// <copyright file="ChronicleIntegrity.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 提供世界线落盘文件的 SHA-256 校验和、.bak 原子轮转与损坏自愈、以及带租约超时的陈旧锁恢复。
// ReadPrimaryStrictAsync、LoadOrHealUnderLockAsync、CommitAtomicAsync、AcquireLeaseAsync
// 由 ChronicleStore 与 ChronicleBackupSnapshot 调用，保证所有附属文件绝不占用 *.json 扩展名。
// 临时文件经 Flush(true) 刷盘后再原子替换；损坏现场隔离为 .corrupt，绝不静默清空玩家进度。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Security.Cryptography;
using System.Text.Json;
using System.Threading;

/// <summary>
/// Atomic file durability, SHA-256 sidecar verification, <c>.bak</c> self-healing, and stale lock recovery helpers.
/// </summary>
public static class ChronicleIntegrity
{
    /// <summary>Maximum serialized UTF-8 byte size permitted for a single timeline file (4 MiB).</summary>
    public const int MaxFileBytes = 4 * 1024 * 1024;

    /// <summary>Computes the 64-character uppercase hexadecimal SHA-256 digest of a byte span.</summary>
    /// <param name="utf8Bytes">Raw UTF-8 payload bytes.</param>
    /// <returns>Uppercase hexadecimal SHA-256 string.</returns>
    public static string ComputeSha256Hex(ReadOnlySpan<byte> utf8Bytes) =>
        Convert.ToHexString(SHA256.HashData(utf8Bytes));

    /// <summary>Checks whether a string is a canonical 64-character uppercase hexadecimal SHA-256 digest.</summary>
    /// <param name="value">Candidate digest string.</param>
    /// <returns><c>true</c> when valid 64-char uppercase hex; otherwise, <c>false</c>.</returns>
    public static bool IsCanonicalDigest(string? value) =>
        value is { Length: 64 }
        && value.All(ch => ch is (>= '0' and <= '9') or (>= 'A' and <= 'F'));

    internal static (byte[] RawUtf8, string Sha256) SerializeVerified(WorldChronicle chronicle)
    {
        var raw = JsonSerializer.SerializeToUtf8Bytes(chronicle);
        if (raw.Length > MaxFileBytes)
        {
            throw new InvalidDataException("Chronicle capacity reached.");
        }

        return (raw, ComputeSha256Hex(raw));
    }

    internal static WorldChronicle DeserializeVerified(ReadOnlySpan<byte> utf8Bytes, string? expectedSha256)
    {
        if (utf8Bytes.IsEmpty)
        {
            throw new IntegrityException("Empty chronicle.");
        }

        if (utf8Bytes.Length > MaxFileBytes)
        {
            throw new InvalidDataException("Oversized chronicle.");
        }

        var chronicle = JsonSerializer.Deserialize<WorldChronicle>(utf8Bytes)
            ?? throw new IntegrityException("Empty chronicle.");
        if (!string.IsNullOrWhiteSpace(expectedSha256))
        {
            var expected = expectedSha256.Trim();
            var actual = ComputeSha256Hex(utf8Bytes);
            if (!string.Equals(actual, expected, StringComparison.OrdinalIgnoreCase))
            {
                throw new IntegrityException("Chronicle SHA-256 checksum mismatch.");
            }
        }

        return chronicle;
    }

    internal static async Task<VerifiedPayload?> ReadPrimaryStrictAsync(string path, CancellationToken ct)
    {
        var bytes = await ReadBoundedFileOrNullAsync(path, ct).ConfigureAwait(false);
        if (bytes is null)
        {
            return null;
        }

        var sidecarSha = await ReadSidecarShaOrNullAsync(path + ".sha256", ct).ConfigureAwait(false);
        var chronicle = DeserializeVerified(bytes, sidecarSha);
        return new VerifiedPayload(chronicle, bytes, ComputeSha256Hex(bytes));
    }

    internal static async Task<(VerifiedPayload? Payload, bool Healed)> LoadOrHealUnderLockAsync(
        string path,
        bool autoHeal,
        CancellationToken ct)
    {
        try
        {
            var primary = await ReadPrimaryStrictAsync(path, ct).ConfigureAwait(false);
            if (primary is not null)
            {
                return (primary, false);
            }

            if (!autoHeal || !File.Exists(path + ".bak"))
            {
                return (null, false);
            }

            var restored = await HealFromVerifiedBackupAsync(path, null, ct).ConfigureAwait(false);
            return (restored, true);
        }
        catch (Exception primaryError) when (autoHeal && primaryError is JsonException or InvalidDataException)
        {
            var restored = await HealFromVerifiedBackupAsync(path, primaryError, ct).ConfigureAwait(false);
            return (restored, true);
        }
    }

    internal static async Task<(byte[] RawUtf8, string Sha256)> CommitAtomicAsync(
        string path,
        WorldChronicle next,
        CancellationToken ct)
    {
        var (raw, sha) = SerializeVerified(next);
        await RotateValidPrimaryToBackupAsync(path, ct).ConfigureAwait(false);
        await WritePayloadAndChecksumAtomicAsync(path, raw, sha, ct).ConfigureAwait(false);
        return (raw, sha);
    }

    internal static async Task WriteRestoredSnapshotAsync(
        string path,
        WorldChronicle chronicle,
        CancellationToken ct)
    {
        var (raw, sha) = SerializeVerified(chronicle);
        await WritePayloadAndChecksumAtomicAsync(path, raw, sha, ct).ConfigureAwait(false);
        await WritePayloadAndChecksumAtomicAsync(path + ".bak", raw, sha, ct).ConfigureAwait(false);
    }

    internal static async Task WriteBytesAtomicAsync(string targetPath, byte[] content, CancellationToken ct)
    {
        var directory = Path.GetDirectoryName(targetPath);
        if (!string.IsNullOrEmpty(directory))
        {
            Directory.CreateDirectory(directory);
        }

        var tempPath = targetPath + "." + Guid.NewGuid().ToString("N") + ".tmp";
        var moved = false;
        try
        {
            await using (var stream = new FileStream(
                tempPath,
                FileMode.CreateNew,
                FileAccess.Write,
                FileShare.None,
                8192,
                useAsync: true))
            {
                await stream.WriteAsync(content.AsMemory(), ct).ConfigureAwait(false);
                await stream.FlushAsync(ct).ConfigureAwait(false);
                FlushToDisk(stream);
            }

            ct.ThrowIfCancellationRequested();
            MoveReplaceWithRetry(tempPath, targetPath);
            moved = true;
        }
        finally
        {
            if (!moved)
            {
                TryDeleteQuietly(tempPath);
            }
        }
    }

    internal static async Task<(FileStream Stream, bool RecoveredStale)> AcquireLeaseAsync(
        string path,
        TimeProvider time,
        TimeSpan staleTimeout,
        TimeSpan acquireTimeout,
        CancellationToken ct)
    {
        var lockPath = path + ".lock";
        var leasePath = path + ".lease";
        var acquireMs = Math.Max(200L, (long)acquireTimeout.TotalMilliseconds);
        var virtualDeadlineMs = time.GetUtcNow().ToUnixTimeMilliseconds() + acquireMs;
        var wallDeadlineTick = Environment.TickCount64 + acquireMs;
        var recoveredStale = false;

        for (var attempt = 0; ; attempt++)
        {
            ct.ThrowIfCancellationRequested();
            try
            {
                var stream = OpenExclusiveLock(lockPath, leasePath, time, staleTimeout);
                return (stream, recoveredStale);
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
            {
                var now = time.GetUtcNow();
                if (IsLockStale(lockPath, leasePath, now, staleTimeout) && TryBreakStaleLock(lockPath, leasePath))
                {
                    recoveredStale = true;
                    continue;
                }

                if (now.ToUnixTimeMilliseconds() >= virtualDeadlineMs
                    || Environment.TickCount64 >= wallDeadlineTick)
                {
                    throw new IOException(
                        $"Timed out acquiring chronicle lock lease for '{Path.GetFileName(path)}'.",
                        ex);
                }

                var cappedAttempt = Math.Min(attempt, 16);
                var delayMs = Math.Min(120, 8 + (7 * cappedAttempt)) + Random.Shared.Next(3, 20);
                await Task.Delay(delayMs, ct).ConfigureAwait(false);
            }
        }
    }

    internal static void SweepStaleTemporaries(string path, DateTime utcNow)
    {
        var dir = Path.GetDirectoryName(path);
        if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir))
        {
            return;
        }

        var prefix = Path.GetFileName(path);
        var cutoff = utcNow.AddHours(-1);
        foreach (var temp in Directory.EnumerateFiles(dir, prefix + ".*.tmp").Take(32))
        {
            if (TryGetLastWriteUtc(temp) < cutoff)
            {
                TryDeleteQuietly(temp);
            }
        }

        foreach (var stale in Directory.EnumerateFiles(dir, prefix + ".lock.stale.*").Take(16))
        {
            if (TryGetLastWriteUtc(stale) < cutoff)
            {
                TryDeleteQuietly(stale);
            }
        }
    }

    private static async Task RotateValidPrimaryToBackupAsync(string path, CancellationToken ct)
    {
        var existing = await ReadBoundedFileOrNullAsync(path, ct).ConfigureAwait(false);
        if (existing is null)
        {
            return;
        }

        var existingSha = await ReadSidecarShaOrNullAsync(path + ".sha256", ct).ConfigureAwait(false);
        try
        {
            _ = DeserializeVerified(existing, existingSha);
        }
        catch (Exception ex) when (ex is JsonException or InvalidDataException)
        {
            // Never overwrite a healthy backup with an unverified or damaged primary file.
            return;
        }

        var verifiedSha = ComputeSha256Hex(existing);
        await WritePayloadAndChecksumAtomicAsync(path + ".bak", existing, verifiedSha, ct).ConfigureAwait(false);
    }

    private static async Task<VerifiedPayload> HealFromVerifiedBackupAsync(
        string path,
        Exception? primaryError,
        CancellationToken ct)
    {
        var bakPath = path + ".bak";
        var bakBytes = await ReadBoundedFileOrNullAsync(bakPath, ct).ConfigureAwait(false);
        if (bakBytes is null)
        {
            throw primaryError ?? new IntegrityException("Missing chronicle backup.");
        }

        var bakSha = await ReadSidecarShaOrNullAsync(bakPath + ".sha256", ct).ConfigureAwait(false);
        WorldChronicle recovered;
        try
        {
            recovered = DeserializeVerified(bakBytes, bakSha);
        }
        catch (Exception ex) when (ex is JsonException or InvalidDataException)
        {
            throw primaryError ?? ex;
        }

        QuarantineCorruptPrimary(path);
        var verifiedSha = ComputeSha256Hex(bakBytes);
        await WritePayloadAndChecksumAtomicAsync(path, bakBytes, verifiedSha, ct).ConfigureAwait(false);
        return new VerifiedPayload(recovered, bakBytes, verifiedSha);
    }

    private static async Task WritePayloadAndChecksumAtomicAsync(
        string targetPath,
        byte[] rawPayload,
        string sha256Hex,
        CancellationToken ct)
    {
        var guid = Guid.NewGuid().ToString("N");
        var tempPayload = targetPath + "." + guid + ".tmp";
        var tempSha = targetPath + ".sha256." + guid + ".tmp";
        var committed = false;
        try
        {
            await WriteTempDurableAsync(tempPayload, rawPayload, ct).ConfigureAwait(false);
            await WriteTempDurableAsync(tempSha, Encoding.ASCII.GetBytes(sha256Hex), ct).ConfigureAwait(false);
            ct.ThrowIfCancellationRequested();
            MoveReplaceWithRetry(tempPayload, targetPath);
            MoveReplaceWithRetry(tempSha, targetPath + ".sha256");
            committed = true;
        }
        finally
        {
            if (!committed)
            {
                TryDeleteQuietly(tempPayload);
                TryDeleteQuietly(tempSha);
            }
        }
    }

    private static async Task WriteTempDurableAsync(string tempPath, byte[] bytes, CancellationToken ct)
    {
        await using var stream = new FileStream(
            tempPath,
            FileMode.CreateNew,
            FileAccess.Write,
            FileShare.None,
            8192,
            useAsync: true);
        await stream.WriteAsync(bytes.AsMemory(), ct).ConfigureAwait(false);
        await stream.FlushAsync(ct).ConfigureAwait(false);
        FlushToDisk(stream);
    }

    private static async Task<byte[]?> ReadBoundedFileOrNullAsync(string path, CancellationToken ct)
    {
        try
        {
            await using var stream = new FileStream(
                path,
                FileMode.Open,
                FileAccess.Read,
                FileShare.Read | FileShare.Delete,
                8192,
                useAsync: true);
            if (stream.Length > MaxFileBytes)
            {
                throw new InvalidDataException("Oversized chronicle.");
            }

            var buffer = new byte[checked((int)stream.Length)];
            var offset = 0;
            while (offset < buffer.Length)
            {
                var read = await stream.ReadAsync(buffer.AsMemory(offset), ct).ConfigureAwait(false);
                if (read == 0)
                {
                    break;
                }

                offset += read;
            }

            return offset == buffer.Length ? buffer : buffer[..offset];
        }
        catch (FileNotFoundException)
        {
            return null;
        }
        catch (DirectoryNotFoundException)
        {
            return null;
        }
    }

    private static async Task<string?> ReadSidecarShaOrNullAsync(string shaPath, CancellationToken ct)
    {
        var raw = await ReadBoundedFileOrNullAsync(shaPath, ct).ConfigureAwait(false);
        return raw is null || raw.Length == 0 ? null : Encoding.UTF8.GetString(raw).Trim();
    }

    private static FileStream OpenExclusiveLock(
        string lockPath,
        string leasePath,
        TimeProvider time,
        TimeSpan staleTimeout)
    {
        if (File.Exists(lockPath) && (File.GetAttributes(lockPath) & FileAttributes.ReadOnly) != 0)
        {
            throw new UnauthorizedAccessException("Chronicle lock file is marked read-only.");
        }

        var stream = new FileStream(lockPath, FileMode.OpenOrCreate, FileAccess.Write, FileShare.None);
        try
        {
            var now = time.GetUtcNow();
            var nowMs = now.ToUnixTimeMilliseconds();
            var ttlMs = Math.Max(1000L, (long)staleTimeout.TotalMilliseconds);
            var lease = new LeaseMetadata(
                Environment.ProcessId,
                nowMs,
                nowMs + ttlMs,
                Guid.NewGuid().ToString("N"));
            var leaseBytes = JsonSerializer.SerializeToUtf8Bytes(lease);
            stream.SetLength(0);
            stream.Write(leaseBytes);
            stream.Flush();
            TryWriteLeaseSidecar(leasePath, leaseBytes, stream, now.UtcDateTime);
            return stream;
        }
        catch
        {
            stream.Dispose();
            throw;
        }
    }

    private static void TryWriteLeaseSidecar(
        string leasePath,
        byte[] leaseBytes,
        FileStream lockStream,
        DateTime acquiredUtc)
    {
        try
        {
            using var sidecar = new FileStream(
                leasePath,
                FileMode.Create,
                FileAccess.Write,
                FileShare.ReadWrite | FileShare.Delete);
            sidecar.Write(leaseBytes);
            sidecar.Flush();
            File.SetLastWriteTimeUtc(lockStream.SafeFileHandle, acquiredUtc);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            // Advisory lease metadata is best-effort; the OS handle lock remains authoritative.
        }
    }

    private static bool IsLockStale(
        string lockPath,
        string leasePath,
        DateTimeOffset now,
        TimeSpan staleTimeout)
    {
        if (TryReadLeaseSidecar(leasePath) is { } lease)
        {
            return now.ToUnixTimeMilliseconds() >= lease.ExpiresUtcMs;
        }

        try
        {
            if (!File.Exists(lockPath))
            {
                return false;
            }

            var modified = File.GetLastWriteTimeUtc(lockPath);
            return now.UtcDateTime - modified >= staleTimeout;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            return false;
        }
    }

    private static LeaseMetadata? TryReadLeaseSidecar(string leasePath)
    {
        try
        {
            if (!File.Exists(leasePath))
            {
                return null;
            }

            using var stream = new FileStream(
                leasePath,
                FileMode.Open,
                FileAccess.Read,
                FileShare.ReadWrite | FileShare.Delete);
            if (stream.Length is <= 0 or > 4096)
            {
                return null;
            }

            return JsonSerializer.Deserialize<LeaseMetadata>(stream);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or JsonException)
        {
            return null;
        }
    }

    private static bool TryBreakStaleLock(string lockPath, string leasePath)
    {
        try
        {
            if (!File.Exists(lockPath))
            {
                return false;
            }

            var attributes = File.GetAttributes(lockPath);
            if ((attributes & FileAttributes.ReadOnly) != 0)
            {
                File.SetAttributes(lockPath, attributes & ~FileAttributes.ReadOnly);
            }

            var retired = lockPath + ".stale." + Guid.NewGuid().ToString("N");
            File.Move(lockPath, retired, overwrite: false);
            TryDeleteQuietly(leasePath);
            TryDeleteQuietly(retired);
            return true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            return false;
        }
    }

    private static void QuarantineCorruptPrimary(string path)
    {
        try
        {
            if (File.Exists(path))
            {
                MoveReplaceWithRetry(path, path + ".corrupt");
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            // Keep healing from verified backup even if quarantine copy contends transiently.
        }
    }

    private static void MoveReplaceWithRetry(string sourceTemp, string destination)
    {
        for (var attempt = 0; ; attempt++)
        {
            try
            {
                File.Move(sourceTemp, destination, overwrite: true);
                return;
            }
            catch (Exception ex) when (attempt < 4 && ex is IOException or UnauthorizedAccessException)
            {
                Thread.Sleep(5 + (attempt * 10));
            }
        }
    }

    private static DateTime TryGetLastWriteUtc(string filePath)
    {
        try
        {
            return File.GetLastWriteTimeUtc(filePath);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            return DateTime.MaxValue;
        }
    }

    private static void TryDeleteQuietly(string filePath)
    {
        try
        {
            if (File.Exists(filePath))
            {
                File.Delete(filePath);
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            // Best-effort temporary file cleanup must never mask primary exceptions.
        }
    }

    // Durable fsync runs in a synchronous helper to satisfy VSTHRD103.
    private static void FlushToDisk(FileStream stream) => stream.Flush(true);

    /// <summary>Verified deserialized chronicle paired with its exact UTF-8 bytes and SHA-256 hex digest.</summary>
    /// <param name="Chronicle">Deserialized worldline instance.</param>
    /// <param name="RawUtf8">Exact serialized UTF-8 byte array.</param>
    /// <param name="Sha256">Uppercase hexadecimal SHA-256 digest.</param>
    public sealed record VerifiedPayload(WorldChronicle Chronicle, byte[] RawUtf8, string Sha256);

    /// <summary>Cross-process lock lease metadata recorded for stale lock inspection and recovery.</summary>
    /// <param name="ProcessId">OS process ID that acquired the lease.</param>
    /// <param name="AcquiredUtcMs">UTC acquisition timestamp in Unix milliseconds.</param>
    /// <param name="ExpiresUtcMs">UTC lease expiration timestamp in Unix milliseconds.</param>
    /// <param name="HolderToken">Opaque unique lease holder token.</param>
    public sealed record LeaseMetadata(
        int ProcessId,
        long AcquiredUtcMs,
        long ExpiresUtcMs,
        string HolderToken);

    /// <summary>
    /// Exception thrown when a persisted chronicle file is empty, truncated, or fails SHA-256 verification.
    /// Derives from <see cref="JsonException"/> to preserve existing caller failure contracts.
    /// </summary>
    public sealed class IntegrityException : JsonException
    {
        /// <summary>Initializes a new instance of the <see cref="IntegrityException"/> class.</summary>
        /// <param name="message">Failure description.</param>
        public IntegrityException(string message)
            : base(message)
        {
        }

        /// <summary>Initializes a new instance of the <see cref="IntegrityException"/> class.</summary>
        /// <param name="message">Failure description.</param>
        /// <param name="innerException">Underlying cause.</param>
        public IntegrityException(string message, Exception? innerException)
            : base(message, innerException)
        {
        }
    }
}

// <copyright file="ChronicleBackupSnapshot.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 定义世界线存储与数据库存档同步导出的原子备份快照包契约。
// ComputeBundleDigest、VerifyBundle
// 由 ChronicleStore.ExportBackupSnapshotAsync 与 ImportBackupSnapshotAsync 调用。
// 导入前强制核对整包 SHA-256、64 位十六进制文件摘要及单世界线载荷完整性。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Threading;

/// <summary>
/// Coordinated point-in-time backup snapshot contract aligning file-backed worldlines with database backups.
/// </summary>
public static class ChronicleBackupSnapshot
{
    /// <summary>Current backup snapshot schema version.</summary>
    public const int CurrentFormatVersion = 1;

    /// <summary>Maximum backup snapshot bundle size permitted on import (64 MiB).</summary>
    public const int MaxBundleBytes = 64 * 1024 * 1024;

    private static readonly JsonSerializerOptions BundleJson = new()
    {
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
        WriteIndented = true,
    };

    /// <summary>Computes the canonical manifest SHA-256 digest over bundle metadata and sorted entries.</summary>
    /// <param name="formatVersion">Snapshot schema version.</param>
    /// <param name="databaseCheckpointTag">Optional external database backup checkpoint or LSN marker.</param>
    /// <param name="entries">Snapshot entries included in the bundle.</param>
    /// <returns>Uppercase 64-character SHA-256 manifest digest.</returns>
    public static string ComputeBundleDigest(
        int formatVersion,
        string? databaseCheckpointTag,
        IReadOnlyList<Entry> entries)
    {
        var builder = new StringBuilder();
        builder.Append("openmu.chronicle.snapshot/v").Append(formatVersion).Append('\n');
        builder.Append("checkpoint=").Append(databaseCheckpointTag ?? string.Empty).Append('\n');
        foreach (var entry in entries.OrderBy(e => e.FileDigest, StringComparer.Ordinal))
        {
            builder.Append(entry.FileDigest)
                .Append(':')
                .Append(entry.Revision)
                .Append(':')
                .Append(entry.Edition)
                .Append(':')
                .Append(entry.PayloadSha256)
                .Append('\n');
        }

        return NarrativeText.Digest(builder.ToString());
    }

    /// <summary>Validates bundle schema version, entry digests, revisions, and manifest SHA-256 integrity.</summary>
    /// <param name="bundle">Candidate snapshot bundle.</param>
    /// <returns><c>true</c> if the bundle is structurally valid and untampered; otherwise, <c>false</c>.</returns>
    public static bool VerifyBundle(Bundle? bundle)
    {
        if (bundle is null
            || bundle.FormatVersion != CurrentFormatVersion
            || bundle.Entries is null
            || bundle.EntryCount != bundle.Entries.Length
            || !ChronicleIntegrity.IsCanonicalDigest(bundle.BundleSha256))
        {
            return false;
        }

        var seen = new HashSet<string>(StringComparer.Ordinal);
        foreach (var entry in bundle.Entries)
        {
            if (entry is null
                || !ChronicleIntegrity.IsCanonicalDigest(entry.FileDigest)
                || !ChronicleIntegrity.IsCanonicalDigest(entry.PayloadSha256)
                || entry.Chronicle is null
                || entry.Revision < 0
                || entry.Chronicle.Revision != entry.Revision
                || !seen.Add(entry.FileDigest))
            {
                return false;
            }
        }

        var expected = ComputeBundleDigest(bundle.FormatVersion, bundle.DatabaseCheckpointTag, bundle.Entries);
        return string.Equals(expected, bundle.BundleSha256, StringComparison.Ordinal);
    }

    internal static Entry CreateEntry(string fileDigest, ChronicleIntegrity.VerifiedPayload verified)
    {
        var chronicle = verified.Chronicle;
        return new Entry(
            fileDigest,
            chronicle.TimelineKey,
            chronicle.Revision,
            chronicle.Edition,
            chronicle.Heroes.Count,
            chronicle.UpdatedAtUtc,
            verified.Sha256,
            chronicle);
    }

    internal static async Task<Bundle> WriteBundleAtomicAsync(
        string destinationPath,
        DateTimeOffset createdAtUtc,
        string? databaseCheckpointTag,
        Entry[] sortedEntries,
        CancellationToken ct)
    {
        var manifestSha = ComputeBundleDigest(CurrentFormatVersion, databaseCheckpointTag, sortedEntries);
        var bundle = new Bundle(
            CurrentFormatVersion,
            createdAtUtc,
            databaseCheckpointTag,
            sortedEntries.Length,
            sortedEntries,
            manifestSha);
        var raw = JsonSerializer.SerializeToUtf8Bytes(bundle, BundleJson);
        if (raw.Length > MaxBundleBytes)
        {
            throw new InvalidDataException("Chronicle backup snapshot exceeds maximum bundle size.");
        }

        await ChronicleIntegrity.WriteBytesAtomicAsync(destinationPath, raw, ct).ConfigureAwait(false);
        return bundle;
    }

    internal static async Task<Bundle> ReadAndVerifyBundleAsync(string snapshotPath, CancellationToken ct)
    {
        await using var stream = new FileStream(
            snapshotPath,
            FileMode.Open,
            FileAccess.Read,
            FileShare.Read,
            8192,
            useAsync: true);
        if (stream.Length <= 0 || stream.Length > MaxBundleBytes)
        {
            throw new ChronicleIntegrity.IntegrityException("Invalid or oversized chronicle snapshot bundle.");
        }

        var raw = new byte[checked((int)stream.Length)];
        var offset = 0;
        while (offset < raw.Length)
        {
            var count = await stream.ReadAsync(raw.AsMemory(offset), ct).ConfigureAwait(false);
            if (count == 0)
            {
                break;
            }

            offset += count;
        }

        var bundle = DeserializeBundle(raw.AsSpan(0, offset));
        if (!VerifyBundle(bundle))
        {
            throw new ChronicleIntegrity.IntegrityException("Chronicle snapshot manifest verification failed.");
        }

        return bundle;
    }

    private static Bundle DeserializeBundle(ReadOnlySpan<byte> utf8Bytes) =>
        JsonSerializer.Deserialize<Bundle>(utf8Bytes)
        ?? throw new ChronicleIntegrity.IntegrityException("Empty chronicle snapshot bundle.");

    /// <summary>Single timeline record captured inside a synchronized backup bundle.</summary>
    /// <param name="FileDigest">64-character uppercase SHA-256 file stem identifying the timeline slot.</param>
    /// <param name="TimelineKey">Logical worldline key when known.</param>
    /// <param name="Revision">Committed optimistic concurrency revision.</param>
    /// <param name="Edition">Active world edition.</param>
    /// <param name="HeroCount">Number of persisted hero arcs.</param>
    /// <param name="UpdatedAtUtc">UTC timestamp of the revision commit.</param>
    /// <param name="PayloadSha256">SHA-256 digest of the source timeline file bytes.</param>
    /// <param name="Chronicle">Full deserialized world chronicle state.</param>
    public sealed record Entry(
        string FileDigest,
        string? TimelineKey,
        long Revision,
        int Edition,
        int HeroCount,
        DateTimeOffset UpdatedAtUtc,
        string PayloadSha256,
        WorldChronicle Chronicle);

    /// <summary>Self-verifying point-in-time archive of all worldlines aligned with a database checkpoint.</summary>
    /// <param name="FormatVersion">Schema version (<c>1</c>).</param>
    /// <param name="CreatedAtUtc">UTC timestamp when the snapshot was exported.</param>
    /// <param name="DatabaseCheckpointTag">Optional PostgreSQL backup label, LSN, or checkpoint tag.</param>
    /// <param name="EntryCount">Exact count of timeline entries in <paramref name="Entries"/>.</param>
    /// <param name="Entries">Deterministically sorted timeline entries.</param>
    /// <param name="BundleSha256">Manifest SHA-256 digest covering version, checkpoint, and entry digests.</param>
    public sealed record Bundle(
        int FormatVersion,
        DateTimeOffset CreatedAtUtc,
        string? DatabaseCheckpointTag,
        int EntryCount,
        Entry[] Entries,
        string BundleSha256);

    /// <summary>Summary returned after atomically restoring a verified backup snapshot bundle.</summary>
    /// <param name="ImportedCount">Number of timeline slots restored.</param>
    /// <param name="MaxRevision">Highest timeline revision restored.</param>
    /// <param name="DatabaseCheckpointTag">Database checkpoint tag carried by the restored bundle.</param>
    public sealed record ImportSummary(
        int ImportedCount,
        long MaxRevision,
        string? DatabaseCheckpointTag);
}

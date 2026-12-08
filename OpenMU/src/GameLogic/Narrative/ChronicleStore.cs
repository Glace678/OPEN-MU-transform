// <copyright file="ChronicleStore.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// 模块导读
// 编年史快照持久化、校验和验证、.bak 损坏自愈、陈旧锁安全恢复与数据库备份同步快照。
// ReadAsync、CommitAsync、UpdateAsync、RecoverAsync、ExportBackupSnapshotAsync、ImportBackupSnapshotAsync
// StoryHost 在该存储的版本协定上提交指令。
// 版本、进程内队列、文件锁及临时文件 Flush(true) 原子发布顺序不可改变。

namespace MUnique.OpenMU.GameLogic.Narrative;

using System.IO;
using System.Threading;

/// <summary>
/// Per-timeline asynchronous queue, cross-process atomic local-volume persistence, <c>.bak</c> self-healing,
/// stale lock recovery, and database-aligned backup snapshot export/import.
/// </summary>
public sealed class ChronicleStore
{
    private static readonly object Registry = new();
    private static readonly Dictionary<string, Gate> Gates = new(
        OperatingSystem.IsWindows() ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal);

    private static long _totalHealed;
    private static long _totalStaleRecovered;

    private readonly string _root;
    private readonly Options _options;
    private long _healed;
    private long _staleRecovered;

    /// <summary>Initializes a new instance of the <see cref="ChronicleStore"/> class with default options.</summary>
    /// <param name="root">Local volume directory holding persisted worldline files.</param>
    public ChronicleStore(string root)
        : this(root, null)
    {
    }

    /// <summary>Initializes a new instance of the <see cref="ChronicleStore"/> class.</summary>
    /// <param name="root">Local volume directory holding persisted worldline files.</param>
    /// <param name="options">Optional clock, lock timeout, and backup self-healing policy.</param>
    public ChronicleStore(string root, Options? options)
    {
        this._root = Path.GetFullPath(root);
        this._options = options ?? new Options();
    }

    /// <summary>Gets the process-wide count of timelines healed from verified <c>.bak</c> files.</summary>
    public static long TotalHealedTimelines => Interlocked.Read(ref _totalHealed);

    /// <summary>Gets the process-wide count of expired stale <c>.lock</c> leases safely broken.</summary>
    public static long TotalStaleLocksRecovered => Interlocked.Read(ref _totalStaleRecovered);

    /// <summary>Gets the count of timelines healed from <c>.bak</c> by this store instance.</summary>
    public long HealedTimelines => Interlocked.Read(ref this._healed);

    /// <summary>Gets the count of expired stale <c>.lock</c> leases recovered by this store instance.</summary>
    public long StaleLocksRecovered => Interlocked.Read(ref this._staleRecovered);

    /// <summary>
    /// Reads and verifies the primary timeline file without mutating disk state.
    /// Throws <see cref="System.Text.Json.JsonException"/> if the primary file is damaged.
    /// </summary>
    /// <param name="id">Logical timeline identifier.</param>
    /// <param name="token">Cancellation token.</param>
    /// <returns>A fresh <see cref="WorldChronicle"/> snapshot, or <c>null</c> when the slot is empty.</returns>
    public async Task<WorldChronicle?> ReadAsync(string id, CancellationToken token)
    {
        var path = this.PathFor(id);
        var gate = AcquireGate(path);
        try
        {
            await gate.Queue.WaitAsync(token).ConfigureAwait(false);
            try
            {
                var verified = await ChronicleIntegrity.ReadPrimaryStrictAsync(path, token).ConfigureAwait(false);
                return verified?.Chronicle;
            }
            finally
            {
                gate.Queue.Release();
            }
        }
        finally
        {
            ReleaseGate(gate);
        }
    }

    /// <summary>
    /// Commits <paramref name="next"/> only when the persisted revision matches <paramref name="expected"/>.
    /// </summary>
    /// <param name="id">Logical timeline identifier.</param>
    /// <param name="expected">Expected current revision (0 for a new slot).</param>
    /// <param name="next">Next worldline state to persist.</param>
    /// <param name="token">Cancellation token.</param>
    /// <returns><c>true</c> if the CAS commit succeeded; otherwise, <c>false</c>.</returns>
    public Task<bool> CommitAsync(string id, long expected, WorldChronicle next, CancellationToken token) =>
        this.UpdateAsync(
            id,
            old => ValueTask.FromResult(
                (old?.Revision ?? 0) == expected
                    ? new Change<bool>(true, next, Retain: false)
                    : new Change<bool>(false)),
            token);

    /// <summary>
    /// Applies a serialized state transition to the latest revision under in-process and cross-process locks.
    /// Do not await external LLM inference or network sends inside <paramref name="change"/>.
    /// </summary>
    /// <typeparam name="T">Caller return value type.</typeparam>
    /// <param name="id">Logical timeline identifier.</param>
    /// <param name="change">Callback receiving an isolated current state and returning optional save intent.</param>
    /// <param name="token">Cancellation token.</param>
    /// <returns>The callback result value.</returns>
    public async Task<T> UpdateAsync<T>(
        string id,
        Func<WorldChronicle?, ValueTask<Change<T>>> change,
        CancellationToken token)
    {
        var path = this.PathFor(id);
        return await this.ExecuteLockedPathAsync(
            path,
            async () =>
            {
                var (loaded, healed) = await ChronicleIntegrity.LoadOrHealUnderLockAsync(
                    path,
                    this._options.AutoHealFromBackup,
                    token).ConfigureAwait(false);
                if (healed)
                {
                    this.RecordHealed();
                }

                var current = loaded?.Chronicle;
                var version = current?.Revision ?? 0;
                var result = await change(current).ConfigureAwait(false);
                if (result.Save is { } next)
                {
                    next.Revision = checked(version + 1);
                    next.TimelineKey ??= id;
                    next.UpdatedAtUtc = this._options.EffectiveTime.GetUtcNow();
                    _ = await ChronicleIntegrity.CommitAtomicAsync(path, next, token).ConfigureAwait(false);
                }

                return result.Value;
            },
            token).ConfigureAwait(false);
    }

    /// <summary>
    /// Acquires the timeline lease and heals a damaged primary file from verified <c>.bak</c>.
    /// </summary>
    /// <param name="id">Logical timeline identifier.</param>
    /// <param name="token">Cancellation token.</param>
    /// <returns>The verified or healed <see cref="WorldChronicle"/>, or <c>null</c> if no slot exists.</returns>
    public Task<WorldChronicle?> RecoverAsync(string id, CancellationToken token = default)
    {
        var path = this.PathFor(id);
        return this.ExecuteLockedPathAsync(
            path,
            async () =>
            {
                var (loaded, healed) = await ChronicleIntegrity.LoadOrHealUnderLockAsync(path, true, token)
                    .ConfigureAwait(false);
                if (healed)
                {
                    this.RecordHealed();
                }

                return loaded?.Chronicle;
            },
            token);
    }

    /// <summary>
    /// Exports a lock-coordinated, SHA-256 verified point-in-time snapshot bundle of all persisted worldlines
    /// so external backup workflows can archive worldlines atomically alongside database dumps.
    /// </summary>
    /// <param name="destinationPath">Target file path for the exported snapshot bundle.</param>
    /// <param name="databaseCheckpointTag">Optional PostgreSQL backup label, LSN, or checkpoint identifier.</param>
    /// <param name="token">Cancellation token.</param>
    /// <returns>The verified exported <see cref="ChronicleBackupSnapshot.Bundle"/>.</returns>
    public async Task<ChronicleBackupSnapshot.Bundle> ExportBackupSnapshotAsync(
        string destinationPath,
        string? databaseCheckpointTag = null,
        CancellationToken token = default)
    {
        var entries = new List<ChronicleBackupSnapshot.Entry>();
        if (Directory.Exists(this._root))
        {
            var files = Directory.GetFiles(this._root, "*.json")
                .OrderBy(p => Path.GetFileNameWithoutExtension(p), StringComparer.Ordinal)
                .ToArray();
            foreach (var filePath in files)
            {
                var digest = Path.GetFileNameWithoutExtension(filePath).ToUpperInvariant();
                if (!ChronicleIntegrity.IsCanonicalDigest(digest))
                {
                    continue;
                }

                var entry = await this.ExportSingleEntryAsync(filePath, digest, token).ConfigureAwait(false);
                if (entry is not null)
                {
                    entries.Add(entry);
                }
            }
        }

        var createdAt = this._options.EffectiveTime.GetUtcNow();
        var sorted = entries.OrderBy(e => e.FileDigest, StringComparer.Ordinal).ToArray();
        return await ChronicleBackupSnapshot.WriteBundleAtomicAsync(
            Path.GetFullPath(destinationPath),
            createdAt,
            databaseCheckpointTag,
            sorted,
            token).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies and atomically restores timelines from a backup snapshot bundle, updating primary and <c>.bak</c>.
    /// </summary>
    /// <param name="snapshotPath">Path to the exported snapshot bundle file.</param>
    /// <param name="token">Cancellation token.</param>
    /// <returns>Summary of restored timelines and database checkpoint metadata.</returns>
    public async Task<ChronicleBackupSnapshot.ImportSummary> ImportBackupSnapshotAsync(
        string snapshotPath,
        CancellationToken token = default)
    {
        var bundle = await ChronicleBackupSnapshot.ReadAndVerifyBundleAsync(
            Path.GetFullPath(snapshotPath),
            token).ConfigureAwait(false);
        Directory.CreateDirectory(this._root);
        long maxRevision = 0;
        var ordered = bundle.Entries.OrderBy(e => e.FileDigest, StringComparer.Ordinal).ToArray();
        foreach (var entry in ordered)
        {
            var targetPath = Path.Combine(this._root, entry.FileDigest + ".json");
            await this.ExecuteLockedPathAsync(
                targetPath,
                async () =>
                {
                    await ChronicleIntegrity.WriteRestoredSnapshotAsync(targetPath, entry.Chronicle, token)
                        .ConfigureAwait(false);
                    return true;
                },
                token).ConfigureAwait(false);
            maxRevision = Math.Max(maxRevision, entry.Revision);
        }

        return new ChronicleBackupSnapshot.ImportSummary(
            ordered.Length,
            maxRevision,
            bundle.DatabaseCheckpointTag);
    }

    private static Gate AcquireGate(string path)
    {
        Gate gate;
        List<Gate>? evicted = null;
        lock (Registry)
        {
            if (!Gates.TryGetValue(path, out gate!))
            {
                evicted = EvictIdleGatesUnderLock();
                Gates[path] = gate = new Gate();
            }

            gate.Users++;
        }

        if (evicted is not null)
        {
            foreach (var old in evicted)
            {
                old.Queue.Dispose();
            }
        }

        return gate;
    }

    private static List<Gate>? EvictIdleGatesUnderLock()
    {
        List<Gate>? evicted = null;
        var cutoff = Environment.TickCount64 - 120_000;
        foreach (var expired in Gates.Where(x => x.Value.Users == 0 && x.Value.LastUse < cutoff).ToArray())
        {
            if (Gates.Remove(expired.Key))
            {
                (evicted ??= []).Add(expired.Value);
            }
        }

        if (Gates.Count >= 96)
        {
            var idle = Gates.Where(x => x.Value.Users == 0).OrderBy(x => x.Value.LastUse).FirstOrDefault();
            if (idle.Key is not null && Gates.Remove(idle.Key))
            {
                (evicted ??= []).Add(idle.Value);
            }
        }

        return evicted;
    }

    private static void ReleaseGate(Gate gate)
    {
        lock (Registry)
        {
            gate.Users--;
            gate.LastUse = Environment.TickCount64;
        }
    }

    private static void SweepIfDue(string path, Gate gate, DateTime utcNow)
    {
        var nowTicks = Environment.TickCount64;
        if (gate.Swept != 0 && nowTicks - gate.Swept < 600_000)
        {
            return;
        }

        gate.Swept = nowTicks;
        ChronicleIntegrity.SweepStaleTemporaries(path, utcNow);
    }

    private async Task<ChronicleBackupSnapshot.Entry?> ExportSingleEntryAsync(
        string filePath,
        string digest,
        CancellationToken token) =>
        await this.ExecuteLockedPathAsync(
            filePath,
            async () =>
            {
                var (loaded, healed) = await ChronicleIntegrity.LoadOrHealUnderLockAsync(
                    filePath,
                    this._options.AutoHealFromBackup,
                    token).ConfigureAwait(false);
                if (healed)
                {
                    this.RecordHealed();
                }

                return loaded is null ? null : ChronicleBackupSnapshot.CreateEntry(digest, loaded);
            },
            token).ConfigureAwait(false);

    private async Task<T> ExecuteLockedPathAsync<T>(
        string path,
        Func<Task<T>> action,
        CancellationToken token)
    {
        var gate = AcquireGate(path);
        try
        {
            await gate.Queue.WaitAsync(token).ConfigureAwait(false);
            try
            {
                Directory.CreateDirectory(this._root);
                var time = this._options.EffectiveTime;
                var (lease, recoveredStale) = await ChronicleIntegrity.AcquireLeaseAsync(
                    path,
                    time,
                    this._options.EffectiveStaleLockTimeout,
                    this._options.EffectiveLockAcquireTimeout,
                    token).ConfigureAwait(false);
                if (recoveredStale)
                {
                    this.RecordStaleRecovered();
                }

                await using (lease.ConfigureAwait(false))
                {
                    SweepIfDue(path, gate, time.GetUtcNow().UtcDateTime);
                    return await action().ConfigureAwait(false);
                }
            }
            finally
            {
                gate.Queue.Release();
            }
        }
        finally
        {
            ReleaseGate(gate);
        }
    }

    private void RecordHealed()
    {
        Interlocked.Increment(ref this._healed);
        Interlocked.Increment(ref _totalHealed);
    }

    private void RecordStaleRecovered()
    {
        Interlocked.Increment(ref this._staleRecovered);
        Interlocked.Increment(ref _totalStaleRecovered);
    }

    private string PathFor(string id) =>
        Path.Combine(this._root, NarrativeText.Digest(id) + ".json");

    /// <summary>
    /// Callback outcome for <see cref="UpdateAsync{T}"/>. When <paramref name="Save"/> is <c>null</c>,
    /// no revision is committed to disk.
    /// </summary>
    /// <typeparam name="T">Return value type.</typeparam>
    /// <param name="Value">Result returned to the caller.</param>
    /// <param name="Save">Modified world chronicle to persist, or <c>null</c> for read-only/aborted turns.</param>
    /// <param name="Retain">Retained for binary/source compatibility with existing callers.</param>
    public sealed record Change<T>(T Value, WorldChronicle? Save = null, bool Retain = true);

    /// <summary>
    /// Durability, stale lock lease, and backup self-healing options for <see cref="ChronicleStore"/>.
    /// </summary>
    /// <param name="Time">Clock source used for lock lease expiration and snapshot timestamps.</param>
    /// <param name="StaleLockTimeout">Threshold after which an unresponsive lock lease may be broken.</param>
    /// <param name="LockAcquireTimeout">Maximum wait budget for acquiring an active lock lease.</param>
    /// <param name="AutoHealFromBackup">Whether updates heal damaged primaries from <c>.bak</c>.</param>
    public sealed record Options(
        TimeProvider? Time = null,
        TimeSpan? StaleLockTimeout = null,
        TimeSpan? LockAcquireTimeout = null,
        bool AutoHealFromBackup = true)
    {
        internal TimeProvider EffectiveTime => this.Time ?? TimeProvider.System;

        internal TimeSpan EffectiveStaleLockTimeout =>
            this.StaleLockTimeout is { TotalMilliseconds: >= 100 } custom
                ? custom
                : TimeSpan.FromSeconds(15);

        internal TimeSpan EffectiveLockAcquireTimeout =>
            this.LockAcquireTimeout is { TotalMilliseconds: >= 50 } custom
                ? custom
                : TimeSpan.FromSeconds(5);
    }

    private sealed class Gate
    {
        internal readonly SemaphoreSlim Queue = new(1);
        internal int Users;
        internal long LastUse;
        internal long Swept;
    }
}

// <copyright file="GuildServerContextContractTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections;
using System.Data;
using System.Data.Common;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Diagnostics;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.EntityFramework;
using Npgsql;
using EfGuild = MUnique.OpenMU.Persistence.EntityFramework.Model.Guild;
using EfGuildMember = MUnique.OpenMU.Persistence.EntityFramework.Model.GuildMember;

/// <summary>
/// Regression tests for <see cref="GuildServerContext"/> tracking, locking, and cancellation contracts.
/// </summary>
[TestFixture]
[NonParallelizable]
public class GuildServerContextContractTests
{
    private sealed class InterceptedGuildContext(
        string connectionString,
        NpgsqlConnection? existingConnection,
        params IInterceptor[] interceptors) : GuildContext
    {
        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            if (existingConnection is not null)
            {
                optionsBuilder.UseNpgsql(existingConnection);
            }
            else
            {
                optionsBuilder.UseNpgsql(connectionString);
            }

            if (interceptors.Length > 0)
            {
                optionsBuilder.AddInterceptors(interceptors);
            }
        }
    }

    private sealed class SuppressConnectionInterceptor : DbConnectionInterceptor
    {
        public override ValueTask<InterceptionResult> ConnectionOpeningAsync(
            DbConnection connection,
            ConnectionEventData eventData,
            InterceptionResult result,
            CancellationToken cancellationToken = default)
        {
            return ValueTask.FromResult(InterceptionResult.Suppress());
        }
    }

    private sealed class SerializationProbeInterceptor(int delayMs) : DbCommandInterceptor
    {
        private int _activeCommands;
        private int _maxConcurrentCommands;
        private int _totalCommands;

        public int MaxConcurrentCommands => Volatile.Read(ref this._maxConcurrentCommands);

        public int TotalCommands => Volatile.Read(ref this._totalCommands);

        public override async ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<DbDataReader> result,
            CancellationToken cancellationToken = default)
        {
            var current = Interlocked.Increment(ref this._activeCommands);
            Interlocked.Increment(ref this._totalCommands);
            UpdateMax(ref this._maxConcurrentCommands, current);
            try
            {
                if (delayMs > 0)
                {
                    await Task.Delay(delayMs, cancellationToken).ConfigureAwait(false);
                }

                DbDataReader reader = command.CommandText.Contains("EXISTS", StringComparison.OrdinalIgnoreCase)
                    ? new SingleBoolDbDataReader(false)
                    : new EmptyDbDataReader();
                return InterceptionResult<DbDataReader>.SuppressWithResult(reader);
            }
            finally
            {
                Interlocked.Decrement(ref this._activeCommands);
            }
        }

        private static void UpdateMax(ref int target, int value)
        {
            while (true)
            {
                var current = Volatile.Read(ref target);
                if (value <= current)
                {
                    return;
                }

                if (Interlocked.CompareExchange(ref target, value, current) == current)
                {
                    return;
                }
            }
        }
    }

    private sealed class SingleBoolDbDataReader(bool value) : EmptyDbDataReader
    {
        private bool _read;

        public override int FieldCount => 1;

        public override bool HasRows => true;

        public override bool Read()
        {
            if (this._read)
            {
                return false;
            }

            this._read = true;
            return true;
        }

        public override Task<bool> ReadAsync(CancellationToken cancellationToken)
            => Task.FromResult(this.Read());

        public override bool GetBoolean(int ordinal) => value;

        public override object GetValue(int ordinal) => value;

        public override bool IsDBNull(int ordinal) => false;

        public override Type GetFieldType(int ordinal) => typeof(bool);
    }

    private class EmptyDbDataReader : DbDataReader
    {
        public override int FieldCount => 0;

        public override int RecordsAffected => 0;

        public override bool HasRows => false;

        public override bool IsClosed => false;

        public override int Depth => 0;

        public override object this[int ordinal] => throw new IndexOutOfRangeException();

        public override object this[string name] => throw new IndexOutOfRangeException();

        public override bool Read() => false;

        public override Task<bool> ReadAsync(CancellationToken cancellationToken) => Task.FromResult(false);

        public override bool NextResult() => false;

        public override Task<bool> NextResultAsync(CancellationToken cancellationToken) => Task.FromResult(false);

        public override bool GetBoolean(int ordinal) => throw new IndexOutOfRangeException();

        public override byte GetByte(int ordinal) => throw new IndexOutOfRangeException();

        public override long GetBytes(int ordinal, long dataOffset, byte[]? buffer, int bufferOffset, int length)
            => throw new IndexOutOfRangeException();

        public override char GetChar(int ordinal) => throw new IndexOutOfRangeException();

        public override long GetChars(int ordinal, long dataOffset, char[]? buffer, int bufferOffset, int length)
            => throw new IndexOutOfRangeException();

        public override string GetDataTypeName(int ordinal) => throw new IndexOutOfRangeException();

        public override DateTime GetDateTime(int ordinal) => throw new IndexOutOfRangeException();

        public override decimal GetDecimal(int ordinal) => throw new IndexOutOfRangeException();

        public override double GetDouble(int ordinal) => throw new IndexOutOfRangeException();

        public override IEnumerator GetEnumerator() => Array.Empty<object>().GetEnumerator();

        public override Type GetFieldType(int ordinal) => throw new IndexOutOfRangeException();

        public override float GetFloat(int ordinal) => throw new IndexOutOfRangeException();

        public override Guid GetGuid(int ordinal) => throw new IndexOutOfRangeException();

        public override short GetInt16(int ordinal) => throw new IndexOutOfRangeException();

        public override int GetInt32(int ordinal) => throw new IndexOutOfRangeException();

        public override long GetInt64(int ordinal) => throw new IndexOutOfRangeException();

        public override string GetName(int ordinal) => throw new IndexOutOfRangeException();

        public override int GetOrdinal(string name) => throw new IndexOutOfRangeException();

        public override string GetString(int ordinal) => throw new IndexOutOfRangeException();

        public override object GetValue(int ordinal) => throw new IndexOutOfRangeException();

        public override int GetValues(object[] values) => 0;

        public override bool IsDBNull(int ordinal) => true;
    }

    private static GuildServerContext Wrap(GuildContext db)
    {
        var repositoryProvider = new NonCachingRepositoryProvider(
            NullLoggerFactory.Instance, null, null, new ContextStack());
        return new GuildServerContext(db, repositoryProvider, NullLogger<GuildServerContext>.Instance);
    }

    /// <summary>
    /// Verifies that a pre-cancelled token aborts all three <see cref="GuildServerContext"/> queries
    /// before executing any database command.
    /// </summary>
    [Test]
    public void CancelledTokenAbortsAllQueriesBeforeDatabase()
    {
        var probe = new SerializationProbeInterceptor(delayMs: 0);
        using var db = new InterceptedGuildContext(
            "Host=127.0.0.1;Port=1;Database=unused",
            existingConnection: null,
            new SuppressConnectionInterceptor(),
            probe);
        using var context = Wrap(db);
        using var cts = new CancellationTokenSource();
        cts.Cancel();

        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await context.GuildWithNameExistsAsync("Alpha", cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await context.GetMemberNamesAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await context.GetAlliancesAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.That(probe.TotalCommands, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that concurrent calls across all three <see cref="GuildServerContext"/> methods
    /// serialize cleanly through the base context lock without overlapping <see cref="DbContext"/> commands.
    /// </summary>
    [Test]
    public async Task ConcurrentCallsSerializeThroughContextLockAsync()
    {
        var probe = new SerializationProbeInterceptor(delayMs: 10);
        using var db = new InterceptedGuildContext(
            "Host=127.0.0.1;Port=1;Database=unused",
            existingConnection: null,
            new SuppressConnectionInterceptor(),
            probe);
        using var context = Wrap(db);

        var tasks = new List<Task>(12);
        for (var i = 0; i < 4; i++)
        {
            tasks.Add(context.GuildWithNameExistsAsync($"G{i}").AsTask());
            tasks.Add(context.GetMemberNamesAsync(Guid.NewGuid()).AsTask());
            tasks.Add(context.GetAlliancesAsync(Guid.NewGuid()).AsTask());
        }

        await Task.WhenAll(tasks).ConfigureAwait(false);

        Assert.That(probe.TotalCommands, Is.EqualTo(12));
        Assert.That(probe.MaxConcurrentCommands, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies against real PostgreSQL 16 that <see cref="GuildServerContext.GetAlliancesAsync"/>
    /// leaves zero entries tracked in the caller <see cref="DbContext.ChangeTracker"/>, populates
    /// <see cref="EfGuild.RawMembers"/>, and allows attaching each returned guild to its own long-lived context.
    /// </summary>
    [Test]
    public async Task PostgreSqlGetAlliancesUsesAsNoTrackingAndCleanAttachAsync()
    {
        var connectionString = Environment.GetEnvironmentVariable("OPENMU_FRAME4_TEST_PG");
        if (string.IsNullOrWhiteSpace(connectionString))
        {
            Assert.Ignore("Requires OPENMU_FRAME4_TEST_PG pointing to a disposable PostgreSQL 16 database.");
        }

        var masterId = Guid.NewGuid();
        var allianceGuildIds = new[] { masterId, Guid.NewGuid(), Guid.NewGuid(), Guid.NewGuid() };

        await using var adminConnection = new NpgsqlConnection(connectionString);
        await adminConnection.OpenAsync().ConfigureAwait(false);
        await using var adminDb = new InterceptedGuildContext(string.Empty, adminConnection);
        await EnsureGuildTablesAsync(adminDb).ConfigureAwait(false);
        await SeedAllianceAsync(adminDb, masterId, allianceGuildIds).ConfigureAwait(false);

        try
        {
            await using var pg = new NpgsqlConnection(connectionString);
            await pg.OpenAsync().ConfigureAwait(false);
            await using var callerDb = new InterceptedGuildContext(string.Empty, pg);
            using var callerContext = Wrap(callerDb);

            var alliedGuilds = await callerContext.GetAlliancesAsync(masterId).ConfigureAwait(false);

            Assert.Multiple(() =>
            {
                Assert.That(alliedGuilds, Has.Count.EqualTo(4));
                Assert.That(callerDb.ChangeTracker.Entries().Count(), Is.EqualTo(0));
                Assert.That(alliedGuilds.Sum(g => g.Members.Count), Is.EqualTo(12));
                Assert.That(alliedGuilds.All(g => g.AllianceGuild is EfGuild master && master.Id == masterId), Is.True);
                var masterGuild = alliedGuilds.Single(g => g.Id == masterId);
                Assert.That(ReferenceEquals(masterGuild.AllianceGuild, masterGuild), Is.True);
            });

            foreach (var guild in alliedGuilds)
            {
                await using var memberConnection = new NpgsqlConnection(connectionString);
                await memberConnection.OpenAsync().ConfigureAwait(false);
                await using var memberDb = new InterceptedGuildContext(string.Empty, memberConnection);
                using var memberContext = Wrap(memberDb);

                memberContext.Attach(guild);
                var expectedTrackedEntries = guild.Id == masterId ? 4 : 5;
                Assert.That(memberDb.ChangeTracker.Entries().Count(), Is.EqualTo(expectedTrackedEntries));
                Assert.That(callerDb.ChangeTracker.Entries().Count(), Is.EqualTo(0));
            }

            await RunAbLatencyAndAllocationBenchmarkAsync(connectionString, masterId).ConfigureAwait(false);
        }
        finally
        {
            await CleanupAllianceAsync(adminDb, allianceGuildIds).ConfigureAwait(false);
        }
    }

    private static async Task RunAbLatencyAndAllocationBenchmarkAsync(string connectionString, Guid masterId)
    {
        const int rounds = 7;
        const int callsPerRound = 50;
        var baselineLatencies = new List<double>(rounds * callsPerRound);
        var candidateLatencies = new List<double>(rounds * callsPerRound);
        long baselineAllocBytes = 0;
        long candidateAllocBytes = 0;

        await using var pg = new NpgsqlConnection(connectionString);
        await pg.OpenAsync().ConfigureAwait(false);
        await using var db = new InterceptedGuildContext(string.Empty, pg);
        using var context = Wrap(db);

        // Warmup both paths once before timing.
        _ = await db.Set<EfGuild>().Where(g => g.AllianceGuildId == masterId)
            .Include(g => g.RawMembers).ToListAsync().ConfigureAwait(false);
        db.ChangeTracker.Clear();
        _ = await context.GetAlliancesAsync(masterId).ConfigureAwait(false);

        for (var round = 0; round < rounds; round++)
        {
            var runBaselineFirst = (round & 1) == 0;
            for (var phase = 0; phase < 2; phase++)
            {
                var isBaseline = (phase == 0) == runBaselineFirst;
                var roundLatencies = new List<double>(callsPerRound);
                long roundAlloc = 0;
                for (var i = 0; i < callsPerRound; i++)
                {
                    db.ChangeTracker.Clear();
                    var allocBefore = GC.GetTotalAllocatedBytes(precise: false);
                    var start = System.Diagnostics.Stopwatch.GetTimestamp();
                    if (isBaseline)
                    {
                        var tracked = await db.Set<EfGuild>()
                            .Where(g => g.AllianceGuildId == masterId)
                            .Include(g => g.RawMembers)
                            .ToListAsync().ConfigureAwait(false);
                        Assert.That(tracked, Has.Count.EqualTo(4));
                        Assert.That(db.ChangeTracker.Entries().Count(), Is.EqualTo(16));
                    }
                    else
                    {
                        var detached = await context.GetAlliancesAsync(masterId).ConfigureAwait(false);
                        Assert.That(detached, Has.Count.EqualTo(4));
                        Assert.That(db.ChangeTracker.Entries().Count(), Is.EqualTo(0));
                    }

                    var elapsedMs = System.Diagnostics.Stopwatch.GetElapsedTime(start).TotalMilliseconds;
                    roundAlloc += Math.Max(0, GC.GetTotalAllocatedBytes(precise: false) - allocBefore);
                    roundLatencies.Add(elapsedMs);
                }

                if (isBaseline)
                {
                    baselineLatencies.AddRange(roundLatencies);
                    baselineAllocBytes += roundAlloc;
                }
                else
                {
                    candidateLatencies.AddRange(roundLatencies);
                    candidateAllocBytes += roundAlloc;
                }
            }
        }

        WriteSummary("baseline_tracked", baselineLatencies, baselineAllocBytes, trackedEntries: 16);
        WriteSummary("candidate_asnotracking_locked", candidateLatencies, candidateAllocBytes, trackedEntries: 0);
    }

    private static void WriteSummary(string label, List<double> latenciesMs, long totalAllocBytes, int trackedEntries)
    {
        latenciesMs.Sort();
        var p50 = Percentile(latenciesMs, 0.50);
        var p95 = Percentile(latenciesMs, 0.95);
        var p99 = Percentile(latenciesMs, 0.99);
        var avgAlloc = totalAllocBytes / Math.Max(1, latenciesMs.Count);
        TestContext.Progress.WriteLine(
            $"pg16_ab variant={label} samples={latenciesMs.Count} tracked_entries={trackedEntries} " +
            $"p50_ms={p50:F4} p95_ms={p95:F4} p99_ms={p99:F4} avg_alloc_bytes={avgAlloc}");
    }

    private static double Percentile(List<double> sorted, double quantile)
    {
        var index = (int)Math.Ceiling(quantile * sorted.Count) - 1;
        return sorted[Math.Clamp(index, 0, sorted.Count - 1)];
    }

    private static async Task EnsureGuildTablesAsync(DbContext db)
    {
        await db.Database.ExecuteSqlRawAsync("""
            CREATE SCHEMA IF NOT EXISTS guild;
            CREATE TABLE IF NOT EXISTS guild."Guild" (
                "Id" uuid PRIMARY KEY,
                "Name" varchar(8) NOT NULL UNIQUE,
                "Logo" bytea NULL,
                "Score" integer NOT NULL DEFAULT 0,
                "Notice" text NULL,
                "HostilityId" uuid NULL REFERENCES guild."Guild"("Id"),
                "AllianceGuildId" uuid NULL REFERENCES guild."Guild"("Id")
            );
            CREATE TABLE IF NOT EXISTS guild."GuildMember" (
                "Id" uuid PRIMARY KEY,
                "GuildId" uuid NOT NULL REFERENCES guild."Guild"("Id") ON DELETE CASCADE,
                "Status" integer NOT NULL DEFAULT 0
            );
            """).ConfigureAwait(false);
    }

    private static async Task SeedAllianceAsync(DbContext db, Guid masterId, Guid[] guildIds)
    {
        for (var i = 0; i < guildIds.Length; i++)
        {
            var guild = new EfGuild
            {
                Id = guildIds[i],
                Name = $"A{i}_{guildIds[i].ToString("N")[..5]}",
                AllianceGuildId = masterId,
                Score = i,
            };

            for (var m = 0; m < 3; m++)
            {
                guild.RawMembers.Add(new EfGuildMember
                {
                    Id = Guid.NewGuid(),
                    GuildId = guild.Id,
                    Status = m == 0 ? GuildPosition.GuildMaster : GuildPosition.NormalMember,
                });
            }

            db.Set<EfGuild>().Add(guild);
        }

        await db.SaveChangesAsync().ConfigureAwait(false);
    }

    private static async Task CleanupAllianceAsync(DbContext db, Guid[] guildIds)
    {
        db.ChangeTracker.Clear();
        await db.Database.ExecuteSqlRawAsync(
            """UPDATE guild."Guild" SET "AllianceGuildId" = NULL WHERE "Id" = ANY({0});""",
            guildIds).ConfigureAwait(false);
        await db.Database.ExecuteSqlRawAsync(
            """DELETE FROM guild."GuildMember" WHERE "GuildId" = ANY({0});""",
            guildIds).ConfigureAwait(false);
        await db.Database.ExecuteSqlRawAsync(
            """DELETE FROM guild."Guild" WHERE "Id" = ANY({0});""",
            guildIds).ConfigureAwait(false);
    }
}

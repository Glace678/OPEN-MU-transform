// <copyright file="SaveBurstContractTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Data.Common;
using System.Diagnostics;
using System.IO.Pipelines;
using System.Threading;
using Microsoft.EntityFrameworkCore.Diagnostics;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using MUnique.OpenMU.Persistence.EntityFramework;
using Npgsql;

[TestFixture]
[NonParallelizable]
public class SaveBurstContractTests
{
    private sealed class Wallet
    {
        public int Id { get; set; }

        public int Balance { get; set; }

        public int Revision { get; set; }
    }

    private sealed class Rows(DbContextOptions<Rows> options) : DbContext(options)
    {
        protected override void OnModelCreating(ModelBuilder model)
        {
            model.Entity<Wallet>(e =>
            {
                e.ToTable("frame4_wallet");
                e.HasKey(x => x.Id);
                e.Property(x => x.Id).ValueGeneratedNever();
                e.Property(x => x.Revision).IsConcurrencyToken();
            });
        }
    }

    private sealed class CommandCounts : DbCommandInterceptor
    {
        public int Count { get; private set; }

        public override ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(DbCommand command, CommandEventData eventData, InterceptionResult<DbDataReader> result, CancellationToken cancellationToken = default)
        {
            this.Count++;
            return ValueTask.FromResult(result);
        }

        public override ValueTask<InterceptionResult<int>> NonQueryExecutingAsync(DbCommand command, CommandEventData eventData, InterceptionResult<int> result, CancellationToken cancellationToken = default)
        {
            this.Count++;
            return ValueTask.FromResult(result);
        }
    }

    private static EntityFrameworkContext Wrap(DbContext db) => new(db, NullLoggerFactory.Instance, new NonCachingRepositoryProvider(NullLoggerFactory.Instance, null, null, new ContextStack()), false, null);

    [Test]
    public async Task NoOpDetectsOnceAndFrozenChangesAreRejectedBeforeSqlAsync()
    {
        using var db = new Rows(new DbContextOptionsBuilder<Rows>().UseNpgsql("Host=127.0.0.1;Port=1;Database=unused").Options);
        using var work = Wrap(db);
        var frozen = new Wallet { Id = 9 };
        ProjectedConfiguration.Freeze(frozen);
        db.Attach(frozen);
        int detections = 0;
        db.ChangeTracker.DetectingAllChanges += (_, _) => ++detections;
        Assert.That(await work.SaveChangesAsync(), Is.True);
        Assert.That(detections, Is.EqualTo(1));
        frozen.Balance++;
        Assert.ThrowsAsync<InvalidOperationException>(async () => await work.SaveChangesAsync());
        Assert.That(db.ChangeTracker.AutoDetectChangesEnabled, Is.True);
        Assert.That(db.Entry(frozen).Property(x => x.Balance).IsModified, Is.True);
        db.ChangeTracker.AutoDetectChangesEnabled = false;
        Assert.ThrowsAsync<InvalidOperationException>(async () => await work.SaveChangesAsync());
        Assert.That(db.ChangeTracker.AutoDetectChangesEnabled, Is.False);
    }

    [Test]
    public async Task PostgreSqlBatchRoundTripAndRollbackAsync()
    {
        var connectionString = Environment.GetEnvironmentVariable("OPENMU_FRAME4_TEST_PG");
        if (string.IsNullOrWhiteSpace(connectionString)) Assert.Ignore("Requires a disposable PostgreSQL connection; only TEMP tables are used.");
        await using var pg = new NpgsqlConnection(connectionString);
        await pg.OpenAsync();
        var counter = new CommandCounts();
        await using var db = new Rows(new DbContextOptionsBuilder<Rows>().UseNpgsql(pg).AddInterceptors(counter).Options);
        using var work = Wrap(db);
        await db.Database.ExecuteSqlRawAsync("""
            CREATE TEMP TABLE frame4_wallet ("Id" int primary key, "Balance" int not null, "Revision" int not null);
            INSERT INTO frame4_wallet SELECT n, 0, 1 FROM generate_series(1,4096) n;
            """);
        var rows = await db.Set<Wallet>().OrderBy(w => w.Id).ToArrayAsync();
        ProjectedConfiguration.Freeze(new object());
        int detections = 0;
        db.ChangeTracker.DetectingAllChanges += (_, _) => ++detections;
        async Task Measure(bool baseline, bool dirty)
        {
            var ms = new List<double>();
            int passes = detections;
            int previousCommands = counter.Count;
            for (int i = 0; i < 510; ++i)
            {
                if (dirty)
                {
                    for (int j = 0; j < 16; ++j) rows[(i * 16 + j) % rows.Length].Balance++;
                }

                var start = Stopwatch.GetTimestamp();
                if (baseline)
                {
                    // Exact pre-change frozen-write guard + default (no configuration listener) EF save.
                    if (db.ChangeTracker.Entries().Any(e => e.State is EntityState.Added or EntityState.Modified or EntityState.Deleted && ProjectedConfiguration.IsFrozen(e.Entity)))
                    {
                        Assert.Fail("Unexpected frozen entity");
                    }

                    await db.SaveChangesAsync();
                }
                else
                {
                    await work.SaveChangesAsync();
                }

                if (i >= 10) ms.Add(Stopwatch.GetElapsedTime(start).TotalMilliseconds);
            }

            int count = detections - passes;
            int commands = counter.Count - previousCommands;
            Assert.That(commands, Is.EqualTo(dirty ? 510 : 0));
            Assert.That(count, Is.EqualTo(510 * (baseline ? 2 : 1)));
            ms.Sort();
            TestContext.Out.WriteLine(FormattableString.Invariant($"save baseline={baseline} dirty={dirty} rows=4096 changed={(dirty ? 16 : 0)} n={ms.Count} detects={count} sql_commands={commands} mean_ms={ms.Average():F4} p99_ms={ms[494]:F4} max_ms={ms[^1]:F4}"));
        }

        await Measure(true, false);
        await Measure(false, false);
        await Measure(true, true);
        await Measure(false, true);
        Assert.That(await db.Set<Wallet>().SumAsync(x => x.Balance), Is.EqualTo(2 * 510 * 16));

        await db.Database.ExecuteSqlRawAsync("""UPDATE frame4_wallet SET "Revision" = 2 WHERE "Id" = 1""");
        rows[0].Balance += 10;
        Assert.That(await work.SaveChangesAsync(), Is.True);
        Assert.That(rows[0].Revision, Is.EqualTo(2));
        var stored = await db.Set<Wallet>().AsNoTracking().SingleAsync(w => w.Id == 1);
        Assert.That(stored.Balance, Is.EqualTo(rows[0].Balance));

        // A missing updated row cannot turn into "success", and another row in
        // the same write set must not commit if the transaction aborts.
        await db.Database.ExecuteSqlRawAsync("""DELETE FROM frame4_wallet WHERE "Id" = 2""");
        rows[1].Balance++;
        var oldThird = rows[2].Balance++;
        Assert.ThrowsAsync<DbUpdateConcurrencyException>(async () => await work.SaveChangesAsync());
        Assert.That(await db.Set<Wallet>().Where(w => w.Id == 3).Select(w => w.Balance).SingleAsync(), Is.EqualTo(oldThird));
        Assert.That(db.Entry(rows[1]).State, Is.EqualTo(EntityState.Modified));
    }

    // One .NET process: a continuous producer emits actual damage packets while
    // another worker checkpoints the same fixed workload to a real database.
    // Time is descriptive, never a CI threshold. Both sides must conserve data.
    [Test]
    public async Task DamageWavesOverlapPostgresAutosavesAsync()
    {
        var connectionString = Environment.GetEnvironmentVariable("OPENMU_FRAME4_TEST_PG");
        if (string.IsNullOrWhiteSpace(connectionString)) Assert.Ignore("Requires a disposable PostgreSQL connection; uses only TEMP tables.");
        const int waves = 16384, saves = 192, targets = 32;
        ulong? referenceDigest = null;
        for (var round = 0; round < 3; round++)
        {
            foreach (var baseline in new[] { round % 2 == 0, round % 2 != 0 })
            {
                await using var pg = new NpgsqlConnection(connectionString);
                await pg.OpenAsync();
                var commands = new CommandCounts();
                await using var db = new Rows(new DbContextOptionsBuilder<Rows>().UseNpgsql(pg).AddInterceptors(commands).Options);
                using var work = Wrap(db);
                await db.Database.ExecuteSqlRawAsync("""
                    CREATE TEMP TABLE frame4_wallet ("Id" int primary key, "Balance" int not null, "Revision" int not null);
                    INSERT INTO frame4_wallet SELECT n, 0, 1 FROM generate_series(1,4096) n;
                    """);
                var rows = await db.Set<Wallet>().OrderBy(x => x.Id).ToArrayAsync();
                ProjectedConfiguration.Freeze(new object());
                int scans = 0;
                db.ChangeTracker.DetectingAllChanges += (_, _) => ++scans;
                var pipe = new DuplexPipe(new PipeOptions(pauseWriterThreshold: 0, resumeWriterThreshold: 0));
                using var connection = new Connection(pipe, null, null, NullLogger<Connection>.Instance);
                ulong digest = 14695981039346656037UL;
                void Wave()
                {
                    for (ushort target = 0; target < targets; target++)
                    {
                        var write = baseline ? PreviousHit(connection, target) : connection.SendObjectHitAsync(0x11, target, (ushort)(100 + target), DamageKind.CriticalBlue, false, false, true, false, 5);
                        if (!write.IsCompletedSuccessfully) throw new InvalidOperationException("Unexpected pipe suspension");
                        write.GetAwaiter().GetResult();
                    }

                    if (!pipe.SendPipe.Reader.TryRead(out var read) || read.Buffer.Length != targets * ObjectHitRef.Length) throw new InvalidOperationException("Incomplete wave");
                    foreach (var segment in read.Buffer)
                        foreach (byte b in segment.Span) digest = unchecked((digest ^ b) * 1099511628211UL);
                    pipe.SendPipe.Reader.AdvanceTo(read.Buffer.End);
                }

                async Task SaveAsync(int n)
                {
                    for (int j = 0; j < 16; ++j) rows[(n * 16 + j) % rows.Length].Balance++;
                    if (baseline)
                    {
                        if (db.ChangeTracker.Entries().Any(e => e.State is EntityState.Added or EntityState.Modified or EntityState.Deleted && ProjectedConfiguration.IsFrozen(e.Entity))) throw new InvalidOperationException("Unexpected frozen row");
                        await db.SaveChangesAsync();
                    }
                    else
                    {
                        await work.SaveChangesAsync();
                    }
                }

                for (var i = 0; i < 100; i++) Wave();
                for (var i = 0; i < 10; i++) await SaveAsync(i);
                int priorCommands = commands.Count, priorScans = scans;
                var gate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                var ready = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                var producer = Task.Run(async () =>
                {
                    ready.SetResult();
                    await gate.Task;
                    var start = Stopwatch.GetTimestamp();
                    for (var i = 0; i < waves; i++) Wave();
                    return (Start: start, End: Stopwatch.GetTimestamp());
                });
                await ready.Task;
                var saveTimes = new double[saves];
                var saveStart = Stopwatch.GetTimestamp();
                gate.SetResult();
                for (var i = 0; i < saves; i++)
                {
                    var start = Stopwatch.GetTimestamp();
                    await SaveAsync(i + 10);
                    saveTimes[i] = Stopwatch.GetElapsedTime(start).TotalMilliseconds;
                }

                var saveEnd = Stopwatch.GetTimestamp();
                var send = await producer;
                var end = Math.Max(saveEnd, send.End);
                var overlap = Math.Min(saveEnd, send.End) - Math.Max(saveStart, send.Start);
                Assert.That(overlap, Is.GreaterThan(0), "The two workers did not actually overlap");
                Assert.That(commands.Count - priorCommands, Is.EqualTo(saves));
                Assert.That(scans - priorScans, Is.EqualTo(saves * (baseline ? 2 : 1)));
                Assert.That(await db.Set<Wallet>().SumAsync(x => x.Balance), Is.EqualTo(16 * (saves + 10)));
                referenceDigest ??= digest;
                Assert.That(digest, Is.EqualTo(referenceDigest));
                Array.Sort(saveTimes);
                TestContext.Out.WriteLine(FormattableString.Invariant($"mixed round={round + 1} baseline={baseline} packets={waves * targets} saves={saves} total_ms={Stopwatch.GetElapsedTime(saveStart, end).TotalMilliseconds:F3} overlap_ms={overlap * 1000.0 / Stopwatch.Frequency:F3} send_pps={waves * targets / Stopwatch.GetElapsedTime(send.Start, send.End).TotalSeconds:F0} save_p99_ms={saveTimes[(int)Math.Ceiling(saves * 0.99) - 1]:F3} sql={saves} detects={scans - priorScans}"));
            }
        }
    }

    // Exact previous generated encoder for this normal hit notification.
    private static ValueTask PreviousHit(Connection c, ushort target)
    {
        int Write()
        {
            var span = c.Output.GetSpan(ObjectHitRef.Length)[..ObjectHitRef.Length];
            span.Clear();
            var p = new ObjectHitRef(span);
            p.HeaderCode = 0x11;
            p.ObjectId = target;
            p.HealthDamage = (ushort)(100 + target);
            p.Kind = DamageKind.CriticalBlue;
            p.IsRageFighterStreakHit = false;
            p.IsRageFighterStreakFinalHit = false;
            p.IsDoubleDamage = true;
            p.IsTripleDamage = false;
            p.ShieldDamage = 5;
            return p.Header.Length;
        }

        return c.SendAsync(Write);
    }
}

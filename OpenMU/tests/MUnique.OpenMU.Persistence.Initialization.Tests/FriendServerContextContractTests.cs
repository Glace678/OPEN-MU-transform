// <copyright file="FriendServerContextContractTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Data.Common;
using System.Diagnostics;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Diagnostics;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Model;
using Npgsql;

/// <summary>
/// Contract, concurrency, cancellation, and PostgreSQL 16 benchmark tests for <see cref="FriendServerContext"/>.
/// </summary>
[TestFixture]
[NonParallelizable]
public sealed class FriendServerContextContractTests
{
    private sealed class CommandCounter : DbCommandInterceptor
    {
        private int _count;

        public int Count => Volatile.Read(ref this._count);

        public void Reset() => Interlocked.Exchange(ref this._count, 0);

        public override ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<DbDataReader> result,
            CancellationToken cancellationToken = default)
        {
            Interlocked.Increment(ref this._count);
            return ValueTask.FromResult(result);
        }

        public override ValueTask<InterceptionResult<int>> NonQueryExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<int> result,
            CancellationToken cancellationToken = default)
        {
            Interlocked.Increment(ref this._count);
            return ValueTask.FromResult(result);
        }
    }

    /// <summary>
    /// Verifies that cancelled tokens abort all <see cref="FriendServerContext"/> operations before hitting SQL.
    /// </summary>
    [Test]
    public void CancelledTokenAbortsOperationsBeforeSql()
    {
        var counter = new CommandCounter();
        var options = new DbContextOptionsBuilder<FriendContext>()
            .UseNpgsql("Host=127.0.0.1;Port=1;Database=unused")
            .AddInterceptors(counter)
            .Options;
        using var friendContext = CreateFriendServerContext(options);
        using var cts = new CancellationTokenSource();
        cts.Cancel();

        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.CreateNewFriendAsync("Alice", "Bob", cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.GetFriendByNamesAsync("Alice", "Bob", cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.GetFriendsAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.GetFriendNamesAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.GetAcceptedFriendNamesAsync(Guid.NewGuid(), new[] { "Bob" }, cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.GetOpenFriendRequesterNamesAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.DeleteAsync("Alice", "Bob", cts.Token).ConfigureAwait(false));
        Assert.CatchAsync<OperationCanceledException>(async () =>
            await friendContext.DeleteBothDirectionsAsync("Alice", "Bob", cts.Token).ConfigureAwait(false));

        Assert.That(counter.Count, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that <see cref="FriendServerContext.CreateNewFriendAsync"/> rejects empty names before SQL.
    /// </summary>
    [Test]
    public void CreateNewFriendRejectsEmptyNamesBeforeSql()
    {
        var counter = new CommandCounter();
        var options = new DbContextOptionsBuilder<FriendContext>()
            .UseNpgsql("Host=127.0.0.1;Port=1;Database=unused")
            .AddInterceptors(counter)
            .Options;
        using var friendContext = CreateFriendServerContext(options);

        Assert.ThrowsAsync<ArgumentException>(async () =>
            await friendContext.CreateNewFriendAsync(string.Empty, "Bob").ConfigureAwait(false));
        Assert.ThrowsAsync<ArgumentException>(async () =>
            await friendContext.CreateNewFriendAsync("Alice", "   ").ConfigureAwait(false));
        Assert.That(counter.Count, Is.EqualTo(0));
        Assert.That(friendContext.Context.ChangeTracker.Entries().ToList(), Is.Empty);
    }

    /// <summary>
    /// Verifies single-query character resolution, missing-name rejection without Guid.Empty,
    /// one-command bidirectional delete, AsNoTracking reads, Lock serialization, and cancellation on PostgreSQL 16.
    /// </summary>
    [Test]
    public async Task PostgreSql16FriendServerContextContractsAsync()
    {
        var connectionString = GetPostgresConnectionString();
        if (string.IsNullOrWhiteSpace(connectionString))
        {
            Assert.Ignore("Requires an isolated PostgreSQL 16 connection via OPENMU_OMU07_TEST_PG or OPENMU_FRAME4_TEST_PG.");
        }

        await EnsureSchemaAndResetAsync(connectionString).ConfigureAwait(false);
        var aliceId = Guid.NewGuid();
        var bobId = Guid.NewGuid();
        var carolId = Guid.NewGuid();
        await SeedCharactersAsync(connectionString, (aliceId, "Alice"), (bobId, "Bob"), (carolId, "Carol"))
            .ConfigureAwait(false);

        var counter = new CommandCounter();
        var options = new DbContextOptionsBuilder<FriendContext>()
            .UseNpgsql(connectionString)
            .AddInterceptors(counter)
            .Options;

        // 1. CreateNewFriendAsync resolves both characters in 1 SQL query and rejects missing names without Guid.Empty.
        using (var ctx = CreateFriendServerContext(options))
        {
            counter.Reset();
            var created = await ctx.CreateNewFriendAsync("Alice", "Bob").ConfigureAwait(false);
            Assert.That(counter.Count, Is.EqualTo(1), "CreateNewFriendAsync must resolve both names in one SQL query.");
            Assert.That(created.CharacterId, Is.EqualTo(aliceId));
            Assert.That(created.FriendId, Is.EqualTo(bobId));
            created.Accepted = true;
            created.RequestOpen = false;

            var reverse = await ctx.CreateNewFriendAsync("Bob", "Alice").ConfigureAwait(false);
            reverse.Accepted = true;
            reverse.RequestOpen = false;

            var pending = await ctx.CreateNewFriendAsync("Alice", "Carol").ConfigureAwait(false);
            pending.Accepted = false;
            pending.RequestOpen = true;

            Assert.That(await ctx.SaveChangesAsync().ConfigureAwait(false), Is.True);
        }

        using (var ctx = CreateFriendServerContext(options))
        {
            counter.Reset();
            Assert.ThrowsAsync<InvalidOperationException>(async () =>
                await ctx.CreateNewFriendAsync("Alice", "MissingHero").ConfigureAwait(false));
            Assert.That(counter.Count, Is.EqualTo(1));
            Assert.That(ctx.Context.ChangeTracker.Entries().ToList(), Is.Empty);

            Assert.ThrowsAsync<InvalidOperationException>(async () =>
                await ctx.CreateNewFriendAsync("MissingHero", "Bob").ConfigureAwait(false));
            Assert.That(ctx.Context.ChangeTracker.Entries().ToList(), Is.Empty);
        }

        await AssertNoEmptyGuidRowsAsync(connectionString).ConfigureAwait(false);

        // 2. Read-only queries use AsNoTracking and batched accepted check executes in 1 SQL command.
        using (var ctx = CreateFriendServerContext(options))
        {
            var friendViews = (await ctx.GetFriendsAsync(aliceId).ConfigureAwait(false)).ToList();
            Assert.That(friendViews, Has.Count.EqualTo(2));

            var friendNames = (await ctx.GetFriendNamesAsync(aliceId).ConfigureAwait(false)).ToList();
            Assert.That(friendNames, Is.EquivalentTo(new[] { "Bob", "Carol" }));

            var openRequesters = (await ctx.GetOpenFriendRequesterNamesAsync(carolId).ConfigureAwait(false)).ToList();
            Assert.That(openRequesters, Is.EquivalentTo(new[] { "Alice" }));

            counter.Reset();
            var accepted = await ctx.GetAcceptedFriendNamesAsync(aliceId, new[] { "Bob", "Carol", "Nobody" })
                .ConfigureAwait(false);
            Assert.That(counter.Count, Is.EqualTo(1));
            Assert.That(accepted, Is.EquivalentTo(new[] { "Bob" }));
            Assert.That(ctx.Context.ChangeTracker.Entries().ToList(), Is.Empty, "Read-only queries must be AsNoTracking.");
        }

        // 3. Concurrent calls on the same FriendServerContext are serialized by this.Lock.
        using (var ctx = CreateFriendServerContext(options))
        {
            var tasks = Enumerable.Range(0, 16)
                .Select(i => (i % 3) switch
                {
                    0 => ctx.GetFriendNamesAsync(aliceId).AsTask().ContinueWith(t => t.Result.Count()),
                    1 => ctx.GetAcceptedFriendNamesAsync(aliceId, new[] { "Bob", "Carol" }).AsTask().ContinueWith(t => t.Result.Count),
                    _ => ctx.GetOpenFriendRequesterNamesAsync(carolId).AsTask().ContinueWith(t => t.Result.Count()),
                })
                .ToArray();

            var counts = await Task.WhenAll(tasks).ConfigureAwait(false);
            Assert.That(counts, Has.Length.EqualTo(16));
            Assert.That(counts.All(c => c > 0), Is.True);
        }

        // 4. DeleteBothDirectionsAsync removes both directions in exactly 1 SQL command.
        using (var ctx = CreateFriendServerContext(options))
        {
            counter.Reset();
            var deletedCount = await ctx.DeleteBothDirectionsAsync("Alice", "Bob").ConfigureAwait(false);
            Assert.That(deletedCount, Is.EqualTo(2));
            Assert.That(counter.Count, Is.EqualTo(1), "Bidirectional delete must execute in one SQL command.");
            Assert.That(await ctx.GetAcceptedFriendNamesAsync(aliceId, new[] { "Bob" }).ConfigureAwait(false), Is.Empty);
            Assert.That(await ctx.GetAcceptedFriendNamesAsync(bobId, new[] { "Alice" }).ConfigureAwait(false), Is.Empty);
        }
    }

    /// <summary>
    /// Runs an isolated PostgreSQL 16 synthetic A/B benchmark (>= 5 iterations) for 10-friend login
    /// and bidirectional delete, reporting p50, p95, p99 latency and allocations.
    /// </summary>
    [Test]
    public async Task PostgreSql16BenchmarkTenFriendLoginAndBidirectionalDeleteAsync()
    {
        var connectionString = GetPostgresConnectionString();
        if (string.IsNullOrWhiteSpace(connectionString))
        {
            Assert.Ignore("Requires an isolated PostgreSQL 16 connection via OPENMU_OMU07_TEST_PG or OPENMU_FRAME4_TEST_PG.");
        }

        await EnsureSchemaAndResetAsync(connectionString).ConfigureAwait(false);
        var heroId = Guid.NewGuid();
        var friendIds = Enumerable.Range(0, 10).Select(_ => Guid.NewGuid()).ToArray();
        var friendNames = Enumerable.Range(0, 10).Select(i => $"BenchFriend{i:D2}").ToArray();
        var characters = new List<(Guid Id, string Name)> { (heroId, "BenchHero") };
        for (var i = 0; i < 10; i++)
        {
            characters.Add((friendIds[i], friendNames[i]));
        }

        // Seed extra noise characters & friendships to resemble realistic table size.
        var noiseIds = Enumerable.Range(0, 200).Select(_ => Guid.NewGuid()).ToArray();
        for (var i = 0; i < noiseIds.Length; i++)
        {
            characters.Add((noiseIds[i], $"NoiseChar{i:D4}"));
        }

        await SeedCharactersAsync(connectionString, characters.ToArray()).ConfigureAwait(false);
        await SeedFriendshipsAsync(connectionString, heroId, friendIds, noiseIds).ConfigureAwait(false);

        var counter = new CommandCounter();
        var options = new DbContextOptionsBuilder<FriendContext>()
            .UseNpgsql(connectionString)
            .AddInterceptors(counter)
            .Options;

        const int abRuns = 5;
        const int opsPerRun = 40;
        var loginBaselineMs = new List<double>(abRuns * opsPerRun);
        var loginBatchedMs = new List<double>(abRuns * opsPerRun);
        long loginBaselineAlloc = 0;
        long loginBatchedAlloc = 0;
        int loginBaselineCommands = 0;
        int loginBatchedCommands = 0;

        // Warmup both paths.
        await RunBaselineLoginAsync(options, heroId, "BenchHero", friendNames).ConfigureAwait(false);
        await RunBatchedLoginAsync(options, heroId, friendNames).ConfigureAwait(false);

        for (var run = 0; run < abRuns; run++)
        {
            for (var op = 0; op < opsPerRun; op++)
            {
                counter.Reset();
                var allocBefore = GC.GetTotalAllocatedBytes(precise: false);
                var t0 = Stopwatch.GetTimestamp();
                var baselineCount = await RunBaselineLoginAsync(options, heroId, "BenchHero", friendNames).ConfigureAwait(false);
                var elapsedMs = Stopwatch.GetElapsedTime(t0).TotalMilliseconds;
                loginBaselineAlloc += GC.GetTotalAllocatedBytes(precise: false) - allocBefore;
                loginBaselineCommands = counter.Count;
                Assert.That(baselineCount, Is.EqualTo(10));
                loginBaselineMs.Add(elapsedMs);

                counter.Reset();
                allocBefore = GC.GetTotalAllocatedBytes(precise: false);
                t0 = Stopwatch.GetTimestamp();
                var batchedCount = await RunBatchedLoginAsync(options, heroId, friendNames).ConfigureAwait(false);
                elapsedMs = Stopwatch.GetElapsedTime(t0).TotalMilliseconds;
                loginBatchedAlloc += GC.GetTotalAllocatedBytes(precise: false) - allocBefore;
                loginBatchedCommands = counter.Count;
                Assert.That(batchedCount, Is.EqualTo(10));
                loginBatchedMs.Add(elapsedMs);
            }
        }

        var deleteBaselineMs = new List<double>(abRuns * 10);
        var deleteSetBasedMs = new List<double>(abRuns * 10);
        long deleteBaselineAlloc = 0;
        long deleteSetBasedAlloc = 0;
        int deleteBaselineCommands = 0;
        int deleteSetBasedCommands = 0;

        for (var run = 0; run < abRuns; run++)
        {
            for (var op = 0; op < 10; op++)
            {
                var targetId = friendIds[op];
                var targetName = friendNames[op];

                await ReinsertPairAsync(connectionString, heroId, targetId).ConfigureAwait(false);
                counter.Reset();
                var allocBefore = GC.GetTotalAllocatedBytes(precise: false);
                var t0 = Stopwatch.GetTimestamp();
                await RunBaselineBidirectionalDeleteAsync(options, "BenchHero", targetName).ConfigureAwait(false);
                var elapsedMs = Stopwatch.GetElapsedTime(t0).TotalMilliseconds;
                deleteBaselineAlloc += GC.GetTotalAllocatedBytes(precise: false) - allocBefore;
                deleteBaselineCommands = counter.Count;
                deleteBaselineMs.Add(elapsedMs);

                await ReinsertPairAsync(connectionString, heroId, targetId).ConfigureAwait(false);
                counter.Reset();
                allocBefore = GC.GetTotalAllocatedBytes(precise: false);
                t0 = Stopwatch.GetTimestamp();
                using (var ctx = CreateFriendServerContext(options))
                {
                    var deleted = await ctx.DeleteBothDirectionsAsync("BenchHero", targetName).ConfigureAwait(false);
                    Assert.That(deleted, Is.EqualTo(2));
                }

                elapsedMs = Stopwatch.GetElapsedTime(t0).TotalMilliseconds;
                deleteSetBasedAlloc += GC.GetTotalAllocatedBytes(precise: false) - allocBefore;
                deleteSetBasedCommands = counter.Count;
                deleteSetBasedMs.Add(elapsedMs);
            }
        }

        var (baseP50, baseP95, baseP99) = Percentiles(loginBaselineMs);
        var (batchP50, batchP95, batchP99) = Percentiles(loginBatchedMs);
        var (delBaseP50, delBaseP95, delBaseP99) = Percentiles(deleteBaselineMs);
        var (delSetP50, delSetP95, delSetP99) = Percentiles(deleteSetBasedMs);

        var totalLoginOps = abRuns * opsPerRun;
        var totalDeleteOps = abRuns * 10;
        TestContext.WriteLine(
            $"OMU-07 PG16 10-Friend Login ({abRuns} A/B runs, {totalLoginOps} ops/variant):\n" +
            $"  Baseline (N+1 tracked): cmds={loginBaselineCommands} p50={baseP50:F3}ms p95={baseP95:F3}ms p99={baseP99:F3}ms alloc={loginBaselineAlloc / (double)totalLoginOps / 1024.0:F1}KB/op\n" +
            $"  Batched (AsNoTracking): cmds={loginBatchedCommands} p50={batchP50:F3}ms p95={batchP95:F3}ms p99={batchP99:F3}ms alloc={loginBatchedAlloc / (double)totalLoginOps / 1024.0:F1}KB/op");
        TestContext.WriteLine(
            $"OMU-07 PG16 Bidirectional Delete ({abRuns} A/B runs, {totalDeleteOps} ops/variant):\n" +
            $"  Baseline (tracked RemoveRange): cmds={deleteBaselineCommands} p50={delBaseP50:F3}ms p95={delBaseP95:F3}ms p99={delBaseP99:F3}ms alloc={deleteBaselineAlloc / (double)totalDeleteOps / 1024.0:F1}KB/op\n" +
            $"  Set-based (ExecuteDeleteAsync): cmds={deleteSetBasedCommands} p50={delSetP50:F3}ms p95={delSetP95:F3}ms p99={delSetP99:F3}ms alloc={deleteSetBasedAlloc / (double)totalDeleteOps / 1024.0:F1}KB/op");

        Assert.That(loginBaselineCommands, Is.EqualTo(12));
        Assert.That(loginBatchedCommands, Is.EqualTo(3));
        Assert.That(batchP95, Is.LessThan(baseP95), "Batched login p95 must be lower than N+1 baseline.");
        Assert.That(deleteBaselineCommands, Is.EqualTo(3));
        Assert.That(deleteSetBasedCommands, Is.EqualTo(1));
    }

    private static string? GetPostgresConnectionString()
        => Environment.GetEnvironmentVariable("OPENMU_OMU07_TEST_PG")
           ?? Environment.GetEnvironmentVariable("OPENMU_FRAME4_TEST_PG");

    private static FriendServerContext CreateFriendServerContext(DbContextOptions<FriendContext> options)
    {
        var dbContext = new FriendContext(options);
        var repoProvider = new NonCachingRepositoryProvider(NullLoggerFactory.Instance, null, null, new ContextStack());
        return new FriendServerContext(dbContext, repoProvider, NullLogger<FriendServerContext>.Instance);
    }

    private static async Task<int> RunBaselineLoginAsync(
        DbContextOptions<FriendContext> options,
        Guid characterId,
        string characterName,
        string[] onlineFriends)
    {
        using (var initCtx = CreateFriendServerContext(options))
        {
            _ = (await initCtx.GetFriendNamesAsync(characterId).ConfigureAwait(false)).ToList();
            _ = (await initCtx.GetOpenFriendRequesterNamesAsync(characterId).ConfigureAwait(false)).ToList();
        }

        var verified = 0;
        foreach (var friendName in onlineFriends)
        {
            using var pairCtx = CreateFriendServerContext(options);
            var item = await pairCtx.GetFriendByNamesAsync(characterName, friendName).ConfigureAwait(false);
            if (item is { Accepted: true, RequestOpen: false })
            {
                verified++;
            }
        }

        return verified;
    }

    private static async Task<int> RunBatchedLoginAsync(
        DbContextOptions<FriendContext> options,
        Guid characterId,
        string[] onlineFriends)
    {
        using var initCtx = CreateFriendServerContext(options);
        _ = (await initCtx.GetFriendNamesAsync(characterId).ConfigureAwait(false)).ToList();
        _ = (await initCtx.GetOpenFriendRequesterNamesAsync(characterId).ConfigureAwait(false)).ToList();

        using var batchCtx = CreateFriendServerContext(options);
        var accepted = await batchCtx.GetAcceptedFriendNamesAsync(characterId, onlineFriends).ConfigureAwait(false);
        return accepted.Count;
    }

    private static async Task RunBaselineBidirectionalDeleteAsync(
        DbContextOptions<FriendContext> options,
        string firstName,
        string secondName)
    {
        using var db = new FriendContext(options);
        var forward = await (from friend in db.Set<Friend>()
                             join friendCharacter in db.Set<CharacterName>() on friend.FriendId equals friendCharacter.Id
                             join character in db.Set<CharacterName>() on friend.CharacterId equals character.Id
                             where friendCharacter.Name == secondName && character.Name == firstName
                             select friend).ToListAsync().ConfigureAwait(false);
        db.RemoveRange(forward);

        var reverse = await (from friend in db.Set<Friend>()
                             join friendCharacter in db.Set<CharacterName>() on friend.FriendId equals friendCharacter.Id
                             join character in db.Set<CharacterName>() on friend.CharacterId equals character.Id
                             where friendCharacter.Name == firstName && character.Name == secondName
                             select friend).ToListAsync().ConfigureAwait(false);
        db.RemoveRange(reverse);

        await db.SaveChangesAsync().ConfigureAwait(false);
    }

    private static async Task EnsureSchemaAndResetAsync(string connectionString)
    {
        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync().ConfigureAwait(false);
        await using var cmd = conn.CreateCommand();
        cmd.CommandText = """
            CREATE SCHEMA IF NOT EXISTS data;
            CREATE SCHEMA IF NOT EXISTS friend;
            CREATE TABLE IF NOT EXISTS data."Character" (
                "Id" uuid PRIMARY KEY,
                "Name" text NOT NULL
            );
            CREATE TABLE IF NOT EXISTS friend."Friend" (
                "Id" uuid PRIMARY KEY,
                "CharacterId" uuid NOT NULL,
                "FriendId" uuid NOT NULL,
                "Accepted" boolean NOT NULL,
                "RequestOpen" boolean NOT NULL,
                CONSTRAINT "AK_Friend_CharacterId_FriendId" UNIQUE ("CharacterId", "FriendId")
            );
            TRUNCATE TABLE friend."Friend", data."Character";
            """;
        await cmd.ExecuteNonQueryAsync().ConfigureAwait(false);
    }

    private static async Task SeedCharactersAsync(string connectionString, params (Guid Id, string Name)[] characters)
    {
        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync().ConfigureAwait(false);
        foreach (var (id, name) in characters)
        {
            await using var cmd = conn.CreateCommand();
            cmd.CommandText = """INSERT INTO data."Character" ("Id", "Name") VALUES (@id, @name);""";
            cmd.Parameters.AddWithValue("id", id);
            cmd.Parameters.AddWithValue("name", name);
            await cmd.ExecuteNonQueryAsync().ConfigureAwait(false);
        }
    }

    private static async Task SeedFriendshipsAsync(
        string connectionString,
        Guid heroId,
        Guid[] friendIds,
        Guid[] noiseIds)
    {
        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync().ConfigureAwait(false);
        foreach (var friendId in friendIds)
        {
            await InsertFriendRowAsync(conn, heroId, friendId, accepted: true, requestOpen: false).ConfigureAwait(false);
            await InsertFriendRowAsync(conn, friendId, heroId, accepted: true, requestOpen: false).ConfigureAwait(false);
        }

        for (var i = 0; i < noiseIds.Length; i++)
        {
            var other = noiseIds[(i + 1) % noiseIds.Length];
            await InsertFriendRowAsync(conn, noiseIds[i], other, accepted: true, requestOpen: false).ConfigureAwait(false);
        }
    }

    private static async Task ReinsertPairAsync(string connectionString, Guid firstId, Guid secondId)
    {
        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync().ConfigureAwait(false);
        await using var cleanup = conn.CreateCommand();
        cleanup.CommandText = """
            DELETE FROM friend."Friend"
            WHERE ("CharacterId" = @a AND "FriendId" = @b) OR ("CharacterId" = @b AND "FriendId" = @a);
            """;
        cleanup.Parameters.AddWithValue("a", firstId);
        cleanup.Parameters.AddWithValue("b", secondId);
        await cleanup.ExecuteNonQueryAsync().ConfigureAwait(false);

        await InsertFriendRowAsync(conn, firstId, secondId, accepted: true, requestOpen: false).ConfigureAwait(false);
        await InsertFriendRowAsync(conn, secondId, firstId, accepted: true, requestOpen: false).ConfigureAwait(false);
    }

    private static async Task InsertFriendRowAsync(
        NpgsqlConnection conn,
        Guid characterId,
        Guid friendId,
        bool accepted,
        bool requestOpen)
    {
        await using var cmd = conn.CreateCommand();
        cmd.CommandText = """
            INSERT INTO friend."Friend" ("Id", "CharacterId", "FriendId", "Accepted", "RequestOpen")
            VALUES (@id, @characterId, @friendId, @accepted, @requestOpen);
            """;
        cmd.Parameters.AddWithValue("id", Guid.NewGuid());
        cmd.Parameters.AddWithValue("characterId", characterId);
        cmd.Parameters.AddWithValue("friendId", friendId);
        cmd.Parameters.AddWithValue("accepted", accepted);
        cmd.Parameters.AddWithValue("requestOpen", requestOpen);
        await cmd.ExecuteNonQueryAsync().ConfigureAwait(false);
    }

    private static async Task AssertNoEmptyGuidRowsAsync(string connectionString)
    {
        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync().ConfigureAwait(false);
        await using var cmd = conn.CreateCommand();
        cmd.CommandText = """
            SELECT COUNT(*) FROM friend."Friend"
            WHERE "CharacterId" = @empty OR "FriendId" = @empty;
            """;
        cmd.Parameters.AddWithValue("empty", Guid.Empty);
        var count = Convert.ToInt64(await cmd.ExecuteScalarAsync().ConfigureAwait(false));
        Assert.That(count, Is.EqualTo(0), "No Friend rows may ever contain Guid.Empty.");
    }

    private static (double P50, double P95, double P99) Percentiles(List<double> samples)
    {
        var sorted = samples.OrderBy(v => v).ToArray();
        return (Percentile(sorted, 0.50), Percentile(sorted, 0.95), Percentile(sorted, 0.99));
    }

    private static double Percentile(double[] sorted, double ratio)
    {
        var index = (int)Math.Ceiling(ratio * sorted.Length) - 1;
        return sorted[Math.Clamp(index, 0, sorted.Length - 1)];
    }
}

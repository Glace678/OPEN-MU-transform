// <copyright file="NarrativeCacheAndPersistenceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.Net;
using System.Net.Http;
using System.Text.Json;
using System.Threading;
using MUnique.OpenMU.GameLogic.Narrative;

/// <summary>
/// Deterministic unit tests for static prefix cache thresholds, atomic chronicle persistence,
/// <c>.bak</c> checksum self-healing, stale lock recovery, backup snapshots, and provider resilience.
/// </summary>
[TestFixture]
public sealed class NarrativeCacheAndPersistenceTests
{
    private static readonly DateTimeOffset BaseUtc = new(2026, 6, 15, 8, 0, 0, TimeSpan.Zero);

    /// <summary>
    /// Verifies static/dynamic prompt separation, configurable token floors, and default backward compatibility.
    /// </summary>
    [Test]
    public void StaticPrefixRemainsByteIdenticalAcrossWorldlineThemeGenreAndBlueprintMutations()
    {
        var ana = new StorySpeaker("ana", "Ana", "keeper");
        var beren = new StorySpeaker("beren", "Beren", "skeptic");
        var viewA = CreateView("0", "house-a", Guid.NewGuid(), "en", ana);
        var worldA = new WorldChronicle();
        var turnA = StoryDirector.Step(worldA, viewA, "inspect");

        var defaultAuto = PromptBook.Build(worldA, viewA, turnA, "hello", 8192)!;
        Assert.That(defaultAuto.Tier, Is.EqualTo("long"));
        Assert.That(defaultAuto.IsStaticPrefix, Is.False);
        Assert.That(defaultAuto.PrefixBytes, Is.InRange(4200, 5600));

        var staticA = PromptBook.Build(worldA, viewA, turnA, "hello", 16384, "static", 4096)!;
        Assert.That(staticA.IsStaticPrefix, Is.True);
        Assert.That(staticA.VerifyPrefixHash(), Is.True);
        Assert.That(staticA.EstimatedPrefixTokens, Is.GreaterThanOrEqualTo(4096));

        var worldB = new WorldChronicle();
        var viewB = CreateView("2", "house-b", Guid.NewGuid(), "zh-CN", beren);
        _ = StoryDirector.Step(worldB, viewB, "theme 深海潮汐吞没苍穹");
        _ = StoryDirector.Step(worldB, viewB, "genre 蒸汽夜航歌剧 | 20,75,95,35");
        var patchJson = JsonSerializer.Serialize(new
        {
            faction = "铜誓守藏会",
            acts = Enumerable.Range(0, 4).Select(i => new
            {
                index = i,
                title = "潮中残碑" + i,
                conflict = "两岸守望者争夺一册航路簿。",
            }),
            regions = new[]
            {
                new { id = 0, landmark = "铜色水钟", faction = "铜誓守藏会", crisis = "深潮越过旧路。" },
            },
            rumors = new[]
            {
                new { region = 0, line = "第一声钟在水底响起。" },
                new { region = 2, line = "雪堂收到未署名的潮汐图。" },
            },
        });
        worldB.Blueprint = worldB.EnsureBlueprint() with
        {
            Generated = BlueprintPatch.Parse(patchJson, worldB.EnsureBlueprint(), viewB.Locale),
        };
        var turnB = StoryDirector.Step(worldB, viewB, "talk 海潮信使");
        var staticB = PromptBook.Build(worldB, viewB, turnB, "海潮信使", 16384, "static", 4096)!;

        Assert.That(staticB.Hash, Is.EqualTo(staticA.Hash));
        Assert.That(staticB.Prefix, Is.EqualTo(staticA.Prefix));
        Assert.That(
            Encoding.UTF8.GetBytes(staticB.Prefix),
            Is.EqualTo(Encoding.UTF8.GetBytes(staticA.Prefix)));
        Assert.That(staticB.Suffix, Does.Contain("\"worldline\"").And.Contain("铜誓守藏会"));

        var thresholdPromoted = PromptBook.Build(worldB, viewB, turnB, "auto threshold", 32768, "auto", 6000)!;
        Assert.That(thresholdPromoted.IsStaticPrefix, Is.True);
        Assert.That(thresholdPromoted.EstimatedPrefixTokens, Is.GreaterThanOrEqualTo(6000));

        var validRoute = new ModelRoute(
            "static-gem",
            "gemini",
            "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent",
            "gemini-2.5-flash",
            ["*"],
            Window: 32768,
            TimeoutMs: 1800,
            Cache: "gemini",
            CachedContent: "cachedContents/chronicle-v2",
            CachedHash: staticA.Hash,
            PrefixProfile: "static",
            MinPrefixTokens: 4096);
        Assert.That(validRoute.IsValid(), Is.True);
        Assert.That(validRoute.EffectiveMinPrefixTokens, Is.EqualTo(4096));
        Assert.That((validRoute with { MinPrefixTokens = 40000 }).IsValid(), Is.False);
        Assert.That((validRoute with { Window = 4096, MinPrefixTokens = 4096 }).IsValid(), Is.False);
    }

    /// <summary>
    /// Verifies atomic rotation, checksum tamper detection, <c>.bak</c> healing, quarantine, and fail-closed dual damage.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [Test]
    public async Task ChronicleStoreAtomicCommitHealsChecksumTamperQuarantinesCorruptAndFailsClosedAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-pr4-store-" + Guid.NewGuid().ToString("N"));
        try
        {
            var store = new ChronicleStore(root);
            Assert.That(
                await store.CommitAsync("alpha", 0, new WorldChronicle { Lore = "v1-lore" }, default)
                    .ConfigureAwait(false),
                Is.True);

            var readOne = await store.ReadAsync("alpha", default).ConfigureAwait(false);
            Assert.That(readOne, Is.Not.Null);
            readOne!.Lore = "dirty-uncommitted-mutation";
            var readTwo = await store.ReadAsync("alpha", default).ConfigureAwait(false);
            Assert.That(readTwo!.Lore, Is.EqualTo("v1-lore"));

            await store.UpdateAsync(
                "alpha",
                current =>
                {
                    current!.Lore = "v2-lore";
                    return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, current));
                },
                default).ConfigureAwait(false);

            var primary = Directory.GetFiles(root, "*.json").Single();
            Assert.That(File.Exists(primary + ".sha256"), Is.True);
            Assert.That(File.Exists(primary + ".bak"), Is.True);
            Assert.That(File.Exists(primary + ".bak.sha256"), Is.True);

            var bitFlipped = File.ReadAllText(primary).Replace("v2-lore", "vX-lore");
            File.WriteAllText(primary, bitFlipped);
            Assert.ThrowsAsync<ChronicleIntegrity.IntegrityException>(
                async () => await store.ReadAsync("alpha", default).ConfigureAwait(false));

            var recovered = await store.RecoverAsync("alpha", default).ConfigureAwait(false);
            Assert.That(recovered, Is.Not.Null);
            Assert.That(recovered!.Revision, Is.EqualTo(1));
            Assert.That(recovered.Lore, Is.EqualTo("v1-lore"));
            Assert.That(store.HealedTimelines, Is.EqualTo(1));
            Assert.That(File.ReadAllText(primary + ".corrupt"), Does.Contain("vX-lore"));
            Assert.That(Directory.GetFiles(root, "*.json"), Has.Length.EqualTo(1));

            File.WriteAllText(primary, "{broken-primary");
            File.WriteAllText(primary + ".bak", "{broken-backup");
            Assert.ThrowsAsync<JsonException>(
                async () => await store.RecoverAsync("alpha", default).ConfigureAwait(false));
        }
        finally
        {
            DeleteDirectoryWithReadOnlyReset(root);
        }
    }

    /// <summary>
    /// Verifies expired crash-left <c>.lock</c> leases recover cleanly while unexpired leases are respected.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [Test]
    public async Task StaleLockLeaseTimeoutRecoversAfterClockAdvancesPastExpirationAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-pr4-lock-" + Guid.NewGuid().ToString("N"));
        try
        {
            var clock = new FakeClock(BaseUtc);
            var options = new ChronicleStore.Options(
                Time: clock,
                StaleLockTimeout: TimeSpan.FromSeconds(10),
                LockAcquireTimeout: TimeSpan.FromMilliseconds(250));
            var store = new ChronicleStore(root, options);
            Assert.That(
                await store.CommitAsync("realm-0", 0, new WorldChronicle { Lore = "seeded" }, default)
                    .ConfigureAwait(false),
                Is.True);

            var primary = Directory.GetFiles(root, "*.json").Single();
            WriteSimulatedStaleLock(
                primary,
                BaseUtc.ToUnixTimeMilliseconds(),
                BaseUtc.AddSeconds(10).ToUnixTimeMilliseconds());

            clock.Advance(TimeSpan.FromSeconds(3));
            Assert.ThrowsAsync<IOException>(
                async () => await store.UpdateAsync(
                    "realm-0",
                    c => ValueTask.FromResult(new ChronicleStore.Change<bool>(true, c)),
                    default).ConfigureAwait(false));
            Assert.That(store.StaleLocksRecovered, Is.EqualTo(0));

            clock.Advance(TimeSpan.FromSeconds(8));
            var updated = await store.UpdateAsync(
                "realm-0",
                current =>
                {
                    current!.Lore = "after-stale-recovery";
                    return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, current));
                },
                default).ConfigureAwait(false);
            Assert.That(updated, Is.True);
            Assert.That(store.StaleLocksRecovered, Is.EqualTo(1));
            var currentWorld = await store.ReadAsync("realm-0", default).ConfigureAwait(false);
            Assert.That(currentWorld!.Revision, Is.EqualTo(2));
            Assert.That(currentWorld.Lore, Is.EqualTo("after-stale-recovery"));
            Assert.That(Directory.GetFiles(root, "*.json"), Has.Length.EqualTo(1));
        }
        finally
        {
            DeleteDirectoryWithReadOnlyReset(root);
        }
    }

    /// <summary>
    /// Verifies point-in-time database-aligned snapshot export, import restoration, and manifest tamper rejection.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [Test]
    public async Task BackupSnapshotExportAndImportRoundTripsAndRejectsTamperedManifestAsync()
    {
        var sourceDir = Path.Combine(Path.GetTempPath(), "openmu-pr4-src-" + Guid.NewGuid().ToString("N"));
        var targetDir = Path.Combine(Path.GetTempPath(), "openmu-pr4-dst-" + Guid.NewGuid().ToString("N"));
        try
        {
            var source = new ChronicleStore(sourceDir, new ChronicleStore.Options(Time: new FakeClock(BaseUtc)));
            _ = await source.CommitAsync("family:1:0", 0, new WorldChronicle { Lore = "alpha-lore" }, default)
                .ConfigureAwait(false);
            _ = await source.CommitAsync("server:main:0", 0, new WorldChronicle { Lore = "beta-lore" }, default)
                .ConfigureAwait(false);

            var bundlePath = Path.Combine(targetDir, "snapshots", "db-sync.snapshot");
            var exported = await source.ExportBackupSnapshotAsync(bundlePath, "pg_wal_lsn_0/99AA10")
                .ConfigureAwait(false);
            Assert.That(exported.EntryCount, Is.EqualTo(2));
            Assert.That(ChronicleBackupSnapshot.VerifyBundle(exported), Is.True);

            var restoredRoot = Path.Combine(targetDir, "restored");
            var target = new ChronicleStore(restoredRoot);
            var summary = await target.ImportBackupSnapshotAsync(bundlePath).ConfigureAwait(false);
            Assert.That(summary.ImportedCount, Is.EqualTo(2));
            Assert.That(summary.DatabaseCheckpointTag, Is.EqualTo("pg_wal_lsn_0/99AA10"));
            Assert.That(Directory.GetFiles(restoredRoot, "*.json"), Has.Length.EqualTo(2));
            Assert.That(
                (await target.ReadAsync("family:1:0", default).ConfigureAwait(false))?.Lore,
                Is.EqualTo("alpha-lore"));
            Assert.That(
                (await target.ReadAsync("server:main:0", default).ConfigureAwait(false))?.Lore,
                Is.EqualTo("beta-lore"));

            var tamperedPath = Path.Combine(targetDir, "snapshots", "tampered.snapshot");
            var tamperedText = File.ReadAllText(bundlePath).Replace("alpha-lore", "forged-lore");
            File.WriteAllText(tamperedPath, tamperedText);
            Assert.ThrowsAsync<ChronicleIntegrity.IntegrityException>(
                async () => await target.ImportBackupSnapshotAsync(tamperedPath).ConfigureAwait(false));
        }
        finally
        {
            DeleteDirectoryWithReadOnlyReset(sourceDir);
            DeleteDirectoryWithReadOnlyReset(targetDir);
        }
    }

    /// <summary>
    /// Verifies HTTP 429 Retry-After backoff, half-open single probe recovery, and cancellation normalization.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [Test]
    public async Task ModelClusterHonorsRetryAfterSingleHalfOpenProbeAndCancellationAsync()
    {
        const string ValidSpeech = "{\"act\":\"say\",\"line\":\"The watchtower hears you.\",\"facts\":[0]}";
        var ana = new StorySpeaker("ana", "Ana", "keeper");
        var bot = new StorySpeaker("bot:77", "Lina", "guide", true);
        var view = CreateView("0", "house", Guid.NewGuid(), "en", ana, bot) with { PermitInterjection = true };
        var world = new WorldChronicle();
        world.Witnesses.Meet(view);
        var turn = StoryDirector.Step(world, view, "talk report from the gate");

        var clock = new FakeClock(BaseUtc);
        var calls = 0;
        var probeEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseProbe = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var client = new HttpClient(new StubHandler(async (req, ct) =>
        {
            if (req.RequestUri!.AbsolutePath == "/cancel-race")
            {
                throw new IOException("Transport aborted while token was cancelling.");
            }

            var current = Interlocked.Increment(ref calls);
            if (current == 1)
            {
                var rateLimited = new HttpResponseMessage(HttpStatusCode.TooManyRequests);
                rateLimited.Headers.RetryAfter = new(TimeSpan.FromSeconds(60));
                return rateLimited;
            }

            if (current == 2)
            {
                probeEntered.TrySetResult();
                await releaseProbe.Task.WaitAsync(ct).ConfigureAwait(false);
            }

            var body = JsonSerializer.Serialize(new
            {
                choices = new[] { new { message = new { content = ValidSpeech } } },
                usage = new { prompt_tokens = 4800, prompt_tokens_details = new { cached_tokens = 4200 } },
            });
            return new HttpResponseMessage(HttpStatusCode.OK)
            {
                Content = new StringContent(body, Encoding.UTF8, "application/json"),
            };
        }));

        var actorRoute = new ModelRoute(
            "primary-actor",
            "openai",
            "https://fixture.invalid/actor",
            "gpt",
            ["actor"],
            Window: 16384,
            TimeoutMs: 2000,
            Cache: "openai",
            PrefixProfile: "static",
            MinPrefixTokens: 4096);
        var cluster = new ModelCluster([actorRoute], client, clock);
        var soloTurn = turn with { Partner = null };

        var first = await cluster.PerformAsync(world, view, soloTurn, "gate", default).ConfigureAwait(false);
        Assert.That(first.Text, Is.EqualTo(soloTurn.Text));
        Assert.That(calls, Is.EqualTo(1));

        clock.Advance(TimeSpan.FromSeconds(30));
        var whileCooling = await cluster.PerformAsync(world, view, soloTurn, "gate", default).ConfigureAwait(false);
        Assert.That(whileCooling.Text, Is.EqualTo(soloTurn.Text));
        Assert.That(calls, Is.EqualTo(1));

        clock.Advance(TimeSpan.FromSeconds(31));
        var probeTask = cluster.PerformAsync(world, view, soloTurn, "gate", default);
        await probeEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var shedConcurrent = await cluster.PerformAsync(world, view, soloTurn, "gate", default).ConfigureAwait(false);
        Assert.That(shedConcurrent.Text, Is.EqualTo(soloTurn.Text));
        Assert.That(calls, Is.EqualTo(2));

        releaseProbe.TrySetResult();
        var probeReply = await probeTask.ConfigureAwait(false);
        Assert.That(probeReply.Text, Does.Contain("watchtower hears you"));

        var observability = cluster.RouteCacheObservability("primary-actor");
        Assert.That(observability, Is.Not.Null);
        Assert.That(observability!.StaticPrefixRequests, Is.EqualTo(2));
        Assert.That(observability.ThresholdEligibleRequests, Is.EqualTo(2));
        Assert.That(observability.ProviderCacheHitResponses, Is.EqualTo(1));
        Assert.That(observability.RateLimitedFallbacks, Is.EqualTo(1));

        using var cts = new CancellationTokenSource();
        cts.Cancel();
        var cancelRoute = actorRoute with { Name = "cancel-race", Endpoint = "https://fixture.invalid/cancel-race" };
        var cancelCluster = new ModelCluster([cancelRoute], client, clock);
        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await cancelCluster.PerformAsync(world, view, soloTurn, "gate", cts.Token)
                .ConfigureAwait(false));
    }

    private static StoryView CreateView(
        string map,
        string family,
        Guid hero,
        string language,
        params StorySpeaker[] speakers) =>
        new(family, hero, true, map, "Town" + map, ["2", "1"], speakers, 30, language, BaseUtc, new());

    private static void WriteSimulatedStaleLock(string primaryPath, long acquiredMs, long expiresMs)
    {
        var lockPath = primaryPath + ".lock";
        var leasePath = primaryPath + ".lease";
        var lease = new ChronicleIntegrity.LeaseMetadata(888888, acquiredMs, expiresMs, "simulated-crash");
        var bytes = JsonSerializer.SerializeToUtf8Bytes(lease);
        File.WriteAllBytes(lockPath, bytes);
        File.WriteAllBytes(leasePath, bytes);
        File.SetAttributes(lockPath, FileAttributes.ReadOnly);
    }

    private static void DeleteDirectoryWithReadOnlyReset(string directoryPath)
    {
        if (!Directory.Exists(directoryPath))
        {
            return;
        }

        foreach (var file in Directory.EnumerateFiles(directoryPath, "*", SearchOption.AllDirectories))
        {
            File.SetAttributes(file, FileAttributes.Normal);
        }

        Directory.Delete(directoryPath, true);
    }

    private sealed class StubHandler(
        Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> handler) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(
            HttpRequestMessage request,
            CancellationToken cancellationToken) =>
            handler(request, cancellationToken);
    }

    private sealed class FakeClock(DateTimeOffset initialUtc) : TimeProvider
    {
        private long _utcMs = initialUtc.ToUnixTimeMilliseconds();

        public override DateTimeOffset GetUtcNow() =>
            DateTimeOffset.FromUnixTimeMilliseconds(Interlocked.Read(ref this._utcMs));

        public void Advance(TimeSpan delta) =>
            Interlocked.Add(ref this._utcMs, (long)delta.TotalMilliseconds);
    }
}

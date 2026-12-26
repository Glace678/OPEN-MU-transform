// Licensed under the MIT license. See LICENSE in the project root.
namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.Buffers.Binary;
using System.IO;
using System.IO.Pipelines;
using System.Net;
using System.Net.Http;
using System.Text;
using System.Text.Json;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.Narrative;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

[TestFixture, NonParallelizable]
public sealed class NarrativeWorldTests
{
    [Test]
    public async Task ActualRemoteHandlerNegotiatesWithoutChangingClassicAssetsAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-wire-test-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var inventory = player.SelectedCharacter!.Inventory!;
        var coins = inventory.Money;
        var logic = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", null);
            await logic.HandlePacketAsync(player, Request(1, "start family 0")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 1).ConfigureAwait(false), Does.Contain("closed"));
            Assert.That(Directory.Exists(root), Is.False);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            await player.RunPersistenceExclusiveAsync(() => logic.HandlePacketAsync(player, Request(2, "start family 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 2).ConfigureAwait(false), Does.Contain("lost road"));
            Assert.That(Directory.GetFiles(root,"*.json"), Has.Length.EqualTo(1));
            await logic.HandlePacketAsync(player, Request(3, "classic")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 3).ConfigureAwait(false), Does.Contain("Classic mode"));
            Assert.That(player.SelectedCharacter!.Inventory, Is.SameAs(inventory));
            Assert.That(inventory.Money, Is.EqualTo(coins));
            await logic.HandlePacketAsync(player, Request(4, "theme stolen")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 4).ConfigureAwait(false), Does.Contain("timeline first"));
            var bad = Request(5, "start"); bad[3] = 0xFA;
            await logic.HandlePacketAsync(player, bad).ConfigureAwait(false);
            Assert.That(StorySession.For(player).Enabled, Is.False, "A SoloTides opcode never opens the narrative session");
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task AdvertisedChineseOverridesEnglishConnectionAndReloadIsAuthorizedAsync()
    {
        var (player,output)=await PlayerAsync().ConfigureAwait(false);
        var root=Path.Combine(Path.GetTempPath(),"chronicle-v2-entry-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var config=Path.Combine(root,"route.json");
        var oldStore=Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var oldConfig=Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS");
        var handler=new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE",root);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS",config);
            File.WriteAllText(config,"[]");
            Assert.That(player.Culture.Name, Does.StartWith("en"));
            await player.RunPersistenceExclusiveAsync(() => handler.HandlePacketAsync(player,Request(1,"@zh-CN start family 0"))).ConfigureAwait(false);
            var text=await ReadAsync(output,1).ConfigureAwait(false);
            Assert.That(text, Does.Contain("不见的归途").And.Contain("当前目标").And.Not.Contain("Volume"));
            // Pipe.TryRead can report an unrelated frame or an empty wake following FlushAsync.
            // An invalid-locale classic command would immediately clear the actual negotiated capability.
            await handler.HandlePacketAsync(player,Request(2,"@zz-YY classic")).ConfigureAwait(false);
            Assert.That(StorySession.For(player).Enabled,Is.True,"Unknown locale is not interpreted as a command");
            Assert.That(StorySession.For(player).Language,Is.EqualTo("zh-CN"));
            await handler.HandlePacketAsync(player,Request(3,"@zh-CN reload")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output,3).ConfigureAwait(false),Does.Contain("只有服务器管理员"));
            player.Account!.State=MUnique.OpenMU.DataModel.Entities.AccountState.GameMaster;
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(player,Request(4,"@zh-CN reload")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output,4).ConfigureAwait(false),Does.Contain("已热重载"));
            File.WriteAllText(config,"{broken");
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(player,Request(5,"@zh-CN reload")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output,5).ConfigureAwait(false),Does.Contain("已保留上一次可用路由"));
            var state=StorySession.For(player);
            var who=player.SelectedCharacter!.Id;
            _=state.Battle(who,25,"2:0",false,true);
            _=state.Battle(who,25,"2:0",true,true);
            var replay=state.Sample();
            Assert.That(replay.Marks!.Select(m=>m.Kind),Is.EqualTo(new[]{CombatMarkKind.Defeat,CombatMarkKind.Victory}));
            Assert.That(replay.Kills,Is.EqualTo(1));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE",oldStore);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS",oldConfig);
            await output.CompleteAsync().ConfigureAwait(false);
            Directory.Delete(root,true);
        }
    }

    [TestCase("party")]
    [TestCase("nearby")]
    public async Task OnlyConsentingPlayersInSameWorldHearStagedBotAsync(string channel)
    {
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var (listener, heard) = await PlayerOnAsync(game).ConfigureAwait(false);
        var (classic, silent) = await PlayerOnAsync(game).ConfigureAwait(false);
        var seed = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed.SelectedCharacter!.Id = Guid.NewGuid(); seed.SelectedCharacter.Name = "Mira";
        var bot = new MUnique.OpenMU.GameLogic.Bots.BotPlayer(game) { Account = seed.Account };
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await bot.SetSelectedCharacterAsync(seed.SelectedCharacter).ConfigureAwait(false);
        bot.IsAlive = true;
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        foreach (var member in new Player[] { leader, listener, classic, bot })
        {
            Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
            if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
                await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
        }
        var master = StorySession.For(leader);
        master.Select(leader.SelectedCharacter!.Id, "party", 0);
        var audience = StorySession.For(listener);
        audience.Select(listener.SelectedCharacter!.Id, "party", 0);
        var world = StoryCapture.World(leader, "party", 0, out var founded)!;
        var v = StoryCapture.Snapshot(leader, master, founded);
        Assert.That(v.Speakers.Any(s => s.Companion && s.Name == "Mira"), Is.True);
        Assert.That(master.TryStage(leader.SelectedCharacter.Id, false), Is.False, "Nobody opts in implicitly");
        master.SetAudience(true); audience.SetAudience(true);
        Assert.That(master.TryStage(leader.SelectedCharacter.Id, false), Is.True);
        Assert.That(master.TryStage(leader.SelectedCharacter.Id, false), Is.False, "No channel storm");
        await StoryStage.DeliverAsync(leader, v, world, channel, "Count the lamps.", default).ConfigureAwait(false);
        using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(3));
        var read = await heard.ReadAsync(stop.Token).ConfigureAwait(false);
        var bytes = read.Buffer.ToArray();
        heard.AdvanceTo(read.Buffer.End);
        var received = Encoding.ASCII.GetString(bytes);
        Assert.That(received, Does.Contain(channel == "party" ? "~[Chronicle] Count the lamps." : "[Chronicle] Count the lamps."));
        Assert.That(received, Does.Contain("Mira"));
        Assert.That(TryReadText(silent), Does.Not.Contain("Count the lamps."), "Classic client received no public performance");
        audience.SetAudience(false);
        await StoryStage.DeliverAsync(leader, v, world, channel, "Another line.", default).ConfigureAwait(false);
        Assert.That(TryReadText(heard), Does.Not.Contain("Another line."));
        await heard.CompleteAsync().ConfigureAwait(false); await silent.CompleteAsync().ConfigureAwait(false);
        await leaderOutput.CompleteAsync().ConfigureAwait(false);
    }

    [Test]
    public async Task HalfOpenProbeAdmitsSingleCallerAndFailsOverConcurrentCallersAsync()
    {
        var clock = new FakeTimeProvider(new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero));
        var (world, view, turn) = NarrativeFixture(clock.GetUtcNow());
        var primaryMode = 0; // 0 = fail, 1 = hold probe, 2 = hold 4-slot barrier
        var primaryCalls = 0;
        var secondaryCalls = 0;
        var probeEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseProbe = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var barrierCount = 0;
        var barrierFull = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseBarrier = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        using var client = new HttpClient(new StubHttpHandler(async (req, ct) =>
        {
            var path = req.RequestUri!.AbsolutePath;
            if (path == "/secondary")
            {
                Interlocked.Increment(ref secondaryCalls);
                return OpenAiReply("Secondary failover.");
            }

            Interlocked.Increment(ref primaryCalls);
            var mode = Volatile.Read(ref primaryMode);
            if (mode == 0)
            {
                return new HttpResponseMessage(HttpStatusCode.TooManyRequests);
            }

            if (mode == 1)
            {
                probeEntered.TrySetResult();
                await releaseProbe.Task.WaitAsync(ct).ConfigureAwait(false);
                return OpenAiReply("Primary recovered.");
            }

            if (Interlocked.Increment(ref barrierCount) == 4)
            {
                barrierFull.TrySetResult();
            }

            await releaseBarrier.Task.WaitAsync(ct).ConfigureAwait(false);
            return OpenAiReply("Primary concurrent.");
        }));

        var cluster = new ModelCluster([TestRoute("primary"), TestRoute("secondary")], client, clock);
        await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(primaryCalls, Is.EqualTo(2));
        Assert.That(secondaryCalls, Is.EqualTo(2));

        clock.Advance(TimeSpan.FromSeconds(29));
        var stillOpen = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(stillOpen.Text, Is.EqualTo("Secondary failover."));
        Assert.That(primaryCalls, Is.EqualTo(2), "Open circuit rejects before cooldown expires");

        clock.Advance(TimeSpan.FromSeconds(1));
        Volatile.Write(ref primaryMode, 1);
        var concurrent = Enumerable.Range(0, 4)
            .Select(_ => cluster.PerformAsync(world, view, turn, "", default))
            .ToArray();
        await probeEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var completedCount = 0;
        var deadline = DateTime.UtcNow.AddSeconds(5);
        while (completedCount < 3 && DateTime.UtcNow < deadline)
        {
            completedCount = concurrent.Count(t => t.IsCompleted);
            if (completedCount < 3)
            {
                await Task.Delay(10).ConfigureAwait(false);
            }
        }

        Assert.That(completedCount, Is.EqualTo(3), "Three callers fail over immediately while probe is in flight");
        Assert.That(primaryCalls, Is.EqualTo(3), "Exactly one probe enters primary after cooldown");
        releaseProbe.TrySetResult();
        var results = await Task.WhenAll(concurrent).ConfigureAwait(false);
        Assert.That(results.Count(r => r.Text == "Primary recovered."), Is.EqualTo(1));
        Assert.That(results.Count(r => r.Text == "Secondary failover."), Is.EqualTo(3));

        Volatile.Write(ref primaryMode, 2);
        var restored = Enumerable.Range(0, 4)
            .Select(_ => cluster.PerformAsync(world, view, turn, "", default))
            .ToArray();
        await barrierFull.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        releaseBarrier.TrySetResult();
        var restoredResults = await Task.WhenAll(restored).ConfigureAwait(false);
        Assert.That(restoredResults.All(r => r.Text == "Primary concurrent."), Is.True);
    }

    [Test]
    public async Task FailedHalfOpenProbeReopensCircuitForCooldownWithoutLeakingSlotsAsync()
    {
        var clock = new FakeTimeProvider(new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero));
        var (world, view, turn) = NarrativeFixture(clock.GetUtcNow());
        var mode = 0; // 0 = fail, 1 = succeed, 2 = 4-slot barrier
        var calls = 0;
        var barrierCount = 0;
        var barrierFull = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseBarrier = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        using var client = new HttpClient(new StubHttpHandler(async (_, ct) =>
        {
            Interlocked.Increment(ref calls);
            var current = Volatile.Read(ref mode);
            if (current == 0)
            {
                return new HttpResponseMessage(HttpStatusCode.TooManyRequests);
            }

            if (current == 1)
            {
                return OpenAiReply("Recovered after retry.");
            }

            if (Interlocked.Increment(ref barrierCount) == 4)
            {
                barrierFull.TrySetResult();
            }

            await releaseBarrier.Task.WaitAsync(ct).ConfigureAwait(false);
            return OpenAiReply("All four slots.");
        }));

        var cluster = new ModelCluster([TestRoute("primary")], client, clock);
        await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(calls, Is.EqualTo(2));

        clock.Advance(TimeSpan.FromSeconds(30));
        var failedProbe = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(failedProbe.Text, Is.EqualTo(turn.Text));
        Assert.That(calls, Is.EqualTo(3));

        clock.Advance(TimeSpan.FromSeconds(29));
        var blocked = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(blocked.Text, Is.EqualTo(turn.Text));
        Assert.That(calls, Is.EqualTo(3), "Failed probe re-opens circuit for a full 30 seconds");

        clock.Advance(TimeSpan.FromSeconds(1));
        Volatile.Write(ref mode, 1);
        var recovered = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(recovered.Text, Is.EqualTo("Recovered after retry."));
        Assert.That(calls, Is.EqualTo(4));

        Volatile.Write(ref mode, 2);
        var allFour = Enumerable.Range(0, 4)
            .Select(_ => cluster.PerformAsync(world, view, turn, "", default))
            .ToArray();
        await barrierFull.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        releaseBarrier.TrySetResult();
        var results = await Task.WhenAll(allFour).ConfigureAwait(false);
        Assert.That(results.All(r => r.Text == "All four slots."), Is.True);
    }

    [Test]
    public async Task CanceledHalfOpenProbeReopensCircuitAndReleasesSlotAsync()
    {
        var clock = new FakeTimeProvider(new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero));
        var (world, view, turn) = NarrativeFixture(clock.GetUtcNow());
        var mode = 0; // 0 = fail, 1 = hang until canceled, 2 = succeed, 3 = 4-slot barrier
        var calls = 0;
        var probeEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var barrierCount = 0;
        var barrierFull = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseBarrier = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        using var client = new HttpClient(new StubHttpHandler(async (_, ct) =>
        {
            Interlocked.Increment(ref calls);
            var current = Volatile.Read(ref mode);
            if (current == 0)
            {
                return new HttpResponseMessage(HttpStatusCode.ServiceUnavailable);
            }

            if (current == 1)
            {
                probeEntered.TrySetResult();
                await Task.Delay(Timeout.Infinite, ct).ConfigureAwait(false);
            }

            if (current == 2)
            {
                return OpenAiReply("Probe succeeded.");
            }

            if (Interlocked.Increment(ref barrierCount) == 4)
            {
                barrierFull.TrySetResult();
            }

            await releaseBarrier.Task.WaitAsync(ct).ConfigureAwait(false);
            return OpenAiReply("Slot intact.");
        }));

        var cluster = new ModelCluster([TestRoute("primary")], client, clock);
        await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(calls, Is.EqualTo(2));

        clock.Advance(TimeSpan.FromSeconds(30));
        Volatile.Write(ref mode, 1);
        using var cts = new CancellationTokenSource();
        var canceledTask = cluster.PerformAsync(world, view, turn, "", cts.Token);
        await probeEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        cts.Cancel();
        Assert.ThrowsAsync<TaskCanceledException>(async () => await canceledTask.ConfigureAwait(false));
        Assert.That(calls, Is.EqualTo(3));

        clock.Advance(TimeSpan.FromSeconds(29));
        Volatile.Write(ref mode, 2);
        var stillOpen = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(stillOpen.Text, Is.EqualTo(turn.Text));
        Assert.That(calls, Is.EqualTo(3), "Canceled probe re-opens circuit for 30 seconds");

        clock.Advance(TimeSpan.FromSeconds(1));
        var recovered = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(recovered.Text, Is.EqualTo("Probe succeeded."));
        Assert.That(calls, Is.EqualTo(4));

        Volatile.Write(ref mode, 3);
        var allFour = Enumerable.Range(0, 4)
            .Select(_ => cluster.PerformAsync(world, view, turn, "", default))
            .ToArray();
        await barrierFull.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        releaseBarrier.TrySetResult();
        var results = await Task.WhenAll(allFour).ConfigureAwait(false);
        Assert.That(results.All(r => r.Text == "Slot intact."), Is.True);
    }

    [Test]
    public async Task StaleInFlightFailureCannotReopenCircuitAfterNewerSuccessAsync()
    {
        var clock = new FakeTimeProvider(new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero));
        var (world, view, turn) = NarrativeFixture(clock.GetUtcNow());
        var seq = 0;
        var allFourEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseFailures = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSuccess = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseStaleFailure = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        using var client = new HttpClient(new StubHttpHandler(async (_, ct) =>
        {
            var id = Interlocked.Increment(ref seq);
            if (id == 4)
            {
                allFourEntered.TrySetResult();
            }

            if (id is 1 or 2)
            {
                await releaseFailures.Task.WaitAsync(ct).ConfigureAwait(false);
                return new HttpResponseMessage(HttpStatusCode.ServiceUnavailable);
            }

            if (id == 3)
            {
                await releaseSuccess.Task.WaitAsync(ct).ConfigureAwait(false);
                return OpenAiReply("Healthy reply clears OpenUntil.");
            }

            if (id == 4)
            {
                await releaseStaleFailure.Task.WaitAsync(ct).ConfigureAwait(false);
                return new HttpResponseMessage(HttpStatusCode.ServiceUnavailable);
            }

            if (id == 5)
            {
                return OpenAiReply("Route stays open immediately.");
            }

            if (id == 6)
            {
                return new HttpResponseMessage(HttpStatusCode.ServiceUnavailable);
            }

            return OpenAiReply("Single fresh failure did not trip breaker.");
        }));

        var cluster = new ModelCluster([TestRoute("primary")], client, clock);
        var req1 = cluster.PerformAsync(world, view, turn, "", default);
        var req2 = cluster.PerformAsync(world, view, turn, "", default);
        var req3 = cluster.PerformAsync(world, view, turn, "", default);
        var req4 = cluster.PerformAsync(world, view, turn, "", default);
        await allFourEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        releaseFailures.TrySetResult();
        await Task.WhenAll(req1, req2).ConfigureAwait(false);

        releaseSuccess.TrySetResult();
        var healthy = await req3.ConfigureAwait(false);
        Assert.That(healthy.Text, Is.EqualTo("Healthy reply clears OpenUntil."));

        releaseStaleFailure.TrySetResult();
        var stale = await req4.ConfigureAwait(false);
        Assert.That(stale.Text, Is.EqualTo(turn.Text));

        var immediate = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(immediate.Text, Is.EqualTo("Route stays open immediately."));

        var oneFailure = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(oneFailure.Text, Is.EqualTo(turn.Text));
        var stillClosed = await cluster.PerformAsync(world, view, turn, "", default).ConfigureAwait(false);
        Assert.That(stillClosed.Text, Is.EqualTo("Single fresh failure did not trip breaker."));
    }

    private static (WorldChronicle World, StoryView View, StoryTurn Turn) NarrativeFixture(DateTimeOffset now)
    {
        var world = new WorldChronicle();
        var view = new StoryView(
            "house", Guid.NewGuid(), true, "0", "Town0", ["2", "1"],
            [new StorySpeaker("ana", "Ana", "keeper"), new StorySpeaker("beren", "Beren", "skeptic")],
            23, "en", now, new());
        world.Witnesses.Meet(view);
        var turn = StoryDirector.Step(world, view, "scene") with { Partner = null };
        Assert.That(turn.Generate, Is.True);
        return (world, view, turn);
    }

    private static ModelRoute TestRoute(string name) =>
        new(name, "openai", "https://fixture.invalid/" + name, name, ["actor"], 4096, 5000);

    private static HttpResponseMessage OpenAiReply(string line)
    {
        var envelope = JsonSerializer.Serialize(new { act = "say", line, facts = new[] { 0 } });
        var body = JsonSerializer.Serialize(new { choices = new[] { new { message = new { content = envelope } } } });
        return new HttpResponseMessage(HttpStatusCode.OK)
        {
            Content = new StringContent(body, Encoding.UTF8, "application/json"),
        };
    }

    private sealed class FakeTimeProvider(DateTimeOffset start) : TimeProvider
    {
        private long _utcTicks = start.UtcTicks;

        public override DateTimeOffset GetUtcNow() => new(Interlocked.Read(ref this._utcTicks), TimeSpan.Zero);

        public void Advance(TimeSpan delta) => Interlocked.Add(ref this._utcTicks, delta.Ticks);
    }

    private sealed class StubHttpHandler(
        Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> handler) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken ct) =>
            handler(request, ct);
    }

    private static async Task<(RemotePlayer, PipeReader)> PlayerAsync()
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var config = seed.GameContext.Configuration;
        Mock.Get(config.Maps.Single()).Setup(m => m.EnterGates).Returns(new List<EnterGate>());
        var init = new MapInitializer(config, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var game = new GameServerContext(new Basic.GameServerDefinition { GameConfiguration = config, ServerConfiguration = new Basic.GameServerConfiguration() },
            Mock.Of<IGuildServer>(), Mock.Of<IEventPublisher>(), Mock.Of<ILoginServer>(), Mock.Of<IFriendServer>(),
            new InMemoryPersistenceContextProvider(), init, NullLoggerFactory.Instance, new PlugInManager(null, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance, new ConfigurationChangeMediator());
        init.PlugInManager = game.PlugInManager; init.PathFinderPool = game.PathFinderPool;
        ((PlugInManager)game.PlugInManager).RegisterPlugIn<MUnique.OpenMU.GameLogic.Views.IViewPlugIn, ChatViewPlugIn>();
        return await PlayerOnAsync(game).ConfigureAwait(false);
    }

    private static async Task<(RemotePlayer, PipeReader)> PlayerOnAsync(IGameServerContext game)
    {
        var seed2 = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed2.SelectedCharacter!.Id = Guid.NewGuid(); seed2.SelectedCharacter.Name = seed2.SelectedCharacter.Id.ToString("N")[..8];
        seed2.Account!.LoginName = seed2.SelectedCharacter.Name;
        var pipe = new Pipe();
        var conn = new Mock<IConnection>(); conn.SetupGet(c => c.Connected).Returns(true);
        conn.SetupGet(c => c.Output).Returns(pipe.Writer); conn.SetupGet(c => c.OutputLock).Returns(new AsyncLock());
        var player = new RemotePlayer(game, conn.Object, new ClientVersion(6, 3, ClientLanguage.English)) { Account = seed2.Account };
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(seed2.SelectedCharacter!).ConfigureAwait(false);
        player.IsAlive = true;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false);
        player.Culture=System.Globalization.CultureInfo.GetCultureInfo("en-US");
        return (player, pipe.Reader);
    }

    private static string TryReadText(PipeReader output)
    {
        if (!output.TryRead(out var read)) return string.Empty;
        var text = Encoding.UTF8.GetString(read.Buffer.ToArray());
        output.AdvanceTo(read.Buffer.End);
        return text;
    }

    private static byte[] Request(uint id, string words)
    {
        var b = new byte[StoryWire.Header + Encoding.UTF8.GetByteCount(words)];
        b[0] = 0xC2; BinaryPrimitives.WriteUInt16BigEndian(b.AsSpan(1), (ushort)b.Length);
        b[3] = StoryWire.Code; b[4] = 1; b[5] = 1;
        BinaryPrimitives.WriteUInt32LittleEndian(b.AsSpan(6), id); b[12] = 1; Encoding.UTF8.GetBytes(words, b.AsSpan(13));
        return b;
    }

    private static async Task<string> ReadAsync(PipeReader output, uint id)
    {
        using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(8));
        var text = new StringBuilder();
        while (true)
        {
            var read = await output.ReadAsync(stop.Token).ConfigureAwait(false);
            var bytes = read.Buffer.ToArray(); var i = 0; var final = false;
            while (i + 3 <= bytes.Length)
            {
                var wide = bytes[i] is 0xC2 or 0xC4;
                var length = wide ? BinaryPrimitives.ReadUInt16BigEndian(bytes.AsSpan(i+1)) : (int)bytes[i+1];
                Assert.That(length, Is.GreaterThanOrEqualTo(3));
                if (i+length > bytes.Length) break;
                if (wide && length >= StoryWire.Header && bytes[i+3] == StoryWire.Code && BinaryPrimitives.ReadUInt32LittleEndian(bytes.AsSpan(i+6)) == id)
                {
                    text.Append(Encoding.UTF8.GetString(bytes,i+13,length-13));
                    final = bytes[i+12] == 1;
                }
                i += length;
            }
            output.AdvanceTo(read.Buffer.GetPosition(i),read.Buffer.End);
            if (final) return text.ToString();
        }
    }
}

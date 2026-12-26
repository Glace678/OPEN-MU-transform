// Licensed under the MIT license. See LICENSE in the project root.
namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.Buffers.Binary;
using System.IO;
using System.IO.Pipelines;
using System.Text;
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
    public async Task MidInferenceCancellationPreservesPendingRewardsAndPaysOnceOnNextTurnAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reward-cancel-" + Guid.NewGuid().ToString("N"));
        var previousStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        var enteredRender = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            var worldKey = await PrepareQuestReadyForFinalRecordAsync(player, output, handler).ConfigureAwait(false);
            var coinsBefore = player.SelectedCharacter!.Inventory!.Money;
            var xpBefore = player.SelectedCharacter.Experience;
            var (expectedZen, expectedXp) = ExpectedSealReward(player, 1);

            StoryHost.RenderTurnOverride = async (_, _, _, _, _, _, _, ct) =>
            {
                enteredRender.TrySetResult();
                await Task.Delay(Timeout.InfiniteTimeSpan, ct).ConfigureAwait(false);
                return new("unreachable");
            };

            await SendTurnAsync(player, handler, 6, "record").ConfigureAwait(false);
            await enteredRender.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            var midState = await new ChronicleStore(root).ReadAsync(worldKey, CancellationToken.None)
                .ConfigureAwait(false);
            var midArc = midState!.Heroes[player.SelectedCharacter.Id];
            Assert.That(midArc.Seals, Is.EqualTo(1));
            Assert.That(midArc.PendingRewardSeals, Is.EqualTo(1));
            Assert.That(midArc.Assignment, Is.Null);
            Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(coinsBefore));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(xpBefore));

            StoryHost.RenderTurnOverride = null;
            await SendTurnAsync(player, handler, 7, "status").ConfigureAwait(false);
            await ReadAsync(output, 7).ConfigureAwait(false);

            Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(coinsBefore + expectedZen));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(xpBefore + expectedXp));
            var afterState = await new ChronicleStore(root).ReadAsync(worldKey, CancellationToken.None)
                .ConfigureAwait(false);
            Assert.That(afterState!.Heroes[player.SelectedCharacter.Id].PendingRewardSeals, Is.EqualTo(0));

            await SendTurnAsync(player, handler, 8, "status").ConfigureAwait(false);
            await ReadAsync(output, 8).ConfigureAwait(false);
            Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(coinsBefore + expectedZen));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(xpBefore + expectedXp));
        }
        finally
        {
            StoryHost.RenderTurnOverride = null;
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previousStore);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task InferenceErrorPreservesPendingRewardsAndRecoversOnNextTurnAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reward-error-" + Guid.NewGuid().ToString("N"));
        var previousStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            var worldKey = await PrepareQuestReadyForFinalRecordAsync(player, output, handler).ConfigureAwait(false);
            var coinsBefore = player.SelectedCharacter!.Inventory!.Money;
            var xpBefore = player.SelectedCharacter.Experience;
            var (expectedZen, expectedXp) = ExpectedSealReward(player, 1);

            StoryHost.RenderTurnOverride = (_, _, _, _, _, _, _, _)
                => Task.FromException<ModelCluster.Performance>(new InvalidOperationException("provider outage"));

            await SendTurnAsync(player, handler, 6, "record").ConfigureAwait(false);
            await ReadAsync(output, 6).ConfigureAwait(false);

            var failedState = await new ChronicleStore(root).ReadAsync(worldKey, CancellationToken.None)
                .ConfigureAwait(false);
            Assert.That(failedState!.Heroes[player.SelectedCharacter.Id].Seals, Is.EqualTo(1));
            Assert.That(failedState.Heroes[player.SelectedCharacter.Id].PendingRewardSeals, Is.EqualTo(1));
            Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(coinsBefore));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(xpBefore));

            StoryHost.RenderTurnOverride = null;
            await SendTurnAsync(player, handler, 7, "status").ConfigureAwait(false);
            await ReadAsync(output, 7).ConfigureAwait(false);

            Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(coinsBefore + expectedZen));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(xpBefore + expectedXp));
            var recoveredState = await new ChronicleStore(root).ReadAsync(worldKey, CancellationToken.None)
                .ConfigureAwait(false);
            Assert.That(recoveredState!.Heroes[player.SelectedCharacter.Id].PendingRewardSeals, Is.EqualTo(0));
        }
        finally
        {
            StoryHost.RenderTurnOverride = null;
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previousStore);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task AuthorizationFailureLeavesPendingRewardsAndOptimisticSettlementPreventsDoublePayAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reward-auth-" + Guid.NewGuid().ToString("N"));
        var previousStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        var enteredRender = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseRender = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            var worldKey = await PrepareQuestReadyForFinalRecordAsync(player, output, handler).ConfigureAwait(false);
            var coinsBefore = player.SelectedCharacter!.Inventory!.Money;
            var xpBefore = player.SelectedCharacter.Experience;

            StoryHost.RenderTurnOverride = async (_, _, _, _, _, _, _, ct) =>
            {
                enteredRender.TrySetResult();
                await releaseRender.Task.WaitAsync(ct).ConfigureAwait(false);
                return new("Rendered after disconnect.");
            };

            await SendTurnAsync(player, handler, 6, "record").ConfigureAwait(false);
            await enteredRender.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Mock.Get(player.Connection!).SetupGet(c => c.Connected).Returns(false);
            releaseRender.TrySetResult();
            await Task.Delay(300).ConfigureAwait(false);

            var afterDisconnect = await new ChronicleStore(root).ReadAsync(worldKey, CancellationToken.None)
                .ConfigureAwait(false);
            Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(coinsBefore));
            Assert.That(player.SelectedCharacter.Experience, Is.EqualTo(xpBefore));
            Assert.That(afterDisconnect!.Heroes[player.SelectedCharacter.Id].PendingRewardSeals, Is.EqualTo(1));

            var payCalls = 0;
            var first = StoryHost.SettlePendingRewardsAsync(
                root,
                worldKey,
                player.SelectedCharacter.Id,
                afterDisconnect.Edition,
                afterDisconnect.Revision,
                _ => { Interlocked.Increment(ref payCalls); return ValueTask.FromResult(true); },
                CancellationToken.None);
            var second = StoryHost.SettlePendingRewardsAsync(
                root,
                worldKey,
                player.SelectedCharacter.Id,
                afterDisconnect.Edition,
                afterDisconnect.Revision,
                _ => { Interlocked.Increment(ref payCalls); return ValueTask.FromResult(true); },
                CancellationToken.None);
            var statuses = await Task.WhenAll(first, second).ConfigureAwait(false);

            Assert.That(payCalls, Is.EqualTo(1));
            Assert.That(statuses.Count(s => s == StoryHost.SettlementStatus.Paid), Is.EqualTo(1));
            Assert.That(statuses.Count(s => s == StoryHost.SettlementStatus.Skipped), Is.EqualTo(1));
            var settled = await new ChronicleStore(root).ReadAsync(worldKey, CancellationToken.None)
                .ConfigureAwait(false);
            Assert.That(settled!.Heroes[player.SelectedCharacter.Id].PendingRewardSeals, Is.EqualTo(0));
        }
        finally
        {
            StoryHost.RenderTurnOverride = null;
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previousStore);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task LegacyChronicleSaveWithoutPendingRewardSealsLoadsWithZeroPendingAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reward-legacy-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        try
        {
            var heroId = Guid.NewGuid();
            var key = "legacy-world-key";
            var path = Path.Combine(root, NarrativeText.Digest(key) + ".json");
            var legacyJson = $$"""
            {
              "Revision": 4,
              "Edition": 1,
              "Lore": "Legacy bell lore.",
              "GenreName": "Epic adventure",
              "Heroes": {
                "{{heroId}}": {
                  "Anchor": "0:0",
                  "Chapter": 1,
                  "Book": 1,
                  "Seals": 2
                }
              },
              "Legacies": {},
              "Witnesses": {},
              "Archives": []
            }
            """;
            await File.WriteAllTextAsync(path, legacyJson).ConfigureAwait(false);

            var loaded = await new ChronicleStore(root).ReadAsync(key, CancellationToken.None).ConfigureAwait(false);
            Assert.That(loaded, Is.Not.Null);
            Assert.That(loaded!.Heroes[heroId].Seals, Is.EqualTo(2));
            Assert.That(loaded.Heroes[heroId].PendingRewardSeals, Is.EqualTo(0));
        }
        finally
        {
            if (Directory.Exists(root)) Directory.Delete(root, true);
        }
    }

    private static async Task<string> PrepareQuestReadyForFinalRecordAsync(
        RemotePlayer player,
        PipeReader output,
        StoryPacketHandlerPlugIn handler)
    {
        await player.RunPersistenceExclusiveAsync(() => handler.HandlePacketAsync(player, Request(1, "start family 0")))
            .ConfigureAwait(false);
        await ReadAsync(output, 1).ConfigureAwait(false);
        await SendTurnAsync(player, handler, 2, "commission").ConfigureAwait(false);
        await ReadAsync(output, 2).ConfigureAwait(false);
        await SendTurnAsync(player, handler, 3, "accept").ConfigureAwait(false);
        await ReadAsync(output, 3).ConfigureAwait(false);
        await SendTurnAsync(player, handler, 4, "inspect").ConfigureAwait(false);
        await ReadAsync(output, 4).ConfigureAwait(false);
        await SendTurnAsync(player, handler, 5, "listen").ConfigureAwait(false);
        await ReadAsync(output, 5).ConfigureAwait(false);
        return StoryCapture.World(player, "family", 0, out _)!;
    }

    private static async Task SendTurnAsync(
        RemotePlayer player,
        StoryPacketHandlerPlugIn handler,
        uint id,
        string command)
    {
        await Task.Delay(220).ConfigureAwait(false);
        await player.RunPersistenceExclusiveAsync(() => handler.HandlePacketAsync(player, Request(id, command)))
            .ConfigureAwait(false);
    }

    private static (int Zen, long Xp) ExpectedSealReward(RemotePlayer player, int seals)
    {
        var rawLevel = (int)(player.Attributes?[MUnique.OpenMU.GameLogic.Attributes.Stats.Level] ?? 1f);
        var level = Math.Clamp(rawLevel, 1, 400);
        var zen = (int)Math.Clamp(level * 250L, 500L, 50_000L) * seals;
        var xp = (long)(int)Math.Clamp(level * 120L, 200L, 25_000L) * seals;
        return (zen, xp);
    }

    private static async Task<(RemotePlayer, PipeReader)> PlayerAsync()
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var config = seed.GameContext.Configuration;
        config.MaximumLevel = 400;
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

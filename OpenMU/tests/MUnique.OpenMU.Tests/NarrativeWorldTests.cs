// Licensed under the MIT license. See LICENSE in the project root.
namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.Buffers.Binary;
using System.Collections.Concurrent;
using System.IO;
using System.IO.Pipelines;
using System.Net;
using System.Net.Http;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Narrative;
using MUnique.OpenMU.GameLogic.NPC;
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
    public async Task BackgroundReflectionReleasesActiveAndSurvivesFollowUpCommandsAsync()
    {
        var reflectionStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseReflection = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var stub = new LocalModelStub(async path =>
        {
            if (path == "/actor")
            {
                return "{\"act\":\"say\",\"line\":\"The lanterns stay lit.\",\"facts\":[0]}";
            }

            reflectionStarted.TrySetResult();
            await releaseReflection.Task.ConfigureAwait(false);
            return "{\"act\":\"say\",\"line\":\"She remembers the lantern vow.\",\"facts\":[0]}";
        });

        var root = Path.Combine(Path.GetTempPath(), "openmu-reflect-ok-" + Guid.NewGuid().ToString("N"));
        var routesPath = Path.Combine(root, "models.json");
        var oldStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var oldModels = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        await using var npc = await SpawnWitnessAsync(player).ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Directory.CreateDirectory(root);
            WriteStubRoutes(routesPath, stub.BaseUrl);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS", routesPath);
            StoryHost.Routing(NarrativeLocale.For("en-US"), true, true);

            await SendAndReadAsync(player, handler, output, 1, "start family 0").ConfigureAwait(false);
            await SendAndReadAsync(player, handler, output, 2, "online").ConfigureAwait(false);
            var session = StorySession.For(player);
            var world = StoryCapture.World(player, session.Scope, session.Slot, out var founder)!;
            await SeedLettersForCompactionAsync(root, world, StoryCapture.Snapshot(player, session, founder))
                .ConfigureAwait(false);
            await Task.Delay(250).ConfigureAwait(false);

            var firstReply = await SendAndReadAsync(player, handler, output, 3, "talk remember the lantern")
                .ConfigureAwait(false);
            Assert.That(firstReply, Does.Contain("The lanterns stay lit."));

            await reflectionStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            var cue = session.BeginCue(player.SelectedCharacter!.Id, out _);
            Assert.That(cue, Is.Not.Null, "StorySession._active must release before background reflection finishes");
            session.Finish(cue!);

            await Task.Delay(250).ConfigureAwait(false);
            var followUpReply = await SendAndReadAsync(player, handler, output, 4, "talk still watching the road")
                .ConfigureAwait(false);
            Assert.That(followUpReply, Does.Contain("The lanterns stay lit."));
            Assert.That(session.LifecycleToken.IsCancellationRequested, Is.False);

            releaseReflection.TrySetResult();
            var impression = await WaitForDigestImpressionAsync(root, world, TimeSpan.FromSeconds(5))
                .ConfigureAwait(false);
            Assert.That(impression, Is.EqualTo("She remembers the lantern vow."));
        }
        finally
        {
            releaseReflection.TrySetResult();
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", oldStore);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS", oldModels);
            await output.CompleteAsync().ConfigureAwait(false);
            if (Directory.Exists(root)) Directory.Delete(root, true);
        }
    }

    [Test]
    public async Task ReflectionFailureLogsWarningAndNeverEmitsDuplicateErrorFrameAsync()
    {
        var reflectionStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseReflection = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var stub = new LocalModelStub(async path =>
        {
            if (path == "/actor")
            {
                return "{\"act\":\"say\",\"line\":\"The watchtower bell rings.\",\"facts\":[0]}";
            }

            reflectionStarted.TrySetResult();
            await releaseReflection.Task.ConfigureAwait(false);
            return "{\"act\":\"say\",\"line\":\"She keeps the bell in mind.\",\"facts\":[0]}";
        });

        var root = Path.Combine(Path.GetTempPath(), "openmu-reflect-err-" + Guid.NewGuid().ToString("N"));
        var storeDir = Path.Combine(root, "store");
        var routesPath = Path.Combine(root, "models.json");
        var oldStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var oldModels = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS");
        using var loggerFactory = new RecordingLoggerFactory();
        var (player, output) = await PlayerAsync(loggerFactory).ConfigureAwait(false);
        await using var npc = await SpawnWitnessAsync(player).ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Directory.CreateDirectory(storeDir);
            WriteStubRoutes(routesPath, stub.BaseUrl);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", storeDir);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS", routesPath);
            StoryHost.Routing(NarrativeLocale.For("en-US"), true, true);

            await SendAndReadAsync(player, handler, output, 1, "start family 0").ConfigureAwait(false);
            await SendAndReadAsync(player, handler, output, 2, "online").ConfigureAwait(false);
            var session = StorySession.For(player);
            var world = StoryCapture.World(player, session.Scope, session.Slot, out var founder)!;
            await SeedLettersForCompactionAsync(storeDir, world, StoryCapture.Snapshot(player, session, founder))
                .ConfigureAwait(false);
            await Task.Delay(250).ConfigureAwait(false);

            var reply = await SendAndReadAsync(player, handler, output, 3, "talk ring the bell")
                .ConfigureAwait(false);
            Assert.That(reply, Does.Contain("The watchtower bell rings."));

            await reflectionStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Directory.Delete(storeDir, true);
            File.WriteAllText(storeDir, "block-directory-creation");
            releaseReflection.TrySetResult();

            var warningLogged = await loggerFactory.WaitForWarningAsync(
                "Narrative reflection failed",
                TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(warningLogged, Is.True, "Reflection failure must log a warning");

            await Task.Delay(150).ConfigureAwait(false);
            Assert.That(output.TryRead(out _), Is.False, "Reflection failure must never emit a duplicate wire frame");
        }
        finally
        {
            releaseReflection.TrySetResult();
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", oldStore);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS", oldModels);
            await output.CompleteAsync().ConfigureAwait(false);
            if (File.Exists(storeDir)) File.Delete(storeDir);
            if (Directory.Exists(root)) Directory.Delete(root, true);
        }
    }

    [Test]
    public async Task SessionResetCancelsInFlightBackgroundReflectionAsync()
    {
        var started = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var canceled = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var client = new HttpClient(new DelegateHttpHandler(async (_, ct) =>
        {
            started.TrySetResult();
            try
            {
                await Task.Delay(Timeout.Infinite, ct).ConfigureAwait(false);
                throw new InvalidOperationException();
            }
            catch (OperationCanceledException) when (ct.IsCancellationRequested)
            {
                canceled.TrySetResult();
                throw;
            }
        }));

        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var root = Path.Combine(Path.GetTempPath(), "openmu-reflect-cancel-" + Guid.NewGuid().ToString("N"));
        using var loggerFactory = new RecordingLoggerFactory();
        try
        {
            var session = StorySession.For(player);
            session.Select(player.SelectedCharacter!.Id, "family", 0);
            var route = new ModelRoute("reflect", "openai", "https://fixture.invalid/reflect", "reflect",
                ["reflection"], 4096, 5000);
            var cluster = new ModelCluster([route], client);
            var view = StoryCapture.Snapshot(player, session, true);
            var target = new WitnessNetwork.DigestTarget(view.Character, "npc:test", Guid.NewGuid(), ["vow"]);
            var job = new StoryHost.Reflection(new ChronicleStore(root), "world", 1, new WorldChronicle(), view,
                cluster, target);

            var queued = StoryHost.TryQueueReflection(
                job,
                () => ValueTask.FromResult(true),
                session.LifecycleToken,
                loggerFactory.CreateLogger("test"));
            Assert.That(queued, Is.True);

            await started.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            session.Reset(false);
            await canceled.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

            await Task.Delay(100).ConfigureAwait(false);
            Assert.That(loggerFactory.Warnings, Is.Empty);
        }
        finally
        {
            await output.CompleteAsync().ConfigureAwait(false);
            if (Directory.Exists(root)) Directory.Delete(root, true);
        }
    }

    private static async Task<(RemotePlayer, PipeReader)> PlayerAsync(ILoggerFactory? loggerFactory = null)
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var config = seed.GameContext.Configuration;
        Mock.Get(config.Maps.Single()).Setup(m => m.EnterGates).Returns(new List<EnterGate>());
        var init = new MapInitializer(config, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var factory = loggerFactory ?? NullLoggerFactory.Instance;
        var game = new GameServerContext(new Basic.GameServerDefinition { GameConfiguration = config, ServerConfiguration = new Basic.GameServerConfiguration() },
            Mock.Of<IGuildServer>(), Mock.Of<IEventPublisher>(), Mock.Of<ILoginServer>(), Mock.Of<IFriendServer>(),
            new InMemoryPersistenceContextProvider(), init, factory, new PlugInManager(null, factory, null, null),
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

    private static async Task<string> SendAndReadAsync(
        RemotePlayer player,
        StoryPacketHandlerPlugIn handler,
        PipeReader output,
        uint id,
        string command)
    {
        await player.RunPersistenceExclusiveAsync(() => handler.HandlePacketAsync(player, Request(id, command)))
            .ConfigureAwait(false);
        return await ReadAsync(output, id).ConfigureAwait(false);
    }

    private static async Task<NonPlayerCharacter> SpawnWitnessAsync(RemotePlayer player)
    {
        var definition = new Basic.MonsterDefinition
        {
            Number = 254,
            ObjectKind = NpcObjectKind.PassiveNpc,
            Designation = "Pasi",
        };
        var spawn = new Basic.MonsterSpawnArea
        {
            MonsterDefinition = definition,
            X1 = player.Position.X,
            Y1 = player.Position.Y,
        };
        var npc = new NonPlayerCharacter(spawn, definition, player.CurrentMap!) { Position = player.Position };
        await player.CurrentMap!.AddAsync(npc).ConfigureAwait(false);
        return npc;
    }

    private static void WriteStubRoutes(string path, string baseUrl)
    {
        var routes = new[]
        {
            new ModelRoute("actor", "openai", baseUrl + "actor", "actor", ["actor", "director", "*"], 4096, 5000),
            new ModelRoute("reflection", "openai", baseUrl + "reflection", "reflection", ["reflection"], 4096, 5000),
        };
        File.WriteAllText(path, JsonSerializer.Serialize(routes));
    }

    private static async Task SeedLettersForCompactionAsync(string root, string world, StoryView view)
    {
        var npc = view.Speakers.First();
        var store = new ChronicleStore(root);
        await store.UpdateAsync(world, current =>
        {
            var chronicle = current ?? new WorldChronicle();
            chronicle.Witnesses.Meet(view);
            for (int i = 0; i < 12; i++)
            {
                chronicle.Witnesses.WriteLetter(view, npc, "promise " + i);
            }

            return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, chronicle));
        }, default).ConfigureAwait(false);
    }

    private static async Task<string?> WaitForDigestImpressionAsync(string root, string world, TimeSpan timeout)
    {
        var store = new ChronicleStore(root);
        var deadline = DateTime.UtcNow + timeout;
        while (DateTime.UtcNow < deadline)
        {
            var chronicle = await store.ReadAsync(world, default).ConfigureAwait(false);
            var impression = chronicle?.Witnesses.Digests.Values
                .SelectMany(list => list)
                .Select(digest => digest.Impression)
                .FirstOrDefault(text => !string.IsNullOrEmpty(text));
            if (impression != null) return impression;
            await Task.Delay(25).ConfigureAwait(false);
        }

        return null;
    }

    private sealed class DelegateHttpHandler(
        Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> handler) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken ct) =>
            handler(request, ct);
    }

    private sealed class LocalModelStub : IDisposable
    {
        private readonly HttpListener _listener = new();
        private readonly CancellationTokenSource _stop = new();
        private readonly Func<string, Task<string>> _respond;

        public LocalModelStub(Func<string, Task<string>> respond)
        {
            this._respond = respond;
            int port;
            using (var probe = new TcpListener(IPAddress.Loopback, 0))
            {
                probe.Start();
                port = ((IPEndPoint)probe.LocalEndpoint).Port;
            }

            this.BaseUrl = $"http://127.0.0.1:{port}/";
            this._listener.Prefixes.Add(this.BaseUrl);
            this._listener.Start();
            _ = Task.Run(this.ServeAsync);
        }

        public string BaseUrl { get; }

        private async Task ServeAsync()
        {
            while (!this._stop.IsCancellationRequested)
            {
                HttpListenerContext context;
                try { context = await this._listener.GetContextAsync().ConfigureAwait(false); }
                catch (ObjectDisposedException) { break; }
                catch (HttpListenerException) { break; }

                _ = Task.Run(() => this.HandleAsync(context));
            }
        }

        private async Task HandleAsync(HttpListenerContext context)
        {
            try
            {
                var content = await this._respond(context.Request.Url?.AbsolutePath ?? "/").ConfigureAwait(false);
                var payload = JsonSerializer.Serialize(new
                {
                    choices = new[] { new { message = new { content } } },
                });
                var bytes = Encoding.UTF8.GetBytes(payload);
                context.Response.StatusCode = 200;
                context.Response.ContentType = "application/json";
                context.Response.ContentLength64 = bytes.Length;
                await context.Response.OutputStream.WriteAsync(bytes).ConfigureAwait(false);
                context.Response.Close();
            }
            catch (Exception)
            {
                try { context.Response.Abort(); }
                catch (Exception) { }
            }
        }

        public void Dispose()
        {
            this._stop.Cancel();
            this._listener.Close();
            this._stop.Dispose();
        }
    }

    private sealed class RecordingLoggerFactory : ILoggerFactory
    {
        public ConcurrentQueue<string> Warnings { get; } = new();

        public void AddProvider(ILoggerProvider provider) { }
        public ILogger CreateLogger(string categoryName) => new RecordingLogger(this.Warnings);
        public void Dispose() { }

        public async Task<bool> WaitForWarningAsync(string fragment, TimeSpan timeout)
        {
            var deadline = DateTime.UtcNow + timeout;
            while (DateTime.UtcNow < deadline)
            {
                if (this.Warnings.Any(message => message.Contains(fragment, StringComparison.Ordinal))) return true;
                await Task.Delay(25).ConfigureAwait(false);
            }

            return false;
        }

        private sealed class RecordingLogger(ConcurrentQueue<string> warnings) : ILogger
        {
            public IDisposable? BeginScope<TState>(TState state) where TState : notnull => null;
            public bool IsEnabled(LogLevel logLevel) => true;

            public void Log<TState>(
                LogLevel logLevel,
                EventId eventId,
                TState state,
                Exception? exception,
                Func<TState, Exception?, string> formatter)
            {
                if (logLevel >= LogLevel.Warning)
                {
                    warnings.Enqueue(formatter(state, exception));
                }
            }
        }
    }
}

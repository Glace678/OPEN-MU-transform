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
    public void StorySessionPermitsUptimeZeroCuesAndEnforcesCooldownAfterCue()
    {
        var nowMs = 0L;
        var hero = Guid.NewGuid();
        var session = new StorySession(() => nowMs);
        session.Select(hero, "family", 0);

        var firstRequest = session.TryBegin(1, immediate: false);
        Assert.That(firstRequest, Is.Not.Null, "Non-immediate request succeeds at uptime zero");
        session.Finish(firstRequest!);

        Assert.That(
            session.Battle(hero, 25, "2:0", won: true, strong: true, out var cueToken, out var generation),
            Is.True,
            "Combat cue arms during the first 30 seconds of OS uptime");
        Assert.That(cueToken.IsCancellationRequested, Is.False);
        Assert.That(generation, Is.GreaterThan(0));

        nowMs = 3_000;
        var cueRequest = session.BeginCue(hero, out var cueId);
        Assert.That(cueRequest, Is.Not.Null);
        Assert.That(cueId, Is.EqualTo(1u));
        session.Finish(cueRequest!);
        session.Disarm(generation);

        nowMs = 10_000;
        Assert.That(
            session.Battle(hero, 25, "2:0", won: true, strong: true, out _, out _),
            Is.False,
            "Cooldown suppresses cues within 30s after BeginCue");

        nowMs = 33_000;
        Assert.That(
            session.Battle(hero, 25, "2:0", won: true, strong: true, out var nextToken, out var nextGen),
            Is.True);
        Assert.That(nextGen, Is.GreaterThan(generation));
        Assert.That(nextToken.IsCancellationRequested, Is.False);
        session.Disarm(nextGen);
    }

    [Test]
    public async Task StorySessionCancelsArmedCueAcrossSelectResetAndChecksDisarmGenerationAsync()
    {
        var nowMs = 0L;
        var hero = Guid.NewGuid();
        var session = new StorySession(() => nowMs);
        session.Select(hero, "family", 0);

        Assert.That(session.Battle(hero, 12, "0:0", won: true, strong: true, out var token1, out var gen1), Is.True);
        session.Select(hero, "family", 1);
        Assert.That(token1.IsCancellationRequested, Is.True, "Select cancels pending cue timer");

        Assert.That(session.Battle(hero, 12, "0:0", won: true, strong: true, out var token2, out var gen2), Is.True);
        Assert.That(gen2, Is.GreaterThan(gen1));

        session.Disarm(gen1);
        Assert.That(
            session.Battle(hero, 12, "0:0", won: true, strong: true, out _, out _),
            Is.False,
            "Stale generation Disarm must not clear a newly armed cue");

        session.Reset(leave: false);
        Assert.That(token2.IsCancellationRequested, Is.True, "Reset(false) cancels pending cue timer");

        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        try
        {
            var liveHero = player.SelectedCharacter!.Id;
            var liveSession = StorySession.For(player);
            liveSession.Select(liveHero, "family", 0);
            Assert.That(
                liveSession.Battle(liveHero, 12, "0:0", won: true, strong: true, out var cueToken, out var cueGen),
                Is.True);

            var cueTask = StoryCue.RunAsync(player, liveSession, liveHero, cueToken, cueGen, TimeSpan.FromSeconds(10));
            liveSession.Reset(leave: true);
            Assert.That(cueToken.IsCancellationRequested, Is.True, "Reset(true) cancels sleeping cue timer");
            Assert.That(liveSession.Enabled, Is.False);

            var completed = await Task.WhenAny(cueTask, Task.Delay(TimeSpan.FromSeconds(2))).ConfigureAwait(false);
            Assert.That(completed, Is.SameAs(cueTask), "Sleeping cue exits promptly on cancellation");
            await cueTask.ConfigureAwait(false);
        }
        finally
        {
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task StorySessionPropertiesRemainSynchronizedUnderConcurrentAccessAsync()
    {
        var session = new StorySession();
        var hero = Guid.NewGuid();
        session.Select(hero, "family", 0);

        var writer = Task.Run(() =>
        {
            for (var i = 0; i < 400; i++)
            {
                session.Language = (i & 1) == 0 ? "en-US" : "zh-CN";
                session.NativePanel = (i & 1) == 0;
                session.Scope = (i & 1) == 0 ? "family" : "party";
                session.Slot = i % 8;
                session.Online = (i & 1) == 1;
                if (i % 25 == 0)
                {
                    session.Select(hero, "party", i % 8);
                }
                else if (i % 50 == 1)
                {
                    session.Reset(leave: false);
                }
            }
        });

        var reader = Task.Run(() =>
        {
            for (var i = 0; i < 400; i++)
            {
                var scope = session.Scope;
                var slot = session.Slot;
                _ = session.Language;
                _ = session.NativePanel;
                _ = session.Online;
                _ = session.Enabled;
                Assert.That(scope, Is.EqualTo("family").Or.EqualTo("party"));
                Assert.That(slot, Is.InRange(0, 7));
            }
        });

        await Task.WhenAll(writer, reader).ConfigureAwait(false);
    }

    [Test]
    public async Task StoryCaptureReadsCompanionCharacterAtomicallyAsync()
    {
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var seed = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        var companion = seed.SelectedCharacter!;
        companion.Id = Guid.NewGuid();
        companion.Name = "Mira";

        var bot = new MUnique.OpenMU.GameLogic.Bots.BotPlayer(game) { Account = seed.Account };
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await bot.SetSelectedCharacterAsync(companion).ConfigureAwait(false);
        bot.IsAlive = true;

        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        Assert.That(await party.AddAsync(leader).ConfigureAwait(false), Is.True);
        Assert.That(await party.AddAsync(bot).ConfigureAwait(false), Is.True);

        var session = StorySession.For(leader);
        session.Select(leader.SelectedCharacter!.Id, "party", 0);
        _ = StoryCapture.World(leader, "party", 0, out var founder);

        using var cts = new CancellationTokenSource();
        var toggleTask = Task.Run(async () =>
        {
            while (!cts.IsCancellationRequested)
            {
                await bot.SetSelectedCharacterAsync(null).ConfigureAwait(false);
                await bot.SetSelectedCharacterAsync(companion).ConfigureAwait(false);
            }
        });

        try
        {
            var expectedKey = "bot:" + companion.Id.ToString("N");
            for (var i = 0; i < 300; i++)
            {
                var view = StoryCapture.Snapshot(leader, session, founder);
                var botSpeaker = view.Speakers.FirstOrDefault(s => s.Companion);
                if (botSpeaker is not null)
                {
                    Assert.That(botSpeaker.Key, Is.EqualTo(expectedKey));
                    Assert.That(botSpeaker.Name, Is.EqualTo("Mira"));
                }
            }
        }
        finally
        {
            cts.Cancel();
            await toggleTask.ConfigureAwait(false);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
        }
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

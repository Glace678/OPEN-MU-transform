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
    public void ModelRegistryReloadsImmediatelyOnPathSwitchAndClear()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reg-switch-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var firstPath = Path.Combine(root, "first.json");
        var secondPath = Path.Combine(root, "second.json");
        var time = new ManualTimeProvider(new DateTimeOffset(2026, 1, 1, 0, 0, 0, TimeSpan.Zero));
        using var client = new HttpClient(new StubHttpHandler((_, _) => throw new InvalidOperationException()));
        var registry = new ModelRegistry(client, time);
        try
        {
            File.WriteAllText(firstPath, SerializeSingleRoute("alpha"));
            File.WriteAllText(secondPath, SerializeSingleRoute("beta"));

            Assert.That(registry.Check(firstPath), Is.True);
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("alpha"));
            Assert.That(registry.Current.Generation, Is.EqualTo(1));

            // Same path within 2s stays throttled.
            File.WriteAllText(firstPath, SerializeSingleRoute("gamma"));
            time.Advance(TimeSpan.FromMilliseconds(500));
            Assert.That(registry.Check(firstPath), Is.True);
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("alpha"));
            Assert.That(registry.Current.Generation, Is.EqualTo(1));

            // Switching paths within 2s bypasses throttle immediately.
            time.Advance(TimeSpan.FromMilliseconds(500));
            Assert.That(registry.Check(secondPath), Is.True);
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("beta"));
            Assert.That(registry.Current.Generation, Is.EqualTo(2));

            // Clearing configured path within 2s switches immediately to empty routes.
            time.Advance(TimeSpan.FromMilliseconds(500));
            Assert.That(registry.Check("   "), Is.True);
            Assert.That(registry.Current.Routes, Is.Empty);
            Assert.That(registry.Current.Generation, Is.EqualTo(3));

            // Switching back within 2s reloads immediately.
            time.Advance(TimeSpan.FromMilliseconds(500));
            Assert.That(registry.Check(firstPath), Is.True);
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("gamma"));
            Assert.That(registry.Current.Generation, Is.EqualTo(4));
        }
        finally
        {
            Directory.Delete(root, true);
        }
    }

    [Test]
    public void ModelRouteEnforces65536ByteLimit()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reg-limit-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var exactPath = Path.Combine(root, "exact.json");
        var overPath = Path.Combine(root, "over.json");
        var time = new ManualTimeProvider(new DateTimeOffset(2026, 1, 1, 0, 0, 0, TimeSpan.Zero));
        using var client = new HttpClient(new StubHttpHandler((_, _) => throw new InvalidOperationException()));
        var registry = new ModelRegistry(client, time);
        try
        {
            var payload = SerializeSingleRoute("alpha");
            var exactContent = payload + new string(' ', ModelRoute.MaxRegistryBytes - Encoding.UTF8.GetByteCount(payload));
            var overContent = exactContent + " ";
            File.WriteAllText(exactPath, exactContent, new UTF8Encoding(false));
            File.WriteAllText(overPath, overContent, new UTF8Encoding(false));

            var loaded = ModelRoute.Load(exactPath);
            Assert.That(loaded.Single().Name, Is.EqualTo("alpha"));
            Assert.Throws<InvalidDataException>(() => ModelRoute.Load(overPath));

            Assert.That(registry.Check(exactPath), Is.True);
            var validSnapshot = registry.Current;
            Assert.That(registry.Check(overPath), Is.False);
            Assert.That(registry.Current, Is.SameAs(validSnapshot));
        }
        finally
        {
            Directory.Delete(root, true);
        }
    }

    [Test]
    public void ModelRegistryDetectsSameLengthSameTickOverwriteAndPreservesSnapshotOnInvalidJson()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reg-hash-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var configPath = Path.Combine(root, "routes.json");
        var fixedTimestampUtc = new DateTime(2026, 1, 1, 12, 0, 0, DateTimeKind.Utc);
        var time = new ManualTimeProvider(new DateTimeOffset(fixedTimestampUtc));
        using var client = new HttpClient(new StubHttpHandler((_, _) => throw new InvalidOperationException()));
        var registry = new ModelRegistry(client, time);
        try
        {
            var firstJson = SerializeSingleRoute("alpha");
            var secondJson = SerializeSingleRoute("bravo");
            Assert.That(Encoding.UTF8.GetByteCount(secondJson), Is.EqualTo(Encoding.UTF8.GetByteCount(firstJson)));

            File.WriteAllText(configPath, firstJson, new UTF8Encoding(false));
            File.SetLastWriteTimeUtc(configPath, fixedTimestampUtc);
            Assert.That(registry.Check(configPath), Is.True);
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("alpha"));
            Assert.That(registry.Current.Generation, Is.EqualTo(1));

            // Overwrite with identical byte length and identical mtime tick.
            File.WriteAllText(configPath, secondJson, new UTF8Encoding(false));
            File.SetLastWriteTimeUtc(configPath, fixedTimestampUtc);
            Assert.That(new FileInfo(configPath).LastWriteTimeUtc, Is.EqualTo(fixedTimestampUtc));

            time.Advance(TimeSpan.FromMilliseconds(2001));
            Assert.That(registry.Check(configPath), Is.True);
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("bravo"));
            Assert.That(registry.Current.Generation, Is.EqualTo(2));

            // Invalid JSON preserves last-good snapshot.
            var goodSnapshot = registry.Current;
            File.WriteAllText(configPath, "{broken", new UTF8Encoding(false));
            time.Advance(TimeSpan.FromMilliseconds(2001));
            Assert.That(registry.Check(configPath), Is.False);
            Assert.That(registry.Current, Is.SameAs(goodSnapshot));
            Assert.That(registry.Current.Routes.Single().Name, Is.EqualTo("bravo"));
        }
        finally
        {
            Directory.Delete(root, true);
        }
    }

    [TestCase(true)]
    [TestCase(false)]
    public async Task ModelClusterResetsTrippedBreakerWhenGeminiCacheFieldsChangeAsync(bool changeCachedContent)
    {
        var time = new ManualTimeProvider(new DateTimeOffset(2026, 1, 1, 0, 0, 0, TimeSpan.Zero));
        var attempts = 0;
        var speechJson = JsonSerializer.Serialize(new
        {
            line = "The lantern steadies at the gate.",
            act = "say",
            facts = new[] { 0 },
        });
        var geminiOk = JsonSerializer.Serialize(new
        {
            candidates = new[] { new { content = new { parts = new[] { new { text = speechJson } } } } },
        });
        using var client = new HttpClient(new StubHttpHandler(async (req, ct) =>
        {
            Interlocked.Increment(ref attempts);
            var body = await req.Content!.ReadAsStringAsync(ct).ConfigureAwait(false);
            if (body.Contains("cachedContents/stale", StringComparison.Ordinal))
            {
                return new HttpResponseMessage(HttpStatusCode.InternalServerError);
            }

            return new HttpResponseMessage(HttpStatusCode.OK)
            {
                Content = new StringContent(geminiOk, Encoding.UTF8, "application/json"),
            };
        }));

        var world = new WorldChronicle();
        var heroId = Guid.NewGuid();
        var view = new StoryView(
            "solo",
            heroId,
            CanDirect: true,
            MapKey: "0",
            MapName: "Lorencia",
            Neighbours: ["Noria"],
            Speakers: [new StorySpeaker("guard", "Guard", "steady", false)],
            Level: 20,
            Language: "en-US",
            Now: time.GetUtcNow(),
            Combat: new CombatSample());
        var turn = new StoryTurn("actor", "guard", "Fallback line.", ["Gate is quiet."], Generate: true);
        var prompt = PromptBook.Build(world, view, turn, "hello", 4096, "auto", 4096)!;

        var staleRoute = new ModelRoute(
            "gem",
            "gemini",
            "https://fixture.invalid/gem",
            "gemini-2.5-flash",
            ["*"],
            4096,
            1000,
            Cache: "gemini",
            CachedContent: "cachedContents/stale",
            CachedHash: prompt.Hash);

        var cluster = new ModelCluster([staleRoute], client, time);
        Assert.That((await cluster.PerformAsync(world, view, turn, "hello", default).ConfigureAwait(false)).Text,
            Is.EqualTo("Fallback line."));
        Assert.That((await cluster.PerformAsync(world, view, turn, "hello", default).ConfigureAwait(false)).Text,
            Is.EqualTo("Fallback line."));
        Assert.That(attempts, Is.EqualTo(2));

        // Unchanged route keeps the tripped breaker open.
        var unchangedCluster = new ModelCluster([staleRoute], client, time, cluster);
        Assert.That((await unchangedCluster.PerformAsync(world, view, turn, "hello", default).ConfigureAwait(false)).Text,
            Is.EqualTo("Fallback line."));
        Assert.That(attempts, Is.EqualTo(2));

        // Changing CachedContent or CachedHash resets the circuit breaker immediately.
        var fixedRoute = changeCachedContent
            ? staleRoute with { CachedContent = "cachedContents/fresh" }
            : staleRoute with { CachedHash = "updated-prefix-hash" };
        var recoveredCluster = new ModelCluster([fixedRoute], client, time, unchangedCluster);
        var reply = await recoveredCluster.PerformAsync(world, view, turn, "hello", default).ConfigureAwait(false);
        Assert.That(attempts, Is.EqualTo(3));
        Assert.That(reply.Text, Does.Contain("The lantern steadies at the gate."));
    }

    private static string SerializeSingleRoute(string name) =>
        JsonSerializer.Serialize(new[]
        {
            new ModelRoute(name, "openai", "https://fixture.invalid/" + name, "fixture", ["*"]),
        });

    private sealed class ManualTimeProvider(DateTimeOffset initialUtc) : TimeProvider
    {
        private DateTimeOffset _utcNow = initialUtc;

        public override DateTimeOffset GetUtcNow() => this._utcNow;

        public void Advance(TimeSpan delta) => this._utcNow += delta;
    }

    private sealed class StubHttpHandler(
        Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> sendAsync) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken ct) =>
            sendAsync(request, ct);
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

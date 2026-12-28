// Licensed under the MIT license. See LICENSE in the project root.
namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.Buffers.Binary;
using System.IO;
using System.IO.Pipelines;
using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Collections.Concurrent;
using System.Net.Sockets;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic.NPC;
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
            await Task.Delay(250).ConfigureAwait(false);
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

    [TestCase("auto", 8192, 24, 160)]
    [TestCase("extended", 32768, 60, 220)]
    [TestCase("shared", 16800, 24, 160)]
    public void RegularTurnFallsBackToCompactWhenLargerTierOverflows(
        string profile, int window, int regionCount, int padLength)
    {
        var chronicle = CreateChronicleWithExpandedAtlas(regionCount, padLength);
        var view = CreateNarrativeView();
        var turn = new StoryTurn("actor", "npc:251", "Fallback line.", ["fact-0"], Generate: true);

        var prompt = PromptBook.Build(chronicle, view, turn, "hello there", window, profile, minimumTokens: 1);

        Assert.That(prompt, Is.Not.Null);
        Assert.That(prompt!.Tier, Is.EqualTo("compact"));
        var budget = Math.Min(window, 131072) - prompt.MaxOutput - 530;
        Assert.That(Encoding.UTF8.GetByteCount(prompt.Prefix) + Encoding.UTF8.GetByteCount(prompt.Suffix),
            Is.LessThanOrEqualTo(budget));
    }

    [Test]
    public void PromptBookReturnsNullWhenCompactAlsoOverflows()
    {
        var chronicle = new WorldChronicle();
        var view = CreateNarrativeView();
        var turn = new StoryTurn("actor", "npc:251", "Fallback line.", [], Generate: true);

        Assert.That(PromptBook.Build(chronicle, view, turn, "hello", 1024, "compact"), Is.Null);
        Assert.That(PromptBook.Build(chronicle, view, turn, "hello", 1024, "auto"), Is.Null);
    }

    [Test]
    public void SpeechEnvelopeAcceptsNullProposalAndUppercaseJsonFence()
    {
        const string nullProposal = "{\"act\":\"say\",\"line\":\"The bell stays quiet.\",\"facts\":[0],\"proposal\":null}";
        const string validProposal = "{\"act\":\"say\",\"line\":\"Check the north road.\",\"facts\":[0],\"proposal\":\"parley\"}";

        var parsedNull = SpeechEnvelope.Parse(nullProposal, 1, false);
        Assert.That(parsedNull, Is.Not.Null);
        Assert.That(parsedNull!.Proposal, Is.Null);
        Assert.That(parsedNull.Line, Is.EqualTo("The bell stays quiet."));

        var parsedFence = SpeechEnvelope.Parse("```JSON\n" + nullProposal + "\n```", 1, false);
        Assert.That(parsedFence, Is.Not.Null);
        Assert.That(parsedFence!.Proposal, Is.Null);

        var parsedMixedFence = SpeechEnvelope.Parse("```Json\n" + validProposal + "\n```", 1, false);
        Assert.That(parsedMixedFence?.Proposal, Is.EqualTo("parley"));

        Assert.That(SpeechEnvelope.Parse("```xml\n" + nullProposal + "\n```", 1, false), Is.Null);
        Assert.That(SpeechEnvelope.Parse(nullProposal.Replace("null", "42"), 1, false), Is.Null);
        Assert.That(SpeechEnvelope.Parse(nullProposal.Replace("null", "[]"), 1, false), Is.Null);
        Assert.That(SpeechEnvelope.Parse(nullProposal.Replace("null", "{}"), 1, false), Is.Null);
        Assert.That(SpeechEnvelope.Parse(nullProposal.Replace("null", "true"), 1, false), Is.Null);
        Assert.That(SpeechEnvelope.Parse(nullProposal.Replace("null", "\"unknown\""), 1, false), Is.Null);
    }

    [TestCase(50, 50, 50, 50, "action")]
    [TestCase(80, 80, 20, 10, "action")]
    [TestCase(80, 20, 80, 10, "action")]
    [TestCase(80, 20, 10, 80, "action")]
    [TestCase(20, 80, 80, 10, "discovery")]
    [TestCase(20, 80, 10, 80, "discovery")]
    [TestCase(20, 10, 80, 80, "mystery")]
    [TestCase(10, 20, 30, 80, "survival")]
    [TestCase(0, 0, 0, 0, "action")]
    public void GenreProfileRouteBreaksTiesInPriorityOrder(
        int action, int discovery, int mystery, int survival, string expectedRoute)
    {
        var profile = new GenreProfile(action, discovery, mystery, survival);
        Assert.That(profile.Route, Is.EqualTo(expectedRoute));
    }

    [Test]
    public void GenreProfileTrySelectAndTryParsePreservePipeBoundsAndKeywords()
    {
        var previous = GenreProfile.Adventure;

        Assert.That(GenreProfile.TryParse("  ACTION  ", out var actionPreset), Is.True);
        Assert.That(actionPreset, Is.EqualTo(new GenreProfile(90, 35, 20, 40)));

        Assert.That(GenreProfile.TryParse("  Discovery ", out var discoveryPreset), Is.True);
        Assert.That(discoveryPreset, Is.EqualTo(GenreProfile.Adventure));

        Assert.That(GenreProfile.TryParse("DUEL and MYSTERY", out var blended), Is.True);
        Assert.That(blended, Is.EqualTo(new GenreProfile(65, 20, 65, 20)));
        Assert.That(blended.Route, Is.EqualTo("action"));

        Assert.That(GenreProfile.TryParse("combat,duel,battle,action", out _), Is.False);
        Assert.That(GenreProfile.TryParse("0, 50, 100, 25", out var exact), Is.True);
        Assert.That(exact, Is.EqualTo(new GenreProfile(0, 50, 100, 25)));
        Assert.That(GenreProfile.TryParse("0,50,101,25", out _), Is.False);
        Assert.That(GenreProfile.TryParse("-1,50,50,25", out _), Is.False);

        Assert.That(
            GenreProfile.TrySelect("Rainy Opera | 10, 20, 30, 40", previous, out var piped, out var pipedLabel),
            Is.True);
        Assert.That(pipedLabel, Is.EqualTo("Rainy Opera"));
        Assert.That(piped, Is.EqualTo(new GenreProfile(10, 20, 30, 40)));
        Assert.That(piped.Route, Is.EqualTo("survival"));

        Assert.That(GenreProfile.TrySelect("mist | 10,20,30,101", previous, out _, out _), Is.False);
        Assert.That(GenreProfile.TrySelect("mist | duel,duel", previous, out _, out _), Is.False);
        Assert.That(GenreProfile.TrySelect("mist | duel,duel,duel,duel", previous, out _, out _), Is.False);
        Assert.That(GenreProfile.TrySelect("mist | action", previous, out _, out _), Is.False);
        Assert.That(GenreProfile.TrySelect(" | 10,20,30,40", previous, out _, out _), Is.False);
        Assert.That(GenreProfile.TrySelect("1,2,3,101", previous, out _, out _), Is.False);
    }

    [Test]
    public async Task ProviderTransportHandlesCaseVariantAndEventPrefixedSseWithoutBreakerTripsAsync()
    {
        const string speech = "{\"act\":\"say\",\"line\":\"The watchtower answered.\",\"facts\":[],\"proposal\":null}";
        var fenced = "```JSON\\n" + speech.Replace("\"", "\\\"") + "\\n```";
        var openAiSse = "data: {\"choices\":[{\"delta\":{\"content\":\"" + fenced + "\"}}]}\n\n"
            + "data: {\"usage\":{\"prompt_tokens\":64,\"prompt_tokens_details\":{\"cached_tokens\":32}}}\n\n"
            + "data: [DONE]\n";
        var anthropicSse = "event: message_start\n"
            + "data: {\"type\":\"message_start\",\"message\":{\"usage\":{\"input_tokens\":40,\"cache_read_input_tokens\":20}}}\n\n"
            + "event: content_block_delta\n"
            + "data: {\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"" + fenced + "\"}}\n\n"
            + "event: message_stop\n"
            + "data: {\"type\":\"message_stop\"}\n";
        var plainJson = "{\"choices\":[{\"message\":{\"content\":\"" + fenced + "\"}}]}";
        var oversizedSse = "event: ping\ndata: " + new string('a', 98400) + "\n";

        using var client = new HttpClient(new StubMessageHandler(req =>
        {
            return req.RequestUri!.AbsolutePath switch
            {
                "/openai-sse" => CreateResponse(openAiSse, "TEXT/EVENT-STREAM"),
                "/anthropic-sse" => CreateResponse(anthropicSse, "text/plain"),
                "/plain-json" => CreateResponse(plainJson, "application/json"),
                _ => CreateResponse(oversizedSse, "TEXT/EVENT-STREAM"),
            };
        }));

        var transport = new ProviderTransport(client);
        var prompt = new PromptBook("prefix", "suffix", "hash", 0);
        var openAiRoute = new ModelRoute("oa", "openai", "https://stub.invalid/openai-sse", "m", ["actor"], 4096);
        var anthropicRoute = new ModelRoute("an", "anthropic", "https://stub.invalid/anthropic-sse", "m", ["actor"], 4096);
        var jsonRoute = new ModelRoute("js", "openai", "https://stub.invalid/plain-json", "m", ["actor"], 4096);
        var bigRoute = new ModelRoute("big", "openai", "https://stub.invalid/oversized", "m", ["actor"], 4096);

        var oaAnswer = await transport.InvokeAsync(openAiRoute, prompt, default).ConfigureAwait(false);
        Assert.That(oaAnswer.Text, Does.Contain("The watchtower answered."));
        Assert.That(oaAnswer.Input, Is.EqualTo(64));
        Assert.That(oaAnswer.Cached, Is.EqualTo(32));

        var anAnswer = await transport.InvokeAsync(anthropicRoute, prompt, default).ConfigureAwait(false);
        Assert.That(anAnswer.Text, Does.Contain("The watchtower answered."));
        Assert.That(anAnswer.Input, Is.EqualTo(60));
        Assert.That(anAnswer.Cached, Is.EqualTo(20));

        var jsonAnswer = await transport.InvokeAsync(jsonRoute, prompt, default).ConfigureAwait(false);
        Assert.That(jsonAnswer.Text, Does.Contain("The watchtower answered."));

        Assert.ThrowsAsync<InvalidDataException>(
            async () => await transport.InvokeAsync(bigRoute, prompt, default).ConfigureAwait(false));

        var chronicle = new WorldChronicle();
        var view = CreateNarrativeView();
        var turn = new StoryTurn("actor", "npc:251", "Fallback line.", [], Generate: true);
        var cluster = new ModelCluster([anthropicRoute], client);
        for (int i = 0; i < 3; i++)
        {
            var perf = await cluster.PerformAsync(chronicle, view, turn, "listen", default).ConfigureAwait(false);
            Assert.That(perf.Text, Is.EqualTo("The watchtower answered."));
        }

        Assert.That(cluster.LocalReplies, Is.EqualTo(0));
        Assert.That(cluster.RouteUsage("an"), Is.EqualTo(new ModelCluster.Usage(3, 180, 60, 2, 0)));
    }

    private static WorldChronicle CreateChronicleWithExpandedAtlas(int regionCount, int padLength)
    {
        var chronicle = new WorldChronicle();
        var baseBlueprint = chronicle.EnsureBlueprint();
        var pad = new string('x', padLength);
        var regions = Enumerable.Range(0, regionCount)
            .Select(i => new WorldBlueprint.Territory(
                i,
                new("Region " + i, "地区" + i),
                new("Landmark " + i + " " + pad, "地标" + i),
                new("Faction " + i, "阵营" + i),
                new("Crisis " + i + " " + pad, "危机" + i)))
            .ToArray();
        chronicle.Blueprint = baseBlueprint with { Regions = regions };
        return chronicle;
    }

    private static StoryView CreateNarrativeView()
    {
        return new StoryView(
            "family",
            Guid.NewGuid(),
            true,
            "0:0",
            "Lorencia",
            [],
            [new StorySpeaker("npc:251", "Hanzo", "skeptic")],
            10,
            "en",
            DateTimeOffset.UtcNow,
            new CombatSample());
    }

    private static HttpResponseMessage CreateResponse(string body, string mediaType)
    {
        var content = new ByteArrayContent(Encoding.UTF8.GetBytes(body));
        content.Headers.ContentType = new MediaTypeHeaderValue(mediaType);
        return new HttpResponseMessage(HttpStatusCode.OK) { Content = content };
    }

    private sealed class StubMessageHandler(Func<HttpRequestMessage, HttpResponseMessage> responder) : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
            => Task.FromResult(responder(request));
    }

    [TestCase("{\"Revision\":2,\"Genre\":null}", TestName = "MalformedPrimary_NullGenre_FallsBackToPrevious")]
    [TestCase("{\"Revision\":2,\"Lore\":null}", TestName = "MalformedPrimary_NullLore_FallsBackToPrevious")]
    [TestCase("{\"Revision\":2,\"GenreName\":null}", TestName = "MalformedPrimary_NullGenreName_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Witnesses\":{\"Nodes\":null}}",
        TestName = "MalformedPrimary_NullWitnessNodes_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Heroes\":{\"11111111-1111-1111-1111-111111111111\":null}}",
        TestName = "MalformedPrimary_NullHeroArc_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Heroes\":{\"11111111-1111-1111-1111-111111111111\":{\"Chapter\":5}}}",
        TestName = "MalformedPrimary_ChapterAboveMax_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Heroes\":{\"11111111-1111-1111-1111-111111111111\":{\"Chapter\":-1}}}",
        TestName = "MalformedPrimary_ChapterNegative_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Archives\":[null]}",
        TestName = "MalformedPrimary_NullArchiveEntry_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Witnesses\":{\"Nodes\":{\"npc:canon:251\":" +
        "{\"Name\":\"Hanzo\",\"Region\":\"0:0\",\"Stance\":\"skeptic\",\"Roads\":null}}}}",
        TestName = "MalformedPrimary_NullNodeRoads_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Witnesses\":{\"Reports\":[{\"Id\":\"22222222-2222-2222-2222-222222222222\"," +
        "\"Family\":\"f\",\"Fact\":\"x\",\"Importance\":1,\"Occurred\":\"2026-01-01T00:00:00Z\",\"Audience\":null}]}}",
        TestName = "MalformedPrimary_NullReportAudience_FallsBackToPrevious")]
    [TestCase(
        "{\"Revision\":2,\"Witnesses\":{\"Digests\":{\"k\":[{\"Id\":\"22222222-2222-2222-2222-222222222222\"," +
        "\"Start\":\"2026-01-01T00:00:00Z\",\"End\":\"2026-01-01T00:00:00Z\",\"Facts\":null}]}}}",
        TestName = "MalformedPrimary_NullDigestFacts_FallsBackToPrevious")]
    public async Task MalformedPrimaryChronicleFallsBackToPreviousBackupAsync(string malformedWorldJson)
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-snapshot-fallback-" + Guid.NewGuid().ToString("N"));
        try
        {
            var store = new ChronicleStore(root);
            var first = new WorldChronicle { Lore = "Backup bell rings." };
            var second = new WorldChronicle { Lore = "Current bell rings." };
            Assert.That(await store.CommitAsync("realm", 0, first, default).ConfigureAwait(false), Is.True);
            Assert.That(await store.CommitAsync("realm", 1, second, default).ConfigureAwait(false), Is.True);

            var primaryPath = Path.Combine(root, NarrativeText.Digest("realm") + ".json");
            await File.WriteAllBytesAsync(primaryPath, WrapSnapshot(malformedWorldJson)).ConfigureAwait(false);

            var recovered = await store.ReadAsync("realm", default).ConfigureAwait(false);
            Assert.That(recovered, Is.Not.Null);
            Assert.That(recovered!.Revision, Is.EqualTo(1));
            Assert.That(recovered.Lore, Is.EqualTo("Backup bell rings."));
        }
        finally
        {
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }
        }
    }

    [Test]
    public async Task MalformedPrimaryAndPreviousChroniclesThrowInvalidDataExceptionAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-snapshot-both-bad-" + Guid.NewGuid().ToString("N"));
        try
        {
            Directory.CreateDirectory(root);
            var primaryPath = Path.Combine(root, NarrativeText.Digest("realm") + ".json");
            await File.WriteAllBytesAsync(primaryPath, WrapSnapshot("{\"Revision\":2,\"Genre\":null}"))
                .ConfigureAwait(false);
            await File.WriteAllBytesAsync(primaryPath + ".previous", WrapSnapshot("{\"Revision\":1,\"Lore\":null}"))
                .ConfigureAwait(false);

            var store = new ChronicleStore(root);
            Assert.ThrowsAsync<InvalidDataException>(
                async () => await store.ReadAsync("realm", default).ConfigureAwait(false));
        }
        finally
        {
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }
        }
    }

    [Test]
    public async Task UnwrappedLegacyChronicleWithoutOptionalFieldsLoadsCleanlyAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-snapshot-legacy-" + Guid.NewGuid().ToString("N"));
        try
        {
            Directory.CreateDirectory(root);
            var heroId = Guid.NewGuid();
            var legacyJson = $"{{\"Revision\":3,\"Lore\":\"Old road.\",\"Heroes\":{{\"{heroId}\":{{\"Chapter\":2}}}}}}";
            var primaryPath = Path.Combine(root, NarrativeText.Digest("realm") + ".json");
            await File.WriteAllTextAsync(primaryPath, legacyJson).ConfigureAwait(false);

            var store = new ChronicleStore(root);
            var loaded = await store.ReadAsync("realm", default).ConfigureAwait(false);
            Assert.That(loaded, Is.Not.Null);
            Assert.That(loaded!.Revision, Is.EqualTo(3));
            Assert.That(loaded.Lore, Is.EqualTo("Old road."));
            Assert.That(loaded.Genre, Is.Not.Null);
            Assert.That(loaded.GenreName, Is.Not.Null);
            Assert.That(loaded.Witnesses.Nodes, Is.Not.Null);
            Assert.That(loaded.Heroes[heroId].Chapter, Is.EqualTo(2));
            Assert.That(loaded.Heroes[heroId].Nemeses, Is.Not.Null);
            Assert.That(loaded.Heroes[heroId].Observed, Is.Not.Null);
        }
        finally
        {
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }
        }
    }

    private static byte[] WrapSnapshot(string worldJson)
    {
        var payload = Encoding.UTF8.GetBytes(worldJson);
        var hash = Convert.ToHexString(SHA256.HashData(payload));
        using var buffer = new MemoryStream();
        using (var writer = new Utf8JsonWriter(buffer))
        {
            writer.WriteStartObject();
            writer.WriteNumber("format", 1);
            writer.WriteString("sha256", hash);
            writer.WritePropertyName("world");
            writer.WriteRawValue(payload, skipInputValidation: true);
            writer.WriteEndObject();
        }

        return buffer.ToArray();
    }

    [Test]
    public async Task LegacyBomChronicleNormalizesForBackupExportAndFallbackAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-bom-test-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        const string timelineId = "legacy/bom-realm";
        var savePath = Path.Combine(root, NarrativeText.Digest(timelineId) + ".json");
        var previousPath = savePath + ".previous";
        var bom = Encoding.UTF8.GetPreamble();
        try
        {
            var legacyWorld = new WorldChronicle { Revision = 3, Lore = "Legacy bell toll." };
            var legacyBytes = JsonSerializer.SerializeToUtf8Bytes(legacyWorld);
            await File.WriteAllBytesAsync(savePath, [.. bom, .. legacyBytes]).ConfigureAwait(false);

            var loaded = await ChronicleSnapshot.LoadAsync(savePath, CancellationToken.None).ConfigureAwait(false);
            Assert.That(loaded, Is.Not.Null);
            Assert.That(loaded!.World.Revision, Is.EqualTo(3));
            Assert.That(loaded.World.Lore, Is.EqualTo("Legacy bell toll."));
            Assert.That(loaded.Payload.AsSpan().StartsWith(bom), Is.False);

            var store = new ChronicleStore(root);
            using var exported = new MemoryStream();
            var exportedOk = await store.ExportAsync(timelineId, exported, CancellationToken.None)
                .ConfigureAwait(false);
            Assert.That(exportedOk, Is.True);
            AssertValidEnvelope(exported.ToArray(), expectedRevision: 3, expectedLore: "Legacy bell toll.");

            var updatedWorld = new WorldChronicle { Revision = 4, Lore = "Updated bell toll." };
            await ChronicleSnapshot.PublishAsync(savePath, updatedWorld, CancellationToken.None).ConfigureAwait(false);
            Assert.That(File.Exists(previousPath), Is.True);
            var previousBytes = await File.ReadAllBytesAsync(previousPath).ConfigureAwait(false);
            AssertValidEnvelope(previousBytes, expectedRevision: 3, expectedLore: "Legacy bell toll.");

            await File.WriteAllTextAsync(savePath, "{corrupt").ConfigureAwait(false);
            var fromCorrupt = await ChronicleSnapshot.LoadAsync(savePath, CancellationToken.None).ConfigureAwait(false);
            Assert.That(fromCorrupt, Is.Not.Null);
            Assert.That(fromCorrupt!.World.Revision, Is.EqualTo(3));
            Assert.That(fromCorrupt.World.Lore, Is.EqualTo("Legacy bell toll."));

            await File.WriteAllBytesAsync(savePath, bom).ConfigureAwait(false);
            var fromBomOnly = await ChronicleSnapshot.LoadAsync(savePath, CancellationToken.None).ConfigureAwait(false);
            Assert.That(fromBomOnly, Is.Not.Null);
            Assert.That(fromBomOnly!.World.Revision, Is.EqualTo(3));
        }
        finally
        {
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }
        }
    }

    [Test]
    public async Task ChronicleSnapshotRejectsBomOnlyMalformedChecksumAndRawBomEncodeAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-bom-edge-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var bomOnlyPath = Path.Combine(root, "bom-only.json");
        var badChecksumPath = Path.Combine(root, "bad-checksum.json");
        var bom = Encoding.UTF8.GetPreamble();
        try
        {
            await File.WriteAllBytesAsync(bomOnlyPath, bom).ConfigureAwait(false);
            var bomError = Assert.ThrowsAsync<InvalidDataException>(
                () => ChronicleSnapshot.LoadAsync(bomOnlyPath, CancellationToken.None));
            Assert.That(bomError!.InnerException, Is.InstanceOf<JsonException>());

            var world = new WorldChronicle { Revision = 2, Lore = "Checked bell." };
            var payload = JsonSerializer.SerializeToUtf8Bytes(world);
            var wrapped = new ChronicleSnapshot(payload, new string('0', 64), world).Encode();
            await File.WriteAllBytesAsync(badChecksumPath, wrapped).ConfigureAwait(false);
            Assert.ThrowsAsync<InvalidDataException>(
                () => ChronicleSnapshot.LoadAsync(badChecksumPath, CancellationToken.None));

            var payloadHash = Convert.ToHexString(SHA256.HashData(payload));
            var rawBomSnapshot = new ChronicleSnapshot([.. bom, .. payload], payloadHash, world);
            Assert.Catch<JsonException>(() => rawBomSnapshot.Encode());
        }
        finally
        {
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }
        }
    }

    private static void AssertValidEnvelope(byte[] envelopeBytes, long expectedRevision, string expectedLore)
    {
        using var document = JsonDocument.Parse(envelopeBytes);
        var root = document.RootElement;
        Assert.That(root.GetProperty("format").GetInt32(), Is.EqualTo(1));
        var worldElement = root.GetProperty("world");
        var expectedHash = Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(worldElement.GetRawText())));
        Assert.That(root.GetProperty("sha256").GetString(), Is.EqualTo(expectedHash));
        Assert.That(worldElement.GetProperty("Revision").GetInt64(), Is.EqualTo(expectedRevision));
        Assert.That(worldElement.GetProperty("Lore").GetString(), Is.EqualTo(expectedLore));
    }

    [Test]
    public void SeedRekeysClassicWitnessDigestsAndRestoresRecall()
    {
        var blueprint = new WorldChronicle().EnsureBlueprint();
        var hero = Guid.NewGuid();
        var heroPrefix = hero.ToString("N");
        var now = new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero);
        var legacyHanzo = heroPrefix + "/npc:0:1:251:120:130:0";
        var canonicalHanzo = heroPrefix + "/" + WorldBlueprint.KeyFor(251);
        var legacyEmpty = heroPrefix + "/npc:0:1:245:10:20:0";
        var canonicalEmpty = heroPrefix + "/" + WorldBlueprint.KeyFor(245);
        var nonClassicKey = heroPrefix + "/npc:0:1:999999:10:20:0";
        var customKey = heroPrefix + "/custom:wanderer";
        const string malformedKey = "no-slash-legacy-key";

        var network = new WitnessNetwork { RosterVersion = 1 };
        var digestId = Guid.NewGuid();
        network.Digests[legacyHanzo] = [new(digestId, now.AddHours(-2), now.AddHours(-1), ["Swore to return the tenth jade seal"])];
        network.Digests[legacyEmpty] = [];
        network.Digests[nonClassicKey] = [new(Guid.NewGuid(), now.AddHours(-2), now.AddHours(-1), ["Custom merchant note"])];
        network.Digests[customKey] = [new(Guid.NewGuid(), now.AddHours(-2), now.AddHours(-1), ["Wanderer secret"])];
        network.Digests[malformedKey] = [new(Guid.NewGuid(), now.AddHours(-2), now.AddHours(-1), ["Malformed entry"])];

        network.Seed(blueprint);

        Assert.That(network.RosterVersion, Is.EqualTo(2));
        Assert.That(network.Digests.ContainsKey(legacyHanzo), Is.False);
        Assert.That(network.Digests.ContainsKey(canonicalHanzo), Is.True);
        Assert.That(network.Digests[canonicalHanzo].Single().Id, Is.EqualTo(digestId));
        Assert.That(network.Digests.ContainsKey(legacyEmpty), Is.False);
        Assert.That(network.Digests[canonicalEmpty], Is.Empty);
        Assert.That(network.Digests.ContainsKey(nonClassicKey), Is.True);
        Assert.That(network.Digests.ContainsKey(customKey), Is.True);
        Assert.That(network.Digests.ContainsKey(malformedKey), Is.True);

        var speaker = new StorySpeaker(WorldBlueprint.KeyFor(251), "Hanzo", "skeptic");
        var site = new StoryView("house", hero, true, "0:0", "Lorencia", [], [speaker], 10, "en", now, new());
        var memories = network.Recall(site, speaker);
        Assert.That(memories.Any(m => m.Contains("Swore to return the tenth jade seal", StringComparison.Ordinal)), Is.True);
    }

    [Test]
    public void SeedMergesCollidingDigestsDeduplicatesOrdersAndCapsAtSixStages()
    {
        var blueprint = new WorldChronicle().EnsureBlueprint();
        var hero = Guid.NewGuid();
        var heroPrefix = hero.ToString("N");
        var start = new DateTimeOffset(2026, 1, 1, 10, 0, 0, TimeSpan.Zero);
        var canonicalKey = heroPrefix + "/" + WorldBlueprint.KeyFor(251);
        var legacyA = heroPrefix + "/npc:0:1:251:10:20:0";
        var legacyB = heroPrefix + "/npc:0:2:251:11:21:0";

        WitnessNetwork.Digest Stage(int index, Guid? id = null) =>
            new(id ?? Guid.NewGuid(), start.AddMinutes(index * 10), start.AddMinutes(index * 10 + 5), [$"fact-{index}-a", $"fact-{index}-b"]);

        var sharedId = Guid.NewGuid();
        var s0 = Stage(0);
        var s1 = Stage(1);
        var s2 = Stage(2);
        var s3 = Stage(3, sharedId);
        var s4 = Stage(4);
        var s5 = Stage(5);
        var s6 = Stage(6);
        var s7 = Stage(7);

        var network = new WitnessNetwork { RosterVersion = 1 };
        network.Digests[canonicalKey] = [s6, s3, s1];
        network.Digests[legacyA] = [s7, Stage(3, sharedId), s0];
        network.Digests[legacyB] = [s5, s2, s4];

        network.Seed(blueprint);

        Assert.That(network.Digests.ContainsKey(legacyA), Is.False);
        Assert.That(network.Digests.ContainsKey(legacyB), Is.False);
        var merged = network.Digests[canonicalKey];
        Assert.That(merged, Has.Count.EqualTo(6));
        Assert.That(merged.Select(d => d.Id).Distinct().Count(), Is.EqualTo(6));
        Assert.That(merged[0].Start, Is.EqualTo(s0.Start));
        Assert.That(merged[0].End, Is.EqualTo(s2.End));
        Assert.That(merged[0].Facts, Is.EqualTo(new[] { "fact-0-a", "fact-2-a", "fact-2-b" }));
        Assert.That(merged.Skip(1).Select(d => d.Id), Is.EqualTo(new[] { s3.Id, s4.Id, s5.Id, s6.Id, s7.Id }));
    }

    [Test]
    public void SeedFreesMigratedLegacySlotsUnderDigestCapAndSkipsV2Saves()
    {
        var blueprint = new WorldChronicle().EnsureBlueprint();
        var now = new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero);
        var hero = Guid.NewGuid();
        var heroPrefix = hero.ToString("N");
        var canonicalKey = heroPrefix + "/" + WorldBlueprint.KeyFor(251);
        var legacyKey = heroPrefix + "/npc:0:1:251:10:20:0";

        var network = new WitnessNetwork { RosterVersion = 1 };
        network.Digests[canonicalKey] = [new(Guid.NewGuid(), now.AddMinutes(10), now.AddMinutes(15), ["canonical-fact"])];
        network.Digests[legacyKey] = [new(Guid.NewGuid(), now.AddMinutes(1), now.AddMinutes(5), ["legacy-fact"])];
        for (int i = 0; i < 382; i++)
        {
            var fillerKey = Guid.NewGuid().ToString("N") + "/" + WorldBlueprint.KeyFor(245);
            network.Digests[fillerKey] = [new(Guid.NewGuid(), now.AddMinutes(100 + i), now.AddMinutes(101 + i), [$"filler-{i}"])];
        }

        Assert.That(network.Digests, Has.Count.EqualTo(384));
        network.Seed(blueprint);

        Assert.That(network.Digests, Has.Count.EqualTo(383));
        Assert.That(network.Digests.ContainsKey(legacyKey), Is.False);

        var newHero = Guid.NewGuid();
        var speaker = new StorySpeaker(WorldBlueprint.KeyFor(251), "Hanzo", "skeptic");
        var site = new StoryView("house", newHero, true, "0:0", "Lorencia", [], [speaker], 10, "en", now.AddHours(10), new());
        for (int i = 0; i < 13; i++)
            network.WriteLetter(site with { Now = site.Now.AddMinutes(i) }, speaker, $"letter-{i}");

        Assert.That(network.Digests, Has.Count.EqualTo(384));
        Assert.That(network.Digests.ContainsKey(canonicalKey), Is.True, "Freed legacy slot prevented evicting the hero's canonical digest");

        var v2Network = new WitnessNetwork { RosterVersion = 2 };
        v2Network.Digests[legacyKey] = [new(Guid.NewGuid(), now, now.AddMinutes(1), ["untouched-v2"])];
        v2Network.Seed(blueprint);
        Assert.That(v2Network.Digests.ContainsKey(legacyKey), Is.True);
        Assert.That(v2Network.Digests.ContainsKey(canonicalKey), Is.False);
    }

    [Test]
    public async Task StageDeliveryIsolatesDisconnectedAndThrowingRecipientsAsync()
    {
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var disconnectedConn = new Mock<IConnection>();
        disconnectedConn.SetupGet(c => c.Connected).Returns(false);
        disconnectedConn.SetupGet(c => c.Output).Throws(new AssertionException("Disconnected recipient should not be written to."));
        var disconnected = await PlayerOnWithConnectionAsync(game, disconnectedConn.Object).ConfigureAwait(false);

        var throwingConn = new Mock<IConnection>();
        throwingConn.SetupGet(c => c.Connected).Returns(true);
        throwingConn.SetupGet(c => c.OutputLock).Returns(new AsyncLock());
        throwingConn.SetupGet(c => c.Output).Throws(new InvalidOperationException("broken pipe"));
        var throwing = await PlayerOnWithConnectionAsync(game, throwingConn.Object).ConfigureAwait(false);

        var canceledConn = new Mock<IConnection>();
        canceledConn.SetupGet(c => c.Connected).Returns(true);
        canceledConn.SetupGet(c => c.OutputLock).Returns(new AsyncLock());
        canceledConn.SetupGet(c => c.Output).Throws(new OperationCanceledException("recipient disconnected"));
        var recipientCanceled = await PlayerOnWithConnectionAsync(game, canceledConn.Object).ConfigureAwait(false);

        var (healthy, healthyOutput) = await PlayerOnAsync(game).ConfigureAwait(false);
        var bot = await BotOnAsync(game, "Mira").ConfigureAwait(false);
        await using var party = new PartyManager(6, NullLogger<Party>.Instance).CreateParty();
        try
        {
            foreach (var member in new Player[] { leader, disconnected, throwing, recipientCanceled, healthy, bot })
            {
                Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
                if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
                    await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
            }

            foreach (var participant in new[] { leader, disconnected, throwing, recipientCanceled, healthy })
            {
                var session = StorySession.For(participant);
                session.Select(participant.SelectedCharacter!.Id, "party", 0);
                session.SetAudience(true);
            }

            var world = StoryCapture.World(leader, "party", 0, out var founded)!;
            var view = StoryCapture.Snapshot(leader, StorySession.For(leader), founded);
            await StoryStage.DeliverAsync(leader, view, world, "party", "Hold the lanterns.", default).ConfigureAwait(false);

            using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(3));
            var read = await healthyOutput.ReadAsync(stop.Token).ConfigureAwait(false);
            var bytes = read.Buffer.ToArray();
            healthyOutput.AdvanceTo(read.Buffer.End);
            var received = Encoding.ASCII.GetString(bytes);
            Assert.That(received, Does.Contain("~[Chronicle] Hold the lanterns."));
            Assert.That(received, Does.Contain("Mira"));
            disconnectedConn.VerifyGet(c => c.Output, Times.Never);

            using var canceledLeader = new CancellationTokenSource();
            canceledLeader.Cancel();
            Assert.ThrowsAsync<OperationCanceledException>(async () =>
                await StoryStage.DeliverAsync(leader, view, world, "party", "Canceled line.", canceledLeader.Token)
                    .ConfigureAwait(false));
        }
        finally
        {
            await healthyOutput.CompleteAsync().ConfigureAwait(false);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task LeaderReplyCompletesWhenStageListenerFaultsAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-stage-fault-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var faultyConn = new Mock<IConnection>();
        faultyConn.SetupGet(c => c.Connected).Returns(true);
        faultyConn.SetupGet(c => c.OutputLock).Returns(new AsyncLock());
        faultyConn.SetupGet(c => c.Output).Throws(new InvalidOperationException("listener socket closed"));
        var faulty = await PlayerOnWithConnectionAsync(game, faultyConn.Object).ConfigureAwait(false);
        var (healthy, healthyOutput) = await PlayerOnAsync(game).ConfigureAwait(false);
        var bot = await BotOnAsync(game, "Mira").ConfigureAwait(false);
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            foreach (var member in new Player[] { leader, faulty, healthy, bot })
            {
                Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
                if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
                    await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
            }

            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(1, "start party 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 1).ConfigureAwait(false), Is.Not.Empty);

            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(2, "audience on")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 2).ConfigureAwait(false), Is.Not.Empty);

            foreach (var listener in new[] { faulty, healthy })
            {
                var session = StorySession.For(listener);
                session.Select(listener.SelectedCharacter!.Id, "party", 0);
                session.SetAudience(true);
            }

            await Task.Delay(250).ConfigureAwait(false);
            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(3, "perform party"))).ConfigureAwait(false);

            var leaderReply = await ReadAsync(leaderOutput, 3).ConfigureAwait(false);
            Assert.That(leaderReply, Is.Not.Empty);
            Assert.That(leaderReply, Does.Not.Contain(NarrativeLocale.For("en-US").Text("host.error")));

            using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(3));
            var read = await healthyOutput.ReadAsync(stop.Token).ConfigureAwait(false);
            var bytes = read.Buffer.ToArray();
            healthyOutput.AdvanceTo(read.Buffer.End);
            var received = Encoding.ASCII.GetString(bytes);
            Assert.That(received, Does.Contain("~[Chronicle]"));
            Assert.That(received, Does.Contain("Mira"));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await healthyOutput.CompleteAsync().ConfigureAwait(false);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task CrossWorldPlayersDoNotStarveSameWorldStageListenersAsync()
    {
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var bot = await BotOnAsync(game, "Mira").ConfigureAwait(false);
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        var crossWorld = new List<(RemotePlayer Player, PipeReader Output)>();
        var sameWorld = new List<(RemotePlayer Player, PipeReader Output)>();
        try
        {
            foreach (var member in new Player[] { leader, bot })
            {
                Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
                if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
                    await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
            }

            for (var i = 0; i < 25; i++)
            {
                var (other, output) = await PlayerOnAsync(game).ConfigureAwait(false);
                if (!other.CurrentMap!.GetAttackablesInRange(other.Position, 1).Contains(other))
                    await other.CurrentMap.AddAsync(other).ConfigureAwait(false);
                var session = StorySession.For(other);
                session.Select(other.SelectedCharacter!.Id, "realm", 1);
                session.SetAudience(true);
                crossWorld.Add((other, output));
            }

            for (var i = 0; i < 25; i++)
            {
                var (listener, output) = await PlayerOnAsync(game).ConfigureAwait(false);
                if (!listener.CurrentMap!.GetAttackablesInRange(listener.Position, 1).Contains(listener))
                    await listener.CurrentMap.AddAsync(listener).ConfigureAwait(false);
                var session = StorySession.For(listener);
                session.Select(listener.SelectedCharacter!.Id, "realm", 0);
                session.SetAudience(true);
                sameWorld.Add((listener, output));
            }

            var leaderSession = StorySession.For(leader);
            leaderSession.Select(leader.SelectedCharacter!.Id, "realm", 0);
            leaderSession.SetAudience(true);
            var world = StoryCapture.World(leader, "realm", 0, out var founded)!;
            var view = StoryCapture.Snapshot(leader, leaderSession, founded);

            await StoryStage.DeliverAsync(leader, view, world, "nearby", "Lanterns across the square.", default)
                .ConfigureAwait(false);

            var crossWorldReceived = crossWorld.Count(item =>
                TryReadText(item.Output).Contains("Lanterns across the square.", StringComparison.Ordinal));
            Assert.That(crossWorldReceived, Is.EqualTo(0));

            var sameWorldReceived = sameWorld.Count(item =>
                TryReadText(item.Output).Contains("[Chronicle] Lanterns across the square.", StringComparison.Ordinal));
            if (TryReadText(leaderOutput).Contains("[Chronicle] Lanterns across the square.", StringComparison.Ordinal))
            {
                sameWorldReceived++;
            }

            Assert.That(sameWorldReceived, Is.EqualTo(24));
        }
        finally
        {
            foreach (var (_, output) in crossWorld) await output.CompleteAsync().ConfigureAwait(false);
            foreach (var (_, output) in sameWorld) await output.CompleteAsync().ConfigureAwait(false);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
        }
    }

    private static async Task<MUnique.OpenMU.GameLogic.Bots.BotPlayer> BotOnAsync(IGameServerContext game, string name)
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed.SelectedCharacter!.Id = Guid.NewGuid();
        seed.SelectedCharacter.Name = name;
        var bot = new MUnique.OpenMU.GameLogic.Bots.BotPlayer(game) { Account = seed.Account };
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await bot.SetSelectedCharacterAsync(seed.SelectedCharacter).ConfigureAwait(false);
        bot.IsAlive = true;
        return bot;
    }

    private static async Task<RemotePlayer> PlayerOnWithConnectionAsync(IGameServerContext game, IConnection connection)
    {
        var seed2 = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed2.SelectedCharacter!.Id = Guid.NewGuid();
        seed2.SelectedCharacter.Name = seed2.SelectedCharacter.Id.ToString("N")[..8];
        seed2.Account!.LoginName = seed2.SelectedCharacter.Name;
        var player = new RemotePlayer(game, connection, new ClientVersion(6, 3, ClientLanguage.English))
        {
            Account = seed2.Account,
        };
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(seed2.SelectedCharacter!).ConfigureAwait(false);
        player.IsAlive = true;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false);
        player.Culture = System.Globalization.CultureInfo.GetCultureInfo("en-US");
        return player;
    }

    [Test]
    public async Task PublicTurnsKeepQuestNoticePrivateInOfflineAndFallbackModesAsync()
    {
        var questDone = NarrativeLocale.For("en").Text("quest.done");
        var bot = new StorySpeaker("bot:01", "Mira", "skeptic", true);
        var ana = new StorySpeaker("ana", "Ana", "keeper");
        var beren = new StorySpeaker("beren", "Beren", "skeptic");
        var heroId = Guid.NewGuid();
        var now = new DateTimeOffset(2026, 1, 1, 12, 0, 0, TimeSpan.Zero);

        // 1. perform completing pursue: offline StoryHost.RunAsync and stubbed ModelCluster fallback
        var root = Path.Combine(Path.GetTempPath(), "openmu-quest-privacy-" + Guid.NewGuid().ToString("N"));
        try
        {
            var store = new ChronicleStore(root);
            var pursueView = new StoryView("house", heroId, true, "0", "Lorencia", ["2"], [bot], 20, "en", now,
                new CombatSample(Kills: 3, Epoch: Guid.NewGuid()));
            var seeded = new WorldChronicle();
            seeded.Heroes[heroId] = new WorldChronicle.HeroArc
            {
                Anchor = "0",
                Assignment = new QuestBoard.Job("pursue", "0", 0, 3, 0),
            };
            await store.UpdateAsync("slot-perform", _ => ValueTask.FromResult(
                new ChronicleStore.Change<bool>(true, seeded)), default).ConfigureAwait(false);

            var offlinePerform = await StoryHost.RunAsync(root, "slot-perform", pursueView, "perform party", false,
                () => ValueTask.FromResult(true), default).ConfigureAwait(false);
            Assert.That(offlinePerform.Performance.PublicPerformance, Is.True);
            Assert.That(offlinePerform.Performance.Text, Does.Not.Contain(questDone));
            Assert.That(offlinePerform.Performance.PrivateNotice, Is.EqualTo(questDone));

            // 2. scene completing parley: offline StoryHost.RunAsync
            var parleyView = new StoryView("house", heroId, true, "0", "Lorencia", ["2"], [ana, beren], 20, "en", now,
                new CombatSample());
            var parleyWorld = new WorldChronicle();
            parleyWorld.Heroes[heroId] = new WorldChronicle.HeroArc
            {
                Anchor = "0",
                Assignment = new QuestBoard.Job("parley", "0", 0, 1, 0),
            };
            await store.UpdateAsync("slot-scene", _ => ValueTask.FromResult(
                new ChronicleStore.Change<bool>(true, parleyWorld)), default).ConfigureAwait(false);

            var offlineScene = await StoryHost.RunAsync(root, "slot-scene", parleyView, "scene", false,
                () => ValueTask.FromResult(true), default).ConfigureAwait(false);
            Assert.That(offlineScene.Performance.Text, Does.Not.Contain(questDone));
            Assert.That(offlineScene.Performance.PrivateNotice, Is.EqualTo(questDone));

            // 3. Stubbed model-fallback mode for both perform and scene
            var capturedBodies = new List<string>();
            using var client = new HttpClient(new StubHttpHandler(async (request, token) =>
            {
                capturedBodies.Add(await request.Content!.ReadAsStringAsync(token).ConfigureAwait(false));
                return new HttpResponseMessage(HttpStatusCode.OK)
                {
                    Content = new StringContent("{\"choices\":[{\"message\":{\"content\":\"invalid\"}}]}",
                        Encoding.UTF8, "application/json"),
                };
            }));
            var route = new ModelRoute("stub", "openai", "https://fixture.invalid/v1", "stub-model", ["*"], 4096, 1000);
            var cluster = new ModelCluster([route], client);

            var fallbackPerformWorld = new WorldChronicle();
            fallbackPerformWorld.Heroes[heroId] = new WorldChronicle.HeroArc
            {
                Anchor = "0",
                Assignment = new QuestBoard.Job("pursue", "0", 0, 3, 0),
            };
            var performTurn = StoryDirector.Step(fallbackPerformWorld, pursueView, "perform party");
            Assert.That(performTurn.PublicScene, Is.True);
            Assert.That(performTurn.Text, Does.Not.Contain(questDone));
            Assert.That(performTurn.PrivateNotice, Is.EqualTo(questDone));

            var fallbackPerform = await cluster.PerformAsync(fallbackPerformWorld, pursueView, performTurn, "", default)
                .ConfigureAwait(false);
            Assert.That(fallbackPerform.Text, Does.Not.Contain(questDone));
            Assert.That(fallbackPerform.PrivateNotice, Is.EqualTo(questDone));

            var fallbackSceneWorld = new WorldChronicle();
            fallbackSceneWorld.Heroes[heroId] = new WorldChronicle.HeroArc
            {
                Anchor = "0",
                Assignment = new QuestBoard.Job("parley", "0", 0, 1, 0),
            };
            var sceneTurn = StoryDirector.Step(fallbackSceneWorld, parleyView, "scene");
            Assert.That(sceneTurn.PublicScene, Is.True);
            Assert.That(sceneTurn.Text, Does.Not.Contain(questDone));
            Assert.That(sceneTurn.PrivateNotice, Is.EqualTo(questDone));

            var sceneCluster = new ModelCluster([route], client);
            capturedBodies.Clear();
            var fallbackScene = await sceneCluster.PerformAsync(fallbackSceneWorld, parleyView, sceneTurn, "", default)
                .ConfigureAwait(false);
            Assert.That(fallbackScene.Text, Does.Not.Contain(questDone));
            Assert.That(fallbackScene.PrivateNotice, Is.EqualTo(questDone));
            Assert.That(capturedBodies, Is.Not.Empty);
            Assert.That(capturedBodies.All(body => !body.Contains(questDone, StringComparison.Ordinal)), Is.True,
                "Second speaker prompt must never receive private quest completion notice");

            // 4. Non-completing public turn keeps PrivateNotice null
            var quietTurn = StoryDirector.Step(fallbackSceneWorld, parleyView, "scene");
            Assert.That(quietTurn.PrivateNotice, Is.Null);
        }
        finally
        {
            if (Directory.Exists(root)) Directory.Delete(root, true);
        }
    }

    [Test]
    public async Task PerformPacketBroadcastsPublicTextWhileDeliveringQuestNoticePrivatelyAsync()
    {
        var questDone = NarrativeLocale.For("en").Text("quest.done");
        var root = Path.Combine(Path.GetTempPath(), "openmu-perform-wire-" + Guid.NewGuid().ToString("N"));
        var previousStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var (listener, listenerOutput) = await PlayerOnAsync(game).ConfigureAwait(false);
        var seed = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed.SelectedCharacter!.Id = Guid.NewGuid();
        seed.SelectedCharacter.Name = "Mira";
        var bot = new MUnique.OpenMU.GameLogic.Bots.BotPlayer(game) { Account = seed.Account };
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await bot.SetSelectedCharacterAsync(seed.SelectedCharacter).ConfigureAwait(false);
        bot.IsAlive = true;
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        try
        {
            foreach (var member in new Player[] { leader, listener, bot })
            {
                Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
                if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
                    await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
            }

            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            var handler = new StoryPacketHandlerPlugIn();
            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(1, "start party 0"))).ConfigureAwait(false);
            _ = await ReadAsync(leaderOutput, 1).ConfigureAwait(false);

            var leaderSession = StorySession.For(leader);
            var listenerSession = StorySession.For(listener);
            listenerSession.Select(listener.SelectedCharacter!.Id, "party", 0);
            leaderSession.SetAudience(true);
            listenerSession.SetAudience(true);

            var worldKey = StoryCapture.World(leader, "party", 0, out _)!;
            var store = new ChronicleStore(root);
            await store.UpdateAsync(worldKey, current =>
            {
                current!.Heroes[leader.SelectedCharacter!.Id].Assignment =
                    new QuestBoard.Job("pursue", "0", 0, 1, 0);
                return ValueTask.FromResult(new ChronicleStore.Change<bool>(true, current));
            }, default).ConfigureAwait(false);

            leaderSession.Battle(leader.SelectedCharacter!.Id, 25, "0", true, false);
            await Task.Delay(250).ConfigureAwait(false);
            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(2, "perform party"))).ConfigureAwait(false);

            var privateReply = await ReadAsync(leaderOutput, 2).ConfigureAwait(false);
            using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(3));
            var heard = await listenerOutput.ReadAsync(stop.Token).ConfigureAwait(false);
            var broadcast = Encoding.UTF8.GetString(heard.Buffer.ToArray());
            listenerOutput.AdvanceTo(heard.Buffer.End);

            Assert.That(broadcast, Does.Contain("~[Chronicle]"));
            Assert.That(broadcast, Does.Not.Contain(questDone));
            Assert.That(privateReply, Does.Contain(questDone));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previousStore);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await listenerOutput.CompleteAsync().ConfigureAwait(false);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
        }
    }

    private sealed class StubHttpHandler(Func<HttpRequestMessage, CancellationToken, Task<HttpResponseMessage>> send)
        : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken ct) =>
            send(request, ct);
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
        var tick = 0L;
        var session = new StorySession(() => Interlocked.Add(ref tick, 500));
        var hero = Guid.NewGuid();
        session.Select(hero, "family", 0);

        var writer = Task.Run(() =>
        {
            uint reqId = 1;
            for (var i = 0; i < 400; i++)
            {
                var language = (i & 1) == 0 ? "en-US" : "zh-CN";
                session.Select(hero, (i & 1) == 0 ? "family" : "party", i % 8);
                session.TrySetMode(reqId++, (i & 1) == 1, language);
                if (session.TryBegin(reqId++, immediate: true, language) is { } job)
                {
                    session.Finish(job);
                }

                if (i % 50 == 1)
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
            await Task.Delay(250).ConfigureAwait(false);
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
            await Task.Delay(250).ConfigureAwait(false);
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

    [Test]
    public async Task DisabledStoreDoesNotAllocateSessionOrSetLocaleAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-disabled-store-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", null);
            await handler.HandlePacketAsync(player, Request(1, "@zh-CN start family 0")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 1).ConfigureAwait(false), Does.Contain("尚未开启编年史"));
            Assert.That(StorySession.Find(player, out _), Is.False, "Disabled store must not allocate StorySession");

            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            await player.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(player, Request(1, "start family 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 1).ConfigureAwait(false), Does.Contain("lost road"));
            var session = StorySession.For(player);
            Assert.That(session.Language, Is.Null);
            Assert.That(session.NativePanel, Is.False);

            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", string.Empty);
            await handler.HandlePacketAsync(player, Request(2, "@zh-CN start family 0")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 2).ConfigureAwait(false), Does.Contain("尚未开启编年史"));
            Assert.That(session.Language, Is.Null, "Disabled store must not overwrite session Language");
            Assert.That(session.NativePanel, Is.False, "Disabled store must not overwrite NativePanel");
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task RejectedStartAndNewPreserveActiveSessionAndBattleHistoryAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-reject-select-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var (member, memberOutput) = await PlayerOnAsync(leader.GameServerContext).ConfigureAwait(false);
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        Assert.That(await party.AddAsync(leader).ConfigureAwait(false), Is.True);
        Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            await playerCommandAsync(leader, 1, "start party 0").ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 1).ConfigureAwait(false), Does.Contain("lost road"));
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(2, "online")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 2).ConfigureAwait(false), Does.Contain("Online models"));
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(3, "audience on")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 3).ConfigureAwait(false), Does.Contain("audible"));

            var leaderSession = StorySession.For(leader);
            var leaderId = leader.SelectedCharacter!.Id;
            _ = leaderSession.Battle(leaderId, 25, "2:0", false, true);
            _ = leaderSession.Battle(leaderId, 25, "2:0", true, true);
            var leaderBefore = leaderSession.Sample();

            await playerCommandAsync(leader, 4, "new party 0").ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 4).ConfigureAwait(false),
                Does.Contain("already contains a chronicle"));
            Assert.That(leaderSession.Enabled, Is.True);
            Assert.That(leaderSession.Scope, Is.EqualTo("party"));
            Assert.That(leaderSession.Slot, Is.EqualTo(0));
            Assert.That(leaderSession.Online, Is.True);
            Assert.That(leaderSession.Hears(leaderId), Is.True);
            var leaderAfter = leaderSession.Sample();
            Assert.That(leaderAfter.Epoch, Is.EqualTo(leaderBefore.Epoch));
            Assert.That(leaderAfter.Kills, Is.EqualTo(leaderBefore.Kills));
            Assert.That(leaderAfter.Marks!.Select(m => m.Kind),
                Is.EqualTo(leaderBefore.Marks!.Select(m => m.Kind)));

            await playerCommandAsync(member, 1, "start family 0").ConfigureAwait(false);
            Assert.That(await ReadAsync(memberOutput, 1).ConfigureAwait(false), Does.Contain("lost road"));
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(member, Request(2, "online")).ConfigureAwait(false);
            Assert.That(await ReadAsync(memberOutput, 2).ConfigureAwait(false), Does.Contain("Online models"));

            var memberSession = StorySession.For(member);
            var memberId = member.SelectedCharacter!.Id;
            _ = memberSession.Battle(memberId, 25, "2:0", true, true);
            var memberBefore = memberSession.Sample();

            await playerCommandAsync(member, 3, "start party 1").ConfigureAwait(false);
            Assert.That(await ReadAsync(memberOutput, 3).ConfigureAwait(false), Does.Contain("not been founded"));
            Assert.That(memberSession.Enabled, Is.True);
            Assert.That(memberSession.Scope, Is.EqualTo("family"));
            Assert.That(memberSession.Slot, Is.EqualTo(0));
            Assert.That(memberSession.Online, Is.True);
            var memberAfter = memberSession.Sample();
            Assert.That(memberAfter.Epoch, Is.EqualTo(memberBefore.Epoch));
            Assert.That(memberAfter.Kills, Is.EqualTo(memberBefore.Kills));
            Assert.That(memberAfter.Marks!.Select(m => m.Kind),
                Is.EqualTo(memberBefore.Marks!.Select(m => m.Kind)));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
            await memberOutput.CompleteAsync().ConfigureAwait(false);
        }

        ValueTask playerCommandAsync(RemotePlayer p, uint id, string words)
            => p.RunPersistenceExclusiveAsync(() => handler.HandlePacketAsync(p, Request(id, words)));
    }

    [Test]
    public async Task ControlVerbsRejectReplayedAndRapidRequestsWithoutMutatingStateAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-control-dedup-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (leader, output) = await PlayerAsync().ConfigureAwait(false);
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        Assert.That(await party.AddAsync(leader).ConfigureAwait(false), Is.True);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(1, "start party 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 1).ConfigureAwait(false), Does.Contain("lost road"));
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(2, "online")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 2).ConfigureAwait(false), Does.Contain("Online models"));
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(3, "audience on")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 3).ConfigureAwait(false), Does.Contain("audible"));

            var session = StorySession.For(leader);
            var heroId = leader.SelectedCharacter!.Id;

            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(3, "@zh-CN classic")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 3).ConfigureAwait(false), Does.Contain("书记官尚未落笔"));
            Assert.That(session.Enabled, Is.True);
            Assert.That(session.Online, Is.True);
            Assert.That(session.Hears(heroId), Is.True);
            Assert.That(session.Language, Is.Null);
            Assert.That(session.NativePanel, Is.False);

            await handler.HandlePacketAsync(leader, Request(2, "offline")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 2).ConfigureAwait(false), Does.Contain("give the scribe a moment"));
            Assert.That(session.Online, Is.True);

            await handler.HandlePacketAsync(leader, Request(3, "audience off")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 3).ConfigureAwait(false), Does.Contain("give the scribe a moment"));
            Assert.That(session.Hears(heroId), Is.True);

            await handler.HandlePacketAsync(leader, Request(4, "offline")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 4).ConfigureAwait(false), Does.Contain("Local voices only."));
            Assert.That(session.Online, Is.False);

            await handler.HandlePacketAsync(leader, Request(5, "online")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 5).ConfigureAwait(false), Does.Contain("give the scribe a moment"));
            Assert.That(session.Online, Is.False);

            await handler.HandlePacketAsync(leader, Request(6, "audience off")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 6).ConfigureAwait(false), Does.Contain("give the scribe a moment"));
            Assert.That(session.Hears(heroId), Is.True);

            await handler.HandlePacketAsync(leader, Request(7, "classic")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 7).ConfigureAwait(false), Does.Contain("give the scribe a moment"));
            Assert.That(session.Enabled, Is.True);

            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(8, "classic")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 8).ConfigureAwait(false), Does.Contain("Classic mode"));
            Assert.That(session.Enabled, Is.False);
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public async Task PerformRejectedByTryBeginPreservesStagingCooldownAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-perform-cooldown-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var seed = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed.SelectedCharacter!.Id = Guid.NewGuid();
        seed.SelectedCharacter.Name = "Mira";
        var bot = new MUnique.OpenMU.GameLogic.Bots.BotPlayer(game) { Account = seed.Account };
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await bot.SetSelectedCharacterAsync(seed.SelectedCharacter).ConfigureAwait(false);
        bot.IsAlive = true;
        await using var party = new PartyManager(5, NullLogger<Party>.Instance).CreateParty();
        foreach (var member in new Player[] { leader, bot })
        {
            Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
            if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
                await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
        }

        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(1, "start party 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 1).ConfigureAwait(false), Does.Contain("lost road"));
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(2, "audience on")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 2).ConfigureAwait(false), Does.Contain("audible"));

            await handler.HandlePacketAsync(leader, Request(3, "perform party")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 3).ConfigureAwait(false),
                Does.Contain("give the scribe a moment"));

            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(2, "perform party")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 2).ConfigureAwait(false),
                Does.Contain("give the scribe a moment"));

            await leader.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(leader, Request(4, "perform party"))).ConfigureAwait(false);
            var staged = await ReadAsync(leaderOutput, 4).ConfigureAwait(false);
            Assert.That(staged, Does.Not.Contain("thirty seconds"));
            Assert.That(staged, Does.Not.Contain("give the scribe a moment"));

            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(leader, Request(5, "perform party")).ConfigureAwait(false);
            Assert.That(await ReadAsync(leaderOutput, 5).ConfigureAwait(false), Does.Contain("thirty seconds"));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await leaderOutput.CompleteAsync().ConfigureAwait(false);
        }
    }

    [Test]
    public void TrySetModeAndWorldSwitchCancelPendingCueAndLifecycleTokens()
    {
        var nowMs = 0L;
        var hero = Guid.NewGuid();
        var session = new StorySession(() => nowMs);
        session.Select(hero, "family", 0);

        Assert.That(session.Battle(hero, 12, "0:0", won: true, strong: true, out var cueToken, out _), Is.True);
        var lifecycleBeforeMode = session.LifecycleToken;
        Assert.That(lifecycleBeforeMode.IsCancellationRequested, Is.False);

        nowMs = 500;
        Assert.That(session.TrySetMode(1, online: true, language: "en-US"), Is.True);
        Assert.That(cueToken.IsCancellationRequested, Is.True, "TrySetMode must cancel pending cue timer");
        Assert.That(
            lifecycleBeforeMode.IsCancellationRequested,
            Is.True,
            "TrySetMode must cancel in-flight reflection lifecycle token");
        Assert.That(session.LifecycleToken.IsCancellationRequested, Is.False);

        var lifecycleBeforeSwitch = session.LifecycleToken;
        session.Select(hero, "family", 0);
        Assert.That(
            lifecycleBeforeSwitch.IsCancellationRequested,
            Is.False,
            "Re-selecting the same active world must keep the current reflection lifecycle token");

        session.Select(hero, "party", 1);
        Assert.That(
            lifecycleBeforeSwitch.IsCancellationRequested,
            Is.True,
            "Switching worlds must cancel the previous reflection lifecycle token");
        Assert.That(session.LifecycleToken.IsCancellationRequested, Is.False);
    }

    private static async Task<(RemotePlayer, PipeReader)> PlayerAsync(ILoggerFactory? loggerFactory = null)
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var config = seed.GameContext.Configuration;
        config.MaximumLevel = 400;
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

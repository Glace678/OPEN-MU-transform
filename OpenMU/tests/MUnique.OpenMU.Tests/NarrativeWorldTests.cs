// <copyright file="NarrativeWorldTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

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

/// <summary>
/// End-to-end packet handler, locale negotiation, public performance consent, and persistence recovery tests.
/// </summary>
[TestFixture]
[NonParallelizable]
public sealed class NarrativeWorldTests
{
    /// <summary>
    /// Verifies that the remote packet handler negotiates timelines without altering classic character inventory.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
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
            await player.RunPersistenceExclusiveAsync(
                () => logic.HandlePacketAsync(player, Request(2, "start family 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 2).ConfigureAwait(false), Does.Contain("lost road"));
            Assert.That(Directory.GetFiles(root, "*.json"), Has.Length.EqualTo(1));
            await logic.HandlePacketAsync(player, Request(3, "classic")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 3).ConfigureAwait(false), Does.Contain("Classic mode"));
            Assert.That(player.SelectedCharacter!.Inventory, Is.SameAs(inventory));
            Assert.That(inventory.Money, Is.EqualTo(coins));
            await logic.HandlePacketAsync(player, Request(4, "theme stolen")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 4).ConfigureAwait(false), Does.Contain("timeline first"));
            var bad = Request(5, "start");
            bad[3] = 0xFA;
            await logic.HandlePacketAsync(player, bad).ConfigureAwait(false);
            Assert.That(
                StorySession.For(player).Enabled,
                Is.False,
                "A SoloTides opcode never opens the narrative session");
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }

            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies advertised UI Chinese overrides connection culture and model reload enforces administrator checks.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [Test]
    public async Task AdvertisedChineseOverridesEnglishConnectionAndReloadIsAuthorizedAsync()
    {
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var root = Path.Combine(Path.GetTempPath(), "chronicle-v2-entry-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        var config = Path.Combine(root, "route.json");
        var oldStore = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var oldConfig = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_MODELS");
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS", config);
            File.WriteAllText(config, "[]");
            Assert.That(player.Culture.Name, Does.StartWith("en"));
            await player.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(player, Request(1, "@zh-CN start family 0"))).ConfigureAwait(false);
            var text = await ReadAsync(output, 1).ConfigureAwait(false);
            Assert.That(text, Does.Contain("不见的归途").And.Contain("当前目标").And.Not.Contain("Volume"));
            await handler.HandlePacketAsync(player, Request(2, "@zz-YY classic")).ConfigureAwait(false);
            Assert.That(StorySession.For(player).Enabled, Is.True, "Unknown locale is not interpreted as a command");
            Assert.That(StorySession.For(player).Language, Is.EqualTo("zh-CN"));
            await handler.HandlePacketAsync(player, Request(3, "@zh-CN reload")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 3).ConfigureAwait(false), Does.Contain("只有服务器管理员"));
            player.Account!.State = MUnique.OpenMU.DataModel.Entities.AccountState.GameMaster;
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(player, Request(4, "@zh-CN reload")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 4).ConfigureAwait(false), Does.Contain("已热重载"));
            File.WriteAllText(config, "{broken");
            await Task.Delay(250).ConfigureAwait(false);
            await handler.HandlePacketAsync(player, Request(5, "@zh-CN reload")).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 5).ConfigureAwait(false), Does.Contain("已保留上一次可用路由"));
            var state = StorySession.For(player);
            var who = player.SelectedCharacter!.Id;
            _ = state.Battle(who, 25, "2:0", false, true);
            _ = state.Battle(who, 25, "2:0", true, true);
            var replay = state.Sample();
            Assert.That(
                replay.Marks!.Select(m => m.Kind),
                Is.EqualTo(new[] { CombatMarkKind.Defeat, CombatMarkKind.Victory }));
            Assert.That(replay.Kills, Is.EqualTo(1));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", oldStore);
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_MODELS", oldConfig);
            await output.CompleteAsync().ConfigureAwait(false);
            Directory.Delete(root, true);
        }
    }

    /// <summary>
    /// Verifies that only consenting players on the same timeline receive public companion performances.
    /// </summary>
    /// <param name="channel">Broadcast channel (<c>party</c> or <c>nearby</c>).</param>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [TestCase("party")]
    [TestCase("nearby")]
    public async Task OnlyConsentingPlayersInSameWorldHearStagedBotAsync(string channel)
    {
        var (leader, leaderOutput) = await PlayerAsync().ConfigureAwait(false);
        var game = leader.GameServerContext;
        var (listener, heard) = await PlayerOnAsync(game).ConfigureAwait(false);
        var (classic, silent) = await PlayerOnAsync(game).ConfigureAwait(false);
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
        foreach (var member in new Player[] { leader, listener, classic, bot })
        {
            Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
            if (!member.CurrentMap!.GetAttackablesInRange(member.Position, 1).Contains(member))
            {
                await member.CurrentMap.AddAsync(member).ConfigureAwait(false);
            }
        }

        var master = StorySession.For(leader);
        master.Select(leader.SelectedCharacter!.Id, "party", 0);
        var audience = StorySession.For(listener);
        audience.Select(listener.SelectedCharacter!.Id, "party", 0);
        var world = StoryCapture.World(leader, "party", 0, out var founded)!;
        var v = StoryCapture.Snapshot(leader, master, founded);
        Assert.That(v.Speakers.Any(s => s.Companion && s.Name == "Mira"), Is.True);
        Assert.That(master.TryStage(leader.SelectedCharacter.Id, false), Is.False, "Nobody opts in implicitly");
        master.SetAudience(true);
        audience.SetAudience(true);
        Assert.That(master.TryStage(leader.SelectedCharacter.Id, false), Is.True);
        Assert.That(master.TryStage(leader.SelectedCharacter.Id, false), Is.False, "No channel storm");
        await StoryStage.DeliverAsync(leader, v, world, channel, "Count the lamps.", default).ConfigureAwait(false);
        using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(3));
        var read = await heard.ReadAsync(stop.Token).ConfigureAwait(false);
        var bytes = read.Buffer.ToArray();
        heard.AdvanceTo(read.Buffer.End);
        var received = Encoding.ASCII.GetString(bytes);
        Assert.That(
            received,
            Does.Contain(channel == "party" ? "~[Chronicle] Count the lamps." : "[Chronicle] Count the lamps."));
        Assert.That(received, Does.Contain("Mira"));
        Assert.That(
            TryReadText(silent),
            Does.Not.Contain("Count the lamps."),
            "Classic client received no public performance");
        audience.SetAudience(false);
        await StoryStage.DeliverAsync(leader, v, world, channel, "Another line.", default).ConfigureAwait(false);
        Assert.That(TryReadText(heard), Does.Not.Contain("Another line."));
        await heard.CompleteAsync().ConfigureAwait(false);
        await silent.CompleteAsync().ConfigureAwait(false);
        await leaderOutput.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that packet turns self-heal a crash-truncated primary file from <c>.bak</c> and export DB snapshots.
    /// </summary>
    /// <returns>A task representing the asynchronous test operation.</returns>
    [Test]
    public async Task PacketHandlerRecoversCorruptedPrimaryFromBackupAndExportsAlignedSnapshotAsync()
    {
        var root = Path.Combine(Path.GetTempPath(), "openmu-heal-wire-" + Guid.NewGuid().ToString("N"));
        var backupDir = Path.Combine(Path.GetTempPath(), "openmu-heal-snap-" + Guid.NewGuid().ToString("N"));
        var previous = Environment.GetEnvironmentVariable("OPENMU_NARRATIVE_STORE");
        var (player, output) = await PlayerAsync().ConfigureAwait(false);
        var handler = new StoryPacketHandlerPlugIn();
        try
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", root);
            await player.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(player, Request(10, "@zh-CN start family 0"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 10).ConfigureAwait(false), Does.Contain("当前目标"));

            await Task.Delay(250).ConfigureAwait(false);
            await player.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(player, Request(11, "@zh-CN inspect"))).ConfigureAwait(false);
            Assert.That(await ReadAsync(output, 11).ConfigureAwait(false), Does.Contain("拓下"));

            var jsonFiles = Directory.GetFiles(root, "*.json");
            Assert.That(jsonFiles, Has.Length.EqualTo(1));
            var primaryPath = jsonFiles[0];
            Assert.That(File.Exists(primaryPath + ".bak"), Is.True);
            Assert.That(File.Exists(primaryPath + ".sha256"), Is.True);

            File.WriteAllText(primaryPath, "{\"Revision\":999,\"truncated");
            await Task.Delay(250).ConfigureAwait(false);
            await player.RunPersistenceExclusiveAsync(
                () => handler.HandlePacketAsync(player, Request(12, "@zh-CN listen"))).ConfigureAwait(false);
            var recoveredReply = await ReadAsync(output, 12).ConfigureAwait(false);
            Assert.That(recoveredReply, Does.Not.Contain("error").And.Contain("当前目标"));
            Assert.That(File.Exists(primaryPath + ".corrupt"), Is.True);
            Assert.That(Directory.GetFiles(root, "*.json"), Has.Length.EqualTo(1));

            var store = new ChronicleStore(root);
            var snapshotPath = Path.Combine(backupDir, "worldlines.snapshot");
            var bundle = await store.ExportBackupSnapshotAsync(snapshotPath, "pg-lsn-0/16B3748").ConfigureAwait(false);
            Assert.That(bundle.EntryCount, Is.EqualTo(1));
            Assert.That(ChronicleBackupSnapshot.VerifyBundle(bundle), Is.True);

            var restoredRoot = Path.Combine(backupDir, "restored-store");
            var restoredStore = new ChronicleStore(restoredRoot);
            var importSummary = await restoredStore.ImportBackupSnapshotAsync(snapshotPath).ConfigureAwait(false);
            Assert.That(importSummary.ImportedCount, Is.EqualTo(1));
            Assert.That(importSummary.DatabaseCheckpointTag, Is.EqualTo("pg-lsn-0/16B3748"));
            Assert.That(Directory.GetFiles(restoredRoot, "*.json"), Has.Length.EqualTo(1));
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root))
            {
                Directory.Delete(root, true);
            }

            if (Directory.Exists(backupDir))
            {
                Directory.Delete(backupDir, true);
            }

            await output.CompleteAsync().ConfigureAwait(false);
        }
    }

    private static async Task<(RemotePlayer Player, PipeReader Output)> PlayerAsync()
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var config = seed.GameContext.Configuration;
        Mock.Get(config.Maps.Single()).Setup(m => m.EnterGates).Returns(new List<EnterGate>());
        var init = new MapInitializer(config, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var definition = new Basic.GameServerDefinition
        {
            GameConfiguration = config,
            ServerConfiguration = new Basic.GameServerConfiguration(),
        };
        var game = new GameServerContext(
            definition,
            Mock.Of<IGuildServer>(),
            Mock.Of<IEventPublisher>(),
            Mock.Of<ILoginServer>(),
            Mock.Of<IFriendServer>(),
            new InMemoryPersistenceContextProvider(),
            init,
            NullLoggerFactory.Instance,
            new PlugInManager(null, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        init.PlugInManager = game.PlugInManager;
        init.PathFinderPool = game.PathFinderPool;
        ((PlugInManager)game.PlugInManager).RegisterPlugIn<MUnique.OpenMU.GameLogic.Views.IViewPlugIn, ChatViewPlugIn>();
        return await PlayerOnAsync(game).ConfigureAwait(false);
    }

    private static async Task<(RemotePlayer Player, PipeReader Output)> PlayerOnAsync(IGameServerContext game)
    {
        var seed2 = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        seed2.SelectedCharacter!.Id = Guid.NewGuid();
        seed2.SelectedCharacter.Name = seed2.SelectedCharacter.Id.ToString("N")[..8];
        seed2.Account!.LoginName = seed2.SelectedCharacter.Name;
        var pipe = new Pipe();
        var conn = new Mock<IConnection>();
        conn.SetupGet(c => c.Connected).Returns(true);
        conn.SetupGet(c => c.Output).Returns(pipe.Writer);
        conn.SetupGet(c => c.OutputLock).Returns(new AsyncLock());
        var player = new RemotePlayer(game, conn.Object, new ClientVersion(6, 3, ClientLanguage.English))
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
        return (player, pipe.Reader);
    }

    private static string TryReadText(PipeReader output)
    {
        if (!output.TryRead(out var read))
        {
            return string.Empty;
        }

        var text = Encoding.UTF8.GetString(read.Buffer.ToArray());
        output.AdvanceTo(read.Buffer.End);
        return text;
    }

    private static byte[] Request(uint id, string words)
    {
        var b = new byte[StoryWire.Header + Encoding.UTF8.GetByteCount(words)];
        b[0] = 0xC2;
        BinaryPrimitives.WriteUInt16BigEndian(b.AsSpan(1), (ushort)b.Length);
        b[3] = StoryWire.Code;
        b[4] = 1;
        b[5] = 1;
        BinaryPrimitives.WriteUInt32LittleEndian(b.AsSpan(6), id);
        b[12] = 1;
        Encoding.UTF8.GetBytes(words, b.AsSpan(13));
        return b;
    }

    private static async Task<string> ReadAsync(PipeReader output, uint id)
    {
        using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(8));
        var text = new StringBuilder();
        while (true)
        {
            var read = await output.ReadAsync(stop.Token).ConfigureAwait(false);
            var bytes = read.Buffer.ToArray();
            var i = 0;
            var final = false;
            while (i + 3 <= bytes.Length)
            {
                var wide = bytes[i] is 0xC2 or 0xC4;
                var length = wide ? BinaryPrimitives.ReadUInt16BigEndian(bytes.AsSpan(i + 1)) : (int)bytes[i + 1];
                Assert.That(length, Is.GreaterThanOrEqualTo(3));
                if (i + length > bytes.Length)
                {
                    break;
                }

                if (wide
                    && length >= StoryWire.Header
                    && bytes[i + 3] == StoryWire.Code
                    && BinaryPrimitives.ReadUInt32LittleEndian(bytes.AsSpan(i + 6)) == id)
                {
                    text.Append(Encoding.UTF8.GetString(bytes, i + 13, length - 13));
                    final = bytes[i + 12] == 1;
                }

                i += length;
            }

            output.AdvanceTo(read.Buffer.GetPosition(i), read.Buffer.End);
            if (final)
            {
                return text.ToString();
            }
        }
    }
}

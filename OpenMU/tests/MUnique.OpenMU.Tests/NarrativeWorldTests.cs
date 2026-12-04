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
            Assert.That(await ReadAsync(output, 4).ConfigureAwait(false), Does.Contain("start family"));
            var bad = Request(5, "start"); bad[3] = 0xFA;
            await logic.HandlePacketAsync(player, bad).ConfigureAwait(false);
            Assert.That(output.TryRead(out _), Is.False);
        }
        finally
        {
            Environment.SetEnvironmentVariable("OPENMU_NARRATIVE_STORE", previous);
            if (Directory.Exists(root)) Directory.Delete(root, true);
            await output.CompleteAsync().ConfigureAwait(false);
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
        var seed2 = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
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
        return (player, pipe.Reader);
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

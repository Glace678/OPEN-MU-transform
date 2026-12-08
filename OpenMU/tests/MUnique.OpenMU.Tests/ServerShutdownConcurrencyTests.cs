// <copyright file="ServerShutdownConcurrencyTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using System.IO.Pipelines;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Regression tests for 500-client concurrent disconnects racing <see cref="GameServer.ShutdownAsync"/>
/// and serialized <see cref="Connection.OutputLock"/> completion during abrupt pipe shutdown.
/// </summary>
[TestFixture]
public sealed class ServerShutdownConcurrencyTests
{
    /// <summary>
    /// Verifies 500 players sharing the same AOI neighborhood converge cleanly and rapidly when peer socket drops
    /// race <see cref="GameServer.ShutdownAsync"/>, without hanging beyond bounded shutdown budgets.
    /// </summary>
    [Test]
    public async Task FiveHundredConcurrentDisconnectsAndShutdownConvergePromptlyAsync()
    {
        const int clientCount = 500;
        var provider = new InMemoryPersistenceContextProvider();
        GameServerDefinition serverDefinition;
        GameConfiguration gameConfiguration;
        CharacterClass characterClass;

        using (var setupContext = provider.CreateNewContext())
        {
            gameConfiguration = setupContext.CreateNew<GameConfiguration>();
            gameConfiguration.MaximumInventoryMoney = 2_000_000_000;
            gameConfiguration.RecoveryInterval = int.MaxValue;

            var lorencia = setupContext.CreateNew<GameMapDefinition>();
            lorencia.Number = 0;
            lorencia.ExpMultiplier = 1;
            gameConfiguration.Maps.Add(lorencia);

            characterClass = setupContext.CreateNew<CharacterClass>();
            characterClass.Number = 1;
            characterClass.HomeMap = lorencia;
            gameConfiguration.CharacterClasses.Add(characterClass);

            var serverConfig = setupContext.CreateNew<GameServerConfiguration>();
            serverConfig.MaximumPlayers = 1000;
            serverConfig.Maps.Add(lorencia);

            serverDefinition = setupContext.CreateNew<GameServerDefinition>();
            serverDefinition.ServerID = 1;
            serverDefinition.Description = "ConcurrencyTestServer";
            serverDefinition.ExperienceRate = 1.0f;
            serverDefinition.GameConfiguration = gameConfiguration;
            serverDefinition.ServerConfiguration = serverConfig;
            await setupContext.SaveChangesAsync().ConfigureAwait(false);
        }

        using var gameServer = new GameServer(
            serverDefinition,
            Mock.Of<IGuildServer>(),
            Mock.Of<IEventPublisher>(),
            Mock.Of<ILoginServer>(),
            provider,
            Mock.Of<IFriendServer>(),
            NullLoggerFactory.Instance,
            new PlugInManager([], NullLoggerFactory.Instance, null, null),
            new ConfigurationChangeMediator());

        var listener = new SyntheticGameServerListener();
        gameServer.AddListener(listener);
        await gameServer.StartAsync().ConfigureAwait(false);

        var players = new RemotePlayer[clientCount];
        var connections = new Connection[clientCount];
        var clientVersion = new ClientVersion(6, 3, ClientLanguage.English);

        for (var i = 0; i < clientCount; i++)
        {
            var duplex = new InMemoryDuplexPipe();
            var connection = new Connection(duplex, null, null, NullLogger<Connection>.Instance);
            connections[i] = connection;

            var remotePlayer = new RemotePlayer(gameServer.Context, connection, clientVersion);
            players[i] = remotePlayer;
            await listener.AcceptAsync(remotePlayer).ConfigureAwait(false);

            using var accountContext = provider.CreateNewContext(gameConfiguration);
            var account = accountContext.CreateNew<Account>();
            account.LoginName = $"user_{i}";
            var character = accountContext.CreateNew<Character>();
            character.Name = $"Char_{i}";
            character.CharacterClass = characterClass;
            character.CurrentMap = characterClass.HomeMap;
            character.PositionX = (byte)(120 + (i % 12));
            character.PositionY = (byte)(120 + ((i / 12) % 12));
            character.Inventory = accountContext.CreateNew<ItemStorage>();
            account.Characters.Add(character);
            await accountContext.SaveChangesAsync().ConfigureAwait(false);

            remotePlayer.Account = account;
            await remotePlayer.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
            await remotePlayer.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
            await remotePlayer.SetSelectedCharacterAsync(character).ConfigureAwait(false);
            Assert.That(remotePlayer.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        }

        Assert.That(gameServer.CurrentConnections, Is.EqualTo(clientCount));

        var stopwatch = Stopwatch.StartNew();
        var peerDropStorm = Parallel.ForEachAsync(
            Enumerable.Range(0, clientCount / 2),
            new ParallelOptions { MaxDegreeOfParallelism = 64 },
            async (index, _) =>
            {
                await connections[index].DisconnectAsync().ConfigureAwait(false);
            });
        var serverShutdown = gameServer.ShutdownAsync().AsTask();

        await Task.WhenAll(peerDropStorm, serverShutdown)
            .WaitAsync(TimeSpan.FromSeconds(20))
            .ConfigureAwait(false);
        stopwatch.Stop();

        Assert.Multiple(() =>
        {
            Assert.That(stopwatch.Elapsed, Is.LessThan(TimeSpan.FromSeconds(20)));
            Assert.That(gameServer.ServerState, Is.EqualTo(ServerState.Stopped));
            Assert.That(gameServer.CurrentConnections, Is.Zero);
            Assert.That(players.All(p => p.PlayerState.CurrentState == PlayerState.Finished), Is.True);
            Assert.That(connections.All(c => !c.Connected), Is.True);
        });
    }

    /// <summary>
    /// Verifies concurrent <see cref="Connection.OutputLock"/> writers racing <see cref="Connection.DisconnectAsync"/>
    /// complete cleanly without deadlocks or torn pipe exceptions, and all concurrent disconnect callers join teardown.
    /// </summary>
    [Test]
    public async Task ConnectionConcurrentDisconnectAndSendSerializeCleanlyAsync()
    {
        for (var iteration = 0; iteration < 32; iteration++)
        {
            var duplex = new InMemoryDuplexPipe();
            using var connection = new Connection(duplex, null, null, NullLogger<Connection>.Instance);
            var callbackCompleted = 0;
            connection.Disconnected += async () =>
            {
                await Task.Delay(2).ConfigureAwait(false);
                Interlocked.Exchange(ref callbackCompleted, 1);
            };

            var writerTask = Task.Run(async () =>
            {
                for (var frame = 0; frame < 16 && connection.Connected; frame++)
                {
                    using var guard = await connection.OutputLock.LockAsync().ConfigureAwait(false);
                    if (!connection.Connected)
                    {
                        break;
                    }

                    var span = connection.Output.GetSpan(8);
                    span[..8].Clear();
                    connection.Output.Advance(8);
                    await connection.Output.FlushAsync().ConfigureAwait(false);
                }
            });

            var disconnectA = Task.Run(async () =>
            {
                await connection.DisconnectAsync().ConfigureAwait(false);
                Assert.That(Volatile.Read(ref callbackCompleted), Is.EqualTo(1));
            });
            var disconnectB = Task.Run(async () =>
            {
                await connection.DisconnectAsync().ConfigureAwait(false);
                Assert.That(Volatile.Read(ref callbackCompleted), Is.EqualTo(1));
            });

            await Task.WhenAll(writerTask, disconnectA, disconnectB)
                .WaitAsync(TimeSpan.FromSeconds(5))
                .ConfigureAwait(false);
            Assert.That(connection.Connected, Is.False);
        }
    }

    private sealed class SyntheticGameServerListener : IGameServerListener
    {
        public event AsyncEventHandler<PlayerConnectedEventArgs>? PlayerConnected;

        public ValueTask StartAsync() => ValueTask.CompletedTask;

        public void Stop()
        {
        }

        public async ValueTask AcceptAsync(Player player)
        {
            if (this.PlayerConnected is { } handler)
            {
                await handler(new PlayerConnectedEventArgs(player)).ConfigureAwait(false);
            }
        }
    }

    private sealed class InMemoryDuplexPipe : IDuplexPipe
    {
        private static readonly PipeOptions UnboundedOptions = new(pauseWriterThreshold: 0);
        private readonly Pipe _inbound = new(UnboundedOptions);
        private readonly Pipe _outbound = new(UnboundedOptions);

        public PipeReader Input => this._inbound.Reader;

        public PipeWriter Output => this._outbound.Writer;
    }
}

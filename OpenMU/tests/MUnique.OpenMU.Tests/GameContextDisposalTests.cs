// <copyright file="GameContextDisposalTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.ComponentModel.DataAnnotations;
using System.Runtime.InteropServices;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Deterministic tests for <see cref="GameServer"/> and <see cref="GameContext"/> asynchronous disposal,
/// cancellable periodic loops, configuration change guards, and mini-game teardown.
/// </summary>
[TestFixture]
public class GameContextDisposalTests
{
    /// <summary>
    /// Verifies that synchronous <see cref="IDisposable.Dispose"/> on <see cref="GameServer"/>
    /// routes through asynchronous <see cref="GameContext"/> cleanup.
    /// </summary>
    [Test]
    public void GameServerSyncDisposeExecutesAsyncGameContextCleanup()
    {
        var mediator = new SpyConfigurationChangeMediator();
        var gameServer = CreateGameServer(mediator);
        var context = (GameContext)gameServer.Context;

        ((IDisposable)gameServer).Dispose();

        Assert.That(context.IsDisposed, Is.True);
        Assert.That(context.ArePeriodicTasksStopped, Is.True);
        Assert.That(mediator.LastRegistration?.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that <see cref="GameServer.DisposeAsync"/> awaits <see cref="AsyncDisposable.DisposeAsync"/>
    /// and cleans up registrations and periodic tasks.
    /// </summary>
    [Test]
    public async ValueTask GameServerAsyncDisposeExecutesAsyncGameContextCleanupAsync()
    {
        var mediator = new SpyConfigurationChangeMediator();
        var gameServer = CreateGameServer(mediator);
        var context = (GameContext)gameServer.Context;

        await gameServer.DisposeAsync().ConfigureAwait(false);

        Assert.That(context.IsDisposed, Is.True);
        Assert.That(context.ArePeriodicTasksStopped, Is.True);
        Assert.That(mediator.LastRegistration?.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that active <see cref="MiniGameContext"/> instances are disposed during
    /// <see cref="AsyncDisposable.DisposeAsync"/>.
    /// </summary>
    [Test]
    public async ValueTask DisposeAsyncDisposesActiveMiniGameContextsAsync()
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var persistenceContext = contextProvider.CreateNewContext();
        var gameConfig = CreateGameConfiguration(persistenceContext);
        var miniGameMap = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        miniGameMap.Number = 11;
        miniGameMap.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(miniGameMap);

        var miniGameDef = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.MiniGameDefinition>();
        miniGameDef.Type = MiniGameType.Undefined;
        miniGameDef.GameLevel = 1;
        miniGameDef.MapCreationPolicy = MiniGameMapCreationPolicy.Shared;
        var entranceGate = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.ExitGate>();
        entranceGate.Map = miniGameMap;
        miniGameDef.Entrance = entranceGate;
        miniGameDef.EnterDuration = TimeSpan.FromMinutes(5);
        miniGameDef.GameDuration = TimeSpan.FromMinutes(10);
        miniGameDef.ExitDuration = TimeSpan.FromMinutes(1);
        miniGameDef.MaximumPlayerCount = 10;

        var mapInitializer = new MapInitializer(
            gameConfig,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        var gameContext = new GameContext(
            gameConfig,
            contextProvider,
            mapInitializer,
            new NullLoggerFactory(),
            plugInManager,
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;

        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        var miniGame = await gameContext.GetMiniGameAsync(miniGameDef, player).ConfigureAwait(false);
        Assert.That(miniGame.IsDisposed, Is.False);

        await gameContext.DisposeAsync().ConfigureAwait(false);

        Assert.That(miniGame.IsDisposed, Is.True);
        Assert.That(miniGame.State, Is.EqualTo(MiniGameState.Disposed));
    }

    /// <summary>
    /// Verifies that invoking the configuration change handler after <see cref="GameContext.StopPeriodicTasks"/>
    /// or disposal does not revive recovery ticks or throw <see cref="ObjectDisposedException"/>.
    /// </summary>
    [Test]
    public async ValueTask ConfigChangeAfterStopOrDisposeDoesNotReviveRecoveryOrThrowAsync()
    {
        var mediator = new SpyConfigurationChangeMediator();
        var contextProvider = new InMemoryPersistenceContextProvider();
        var persistenceContext = contextProvider.CreateNewContext();
        var gameConfig = CreateGameConfiguration(persistenceContext);
        var mapInitializer = new MapInitializer(
            gameConfig,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        var gameContext = new GameContext(
            gameConfig,
            contextProvider,
            mapInitializer,
            new NullLoggerFactory(),
            plugInManager,
            NullDropGenerator.Instance,
            mediator);

        gameContext.StopPeriodicTasks();
        gameConfig.RecoveryInterval = 10;
        Assert.DoesNotThrowAsync(async () => await mediator.InvokeLastGameConfigChangeAsync(gameConfig).ConfigureAwait(false));
        Assert.That(gameContext.ArePeriodicTasksStopped, Is.True);

        await gameContext.DisposeAsync().ConfigureAwait(false);

        Assert.DoesNotThrowAsync(async () => await mediator.InvokeLastGameConfigChangeAsync(gameConfig).ConfigureAwait(false));
        Assert.That(gameContext.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that <see cref="AsyncDisposable.DisposeAsync"/> awaits an in-flight periodic task loop
    /// and does not dispose shared <see cref="IPeriodicTaskPlugIn"/> instances owned by <see cref="PlugInManager"/>.
    /// </summary>
    [Test]
    public async ValueTask DisposeAsyncAwaitsInFlightPeriodicTaskAndPreservesSharedPlugInAsync()
    {
        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        var blockingPlugIn = new BlockingPeriodicTaskPlugIn();
        plugInManager.RegisterPlugInAtPlugInPoint<IPeriodicTaskPlugIn>(blockingPlugIn);

        var contextProvider = new InMemoryPersistenceContextProvider();
        var persistenceContext = contextProvider.CreateNewContext();
        var gameConfig = CreateGameConfiguration(persistenceContext);
        var mapInitializer = new MapInitializer(
            gameConfig,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var gameContext = new GameContext(
            gameConfig,
            contextProvider,
            mapInitializer,
            new NullLoggerFactory(),
            plugInManager,
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());

        await blockingPlugIn.Entered.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var disposeTask = gameContext.DisposeAsync().AsTask();
        Assert.That(disposeTask.IsCompleted, Is.False);

        blockingPlugIn.Release();
        await disposeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(gameContext.IsDisposed, Is.True);
        Assert.That(blockingPlugIn.WasDisposed, Is.False);
    }

    private static GameServer CreateGameServer(IConfigurationChangeMediator mediator)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var persistenceContext = contextProvider.CreateNewContext();
        var gameConfig = CreateGameConfiguration(persistenceContext);
        var serverConfig = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameServerConfiguration>();
        serverConfig.MaximumPlayers = 100;
        var serverDef = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameServerDefinition>();
        serverDef.ServerID = 1;
        serverDef.Description = "Test Game Server";
        serverDef.GameConfiguration = gameConfig;
        serverDef.ServerConfiguration = serverConfig;

        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        return new GameServer(
            serverDef,
            new Mock<IGuildServer>().Object,
            new Mock<IEventPublisher>().Object,
            new Mock<ILoginServer>().Object,
            contextProvider,
            new Mock<IFriendServer>().Object,
            new NullLoggerFactory(),
            plugInManager,
            mediator);
    }

    private static GameConfiguration CreateGameConfiguration(MUnique.OpenMU.Persistence.IContext persistenceContext)
    {
        var gameConfig = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        var mapDef = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        mapDef.Number = 0;
        mapDef.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(mapDef);
        gameConfig.MaximumPartySize = 5;
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);
        return gameConfig;
    }

    private sealed class SpyRegistration : IDisposable
    {
        public bool IsDisposed { get; private set; }

        public void Dispose() => this.IsDisposed = true;
    }

    private sealed class SpyConfigurationChangeMediator : IConfigurationChangeMediator
    {
        private Func<Action, GameConfiguration, GameContext, ValueTask>? _onGameConfigChange;

        private GameContext? _registeredContext;

        public SpyRegistration? LastRegistration { get; private set; }

        public IDisposable RegisterObject<TConfig, T>(
            TConfig config,
            T obj,
            Func<Action, TConfig, T, ValueTask>? onChange = null,
            Func<TConfig, T, ValueTask>? onDelete = null)
            where T : class
            where TConfig : class
        {
            if (obj is GameContext gameContext && onChange is Func<Action, GameConfiguration, GameContext, ValueTask> typed)
            {
                this._onGameConfigChange = typed;
                this._registeredContext = gameContext;
            }

            var registration = new SpyRegistration();
            this.LastRegistration = registration;
            return registration;
        }

        public IDisposable RegisterForNew<TConfig, T>(T obj, Func<TConfig, T, ValueTask> onNewConfig)
        {
            return new SpyRegistration();
        }

        public ValueTask InvokeLastGameConfigChangeAsync(GameConfiguration configuration)
        {
            if (this._onGameConfigChange is null || this._registeredContext is null)
            {
                throw new InvalidOperationException("No GameConfiguration change handler was registered.");
            }

            return this._onGameConfigChange(() => { }, configuration, this._registeredContext);
        }
    }

    // Intentionally omit [PlugIn] so PlugInManager assembly discovery in unrelated tests
    // never auto-activates this blocking test double.
    [Display(Name = "Blocking Periodic Task Test PlugIn")]
    [Guid("3A5B8D2C-7E4F-41A9-9C6D-2F1E8B4A7C90")]
    private sealed class BlockingPeriodicTaskPlugIn : IPeriodicTaskPlugIn, IDisposable
    {
        private readonly TaskCompletionSource _entered = new(TaskCreationOptions.RunContinuationsAsynchronously);

        private readonly TaskCompletionSource _release = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public Task Entered => this._entered.Task;

        public bool WasDisposed { get; private set; }

        public void Release() => this._release.TrySetResult();

        public void ForceStart()
        {
        }

        public async ValueTask ExecuteTaskAsync(GameContext gameContext)
        {
            this._entered.TrySetResult();
            await this._release.Task.ConfigureAwait(false);
        }

        public void Dispose() => this.WasDisposed = true;
    }
}

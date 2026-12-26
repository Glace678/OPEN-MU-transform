// <copyright file="BotNavigatorPersistenceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Offline;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.BasicModel;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using GameMapDefinition = MUnique.OpenMU.DataModel.Configuration.GameMapDefinition;

/// <summary>
/// Concurrency regression tests for <see cref="BotNavigator.TryPersistCurrentMapAsync"/>.
/// </summary>
[TestFixture]
public class BotNavigatorPersistenceTests
{
    /// <summary>
    /// Verifies that <see cref="BotNavigator.TryPersistCurrentMapAsync"/> waits until an active
    /// <see cref="Player.RunPersistenceExclusiveAsync(Func{ValueTask}, CancellationToken)"/> scope releases
    /// the persistence lock, never overlaps <see cref="IContext.GetByIdAsync{T}(Guid, CancellationToken)"/>
    /// with the holder, and assigns the context-tracked <see cref="GameMapDefinition"/> afterward.
    /// </summary>
    [Test]
    public async Task TryPersistCurrentMapAsync_BlocksUntilActiveExclusiveScopeReleases_AndNeverOverlapsAsync()
    {
        var mapId = Guid.NewGuid();
        var globalTargetMap = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = mapId,
            Number = 2,
            Name = "Devias",
        };
        var trackedTargetMap = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = mapId,
            Number = 2,
            Name = "Devias",
        };

        var persistence = new TrackingPersistenceProvider(mapId, trackedTargetMap);
        var player = await CreateBotPlayerAsync(persistence).ConfigureAwait(false);
        await using var navigator = new BotNavigator(player);

        var holderHasLock = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseHolder = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        // Model PeriodicSaveProgressPlugIn or OfflinePlayerMuHelper holding the player's persistence lock.
        var holderTask = Task.Run(() => player.RunPersistenceExclusiveAsync(async () =>
        {
            persistence.EnterExternalScope();
            try
            {
                holderHasLock.SetResult();
                await releaseHolder.Task.ConfigureAwait(false);
            }
            finally
            {
                persistence.ExitExternalScope();
            }
        }).AsTask());

        await holderHasLock.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Run navigator map persistence from an independent execution context (as the timer thread does).
        var persistTask = Task.Run(
            () => navigator.TryPersistCurrentMapAsync(globalTargetMap).AsTask());

        await Task.Delay(50).ConfigureAwait(false);
        Assert.That(persistTask.IsCompleted, Is.False, "Map persistence should wait while lock is held.");
        Assert.That(persistence.GetByIdCallCount, Is.EqualTo(0), "GetByIdAsync ran while lock was held.");
        Assert.That(player.SelectedCharacter!.CurrentMap, Is.Not.SameAs(trackedTargetMap));

        releaseHolder.SetResult();
        await holderTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await persistTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(persistence.OverlapDetected, Is.False, "GetByIdAsync overlapped with exclusive holder.");
        Assert.That(persistence.GetByIdCallCount, Is.EqualTo(1));
        Assert.That(player.SelectedCharacter.CurrentMap, Is.SameAs(trackedTargetMap));
        Assert.That(player.SelectedCharacter.CurrentMap, Is.Not.SameAs(globalTargetMap));
    }

    /// <summary>
    /// Verifies that calling <see cref="BotNavigator.TryPersistCurrentMapAsync"/> re-entrantly from
    /// within an already-held <see cref="Player.RunPersistenceExclusiveAsync(Func{ValueTask}, CancellationToken)"/>
    /// scope does not deadlock and updates <see cref="MUnique.OpenMU.DataModel.Entities.Character.CurrentMap"/>.
    /// </summary>
    [Test]
    public async Task TryPersistCurrentMapAsync_ReentrantFromExclusiveScope_DoesNotDeadlockAsync()
    {
        var mapId = Guid.NewGuid();
        var globalTargetMap = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = mapId,
            Number = 3,
            Name = "Noria",
        };
        var trackedTargetMap = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = mapId,
            Number = 3,
            Name = "Noria",
        };

        var persistence = new TrackingPersistenceProvider(mapId, trackedTargetMap);
        var player = await CreateBotPlayerAsync(persistence).ConfigureAwait(false);
        await using var navigator = new BotNavigator(player);

        var runTask = player.RunPersistenceExclusiveAsync(async () =>
        {
            await navigator.TryPersistCurrentMapAsync(globalTargetMap).ConfigureAwait(false);
        }).AsTask();

        await runTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(persistence.GetByIdCallCount, Is.EqualTo(1));
        Assert.That(player.SelectedCharacter!.CurrentMap, Is.SameAs(trackedTargetMap));
    }

    /// <summary>
    /// Verifies that cancelling <see cref="BotNavigator.TryPersistCurrentMapAsync"/> while it is waiting
    /// for the persistence lock exits cleanly without throwing or querying the persistence context.
    /// </summary>
    [Test]
    public async Task TryPersistCurrentMapAsync_WhenCancelledWhileWaitingForLock_ExitsCleanlyAsync()
    {
        var mapId = Guid.NewGuid();
        var globalTargetMap = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = mapId,
            Number = 4,
            Name = "LostTower",
        };
        var trackedTargetMap = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = mapId,
            Number = 4,
            Name = "LostTower",
        };

        var persistence = new TrackingPersistenceProvider(mapId, trackedTargetMap);
        var player = await CreateBotPlayerAsync(persistence).ConfigureAwait(false);
        var originalMap = player.SelectedCharacter!.CurrentMap;
        await using var navigator = new BotNavigator(player);

        var holderHasLock = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseHolder = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        var holderTask = Task.Run(() => player.RunPersistenceExclusiveAsync(async () =>
        {
            holderHasLock.SetResult();
            await releaseHolder.Task.ConfigureAwait(false);
        }).AsTask());

        await holderHasLock.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        using var cts = new CancellationTokenSource();
        var persistTask = Task.Run(
            () => navigator.TryPersistCurrentMapAsync(globalTargetMap, cts.Token).AsTask());

        await Task.Delay(50).ConfigureAwait(false);
        Assert.That(persistTask.IsCompleted, Is.False);

        await cts.CancelAsync().ConfigureAwait(false);

        // Must exit quietly while the holder still owns the lock, without throwing OperationCanceledException.
        await persistTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        releaseHolder.SetResult();
        await holderTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(persistence.GetByIdCallCount, Is.EqualTo(0));
        Assert.That(player.SelectedCharacter.CurrentMap, Is.SameAs(originalMap));
    }

    private static async ValueTask<OfflinePlayer> CreateBotPlayerAsync(TrackingPersistenceProvider persistence)
    {
        var context = persistence.CreateNewContext();
        var gameConfig = context.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        var initialMap = context.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        initialMap.Number = 0;
        initialMap.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(initialMap);
        gameConfig.MaximumPartySize = 5;
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);

        var mapInitializer = new MapInitializer(
            gameConfig,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        var gameContext = new GameContext(
            gameConfig,
            persistence,
            mapInitializer,
            new NullLoggerFactory(),
            plugInManager,
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;

        return await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(gameContext).ConfigureAwait(false);
    }

    private sealed class TrackingPersistenceProvider : IPersistenceContextProvider
    {
        private readonly InMemoryPersistenceContextProvider _inner = new();
        private readonly Guid _trackedMapId;
        private readonly GameMapDefinition _trackedMap;
        private int _externalScopeActive;
        private int _getByIdCallCount;
        private int _overlapDetected;

        public TrackingPersistenceProvider(Guid trackedMapId, GameMapDefinition trackedMap)
        {
            this._trackedMapId = trackedMapId;
            this._trackedMap = trackedMap;
        }

        public IRepositoryProvider RepositoryProvider => this._inner.RepositoryProvider;

        public int GetByIdCallCount => Volatile.Read(ref this._getByIdCallCount);

        public bool OverlapDetected => Volatile.Read(ref this._overlapDetected) != 0;

        public void EnterExternalScope() => Interlocked.Increment(ref this._externalScopeActive);

        public void ExitExternalScope() => Interlocked.Decrement(ref this._externalScopeActive);

        public IContext CreateNewContext() => this._inner.CreateNewContext();

        public IContext CreateNewContext(MUnique.OpenMU.DataModel.Configuration.GameConfiguration gameConfiguration)
            => this._inner.CreateNewContext(gameConfiguration);

        public IConfigurationContext CreateNewConfigurationContext()
            => this._inner.CreateNewConfigurationContext();

        public IContext CreateNewTradeContext() => this._inner.CreateNewTradeContext();

        public IPlayerContext CreateNewPlayerContext(
            MUnique.OpenMU.DataModel.Configuration.GameConfiguration gameConfiguration)
            => new TrackingPlayerContext(this, (InMemoryRepositoryProvider)this._inner.RepositoryProvider);

        public IFriendServerContext CreateNewFriendServerContext()
            => this._inner.CreateNewFriendServerContext();

        public IGuildServerContext CreateNewGuildContext()
            => this._inner.CreateNewGuildContext();

        public IContext CreateNewTypedContext(
            Type editType,
            bool useCache,
            MUnique.OpenMU.DataModel.Configuration.GameConfiguration? gameConfiguration = null)
            => this._inner.CreateNewTypedContext(editType, useCache, gameConfiguration);

        internal Task<T?> OnGetByIdAsync<T>(Guid id, CancellationToken cancellationToken)
            where T : class
        {
            cancellationToken.ThrowIfCancellationRequested();
            Interlocked.Increment(ref this._getByIdCallCount);
            if (Volatile.Read(ref this._externalScopeActive) > 0)
            {
                Volatile.Write(ref this._overlapDetected, 1);
            }

            if (typeof(T) == typeof(GameMapDefinition) && id == this._trackedMapId)
            {
                return Task.FromResult<T?>(this._trackedMap as T);
            }

            return Task.FromResult<T?>(null);
        }
    }

    private sealed class TrackingPlayerContext(
        TrackingPersistenceProvider owner,
        InMemoryRepositoryProvider provider) : PlayerInMemoryContext(provider), IPlayerContext
    {
        async Task<T?> IContext.GetByIdAsync<T>(Guid id, CancellationToken cancellationToken)
            where T : class
        {
            var tracked = await owner.OnGetByIdAsync<T>(id, cancellationToken).ConfigureAwait(false);
            if (tracked is not null)
            {
                return tracked;
            }

            return await this.GetByIdAsync<T>(id, cancellationToken).ConfigureAwait(false);
        }
    }
}

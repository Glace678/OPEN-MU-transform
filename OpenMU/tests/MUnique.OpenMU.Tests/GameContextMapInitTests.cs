// <copyright file="GameContextMapInitTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Deterministic concurrency and rollback tests for <see cref="GameContext"/> map and mini-game initialization.
/// </summary>
[TestFixture]
public class GameContextMapInitTests
{
    /// <summary>
    /// Verifies that a concurrent caller waits until <see cref="IMapInitializer.InitializeStateAsync"/> completes
    /// and receives the same initialized <see cref="GameMap"/> instance.
    /// </summary>
    [Test]
    public async Task GetMapAsync_ConcurrentCallersForSameMap_WaitForInitializeStateAndShareInstanceAsync()
    {
        var initEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseInit = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var initCompletedCount = 0;

        var initializer = new ControlledMapInitializer(async _ =>
        {
            initEntered.TrySetResult();
            await releaseInit.Task.ConfigureAwait(false);
            Interlocked.Increment(ref initCompletedCount);
        });

        await using var gameContext = CreateGameContext(initializer, mapCount: 1);
        var createdEvents = 0;
        gameContext.GameMapCreated += (_, _) => Interlocked.Increment(ref createdEvents);

        var caller1 = gameContext.GetMapAsync(0).AsTask();
        await initEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(await gameContext.GetMapAsync(0, createIfNotExists: false).ConfigureAwait(false), Is.Null);
        Assert.That((await gameContext.GetMapsAsync().ConfigureAwait(false)).ToList(), Is.Empty);

        var caller2 = gameContext.GetMapAsync(0).AsTask();
        await Task.Yield();
        Assert.That(caller2.IsCompleted, Is.False);

        releaseInit.SetResult();

        var map2 = await caller2.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var initCompletedCountAtT2 = Volatile.Read(ref initCompletedCount);
        var map1 = await caller1.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(initCompletedCountAtT2, Is.EqualTo(1));
        Assert.That(map1, Is.Not.Null);
        Assert.That(map2, Is.SameAs(map1));
        Assert.That(initializer.GetCreateCount(0), Is.EqualTo(1));
        Assert.That(initializer.InitializeCalls, Is.EqualTo(1));
        Assert.That(createdEvents, Is.EqualTo(1));
        Assert.That((await gameContext.GetMapsAsync().ConfigureAwait(false)).ToList(), Is.EqualTo(new[] { map1 }));
    }

    /// <summary>
    /// Verifies that when <see cref="IMapInitializer.InitializeStateAsync"/> throws, concurrent callers observe the
    /// failure, the unpublished map's <see cref="MapAiScheduler"/> is stopped, and a subsequent retry creates one
    /// clean instance without split-brain.
    /// </summary>
    [Test]
    public async Task GetMapAsync_WhenInitializeStateThrows_StopsAiSchedulerFailsConcurrentCallersAndRetriesCleanlyAsync()
    {
        var initEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseInit = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var attempt = 0;
        GameMap? failedMap = null;
        MapAiScheduler.Registration? scheduledTick = null;

        var initializer = new ControlledMapInitializer(async map =>
        {
            if (Interlocked.Increment(ref attempt) == 1)
            {
                failedMap = map;
                scheduledTick = map.AiScheduler.Schedule(1, TimeSpan.FromMinutes(1), _ => ValueTask.CompletedTask);
                initEntered.TrySetResult();
                await releaseInit.Task.ConfigureAwait(false);
                throw new InvalidOperationException("Simulated map initialization failure.");
            }
        });

        await using var gameContext = CreateGameContext(initializer, mapCount: 1);

        var caller1 = gameContext.GetMapAsync(0).AsTask();
        await initEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var caller2 = gameContext.GetMapAsync(0).AsTask();

        releaseInit.SetResult();

        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await caller1.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));
        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await caller2.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));

        Assert.That(failedMap, Is.Not.Null);
        Assert.That(scheduledTick, Is.Not.Null);
        Assert.That(scheduledTick!.Stopped, Is.True);
        Assert.That(scheduledTick.Token.IsCancellationRequested, Is.True);
        Assert.That((await gameContext.GetMapsAsync().ConfigureAwait(false)).ToList(), Is.Empty);

        var map3 = await gameContext.GetMapAsync(0).ConfigureAwait(false);
        var map4 = await gameContext.GetMapAsync(0).ConfigureAwait(false);

        Assert.That(map3, Is.Not.Null);
        Assert.That(map3, Is.Not.SameAs(failedMap));
        Assert.That(map4, Is.SameAs(map3));
        Assert.That(initializer.GetCreateCount(0), Is.EqualTo(2));
    }

    /// <summary>
    /// Verifies that a concurrent <see cref="GameContext.GetMiniGameAsync"/> failure disposes the unpublished
    /// <see cref="MiniGameContext"/> without exposing it to any caller, and allows a clean retry.
    /// </summary>
    [Test]
    public async Task GetMiniGameAsync_WhenInitializeStateThrows_NeverExposesDisposedContextAndAllowsRetryAsync()
    {
        var initEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseInit = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var attempt = 0;

        var initializer = new ControlledMapInitializer(async _ =>
        {
            if (Interlocked.Increment(ref attempt) == 1)
            {
                initEntered.TrySetResult();
                await releaseInit.Task.ConfigureAwait(false);
                throw new InvalidOperationException("Simulated mini-game initialization failure.");
            }
        });

        await using var gameContext = CreateGameContext(initializer, mapCount: 1);
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var miniGameDef = CreateMiniGameDefinition(gameContext.Configuration.Maps.First());

        var caller1 = gameContext.GetMiniGameAsync(miniGameDef, player).AsTask();
        await initEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var caller2 = gameContext.GetMiniGameAsync(miniGameDef, player).AsTask();

        Assert.That((await gameContext.GetMapsAsync().ConfigureAwait(false)).ToList(), Is.Empty);

        releaseInit.SetResult();

        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await caller1.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));
        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await caller2.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));
        Assert.That((await gameContext.GetMapsAsync().ConfigureAwait(false)).ToList(), Is.Empty);

        var activeMiniGame = await gameContext.GetMiniGameAsync(miniGameDef, player).ConfigureAwait(false);
        try
        {
            Assert.That(activeMiniGame.IsDisposed, Is.False);
            Assert.That(activeMiniGame.IsDisposing, Is.False);
            Assert.That(
                await gameContext.GetMiniGameAsync(miniGameDef, player).ConfigureAwait(false),
                Is.SameAs(activeMiniGame));
        }
        finally
        {
            await gameContext.RemoveMiniGameAsync(activeMiniGame).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies that callers requesting different map IDs initialize concurrently without global lock contention.
    /// </summary>
    [Test]
    public async Task GetMapAsync_DifferentMapIds_InitializeInParallelAsync()
    {
        var map0Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var map1Entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseBoth = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        var initializer = new ControlledMapInitializer(async map =>
        {
            if (map.MapId == 0)
            {
                map0Entered.TrySetResult();
            }
            else if (map.MapId == 1)
            {
                map1Entered.TrySetResult();
            }

            await releaseBoth.Task.ConfigureAwait(false);
        });

        await using var gameContext = CreateGameContext(initializer, mapCount: 2);

        var task0 = gameContext.GetMapAsync(0).AsTask();
        var task1 = gameContext.GetMapAsync(1).AsTask();

        await Task.WhenAll(map0Entered.Task, map1Entered.Task)
            .WaitAsync(TimeSpan.FromSeconds(5))
            .ConfigureAwait(false);

        releaseBoth.SetResult();

        var results = await Task.WhenAll(task0, task1).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(results[0], Is.Not.Null);
        Assert.That(results[1], Is.Not.Null);
        Assert.That(results[0], Is.Not.SameAs(results[1]));
    }

    /// <summary>
    /// Stress-tests concurrent reads and insertions across many maps to verify zero dictionary concurrency errors
    /// and a single unique <see cref="GameMap"/> instance per map ID.
    /// </summary>
    [Test]
    public async Task GetMapAsync_ConcurrentStressReadsAndInserts_HasNoExceptionsOrSplitBrainAsync()
    {
        const int mapCount = 32;
        const int workerCount = 16;

        var initializer = new ControlledMapInitializer(async _ => await Task.Yield());
        await using var gameContext = CreateGameContext(initializer, mapCount);
        var observedByMapId = new ConcurrentDictionary<ushort, GameMap>();

        var workers = Enumerable.Range(0, workerCount).Select(workerIndex => Task.Run(async () =>
        {
            for (var round = 0; round < 3; round++)
            {
                for (ushort i = 0; i < mapCount; i++)
                {
                    var mapId = (ushort)((i + workerIndex) % mapCount);
                    _ = await gameContext.GetMapAsync(mapId, createIfNotExists: false).ConfigureAwait(false);
                    var map = await gameContext.GetMapAsync(mapId).ConfigureAwait(false);
                    Assert.That(map, Is.Not.Null);

                    var canonical = observedByMapId.GetOrAdd(mapId, map!);
                    Assert.That(map, Is.SameAs(canonical));
                }

                _ = await gameContext.GetMapsAsync().ConfigureAwait(false);
            }
        }));

        await Task.WhenAll(workers).ConfigureAwait(false);

        Assert.That(observedByMapId.Count, Is.EqualTo(mapCount));
        for (ushort mapId = 0; mapId < mapCount; mapId++)
        {
            Assert.That(initializer.GetCreateCount(mapId), Is.EqualTo(1));
        }
    }

    private static GameContext CreateGameContext(IMapInitializer mapInitializer, int mapCount)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var context = contextProvider.CreateNewContext();
        var gameConfig = context.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        gameConfig.MaximumPartySize = 5;
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);

        for (short i = 0; i < mapCount; i++)
        {
            var mapDef = context.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
            mapDef.Number = i;
            mapDef.TerrainData = new byte[ushort.MaxValue + 3];
            gameConfig.Maps.Add(mapDef);
        }

        var plugInManager = new PlugInManager([], new NullLoggerFactory(), null, null);
        return new GameContext(
            gameConfig,
            contextProvider,
            mapInitializer,
            new NullLoggerFactory(),
            plugInManager,
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
    }

    private static MiniGameDefinition CreateMiniGameDefinition(GameMapDefinition mapDefinition)
    {
        return new MUnique.OpenMU.Persistence.BasicModel.MiniGameDefinition
        {
            Name = "TestMiniGame",
            Type = MiniGameType.Undefined,
            GameLevel = 1,
            MapCreationPolicy = MiniGameMapCreationPolicy.Shared,
            Entrance = new MUnique.OpenMU.Persistence.BasicModel.ExitGate { Map = mapDefinition },
            EnterDuration = TimeSpan.FromMinutes(5),
            GameDuration = TimeSpan.FromMinutes(10),
            ExitDuration = TimeSpan.FromMinutes(1),
            MaximumPlayerCount = 10,
        };
    }

    private sealed class ControlledMapInitializer : IMapInitializer
    {
        private readonly Func<GameMap, Task> _onInitializeStateAsync;
        private readonly ConcurrentDictionary<ushort, int> _createCounts = new();
        private int _initializeCalls;

        public ControlledMapInitializer(Func<GameMap, Task> onInitializeStateAsync)
        {
            this._onInitializeStateAsync = onInitializeStateAsync;
        }

        public int InitializeCalls => Volatile.Read(ref this._initializeCalls);

        public int GetCreateCount(ushort mapId) => this._createCounts.GetValueOrDefault(mapId);

        public GameMap? CreateGameMap(ushort mapNumber)
        {
            this._createCounts.AddOrUpdate(mapNumber, 1, static (_, count) => count + 1);
            var definition = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
            {
                Number = (short)mapNumber,
                TerrainData = new byte[ushort.MaxValue + 3],
            };
            return new GameMap(definition, TimeSpan.FromMinutes(1), 8);
        }

        public GameMap CreateGameMap(GameMapDefinition mapDefinition)
        {
            var mapNumber = (ushort)mapDefinition.Number;
            this._createCounts.AddOrUpdate(mapNumber, 1, static (_, count) => count + 1);
            return new GameMap(mapDefinition, TimeSpan.FromMinutes(1), 8);
        }

        public async ValueTask InitializeStateAsync(GameMap createdMap)
        {
            Interlocked.Increment(ref this._initializeCalls);
            await this._onInitializeStateAsync(createdMap).ConfigureAwait(false);
        }

        public ValueTask<NonPlayerCharacter?> InitializeSpawnAsync(
            int spawnIndex,
            GameMap gameMap,
            MonsterSpawnArea spawnArea,
            IEventStateProvider? eventStateProvider = null,
            IDropGenerator? dropGenerator = null)
        {
            return ValueTask.FromResult<NonPlayerCharacter?>(null);
        }

        public ValueTask InitializeNpcsOnEventStartAsync(GameMap createdMap, IEventStateProvider eventStateProvider)
        {
            return ValueTask.CompletedTask;
        }

        public ValueTask InitializeNpcsOnWaveStartAsync(
            GameMap createdMap,
            IEventStateProvider eventStateProvider,
            byte waveNumber)
        {
            return ValueTask.CompletedTask;
        }
    }
}

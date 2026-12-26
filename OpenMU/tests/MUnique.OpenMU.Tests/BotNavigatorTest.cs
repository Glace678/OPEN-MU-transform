// <copyright file="BotNavigatorTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.Resets;
using MUnique.OpenMU.Pathfinding;
using NUnit.Framework;

/// <summary>
/// Regression tests for <see cref="BotNavigator"/> shutdown synchronization, leader settle timing,
/// map-scoped state invalidation, live terrain validation, and accepted walk step cursor advancement.
/// </summary>
[TestFixture]
public class BotNavigatorTest
{
    private const int FixedSeed = 20260303;

    private IGameContext _gameContext = null!;

    /// <summary>
    /// Sets up a fresh game context before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._gameContext = GameContextTestHelper.CreateGameContext();
    }

    /// <summary>
    /// Verifies that <see cref="AsyncDisposable.DisposeAsync"/> waits for an in-flight tick to finish before returning.
    /// </summary>
    [Test]
    public async Task DisposeAsync_DuringActiveTick_WaitsUntilTickCompletesAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);

        var tickEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tokenCancelled = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseTick = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tickCompleted = false;

        var navigator = new BotNavigator(
            bot,
            clock,
            async cancellationToken =>
            {
                using var registration = cancellationToken.Register(() => tokenCancelled.TrySetResult());
                tickEntered.TrySetResult();
                await releaseTick.Task.ConfigureAwait(false);
                tickCompleted = true;
            });

        navigator.Start();

        await AdvanceUntilCompletedAsync(clock, tickEntered.Task).ConfigureAwait(false);

        var disposeTask = navigator.DisposeAsync().AsTask();
        await tokenCancelled.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.Yield();

        Assert.That(disposeTask.IsCompleted, Is.False, "DisposeAsync must wait for the active tick to finish.");
        Assert.That(tickCompleted, Is.False);

        releaseTick.SetResult();
        await disposeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(tickCompleted, Is.True);
        Assert.That(navigator.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that disposing before <see cref="BotNavigator.Start"/>, repeated
    /// <see cref="AsyncDisposable.DisposeAsync"/> calls, and synchronous <see cref="Disposable.Dispose()"/> after
    /// <see cref="AsyncDisposable.DisposeAsync"/> are idempotent and throw no <see cref="ObjectDisposedException"/>.
    /// </summary>
    [Test]
    public async Task DisposeAsync_BeforeStart_AndRepeatedCalls_DoNotThrowAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);

        var navigator = new BotNavigator(bot, clock);

        await navigator.DisposeAsync().ConfigureAwait(false);
        await navigator.DisposeAsync().ConfigureAwait(false);
        navigator.Dispose();
        navigator.Start();

        Assert.That(navigator.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that repeated <see cref="AsyncDisposable.DisposeAsync"/> and synchronous
    /// <see cref="Disposable.Dispose()"/> after starting throw no <see cref="ObjectDisposedException"/>.
    /// </summary>
    [Test]
    public async Task DisposeAsync_AfterStart_RepeatedAndSyncDispose_DoNotThrowAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);

        var navigator = new BotNavigator(bot, clock);
        navigator.Start();

        await navigator.DisposeAsync().ConfigureAwait(false);
        await navigator.DisposeAsync().ConfigureAwait(false);
        navigator.Dispose();

        Assert.That(navigator.IsDisposed, Is.True);
    }

    /// <summary>
    /// Verifies that a leader's first visit to Lorencia (map number 0) waits the full 20-second settle delay.
    /// </summary>
    [Test]
    public async Task HasLeaderSettled_FirstVisitToLorencia_WaitsTwentySecondsAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);
        await using var navigator = new BotNavigator(bot, clock);

        var leader = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        Assert.That(leader.CurrentMap?.Definition.Number, Is.EqualTo((short)0));

        Assert.That(navigator.HasLeaderSettled(leader), Is.False);

        clock.Advance(TimeSpan.FromSeconds(19));
        Assert.That(navigator.HasLeaderSettled(leader), Is.False);

        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(navigator.HasLeaderSettled(leader), Is.True);
    }

    /// <summary>
    /// Verifies that a leader with a null current map returns false without overwriting the tracked leader map.
    /// </summary>
    [Test]
    public async Task HasLeaderSettled_NullCurrentMap_ReturnsFalseWithoutOverwritingLeaderMapAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var clock = new ManualVirtualTimeProvider();
        await using var bot = new BotPlayer(gameContext);
        await using var navigator = new BotNavigator(bot, clock);

        await using var leaderWithoutMap = new Player(gameContext);
        var leaderOnLorencia = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        Assert.That(leaderWithoutMap.CurrentMap, Is.Null);
        Assert.That(leaderOnLorencia.CurrentMap?.Definition.Number, Is.EqualTo((short)0));

        Assert.That(navigator.HasLeaderSettled(leaderWithoutMap), Is.False);
        Assert.That(navigator.HasLeaderSettled(leaderOnLorencia), Is.False);

        clock.Advance(TimeSpan.FromSeconds(20));
        Assert.That(navigator.HasLeaderSettled(leaderOnLorencia), Is.True);

        Assert.That(navigator.HasLeaderSettled(leaderWithoutMap), Is.False);
        Assert.That(navigator.HasLeaderSettled(leaderOnLorencia), Is.True);
    }

    private static async ValueTask AdvanceUntilCompletedAsync(ManualVirtualTimeProvider clock, Task signal)
    {
        for (var step = 0; step < 20 && !signal.IsCompleted; step++)
        {
            await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(500), TimeSpan.FromMilliseconds(250))
                .ConfigureAwait(false);
        }

        await signal.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that an external map transition clears destination, travel path,
    /// shopping target, and buff target on the next <see cref="BotNavigator.EvaluateAsync"/> tick.
    /// </summary>
    [Test]
    public async ValueTask ExternalMapTransitionClearsDestinationTravelPathAndErrandTargetsAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var mapA = player.CurrentMap!;
        var mapB = CreateWalkableMap(number: 2);
        await using var navigator = new BotNavigator(player);

        Assert.That(
            await navigator.TravelTowardAsync(mapA, new Point(32, 20), CancellationToken.None).ConfigureAwait(false),
            Is.True);
        await player.StopWalkingAsync().ConfigureAwait(false);
        navigator.SetMapScopedStateForTest(
            mapA,
            destination: new Point(32, 20),
            shoppingTarget: new Point(40, 40),
            buffTarget: new Point(45, 45));

        player.CurrentMap = mapB;
        player.Position = new Point(15, 15);

        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);

        Assert.That(navigator.NavigationMap, Is.SameAs(mapB));
        Assert.That(navigator.HasDestination, Is.False);
        Assert.That(navigator.TravelPath, Is.Null);
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(0));
        Assert.That(navigator.ShoppingTarget, Is.Null);
        Assert.That(navigator.BuffTarget, Is.Null);
        Assert.That(player.IsOnShoppingTrip, Is.False);
        Assert.That(player.IsOnBuffTrip, Is.False);
        Assert.That(player.IsWalking, Is.False);
    }

    /// <summary>
    /// Verifies that <see cref="BotNavigator.TravelTowardAsync"/> rejects a stale map reference
    /// and clears map-bound state without starting a cross-map walk.
    /// </summary>
    [Test]
    public async ValueTask TravelTowardRejectsStaleMapAndClearsStateAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var mapA = player.CurrentMap!;
        var mapB = CreateWalkableMap(number: 3);
        await using var navigator = new BotNavigator(player);

        Assert.That(
            await navigator.TravelTowardAsync(mapA, new Point(32, 20), CancellationToken.None).ConfigureAwait(false),
            Is.True);
        await player.StopWalkingAsync().ConfigureAwait(false);
        navigator.SetMapScopedStateForTest(
            mapA,
            destination: new Point(32, 20),
            shoppingTarget: new Point(30, 30),
            buffTarget: new Point(35, 35));

        player.CurrentMap = mapB;
        player.Position = new Point(60, 60);

        var result = await navigator.TravelTowardAsync(mapA, new Point(32, 20), CancellationToken.None)
            .ConfigureAwait(false);

        Assert.That(result, Is.False);
        Assert.That(navigator.NavigationMap, Is.SameAs(mapB));
        Assert.That(navigator.HasDestination, Is.False);
        Assert.That(navigator.TravelPath, Is.Null);
        Assert.That(navigator.ShoppingTarget, Is.Null);
        Assert.That(navigator.BuffTarget, Is.Null);
        Assert.That(player.IsWalking, Is.False);
    }

    /// <summary>
    /// Verifies that if a bot changes maps while awaiting <see cref="BotNavigator.TravelPathFinderPool"/>,
    /// <see cref="BotNavigator.TravelTowardAsync"/> aborts and clears map-bound state without walking.
    /// </summary>
    [Test]
    public async ValueTask TravelTowardAbortsWhenMapChangesWhileAwaitingPathFinderPoolAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var mapA = player.CurrentMap!;
        var mapB = CreateWalkableMap(number: 4);
        await using var navigator = new BotNavigator(player);

        var heldPermits = 0;
        while (BotNavigator.TravelPathFinderPool.Wait(0))
        {
            heldPermits++;
        }

        try
        {
            var travelTask = navigator.TravelTowardAsync(mapA, new Point(32, 20), CancellationToken.None).AsTask();
            Assert.That(travelTask.IsCompleted, Is.False);

            player.CurrentMap = mapB;
            player.Position = new Point(50, 50);

            BotNavigator.TravelPathFinderPool.Release(heldPermits);
            heldPermits = 0;

            var result = await travelTask.ConfigureAwait(false);
            Assert.That(result, Is.False);
            Assert.That(navigator.NavigationMap, Is.SameAs(mapB));
            Assert.That(navigator.TravelPath, Is.Null);
            Assert.That(player.IsWalking, Is.False);
        }
        finally
        {
            if (heldPermits > 0)
            {
                BotNavigator.TravelPathFinderPool.Release(heldPermits);
            }
        }
    }

    /// <summary>
    /// Verifies that <see cref="BotNavigator.TryResetCharacterAsync"/> clears shopping and buff
    /// errand targets and flags alongside destination and cached travel path.
    /// </summary>
    [Test]
    public async ValueTask CharacterResetClearsDestinationTravelPathShoppingAndBuffStateAsync()
    {
        var plainPlayer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var resetConfig = new ResetConfiguration
        {
            RequiredLevel = 400,
            LevelAfterReset = 10,
            MoveHome = false,
            LogOut = false,
        };
        plainPlayer.GameContext.FeaturePlugIns.AddPlugIn(
            new ResetFeaturePlugIn { Configuration = resetConfig },
            true);

        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20), plainPlayer.GameContext)
            .ConfigureAwait(false);
        var map = player.CurrentMap!;
        player.Attributes![Stats.Level] = 400;

        await using var navigator = new BotNavigator(player);
        Assert.That(
            await navigator.TravelTowardAsync(map, new Point(32, 20), CancellationToken.None).ConfigureAwait(false),
            Is.True);
        await player.StopWalkingAsync().ConfigureAwait(false);
        navigator.SetMapScopedStateForTest(
            map,
            destination: new Point(32, 20),
            shoppingTarget: new Point(25, 25),
            buffTarget: new Point(28, 28));
        navigator.ResetDueAtUtc = DateTime.UtcNow.AddSeconds(-1);

        var resetQueued = await navigator.TryResetCharacterAsync().ConfigureAwait(false);

        Assert.That(resetQueued, Is.True);
        Assert.That(navigator.NavigationMap, Is.Null);
        Assert.That(navigator.HasDestination, Is.False);
        Assert.That(navigator.TravelPath, Is.Null);
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(0));
        Assert.That(navigator.ShoppingTarget, Is.Null);
        Assert.That(navigator.BuffTarget, Is.Null);
        Assert.That(player.IsOnShoppingTrip, Is.False);
        Assert.That(player.IsOnBuffTrip, Is.False);
    }

    /// <summary>
    /// Verifies that shopping, buff trips, and queued NPC actions refuse to walk or interact
    /// when the player's current map no longer matches the captured map.
    /// </summary>
    [Test]
    public async ValueTask ShoppingAndBuffTripsAndQueuedNpcActionsIgnoreStaleMapAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var mapA = player.CurrentMap!;
        var mapB = CreateWalkableMap(number: 5);
        var buffNpcDef = this.ConfigureBuffNpcOnMap(mapA, new Point(21, 20), out var buffEffect);
        Assert.That(BotBuffHandler.TryGetApplicableBuff(player)?.Npc, Is.SameAs(buffNpcDef));

        await using var navigator = new BotNavigator(player);
        navigator.SetMapScopedStateForTest(
            mapA,
            shoppingTarget: new Point(21, 20),
            buffTarget: new Point(21, 20));

        player.CurrentMap = mapB;
        player.Position = new Point(20, 20);

        Assert.That(
            await navigator.TryShoppingAsync(mapA, inSafezone: false, CancellationToken.None).ConfigureAwait(false),
            Is.False);
        Assert.That(navigator.ShoppingTarget, Is.Null);
        Assert.That(player.IsOnShoppingTrip, Is.False);
        Assert.That(player.IsWalking, Is.False);

        navigator.SetMapScopedStateForTest(mapA, buffTarget: new Point(21, 20));
        Assert.That(
            await navigator.TryBuffTripAsync(mapA, inSafezone: false, CancellationToken.None).ConfigureAwait(false),
            Is.False);
        Assert.That(navigator.BuffTarget, Is.Null);
        Assert.That(player.IsOnBuffTrip, Is.False);
        Assert.That(player.IsWalking, Is.False);

        await navigator.TradeAndUpgradeAsync(mapA, new Point(21, 20)).ConfigureAwait(false);
        await navigator.ClaimBuffAsync(mapA, new Point(21, 20)).ConfigureAwait(false);
        Assert.That(BotBuffHandler.HasEffect(player, buffEffect), Is.False);
    }

    /// <summary>
    /// Verifies that when dynamic terrain blocks an upcoming tile in both WalkMap and AIgrid,
    /// <see cref="BotNavigator.TravelTowardAsync"/> discards the cached route and replans around it.
    /// </summary>
    [Test]
    public async ValueTask CachedRouteReplansImmediatelyWhenUpcomingTileTurnsBlockedAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var map = player.CurrentMap!;
        var destination = new Point(32, 20);
        await using var navigator = new BotNavigator(player);

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        var initialPath = navigator.TravelPath!;
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(3));

        await player.StopWalkingAsync().ConfigureAwait(false);
        player.Position = initialPath[2].Point;

        var blockedTile = initialPath[4].Point;
        map.Terrain.WalkMap[blockedTile.X, blockedTile.Y] = false;
        map.Terrain.UpdateAiGridValue(blockedTile.X, blockedTile.Y);

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);

        var replannedPath = navigator.TravelPath!;
        Assert.That(replannedPath, Is.Not.SameAs(initialPath));
        Assert.That(replannedPath.Any(node => node.Point == blockedTile), Is.False);
        Assert.That(navigator.TravelPathIndex, Is.GreaterThan(0));
    }

    /// <summary>
    /// Verifies that blocking an upcoming cached tile in either WalkMap or AIgrid alone
    /// invalidates the cached route on the next hop.
    /// </summary>
    [TestCase(true, false)]
    [TestCase(false, true)]
    public async ValueTask CachedRouteInvalidatesWhenEitherWalkMapOrAiGridBlocksNextHopAsync(
        bool blockWalkMap, bool blockAiGrid)
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var map = player.CurrentMap!;
        var destination = new Point(32, 20);
        await using var navigator = new BotNavigator(player);

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        var initialPath = navigator.TravelPath!;
        await player.StopWalkingAsync().ConfigureAwait(false);
        player.Position = initialPath[2].Point;

        var blockedTile = initialPath[3].Point;
        if (blockWalkMap)
        {
            map.Terrain.WalkMap[blockedTile.X, blockedTile.Y] = false;
        }

        if (blockAiGrid)
        {
            map.Terrain.AIgrid[blockedTile.X, blockedTile.Y] = 0;
        }

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        Assert.That(navigator.TravelPath, Is.Not.SameAs(initialPath));
    }

    /// <summary>
    /// Verifies that a safezone-flagged AIgrid tile with zero movement cost (<c>0b1000_0000</c>)
    /// invalidates the cached travel route rather than passing a raw non-zero check.
    /// </summary>
    [Test]
    public async ValueTask CachedRouteInvalidatesWhenSafezoneAiGridTileHasZeroCostAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var map = player.CurrentMap!;
        var destination = new Point(32, 20);
        await using var navigator = new BotNavigator(player);

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        var initialPath = navigator.TravelPath!;
        await player.StopWalkingAsync().ConfigureAwait(false);
        player.Position = initialPath[2].Point;

        var blockedTile = initialPath[3].Point;
        map.Terrain.AIgrid[blockedTile.X, blockedTile.Y] = 0b1000_0000;

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        var replannedPath = navigator.TravelPath!;
        Assert.That(replannedPath, Is.Not.SameAs(initialPath));
        Assert.That(replannedPath.Any(node => node.Point == blockedTile), Is.False);
    }

    /// <summary>
    /// Verifies that frozen, stunned, asleep, or teleporting states reject walks with 0 accepted
    /// steps, keeping the cached route and <see cref="BotNavigator.TravelPathIndex"/> intact.
    /// </summary>
    [TestCase("Frozen")]
    [TestCase("Stunned")]
    [TestCase("Asleep")]
    [TestCase("Teleporting")]
    public async ValueTask ZeroStepRejectionKeepsTravelPathIndexUnchangedAndReusesCacheAsync(string reason)
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var map = player.CurrentMap!;
        var destination = new Point(32, 20);
        await using var navigator = new BotNavigator(player);

        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        var initialPath = navigator.TravelPath!;
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(3));

        await player.StopWalkingAsync().ConfigureAwait(false);
        player.Position = initialPath[2].Point;

        var blocker = ApplyMovementBlocker(player, reason);
        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        Assert.That(navigator.TravelPath, Is.SameAs(initialPath));
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(3));
        Assert.That(player.IsWalking, Is.False);

        blocker();
        Assert.That(
            await navigator.TravelTowardAsync(map, destination, CancellationToken.None).ConfigureAwait(false),
            Is.True);
        Assert.That(navigator.TravelPath, Is.SameAs(initialPath));
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(6));
    }

    /// <summary>
    /// Verifies that a mid-hop blocked tile truncates the walk and advances
    /// <see cref="BotNavigator.TravelPathIndex"/> only by the accepted step count.
    /// </summary>
    [Test]
    public async ValueTask MidHopBlockedTileAdvancesTravelPathIndexOnlyByAcceptedStepsAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var map = player.CurrentMap!;

        // Leave AIgrid walkable so FindPath plans through (23, 20), while WalkMap blocks step 2.
        map.Terrain.WalkMap[23, 20] = false;

        await using var navigator = new BotNavigator(player);
        Assert.That(
            await navigator.TravelTowardAsync(map, new Point(30, 20), CancellationToken.None).ConfigureAwait(false),
            Is.True);

        Assert.That(navigator.TravelPathIndex, Is.EqualTo(2));
        Assert.That(player.WalkTarget, Is.EqualTo(new Point(22, 20)));
    }

    /// <summary>
    /// Verifies that <see cref="Player.WalkToWithStepCountAsync"/> returns 0 when step 0 is blocked
    /// and returns the truncated step count when a later step is blocked.
    /// </summary>
    [Test]
    public async ValueTask WalkToWithStepCountReportsZeroAndTruncatedStepCountsAsync()
    {
        var player = await this.CreateBotOnWalkableMapAsync(new Point(20, 20)).ConfigureAwait(false);
        var map = player.CurrentMap!;
        var steps = new[]
        {
            new WalkingStep(new Point(20, 20), new Point(21, 20), Direction.East),
            new WalkingStep(new Point(21, 20), new Point(22, 20), Direction.East),
            new WalkingStep(new Point(22, 20), new Point(23, 20), Direction.East),
        };

        map.Terrain.WalkMap[21, 20] = false;
        var blockedFirst = await player.WalkToWithStepCountAsync(new Point(23, 20), steps).ConfigureAwait(false);
        Assert.That(blockedFirst, Is.EqualTo(0));

        map.Terrain.WalkMap[21, 20] = true;
        map.Terrain.WalkMap[23, 20] = false;
        var truncated = await player.WalkToWithStepCountAsync(new Point(23, 20), steps).ConfigureAwait(false);
        Assert.That(truncated, Is.EqualTo(2));
    }

    private static GameMap CreateWalkableMap(short number)
    {
        var definition = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition
        {
            Id = new Guid(FixedSeed, number, 0, 0, 0, 0, 0, 0, 0, 0, 1),
            Number = number,
            Name = $"TestMap{number}",
            TerrainData = new byte[ushort.MaxValue + 3],
        };
        return new GameMap(definition, TimeSpan.FromSeconds(60), 8);
    }

    private static Action ApplyMovementBlocker(Player player, string reason)
    {
        if (reason == "Teleporting")
        {
            player.IsTeleporting = true;
            return () => player.IsTeleporting = false;
        }

        var attribute = reason switch
        {
            "Frozen" => Stats.IsFrozen,
            "Stunned" => Stats.IsStunned,
            "Asleep" => Stats.IsAsleep,
            _ => throw new ArgumentOutOfRangeException(nameof(reason), reason, "Unsupported blocker kind."),
        };

        var element = new SimpleElement(1f, AggregateType.AddRaw);
        player.Attributes!.AddElement(element, attribute);
        return () => player.Attributes!.RemoveElement(element, attribute);
    }

    private async ValueTask<OfflinePlayer> CreateBotOnWalkableMapAsync(
        Point startPosition, IGameContext? gameContext = null)
    {
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(gameContext ?? this._gameContext)
            .ConfigureAwait(false);
        var map = CreateWalkableMap(number: 1);
        player.CurrentMap = map;
        player.Position = startPosition;
        return player;
    }

    private MonsterDefinition ConfigureBuffNpcOnMap(
        GameMap map, Point position, out MagicEffectDefinition effectDefinition)
    {
        effectDefinition = new MUnique.OpenMU.Persistence.BasicModel.MagicEffectDefinition
        {
            Number = 3,
            Duration = new MUnique.OpenMU.Persistence.BasicModel.PowerUpDefinitionValue
            {
                ConstantValue = { Value = 120 },
            },
            PowerUpDefinitions =
            {
                new MUnique.OpenMU.Persistence.BasicModel.PowerUpDefinition
                {
                    TargetAttribute = Stats.AttackSpeedAny,
                    Boost = new MUnique.OpenMU.Persistence.BasicModel.PowerUpDefinitionValue
                    {
                        ConstantValue = { Value = 10 },
                    },
                },
            },
        };

        var npcDef = new MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition
        {
            Number = 257,
            Designation = "Elf Soldier",
            ObjectKind = NpcObjectKind.PassiveNpc,
            NpcWindow = NpcWindow.NpcDialog,
        };
        npcDef.Buffs.Add(new MUnique.OpenMU.Persistence.BasicModel.Buff { MagicEffectDefinition = effectDefinition });
        this._gameContext.Configuration.Monsters.Add(npcDef);

        var spawnArea = new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea
        {
            MonsterDefinition = npcDef,
            X1 = position.X,
            Y1 = position.Y,
            X2 = position.X,
            Y2 = position.Y,
            Quantity = 1,
        };
        var npc = new NonPlayerCharacter(spawnArea, npcDef, map);
        npc.Position = position;
        map.AddAsync(npc).AsTask().GetAwaiter().GetResult();
        return npcDef;
    }
}

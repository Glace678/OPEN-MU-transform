// <copyright file="BotNavigatorUnreachableCooldownTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using NUnit.Framework;

/// <summary>
/// Fixed-seed (<c>SEED=20260303</c>) regression tests for <see cref="BotNavigator"/> unreachable-target
/// cooldowns and non-destructive <see cref="BotNavigator.TravelTowardAsync"/> failure handling.
/// </summary>
[TestFixture]
public sealed class BotNavigatorUnreachableCooldownTests
{
    private const int RegressionSeed = 20260303;
    private const byte BarrierX = 60;

    /// <summary>
    /// <see cref="BotNavigator.TravelTowardAsync"/> must leave <c>_travelPath</c>, <c>_travelPathIndex</c>,
    /// and <c>_travelPathTarget</c> intact when <see cref="PathFinder.FindPath"/> returns null or empty.
    /// </summary>
    [Test]
    public async Task TravelTowardAsync_PreservesCachedRouteOnPathfindingFailureAsync()
    {
        var rng = new Random(RegressionSeed);
        var (gameContext, map) = await CreateSplitMapAsync().ConfigureAwait(false);
        var botStart = new Point(20, (byte)rng.Next(20, 40));
        var reachableDest = new Point(20, (byte)(botStart.Y + 20));
        var unreachableDest = new Point((byte)(BarrierX + 20), botStart.Y);

        var bot = await CreateBotOnMapAsync(gameContext, map, "RouteBot", botStart).ConfigureAwait(false);
        await using var navigator = new BotNavigator(bot);

        var firstResult = await navigator.TravelTowardAsync(map, reachableDest, CancellationToken.None)
            .ConfigureAwait(false);
        Assert.That(firstResult, Is.True);
        Assert.That(navigator.TravelPath, Is.Not.Null);

        var savedPath = navigator.TravelPath;
        var savedIndex = navigator.TravelPathIndex;
        var savedTarget = navigator.TravelPathTarget;
        await bot.StopWalkingAsync().ConfigureAwait(false);

        var failedResult = await navigator.TravelTowardAsync(map, unreachableDest, CancellationToken.None)
            .ConfigureAwait(false);

        Assert.That(failedResult, Is.False);
        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.TravelPath, Is.SameAs(savedPath));
        Assert.That(navigator.TravelPathIndex, Is.EqualTo(savedIndex));
        Assert.That(navigator.TravelPathTarget, Is.EqualTo(savedTarget));
    }

    /// <summary>
    /// An unreachable monster is placed on cooldown, triggers only one failed A* search during the cooldown
    /// window, preserves an active spawn-area destination and cached travel path, and retries early once
    /// the monster moves beyond the reset threshold.
    /// </summary>
    [Test]
    public async Task HuntOrRelocate_UnreachableMonsterEntersCooldownAndPreservesActiveRouteAsync()
    {
        var rng = new Random(RegressionSeed);
        var nowUtc = new DateTime(2026, 3, 3, 0, 0, 0, DateTimeKind.Utc);
        var (gameContext, map) = await CreateSplitMapAsync().ConfigureAwait(false);

        var baseY = (byte)rng.Next(30, 60);
        var spawnArea = CreateSafeMonsterSpawn(gameContext, map, x1: 15, x2: 15, y1: baseY, y2: baseY);
        var bot = await CreateBotOnMapAsync(gameContext, map, "HunterBot", new Point(45, baseY)).ConfigureAwait(false);
        await using var navigator = new BotNavigator(bot, () => nowUtc);

        // Prime an active spawn-area destination and cached route on the west side.
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        nowUtc = nowUtc.AddSeconds(9);
        await bot.MoveAsync(new Point(44, baseY)).ConfigureAwait(false);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        Assert.That(navigator.HasDestination, Is.True);
        Assert.That(navigator.TravelPath, Is.Not.Null);
        var activeDestination = navigator.Destination;
        var activePath = navigator.TravelPath;
        await bot.MoveAsync(bot.WalkTarget).ConfigureAwait(false);

        // Place an unreachable monster across the barrier within MonsterSeekRadius (40 tiles).
        await using var blockedMonster = await SpawnMonsterAsync(
            gameContext,
            map,
            spawnArea,
            new Point((byte)(BarrierX + 10), baseY)).ConfigureAwait(false);

        // First tick probes the unreachable monster once, records cooldown, and keeps walking the active route.
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.UnreachableTargetCooldownCount, Is.EqualTo(1));
        Assert.That(navigator.HasDestination, Is.True);
        Assert.That(navigator.Destination, Is.EqualTo(activeDestination));
        Assert.That(navigator.TravelPath, Is.SameAs(activePath));

        // Subsequent 1 Hz ticks inside the cooldown window must not repeat failed searches.
        for (var tick = 0; tick < 5; tick++)
        {
            await bot.StopWalkingAsync().ConfigureAwait(false);
            nowUtc = nowUtc.AddSeconds(1);
            await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        }

        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.Destination, Is.EqualTo(activeDestination));

        // Moving the monster beyond the reset threshold to a reachable west-side tile clears its cooldown early.
        var reachableSpot = new Point(28, baseY);
        await blockedMonster.MoveAsync(reachableSpot).ConfigureAwait(false);
        await bot.StopWalkingAsync().ConfigureAwait(false);
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);

        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.UnreachableTargetCooldownCount, Is.EqualTo(0));
        Assert.That(navigator.Destination, Is.EqualTo(reachableSpot));
    }

    /// <summary>
    /// An unreachable party leader triggers leader-follow backoff, stops 1 Hz failed searches, lets the
    /// follower hunt locally while preserving its hunting destination, and retries early once the leader
    /// moves to a reachable tile.
    /// </summary>
    [Test]
    public async Task TryFollowLeader_UnreachableLeaderBacksOffHuntsLocallyAndRetriesOnMoveAsync()
    {
        var rng = new Random(RegressionSeed);
        var nowUtc = new DateTime(2026, 3, 3, 1, 0, 0, DateTimeKind.Utc);
        var (gameContext, map) = await CreateSplitMapAsync().ConfigureAwait(false);

        var baseY = (byte)rng.Next(40, 80);
        var spawnArea = CreateSafeMonsterSpawn(gameContext, map, x1: 20, x2: 20, y1: baseY, y2: baseY);
        var leader = await CreateHumanOnMapAsync(
            gameContext,
            map,
            "Leader",
            new Point((byte)(BarrierX + 15), baseY)).ConfigureAwait(false);
        var follower = await CreateBotOnMapAsync(
            gameContext,
            map,
            "Follower",
            new Point(35, baseY)).ConfigureAwait(false);

        var party = gameContext.PartyManager.CreateParty();
        await party.AddAsync(leader).ConfigureAwait(false);
        await party.AddAsync(follower).ConfigureAwait(false);

        await using var localMonster = await SpawnMonsterAsync(
            gameContext,
            map,
            spawnArea,
            new Point(22, baseY)).ConfigureAwait(false);

        await using var navigator = new BotNavigator(follower, () => nowUtc);

        // First tick attempts to follow the leader once, backs off, and falls through to hunt the local monster.
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);

        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.HasLeaderFollowCooldown, Is.True);
        Assert.That(navigator.HasDestination, Is.True);
        Assert.That(navigator.Destination, Is.EqualTo(localMonster.Position));

        // Additional 1 Hz ticks inside the cooldown window must not thrash failed searches.
        for (var tick = 0; tick < 4; tick++)
        {
            await follower.StopWalkingAsync().ConfigureAwait(false);
            nowUtc = nowUtc.AddSeconds(1);
            await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        }

        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.Destination, Is.EqualTo(localMonster.Position));

        // Once the leader moves to a reachable tile beyond the reset threshold, following resumes immediately.
        var reachableLeaderSpot = new Point(15, baseY);
        await leader.MoveAsync(reachableLeaderSpot).ConfigureAwait(false);
        await follower.StopWalkingAsync().ConfigureAwait(false);
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);

        Assert.That(navigator.FailedTravelPathSearchCount, Is.EqualTo(1));
        Assert.That(navigator.HasLeaderFollowCooldown, Is.False);
        Assert.That(navigator.Destination, Is.EqualTo(reachableLeaderSpot));
    }

    /// <summary>
    /// Inside a mini-game, an unreachable leader falls through to reachable event targets and an
    /// unreachable event objective enters cooldown without 1 Hz thrashing.
    /// </summary>
    [Test]
    public async Task EvaluateInsideMiniGame_UnreachableLeaderFallsThroughAndEventTargetEntersCooldownAsync()
    {
        var rng = new Random(RegressionSeed);
        var nowUtc = new DateTime(2026, 3, 3, 2, 0, 0, DateTimeKind.Utc);
        var (gameContext, map) = await CreateSplitMapAsync().ConfigureAwait(false);

        var baseY = (byte)rng.Next(40, 80);
        var spawnArea = CreateSafeMonsterSpawn(gameContext, map, x1: 20, x2: 20, y1: baseY, y2: baseY);
        var leader = await CreateHumanOnMapAsync(
            gameContext,
            map,
            "EventLeader",
            new Point((byte)(BarrierX + 18), baseY)).ConfigureAwait(false);
        var follower = await CreateBotOnMapAsync(
            gameContext,
            map,
            "EventBot",
            new Point(45, baseY)).ConfigureAwait(false);

        var miniGameDefinition = new MUnique.OpenMU.Persistence.BasicModel.MiniGameDefinition
        {
            Type = MiniGameType.BloodCastle,
            GameLevel = 1,
            Entrance = map.Definition.ExitGates.First(),
            MaximumPlayerCount = 4,
            EnterDuration = TimeSpan.FromMinutes(1),
            GameDuration = TimeSpan.FromMinutes(5),
        };
        var mapInitializer = new MapInitializer(
            gameContext.Configuration,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var key = MiniGameMapKey.Create(miniGameDefinition, leader);
        await using var miniGame = new MiniGameContext(key, miniGameDefinition, gameContext, mapInitializer);
        leader.CurrentMiniGame = miniGame;
        follower.CurrentMiniGame = miniGame;

        var party = gameContext.PartyManager.CreateParty();
        await party.AddAsync(leader).ConfigureAwait(false);
        await party.AddAsync(follower).ConfigureAwait(false);

        // Unreachable event target is closer (17 tiles across barrier); reachable target is 20 tiles west.
        await using var unreachableObjective = await SpawnMonsterAsync(
            gameContext,
            map,
            spawnArea,
            new Point((byte)(BarrierX + 2), baseY)).ConfigureAwait(false);
        await using var reachableObjective = await SpawnMonsterAsync(
            gameContext,
            map,
            spawnArea,
            new Point(25, baseY)).ConfigureAwait(false);

        await using var navigator = new BotNavigator(follower, () => nowUtc);

        // Run up to 3 ticks: leader fails once and enters cooldown; unreachable objective can fail at most once
        // before entering cooldown, after which the bot homes in on the reachable event objective.
        var reachedReachableObjective = false;
        for (var tick = 0; tick < 6; tick++)
        {
            await follower.StopWalkingAsync().ConfigureAwait(false);
            nowUtc = nowUtc.AddSeconds(1);
            await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
            if (navigator.TravelPathTarget == reachableObjective.Position)
            {
                reachedReachableObjective = true;
            }
        }

        Assert.That(navigator.HasLeaderFollowCooldown, Is.True);
        Assert.That(reachedReachableObjective, Is.True);
        Assert.That(navigator.FailedTravelPathSearchCount, Is.LessThanOrEqualTo(2));

        // Remove the reachable objective so only the unreachable leader and objective remain; verify no 1 Hz thrash.
        await map.RemoveAsync(reachableObjective).ConfigureAwait(false);
        var failedBeforeIdleTicks = navigator.FailedTravelPathSearchCount;
        for (var tick = 0; tick < 4; tick++)
        {
            await follower.StopWalkingAsync().ConfigureAwait(false);
            nowUtc = nowUtc.AddSeconds(1);
            await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        }

        Assert.That(
            navigator.FailedTravelPathSearchCount,
            Is.LessThanOrEqualTo(failedBeforeIdleTicks + 1),
            "unreachable event objective may fail at most once if not already on cooldown, then must stop thrashing");
    }

    /// <summary>
    /// Verifies that the per-bot unreachable cooldown map is cleared on map change and on disposal.
    /// </summary>
    [Test]
    public async Task Cooldowns_AreClearedOnMapChangeAndDisposalAsync()
    {
        var nowUtc = new DateTime(2026, 3, 3, 3, 0, 0, DateTimeKind.Utc);
        var (gameContext, map) = await CreateSplitMapAsync().ConfigureAwait(false);
        var spawnArea = CreateSafeMonsterSpawn(gameContext, map, x1: 20, x2: 20, y1: 40, y2: 40);
        var bot = await CreateBotOnMapAsync(gameContext, map, "ClearBot", new Point(45, 40)).ConfigureAwait(false);
        await using var blockedMonster = await SpawnMonsterAsync(
            gameContext,
            map,
            spawnArea,
            new Point((byte)(BarrierX + 10), 40)).ConfigureAwait(false);

        var navigator = new BotNavigator(bot, () => nowUtc);
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        Assert.That(navigator.UnreachableTargetCooldownCount, Is.EqualTo(1));

        // Moving to a different GameMap instance clears all cooldown entries on next evaluation.
        var secondMapDef = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition { Number = 1, Name = "Second" };
        var secondMap = new GameMap(secondMapDef, TimeSpan.FromSeconds(60), 8);
        FillOpenTerrain(secondMap.Terrain);
        bot.CurrentMap = secondMap;

        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        Assert.That(navigator.UnreachableTargetCooldownCount, Is.EqualTo(0));

        // Re-populate on original map, then dispose and verify cleanup.
        bot.CurrentMap = map;
        nowUtc = nowUtc.AddSeconds(1);
        await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
        Assert.That(navigator.UnreachableTargetCooldownCount, Is.EqualTo(1));

        await navigator.DisposeAsync().ConfigureAwait(false);
        Assert.That(navigator.UnreachableTargetCooldownCount, Is.EqualTo(0));
        Assert.That(navigator.HasLeaderFollowCooldown, Is.False);
    }

    /// <summary>
    /// Verifies that the per-bot unreachable cooldown map stays bounded on high-churn maps.
    /// </summary>
    [Test]
    public async Task Cooldowns_StayBoundedWhenManyUnreachableTargetsAreEncounteredAsync()
    {
        var nowUtc = new DateTime(2026, 3, 3, 4, 0, 0, DateTimeKind.Utc);
        var (gameContext, map) = await CreateSplitMapAsync().ConfigureAwait(false);
        var spawnArea = CreateSafeMonsterSpawn(gameContext, map, x1: 20, x2: 20, y1: 40, y2: 40);
        var bot = await CreateBotOnMapAsync(gameContext, map, "BoundBot", new Point(45, 40)).ConfigureAwait(false);
        await using var navigator = new BotNavigator(bot, () => nowUtc);

        var spawned = new List<Monster>();
        try
        {
            for (var i = 0; i < 80; i++)
            {
                var pos = new Point((byte)(BarrierX + 2 + (i % 10)), (byte)(35 + (i / 10)));
                var monster = await SpawnMonsterAsync(gameContext, map, spawnArea, pos).ConfigureAwait(false);
                spawned.Add(monster);
            }

            for (var tick = 0; tick < 80; tick++)
            {
                await bot.StopWalkingAsync().ConfigureAwait(false);
                nowUtc = nowUtc.AddMilliseconds(50);
                await navigator.EvaluateAsync(CancellationToken.None).ConfigureAwait(false);
            }

            Assert.That(navigator.UnreachableTargetCooldownCount, Is.GreaterThan(0));
            Assert.That(navigator.UnreachableTargetCooldownCount, Is.LessThanOrEqualTo(64));
        }
        finally
        {
            foreach (var monster in spawned)
            {
                await monster.DisposeAsync().ConfigureAwait(false);
            }
        }
    }

    private static async Task<(IGameContext GameContext, GameMap Map)> CreateSplitMapAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var map = await gameContext.GetMapAsync(0).ConfigureAwait(false);
        Assert.That(map, Is.Not.Null);
        FillOpenTerrain(map!.Terrain);

        for (var y = 0; y < 256; y++)
        {
            map.Terrain.WalkMap[BarrierX, y] = false;
            map.Terrain.AIgrid[BarrierX, y] = 0;
        }

        if (map.Definition.ExitGates.Count == 0)
        {
            map.Definition.ExitGates.Add(new MUnique.OpenMU.Persistence.BasicModel.ExitGate
            {
                Map = map.Definition,
                IsSpawnGate = true,
                X1 = 10,
                X2 = 12,
                Y1 = 10,
                Y2 = 12,
            });
        }

        return (gameContext, map);
    }

    private static void FillOpenTerrain(GameMapTerrain terrain)
    {
        for (var x = 0; x < 256; x++)
        {
            for (var y = 0; y < 256; y++)
            {
                terrain.SafezoneMap[x, y] = false;
                terrain.WalkMap[x, y] = true;
                terrain.AIgrid[x, y] = 1;
            }
        }
    }

    private static MonsterSpawnArea CreateSafeMonsterSpawn(
        IGameContext gameContext,
        GameMap map,
        byte x1,
        byte x2,
        byte y1,
        byte y2)
    {
        var definition = new MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition
        {
            Number = 1,
            Designation = "TestSpider",
            ObjectKind = NpcObjectKind.Monster,
            MoveRange = 0,
            AttackRange = 1,
            ViewRange = 5,
            MoveDelay = TimeSpan.FromMilliseconds(400),
            AttackDelay = TimeSpan.FromMilliseconds(1500),
            RespawnDelay = TimeSpan.FromSeconds(10),
        };
        definition.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute
        {
            AttributeDefinition = Stats.Level,
            Value = 1,
        });
        definition.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute
        {
            AttributeDefinition = Stats.MaximumHealth,
            Value = 50,
        });
        definition.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute
        {
            AttributeDefinition = Stats.MinimumPhysBaseDmg,
            Value = 1,
        });
        definition.Attributes.Add(new MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute
        {
            AttributeDefinition = Stats.MaximumPhysBaseDmg,
            Value = 2,
        });

        var spawn = new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea
        {
            GameMap = map.Definition,
            MonsterDefinition = definition,
            Quantity = 1,
            SpawnTrigger = SpawnTrigger.Automatic,
            X1 = x1,
            X2 = x2,
            Y1 = y1,
            Y2 = y2,
        };
        map.Definition.MonsterSpawns.Add(spawn);
        gameContext.Configuration.Monsters.Add(definition);
        return spawn;
    }

    private static async Task<Monster> SpawnMonsterAsync(
        IGameContext gameContext,
        GameMap map,
        MonsterSpawnArea spawn,
        Point position)
    {
        var monster = new Monster(
            spawn,
            spawn.MonsterDefinition!,
            map,
            NullDropGenerator.Instance,
            new NullMonsterIntelligence(),
            gameContext.PlugInManager,
            gameContext.PathFinderPool);
        monster.Initialize();
        monster.Position = position;
        await map.AddAsync(monster).ConfigureAwait(false);
        return monster;
    }

    private static async ValueTask<OfflinePlayer> CreateBotOnMapAsync(
        IGameContext gameContext,
        GameMap map,
        string name,
        Point position)
    {
        var bot = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(gameContext).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false);
        bot.SelectedCharacter!.Name = name;
        bot.IsAlive = true;
        bot.Account!.IsBot = true;
        bot.Attributes![Stats.Level] = 20;
        bot.Attributes.AddElement(new SimpleElement(500, AggregateType.AddRaw), Stats.MaximumHealth);
        bot.Attributes[Stats.CurrentHealth] = 500;
        bot.Attributes.AddElement(new SimpleElement(100, AggregateType.AddRaw), Stats.DefensePvm);
        bot.Attributes.AddElement(new SimpleElement(50, AggregateType.AddRaw), Stats.MinimumPhysBaseDmg);
        bot.Attributes.AddElement(new SimpleElement(80, AggregateType.AddRaw), Stats.MaximumPhysBaseDmg);
        bot.Attributes.AddElement(new SimpleElement(200, AggregateType.AddRaw), Stats.AttackRatePvm);
        bot.CurrentMap = map;
        bot.Position = position;
        await map.AddAsync(bot).ConfigureAwait(false);
        return bot;
    }

    private static async ValueTask<Player> CreateHumanOnMapAsync(
        IGameContext gameContext,
        GameMap map,
        string name,
        Point position)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false);
        player.SelectedCharacter!.Name = name;
        player.IsAlive = true;
        player.Attributes![Stats.Level] = 20;
        player.CurrentMap = map;
        player.Position = position;
        await map.AddAsync(player).ConfigureAwait(false);
        return player;
    }
}

// <copyright file="BotNavigatorHomingTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Verify BotNavigator sticky monster homing, cached path reuse, and NpcObjectKind.Monster filtering.
// Entry: NUnit fixed-seed regression tests (seed 20260303).
// Collaborators: BotNavigator, OfflinePlayer, Monster, GameMap, Rand.
// Invariant: Scope the fixed random seed to the test thread and restore its previous value in finally.
namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.Pathfinding;
using NUnit.Framework;
using BasicMonsterAttribute = MUnique.OpenMU.Persistence.BasicModel.MonsterAttribute;
using BasicMonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;

/// <summary>
/// Regression tests for sticky homing target tracking and shared huntable monster filtering in
/// <see cref="BotNavigator"/>.
/// </summary>
[TestFixture]
[NonParallelizable]
public class BotNavigatorHomingTest
{
    private const int RegressionSeed = 20260303;

    private static readonly MethodInfo UpdateHuntingOriginMethod = typeof(BotNavigator).GetMethod(
        "UpdateHuntingOriginAndRecoverIfStuckAsync",
        BindingFlags.Instance | BindingFlags.NonPublic)!;

    private static readonly MethodInfo HuntOrRelocateMethod = typeof(BotNavigator).GetMethod(
        "HuntOrRelocateAsync",
        BindingFlags.Instance | BindingFlags.NonPublic)!;

    /// <summary>
    /// With 3 valid monsters 15 tiles from the bot origin under fixed seed 20260303, the navigator picks one
    /// homing target once, keeps converging on it across consecutive 3-step hops without switching targets or
    /// invalidating the cached travel path, and clears the sticky target once in combat range.
    /// </summary>
    [Test]
    public async Task HomingTargetRemainsStickyAndReusesTravelPathAcrossHopsAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var map = (await gameContext.GetMapAsync(0).ConfigureAwait(false))!;
        await using var bot = await CreateBotOnMapAsync(gameContext, map, new Point(100, 100)).ConfigureAwait(false);
        await using var navigator = new BotNavigator(bot);

        var targets = new[]
        {
            await SpawnMonsterAsync(gameContext, map, new Point(115, 100), NpcObjectKind.Monster).ConfigureAwait(false),
            await SpawnMonsterAsync(gameContext, map, new Point(100, 115), NpcObjectKind.Monster).ConfigureAwait(false),
            await SpawnMonsterAsync(gameContext, map, new Point(85, 100), NpcObjectKind.Monster).ConfigureAwait(false),
        };

        try
        {
            var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
            var previousRandom = randomField.GetValue(null);
            try
            {
                randomField.SetValue(null, new Random(RegressionSeed));

                Monster? initialTarget = null;
                IList<PathResultNode>? initialPath = null;
                var hopCount = 0;

                while (hopCount < 10)
                {
                    var (monstersNearby, recovered) = await InvokeUpdateHuntingOriginAsync(
                            navigator, map, inSafezone: false)
                        .ConfigureAwait(false);
                    Assert.That(recovered, Is.False);

                    if (monstersNearby > 0)
                    {
                        await InvokeHuntOrRelocateAsync(navigator, map, inSafezone: false, monstersNearby)
                            .ConfigureAwait(false);
                        break;
                    }

                    await InvokeHuntOrRelocateAsync(navigator, map, inSafezone: false, monstersNearby)
                        .ConfigureAwait(false);

                    hopCount++;
                    Assert.That(navigator.HomingTarget, Is.Not.Null);
                    Assert.That(navigator.TravelPath, Is.Not.Null);

                    if (initialTarget is null)
                    {
                        initialTarget = navigator.HomingTarget;
                        initialPath = navigator.TravelPath;
                    }
                    else
                    {
                        Assert.That(navigator.HomingTarget, Is.SameAs(initialTarget),
                            $"Bot switched homing target on hop {hopCount}.");
                        Assert.That(navigator.TravelPath, Is.SameAs(initialPath),
                            $"Bot invalidated cached _travelPath on hop {hopCount}.");
                    }

                    // Advance the bot to the end of the issued 3-step hop to simulate walk completion.
                    var hopEndpoint = bot.WalkTarget;
                    await bot.StopWalkingAsync().ConfigureAwait(false);
                    await bot.MoveAsync(hopEndpoint).ConfigureAwait(false);
                }

                Assert.That(hopCount, Is.GreaterThanOrEqualTo(3),
                    "Bot should require multiple 3-step hops to cross 15 tiles.");
                Assert.That(initialTarget, Is.Not.Null);
                Assert.That(bot.GetDistanceTo(initialTarget!), Is.LessThanOrEqualTo(6),
                    "Bot should converge within combat range of its initial homing target.");
                Assert.That(navigator.HomingTarget, Is.Null,
                    "Sticky homing target should be cleared once the bot enters combat range.");
            }
            finally
            {
                randomField.SetValue(null, previousRandom);
            }
        }
        finally
        {
            foreach (var monster in targets)
            {
                await monster.DisposeAsync().ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// A live Guard (and other non-monster NPCs such as Traps and Destructibles) outside a safezone must be
    /// ignored by both the stuck watchdog and nearest-monster homing.
    /// </summary>
    [Test]
    public async Task GuardOutsideSafezoneIsIgnoredByStuckWatchdogAndHomingAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var map = (await gameContext.GetMapAsync(0).ConfigureAwait(false))!;
        await using var bot = await CreateBotOnMapAsync(gameContext, map, new Point(100, 100)).ConfigureAwait(false);
        await using var navigator = new BotNavigator(bot);

        await using var guard = await SpawnMonsterAsync(gameContext, map, new Point(102, 100), NpcObjectKind.Guard)
            .ConfigureAwait(false);
        await using var trap = await SpawnMonsterAsync(gameContext, map, new Point(103, 100), NpcObjectKind.Trap)
            .ConfigureAwait(false);
        await using var destructible = await SpawnMonsterAsync(
                gameContext, map, new Point(104, 100), NpcObjectKind.Destructible)
            .ConfigureAwait(false);

        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previousRandom = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new Random(RegressionSeed));

            Assert.That(BotNavigator.IsHuntableMonster(bot, guard), Is.False);
            Assert.That(BotNavigator.IsHuntableMonster(bot, trap), Is.False);
            Assert.That(BotNavigator.IsHuntableMonster(bot, destructible), Is.False);

            var (monstersNearby, recovered) = await InvokeUpdateHuntingOriginAsync(navigator, map, inSafezone: false)
                .ConfigureAwait(false);

            Assert.That(recovered, Is.False);
            Assert.That(monstersNearby, Is.EqualTo(0),
                "Patrolling Guards, Traps, and Destructibles outside safezones must not count as nearby monsters.");

            var found = navigator.TryFindNearestMonsterGround(map, out _);

            Assert.That(found, Is.False, "TryFindNearestMonsterGround must not select a Guard.");
            Assert.That(navigator.HomingTarget, Is.Null);
        }
        finally
        {
            randomField.SetValue(null, previousRandom);
        }
    }

    /// <summary>
    /// When the tracked homing target dies, enters a safezone, or becomes unreachable, the navigator clears
    /// the sticky reference and acquires a new valid monster on the next evaluation.
    /// </summary>
    [Test]
    public async Task StickyTargetClearsAndReacquiresWhenInvalidatedAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var map = (await gameContext.GetMapAsync(0).ConfigureAwait(false))!;
        await using var bot = await CreateBotOnMapAsync(gameContext, map, new Point(100, 100)).ConfigureAwait(false);
        await using var navigator = new BotNavigator(bot);

        var first = await SpawnMonsterAsync(gameContext, map, new Point(112, 100), NpcObjectKind.Monster)
            .ConfigureAwait(false);
        Monster? second = null;
        Monster? third = null;

        try
        {
            // Acquire initial sticky target while only first is on the map.
            Assert.That(navigator.TryFindNearestMonsterGround(map, out var ground1), Is.True);
            Assert.That(navigator.HomingTarget, Is.SameAs(first));
            Assert.That(ground1, Is.EqualTo(first.Position));

            // Case 1: Tracked target dies/despawns -> clears and picks second.
            await first.DisposeAsync().ConfigureAwait(false);
            second = await SpawnMonsterAsync(gameContext, map, new Point(116, 100), NpcObjectKind.Monster)
                .ConfigureAwait(false);
            Assert.That(navigator.TryFindNearestMonsterGround(map, out var ground2), Is.True);
            Assert.That(navigator.HomingTarget, Is.SameAs(second));
            Assert.That(ground2, Is.EqualTo(second.Position));

            // Case 2: Tracked target enters a safezone -> clears and picks third.
            map.Terrain.SafezoneMap[second.Position.X, second.Position.Y] = true;
            third = await SpawnMonsterAsync(gameContext, map, new Point(120, 100), NpcObjectKind.Monster)
                .ConfigureAwait(false);
            Assert.That(navigator.TryFindNearestMonsterGround(map, out var ground3), Is.True);
            Assert.That(navigator.HomingTarget, Is.SameAs(third));
            Assert.That(ground3, Is.EqualTo(third.Position));

            // Case 3: Tracked target becomes unreachable (surrounded by unwalkable terrain) -> TravelTowardAsync
            // returns false and clears the sticky reference.
            BlockAroundPoint(map, third.Position);
            await InvokeHuntOrRelocateAsync(navigator, map, inSafezone: false, monstersNearby: 0)
                .ConfigureAwait(false);
            Assert.That(navigator.HomingTarget, Is.Null,
                "Unreachable homing target must be cleared when TravelTowardAsync returns false.");
        }
        finally
        {
            await first.DisposeAsync().ConfigureAwait(false);
            if (second is not null)
            {
                await second.DisposeAsync().ConfigureAwait(false);
            }

            if (third is not null)
            {
                await third.DisposeAsync().ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// Disposal releases any strong reference to a tracked homing monster.
    /// </summary>
    [Test]
    public async Task DisposeClearsHomingTargetReferenceAsync()
    {
        var gameContext = GameContextTestHelper.CreateGameContext();
        var map = (await gameContext.GetMapAsync(0).ConfigureAwait(false))!;
        await using var bot = await CreateBotOnMapAsync(gameContext, map, new Point(100, 100)).ConfigureAwait(false);
        await using var monster = await SpawnMonsterAsync(gameContext, map, new Point(112, 100), NpcObjectKind.Monster)
            .ConfigureAwait(false);

        var navigator = new BotNavigator(bot);
        Assert.That(navigator.TryFindNearestMonsterGround(map, out _), Is.True);
        Assert.That(navigator.HomingTarget, Is.SameAs(monster));

        await navigator.DisposeAsync().ConfigureAwait(false);

        Assert.That(navigator.HomingTarget, Is.Null);
    }

    private static ValueTask<(int MonstersNearby, bool Recovered)> InvokeUpdateHuntingOriginAsync(
        BotNavigator navigator, GameMap map, bool inSafezone)
    {
        return (ValueTask<(int MonstersNearby, bool Recovered)>)UpdateHuntingOriginMethod.Invoke(
            navigator,
            [map, inSafezone, CancellationToken.None])!;
    }

    private static ValueTask InvokeHuntOrRelocateAsync(
        BotNavigator navigator, GameMap map, bool inSafezone, int monstersNearby)
    {
        return (ValueTask)HuntOrRelocateMethod.Invoke(
            navigator,
            [map, inSafezone, monstersNearby, null, CancellationToken.None])!;
    }

    private static void BlockAroundPoint(GameMap map, Point center)
    {
        for (int dx = -2; dx <= 2; dx++)
        {
            for (int dy = -2; dy <= 2; dy++)
            {
                if (dx == 0 && dy == 0)
                {
                    continue;
                }

                var x = center.X + dx;
                var y = center.Y + dy;
                map.Terrain.WalkMap[x, y] = false;
                map.Terrain.AIgrid[x, y] = 0;
            }
        }
    }

    private static async ValueTask<OfflinePlayer> CreateBotOnMapAsync(
        IGameContext gameContext, GameMap map, Point position)
    {
        var bot = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(gameContext).ConfigureAwait(false);
        await bot.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false);
        bot.SelectedCharacter!.Name = "HomingBot";
        bot.IsAlive = true;
        bot.Account!.IsBot = true;
        bot.Attributes![Stats.Level] = 20;
        bot.Attributes[Stats.MaximumHealth] = 500;
        bot.Attributes[Stats.CurrentHealth] = 500;
        bot.Attributes[Stats.DefensePvm] = 50;
        await bot.SkillList!.AddLearnedSkillAsync(new TestAttackSkill { AttackDamage = 40 }).ConfigureAwait(false);

        if (!ReferenceEquals(bot.CurrentMap, map))
        {
            await map.AddAsync(bot).ConfigureAwait(false);
        }

        await bot.MoveAsync(position).ConfigureAwait(false);
        return bot;
    }

    private static async ValueTask<Monster> SpawnMonsterAsync(
        IGameContext gameContext, GameMap map, Point position, NpcObjectKind objectKind)
    {
        var definition = new BasicMonsterDefinition
        {
            ObjectKind = objectKind,
            Number = 1,
            Designation = objectKind.ToString(),
        };
        definition.Attributes.Add(new BasicMonsterAttribute { AttributeDefinition = Stats.Level, Value = 5 });
        definition.Attributes.Add(
            new BasicMonsterAttribute { AttributeDefinition = Stats.MinimumPhysBaseDmg, Value = 2 });
        definition.Attributes.Add(
            new BasicMonsterAttribute { AttributeDefinition = Stats.MaximumPhysBaseDmg, Value = 2 });
        definition.Attributes.Add(new BasicMonsterAttribute { AttributeDefinition = Stats.DefenseBase, Value = 5 });
        definition.Attributes.Add(new BasicMonsterAttribute { AttributeDefinition = Stats.MaximumHealth, Value = 100 });
        definition.Attributes.Add(new BasicMonsterAttribute { AttributeDefinition = Stats.AttackRatePvm, Value = 20 });

        var spawnArea = new MonsterSpawnArea
        {
            MonsterDefinition = definition,
            GameMap = map.Definition,
            X1 = position.X,
            Y1 = position.Y,
            X2 = position.X,
            Y2 = position.Y,
            Quantity = 1,
        };

        var monster = new Monster(
            spawnArea,
            definition,
            map,
            NullDropGenerator.Instance,
            new Mock<INpcIntelligence>().Object,
            gameContext.PlugInManager,
            gameContext.PathFinderPool);

        monster.Initialize();
        monster.Attributes[Stats.CurrentHealth] = 100;
        await map.AddAsync(monster).ConfigureAwait(false);
        return monster;
    }

    private sealed class TestAttackSkill : Skill
    {
        public TestAttackSkill()
        {
            this.Requirements = [];
            this.ConsumeRequirements = [];
            this.Range = 1;
            this.SkillType = SkillType.DirectHit;
            this.DamageType = DamageType.Curse;
        }
    }
}

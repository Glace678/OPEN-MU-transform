// <copyright file="MultiHitAndDelayedSkillLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections.Concurrent;
using System.Reflection;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// Deterministic regression tests for <see cref="SkillHitLifetime"/> guards and <see cref="TimeProvider"/> delays
/// across Dragon Roar, Rage, Nova, and Fire Scream.
/// </summary>
[TestFixture]
[NonParallelizable]
public class MultiHitAndDelayedSkillLifecycleTests
{
    private const short DarkSideSkillNumber = 263;
    private const short NovaStartSkillNumber = 58;
    private const short NovaEndSkillNumber = 40;
    private const short DragonRoarSkillNumber = 264;
    private const short FireScreamSkillNumber = 78;

    /// <summary>
    /// Dragon Roar applies all follow-up hits to a surviving target and stops follow-up hits when the target dies,
    /// respawns on the same map, enters a safezone, or the attacker dies or enters a safezone.
    /// </summary>
    /// <param name="scenario">The lifecycle mutation to apply after hit 1.</param>
    /// <param name="expectedHits">Expected total hit count on the extra target.</param>
    [TestCase("live", 4)]
    [TestCase("target-dies", 1)]
    [TestCase("target-respawns", 1)]
    [TestCase("target-safezone", 1)]
    [TestCase("attacker-dies", 1)]
    [TestCase("attacker-safezone", 1)]
    public async Task DragonRoar_FollowUpHits_RespectLifetimeAndSafezoneGuardsAsync(string scenario, int expectedHits)
    {
        var clock = new ManualVirtualTimeProvider();
        await using var game = CreateMultiMapContext(clock);
        await using var attacker = await CreateCombatPlayerAsync(game, mapNumber: 0, new Point(20, 20))
            .ConfigureAwait(false);
        var primaryTarget = await CreateMonsterAsync(game, attacker.CurrentMap!, new Point(21, 20), 5000)
            .ConfigureAwait(false);
        var extraHealth = scenario == "target-dies" ? 1 : 5000;
        var extraTarget = await CreateMonsterAsync(game, attacker.CurrentMap!, new Point(22, 20), extraHealth)
            .ConfigureAwait(false);

        var skillEntry = CreateSkillEntry(DragonRoarSkillNumber, numberOfHits: 4);
        var hits = new ConcurrentQueue<HitInfo>();
        ConfigureHitCallback(attacker, extraTarget, hit =>
        {
            hits.Enqueue(hit);
            if (hits.Count == 1)
            {
                ApplySyncMutation(scenario, attacker, extraTarget);
            }
        });

        await RunWithDeterministicRandomAsync(() => new DragonRoarSkillPlugIn().AfterTargetGotAttackedAsync(
            attacker,
            primaryTarget,
            skillEntry,
            primaryTarget.Position,
            new HitInfo(50, 0, default))).ConfigureAwait(false);

        Assert.That(hits.Count, Is.EqualTo(expectedHits));
    }

    /// <summary>
    /// Rage skill waves are driven by <see cref="Player.TimeProvider"/> at 200 ms cadence and reject wave 2 when the
    /// target respawns on the same map, enters safezone, or the attacker leaves the map, enters safezone, or respawns.
    /// </summary>
    /// <param name="scenario">The lifecycle mutation to apply between wave 1 and wave 2.</param>
    /// <param name="expectedHits">Expected total hit count across both waves.</param>
    [TestCase("live", 2)]
    [TestCase("target-respawns", 1)]
    [TestCase("target-safezone", 1)]
    [TestCase("attacker-safezone", 1)]
    [TestCase("attacker-map-change", 1)]
    [TestCase("attacker-respawns", 1)]
    public async Task RageSkill_Waves_UseTimeProviderAndSkillHitLifetimeAsync(string scenario, int expectedHits)
    {
        var clock = new ManualVirtualTimeProvider();
        await using var game = CreateMultiMapContext(clock);
        await using var attacker = await CreateCombatPlayerAsync(game, mapNumber: 0, new Point(20, 20))
            .ConfigureAwait(false);
        await LearnSkillAsync(attacker, DarkSideSkillNumber, range: 6).ConfigureAwait(false);
        var target = await CreateMonsterAsync(game, attacker.CurrentMap!, new Point(22, 20), 5000)
            .ConfigureAwait(false);

        var hits = new ConcurrentQueue<HitInfo>();
        ConfigureHitCallback(attacker, target, hits.Enqueue);

        await RunWithDeterministicRandomAsync(() => new RageSkillAttackAction()
            .AttackAsync(attacker, target.Id, (ushort)DarkSideSkillNumber)).ConfigureAwait(false);

        Assert.That(hits.Count, Is.EqualTo(0), "No wave should fire before virtual time advances.");

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(199), TimeSpan.FromMilliseconds(50))
            .ConfigureAwait(false);
        Assert.That(hits.Count, Is.EqualTo(0), "Wave 1 must not fire before 200 ms.");

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(1), TimeSpan.FromMilliseconds(1))
            .ConfigureAwait(false);
        await WaitForConditionAsync(() => hits.Count >= 1).ConfigureAwait(false);
        Assert.That(hits.Count, Is.EqualTo(1));

        await ApplyAsyncMutationAsync(scenario, game, attacker, target).ConfigureAwait(false);

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(200), TimeSpan.FromMilliseconds(50))
            .ConfigureAwait(false);
        if (expectedHits > 1)
        {
            await WaitForConditionAsync(() => hits.Count >= expectedHits).ConfigureAwait(false);
        }

        Assert.That(hits.Count, Is.EqualTo(expectedHits));
    }

    /// <summary>
    /// Nova charging and 500 ms detonation delay are driven by <see cref="Player.TimeProvider"/> and guard against
    /// target same-map respawn, target safezone entry, and caster map change, safezone entry, or respawn.
    /// </summary>
    /// <param name="scenario">The lifecycle mutation to apply during the 500 ms detonation delay.</param>
    /// <param name="expectedHits">Expected detonation hit count.</param>
    [TestCase("live", 1)]
    [TestCase("target-respawns", 0)]
    [TestCase("target-safezone", 0)]
    [TestCase("attacker-safezone", 0)]
    [TestCase("attacker-map-change", 0)]
    [TestCase("attacker-respawns", 0)]
    public async Task NovaSkill_Detonation_UsesTimeProviderAndSkillHitLifetimeAsync(string scenario, int expectedHits)
    {
        var clock = new ManualVirtualTimeProvider();
        await using var game = CreateMultiMapContext(clock);
        await using var attacker = await CreateCombatPlayerAsync(game, mapNumber: 0, new Point(20, 20))
            .ConfigureAwait(false);
        await ConfigureNovaSkillsAsync(game, attacker).ConfigureAwait(false);
        var target = await CreateMonsterAsync(game, attacker.CurrentMap!, new Point(22, 20), 5000)
            .ConfigureAwait(false);

        var stageUpdates = 0;
        var stageView = Mock.Get(attacker.ViewPlugIns.GetPlugIn<IShowSkillStageUpdatePlugIn>()!);
        stageView.Setup(p => p.UpdateSkillStageAsync(attacker, NovaStartSkillNumber, It.IsAny<byte>()))
            .Callback(() => Interlocked.Increment(ref stageUpdates))
            .Returns(ValueTask.CompletedTask);

        var detonationSignal = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var animationView = Mock.Get(attacker.ViewPlugIns.GetPlugIn<IShowSkillAnimationPlugIn>()!);
        animationView.Setup(p => p.ShowSkillAnimationAsync(attacker, attacker, NovaEndSkillNumber, true))
            .Callback(() => detonationSignal.TrySetResult())
            .Returns(ValueTask.CompletedTask);

        var hits = new ConcurrentQueue<HitInfo>();
        ConfigureHitCallback(attacker, target, hits.Enqueue);

        await new NovaSkillStartPlugin().PerformSkillAsync(attacker, target, (ushort)NovaStartSkillNumber)
            .ConfigureAwait(false);
        await WaitForConditionAsync(() => Volatile.Read(ref stageUpdates) >= 1).ConfigureAwait(false);
        Assert.That(hits.Count, Is.EqualTo(0), "Nova must not detonate while charging.");

        // Cancel charging so RunNovaAsync transitions immediately into AttackTargetsAsync (500 ms detonation delay).
        await new NovaSkillStopPlugin().PerformSkillAsync(attacker, target, (ushort)NovaEndSkillNumber)
            .ConfigureAwait(false);
        await detonationSignal.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.Delay(10).ConfigureAwait(false);

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(499), TimeSpan.FromMilliseconds(100))
            .ConfigureAwait(false);
        Assert.That(hits.Count, Is.EqualTo(0), "Nova must not detonate before 500 ms.");

        await ApplyAsyncMutationAsync(scenario, game, attacker, target).ConfigureAwait(false);

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(1), TimeSpan.FromMilliseconds(1))
            .ConfigureAwait(false);
        if (expectedHits > 0)
        {
            await WaitForConditionAsync(() => hits.Count >= expectedHits).ConfigureAwait(false);
        }

        Assert.That(hits.Count, Is.EqualTo(expectedHits));
    }

    /// <summary>
    /// Fire Scream explosion delay uses <see cref="Player.TimeProvider"/> (100 ms) and guards against target same-map
    /// respawn, target safezone entry, and attacker death/respawn, safezone entry, or map change.
    /// </summary>
    /// <param name="scenario">The lifecycle mutation to apply during the 100 ms explosion delay.</param>
    /// <param name="expectedHits">Expected explosion hit count.</param>
    [TestCase("live", 1)]
    [TestCase("target-respawns", 0)]
    [TestCase("target-safezone", 0)]
    [TestCase("attacker-safezone", 0)]
    [TestCase("attacker-map-change", 0)]
    [TestCase("attacker-respawns", 0)]
    public async Task FireScream_Explosion_UsesTimeProviderAndGuardsAsync(string scenario, int expectedHits)
    {
        var clock = new ManualVirtualTimeProvider();
        await using var game = CreateMultiMapContext(clock);
        await using var attacker = await CreateCombatPlayerAsync(game, mapNumber: 0, new Point(20, 20))
            .ConfigureAwait(false);
        var primaryTarget = await CreateMonsterAsync(game, attacker.CurrentMap!, new Point(21, 20), 5000)
            .ConfigureAwait(false);
        var splashTarget = await CreateMonsterAsync(game, attacker.CurrentMap!, new Point(22, 20), 5000)
            .ConfigureAwait(false);

        var hits = new ConcurrentQueue<HitInfo>();
        ConfigureHitCallback(attacker, splashTarget, hits.Enqueue);

        var skillEntry = CreateSkillEntry(FireScreamSkillNumber, numberOfHits: 1);
        var explosionTask = StartWithDeterministicRandom(() => new FireScreamSkillPlugIn()
            .AfterTargetGotAttackedAsync(
                attacker,
                primaryTarget,
                skillEntry,
                primaryTarget.Position,
                new HitInfo(100, 0, default)));

        Assert.That(explosionTask.IsCompleted, Is.False, "Explosion must await virtual 100 ms delay.");
        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(99), TimeSpan.FromMilliseconds(25))
            .ConfigureAwait(false);
        Assert.That(hits.Count, Is.EqualTo(0), "Explosion must not fire before 100 ms.");

        await ApplyAsyncMutationAsync(scenario, game, attacker, splashTarget).ConfigureAwait(false);

        await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(1), TimeSpan.FromMilliseconds(1))
            .ConfigureAwait(false);
        await explosionTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(hits.Count, Is.EqualTo(expectedHits));
    }

    /// <summary>
    /// Fire Scream falls back cleanly to <see cref="TimeProvider.System"/> when invoked by a non-<see cref="Player"/>
    /// attacker (such as a monster or custom <see cref="IAttacker"/>) without throwing null-reference errors.
    /// </summary>
    [Test]
    public async Task FireScream_NonPlayerAttacker_FallsBackToSystemTimeProviderWithoutErrorAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        await using var game = CreateMultiMapContext(clock);
        await using var observer = await CreateCombatPlayerAsync(game, mapNumber: 0, new Point(20, 20))
            .ConfigureAwait(false);
        var map = observer.CurrentMap!;
        var monsterAttacker = await CreateMonsterAsync(game, map, new Point(21, 20), 5000).ConfigureAwait(false);
        var splashTarget = await CreateMonsterAsync(game, map, new Point(22, 20), 5000).ConfigureAwait(false);
        var healthBefore = splashTarget.Attributes[Stats.CurrentHealth];

        var skillEntry = CreateSkillEntry(FireScreamSkillNumber, numberOfHits: 1);
        var explosionTask = StartWithDeterministicRandom(() => new FireScreamSkillPlugIn()
            .AfterTargetGotAttackedAsync(
                monsterAttacker,
                splashTarget,
                skillEntry,
                splashTarget.Position,
                new HitInfo(100, 0, default)));

        // Do not advance the virtual clock; non-Player attacker must resolve via TimeProvider.System.
        await explosionTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(splashTarget.Attributes[Stats.CurrentHealth], Is.EqualTo(healthBefore - 10));
    }

    private static void ApplySyncMutation(string scenario, Player attacker, Monster target)
    {
        switch (scenario)
        {
            case "target-respawns":
                RespawnMonsterSameMap(target);
                break;
            case "target-safezone":
                target.CurrentMap!.Terrain.SafezoneMap[target.Position.X, target.Position.Y] = true;
                break;
            case "attacker-dies":
                attacker.IsAlive = false;
                break;
            case "attacker-safezone":
                attacker.CurrentMap!.Terrain.SafezoneMap[attacker.Position.X, attacker.Position.Y] = true;
                break;
        }
    }

    private static async ValueTask ApplyAsyncMutationAsync(
        string scenario,
        GameContext game,
        Player attacker,
        Monster target)
    {
        switch (scenario)
        {
            case "target-respawns":
                RespawnMonsterSameMap(target);
                break;
            case "target-safezone":
                target.CurrentMap!.Terrain.SafezoneMap[target.Position.X, target.Position.Y] = true;
                break;
            case "attacker-safezone":
                attacker.CurrentMap!.Terrain.SafezoneMap[attacker.Position.X, attacker.Position.Y] = true;
                break;
            case "attacker-map-change":
                var map1Gate = game.Configuration.Maps.First(m => m.Number == 1).ExitGates.First();
                await attacker.WarpToAsync(map1Gate).ConfigureAwait(false);
                await attacker.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
                break;
            case "attacker-respawns":
                await RespawnPlayerSameMapAsync(attacker).ConfigureAwait(false);
                break;
        }
    }

    private static void RespawnMonsterSameMap(Monster target)
    {
        SetLastDeath(target, new DeathInformation(999, "respawn-test", new HitInfo(10, 0, default), 0));
    }

    private static ValueTask RespawnPlayerSameMapAsync(Player player)
    {
        SetLastDeath(player, new DeathInformation(999, "respawn-test", new HitInfo(10, 0, default), 0));
        player.IsAlive = true;
        return ValueTask.CompletedTask;
    }

    private static void SetLastDeath(object actor, DeathInformation death)
    {
        var prop = actor.GetType().GetProperty(nameof(IAttackable.LastDeath))!;
        var declaringProp = prop.DeclaringType!.GetProperty(nameof(IAttackable.LastDeath))!;
        var setter = declaringProp.GetSetMethod(nonPublic: true)!;
        setter.Invoke(actor, [death]);
    }

    private static void ConfigureHitCallback(Player observer, IAttackable target, Action<HitInfo> onHit)
    {
        var view = Mock.Get(observer.ViewPlugIns.GetPlugIn<IShowHitPlugIn>()!);
        view.Setup(p => p.ShowHitAsync(target, It.IsAny<HitInfo>()))
            .Callback<IAttackable, HitInfo>((_, hit) => onHit(hit))
            .Returns(ValueTask.CompletedTask);
    }

    private static SkillEntry CreateSkillEntry(short skillNumber, short numberOfHits)
    {
        return new SkillEntry
        {
            Skill = new Basic.Skill
            {
                Number = skillNumber,
                Range = 6,
                SkillType = SkillType.AreaSkillExplicitTarget,
                DamageType = DamageType.Physical,
                NumberOfHitsPerAttack = numberOfHits,
            },
        };
    }

    private static ValueTask LearnSkillAsync(Player player, short skillNumber, short range)
    {
        var skill = new Basic.Skill
        {
            Number = skillNumber,
            Range = range,
            SkillType = SkillType.DirectHit,
            DamageType = DamageType.Physical,
            NumberOfHitsPerAttack = 1,
        };
        return player.SkillList!.AddLearnedSkillAsync(skill);
    }

    private static async ValueTask ConfigureNovaSkillsAsync(GameContext game, Player player)
    {
        var novaStart = new Basic.Skill
        {
            Number = NovaStartSkillNumber,
            Range = 6,
            SkillType = SkillType.Other,
        };
        game.Configuration.Skills.Add(novaStart);

        var novaEnd = new Basic.Skill
        {
            Number = NovaEndSkillNumber,
            Range = 6,
            SkillType = SkillType.DirectHit,
            DamageType = DamageType.Wizardry,
            NumberOfHitsPerAttack = 1,
        };
        game.Configuration.Skills.Add(novaEnd);
        await player.SkillList!.AddLearnedSkillAsync(novaEnd).ConfigureAwait(false);
    }

    private static async ValueTask<Player> CreateCombatPlayerAsync(GameContext game, short mapNumber, Point position)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        var mapDef = game.Configuration.Maps.First(m => m.Number == mapNumber);
        var gate = new Basic.ExitGate
        {
            Map = mapDef,
            X1 = position.X,
            X2 = position.X,
            Y1 = position.Y,
            Y2 = position.Y,
        };
        await player.WarpToAsync(gate).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

        var attributes = player.Attributes!;
        attributes.AddElement(new ConstantElement(1000), Stats.AttackRatePvm);
        attributes.AddElement(new ConstantElement(80), Stats.MinimumPhysBaseDmg);
        attributes.AddElement(new ConstantElement(80), Stats.MaximumPhysBaseDmg);
        attributes.AddElement(new ConstantElement(80), Stats.MinimumWizBaseDmg);
        attributes.AddElement(new ConstantElement(80), Stats.MaximumWizBaseDmg);
        attributes[Stats.CurrentMana] = 500;
        attributes[Stats.CurrentAbility] = 500;
        return player;
    }

    private static async ValueTask<Monster> CreateMonsterAsync(
        GameContext game,
        GameMap map,
        Point position,
        int health)
    {
        var def = new Basic.MonsterDefinition
        {
            Number = 3,
            Designation = "TestMonster",
            AttackRange = 1,
            ViewRange = 5,
            MoveRange = 0,
        };
        def.Attributes.Add(new Basic.MonsterAttribute
        {
            AttributeDefinition = Stats.MaximumHealth,
            Value = health,
        });
        def.Attributes.Add(new Basic.MonsterAttribute
        {
            AttributeDefinition = Stats.DefenseRatePvm,
            Value = 0,
        });
        def.Attributes.Add(new Basic.MonsterAttribute
        {
            AttributeDefinition = Stats.DefensePvm,
            Value = 0,
        });

        var spawn = new Basic.MonsterSpawnArea
        {
            MonsterDefinition = def,
            GameMap = map.Definition,
            X1 = position.X,
            X2 = position.X,
            Y1 = position.Y,
            Y2 = position.Y,
            Quantity = 1,
        };
        var monster = new Monster(
            spawn,
            def,
            map,
            NullDropGenerator.Instance,
            new Mock<INpcIntelligence>().Object,
            game.PlugInManager,
            game.PathFinderPool);
        monster.Initialize();
        await map.AddAsync(monster).ConfigureAwait(false);
        return monster;
    }

    private static GameContext CreateMultiMapContext(TimeProvider clock)
    {
        var provider = new InMemoryPersistenceContextProvider();
        var ctx = provider.CreateNewContext();
        var config = ctx.CreateNew<Basic.GameConfiguration>();
        config.MaximumPartySize = 5;
        config.RecoveryInterval = int.MaxValue;
        config.MaximumInventoryMoney = int.MaxValue;
        config.MaximumVaultMoney = int.MaxValue;
        config.ItemDropDuration = TimeSpan.FromMinutes(1);
        config.GlobalBaseAttributeValues.Add(
            ctx.CreateNew<ConstValueAttribute>(1, Stats.MoneyAmountRate, AggregateType.AddRaw));

        for (short mapNum = 0; mapNum <= 1; mapNum++)
        {
            var mapDef = ctx.CreateNew<Basic.GameMapDefinition>();
            mapDef.Number = mapNum;
            mapDef.Name = $"Map_{mapNum}";
            mapDef.TerrainData = new byte[ushort.MaxValue + 3];
            var gate = ctx.CreateNew<Basic.ExitGate>();
            gate.Map = mapDef;
            gate.X1 = 10;
            gate.X2 = 10;
            gate.Y1 = 10;
            gate.Y2 = 10;
            gate.IsSpawnGate = true;
            mapDef.ExitGates.Add(gate);
            config.Maps.Add(mapDef);
        }

        config.CharacterClasses.Add(TransitionTestData.CreateClass(ctx, config.Maps.First(), false));

        var mapInitializer = new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var game = new GameContext(
            config,
            provider,
            mapInitializer,
            NullLoggerFactory.Instance,
            new PlugInManager(null, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator())
        {
            TimeProvider = clock,
        };
        mapInitializer.PlugInManager = game.PlugInManager;
        mapInitializer.PathFinderPool = game.PathFinderPool;
        return game;
    }

    private static async ValueTask RunWithDeterministicRandomAsync(Func<ValueTask> action)
    {
        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previous = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new FixedLowRandom());
            await action().ConfigureAwait(false);
        }
        finally
        {
            randomField.SetValue(null, previous);
        }
    }

    private static Task StartWithDeterministicRandom(Func<ValueTask> action)
    {
        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previous = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new FixedLowRandom());
            return action().AsTask();
        }
        finally
        {
            randomField.SetValue(null, previous);
        }
    }

    private static async ValueTask WaitForConditionAsync(Func<bool> predicate)
    {
        for (var i = 0; i < 100 && !predicate(); i++)
        {
            await Task.Delay(5).ConfigureAwait(false);
        }
    }

    private sealed class FixedLowRandom : Random
    {
        public override double NextDouble() => 0.1;
    }
}

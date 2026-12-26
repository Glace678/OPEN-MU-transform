// <copyright file="KillLootSnapshotTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Verify kill-time loot snapshot isolation and saturated XP summation.
// Entry: NUnit test cases covering delayed drops, map warps, party exits, and XP overflow.
// Collaborators: AttackableNpcBase, DefaultDropGenerator, Party, GameMap, DroppedItem, DroppedMoney.
// Invariant: Mutations during the drop delay never alter death coordinates, map table, or owners.
namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;
using NUnit.Framework;

/// <summary>
/// Tests for kill-time loot snapshotting in <see cref="AttackableNpcBase"/> and
/// map-definition overrides in <see cref="DefaultDropGenerator"/>.
/// </summary>
[TestFixture]
public class KillLootSnapshotTests
{
    /// <summary>
    /// Verifies that mutating monster position, warping the killer to another map, and having the
    /// killer leave their party during the drop delay does not alter drop coordinates, map drop
    /// table selection, or original party item ownership.
    /// </summary>
    [Test]
    public async Task DelayedDrop_UsesSnapshottedPositionMapAndPartyOwners_WhenMutatedDuringDelayAsync()
    {
        var killer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = killer.GameContext;
        gameContext.Configuration.ShouldDropMoney = true;

        var deathMapItem = CreateItemDefinition(group: 14, number: 13, dropLevel: 1);
        var townMapItem = CreateItemDefinition(group: 14, number: 14, dropLevel: 1);
        var deathMap = killer.CurrentMap!;
        deathMap.Definition.DropItemGroups.Add(CreateGuaranteedItemGroup(deathMapItem));

        var townMapDefinition = CreateMapDefinition(number: 1);
        townMapDefinition.DropItemGroups.Add(CreateGuaranteedItemGroup(townMapItem));
        gameContext.Configuration.Maps.Add(townMapDefinition);
        var townMap = await gameContext.GetMapAsync(1).ConfigureAwait(false);
        Assert.That(townMap, Is.Not.Null);

        var teammate = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        var stranger = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        var party = new Party(new PartyManager(5, new NullLogger<Party>()), 5, new NullLogger<Party>());
        await party.AddAsync(killer).ConfigureAwait(false);
        await party.AddAsync(teammate).ConfigureAwait(false);

        var deathPosition = new Point(40, 40);
        var dropGenerator = new DefaultDropGenerator(gameContext.Configuration, CreateZeroRandomizer());
        var npc = CreateGatedNpc(deathMap, deathPosition, dropGenerator, gameContext.PlugInManager, numberOfDrops: 1);

        var deathMapDropAdded = new TaskCompletionSource<DroppedItem>(TaskCreationOptions.RunContinuationsAsynchronously);
        var townMapDropCount = 0;
        deathMap.ObjectAdded += args =>
        {
            if (args.Object is DroppedItem dropped)
            {
                deathMapDropAdded.TrySetResult(dropped);
            }

            return ValueTask.CompletedTask;
        };
        townMap!.ObjectAdded += args =>
        {
            if (args.Object is DroppedItem or DroppedMoney)
            {
                townMapDropCount++;
            }

            return ValueTask.CompletedTask;
        };

        await npc.TriggerDeathAsync(killer).ConfigureAwait(false);
        await npc.DelayEntered.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Mutate live state during the 1-second delay window.
        npc.Position = new Point(120, 120);
        await killer.WarpToAsync(new ExitGate
        {
            Map = townMapDefinition,
            X1 = 50,
            X2 = 50,
            Y1 = 50,
            Y2 = 50,
        }).ConfigureAwait(false);
        await killer.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        await party.KickMySelfAsync(killer).ConfigureAwait(false);

        Assert.That(killer.CurrentMap, Is.SameAs(townMap));
        Assert.That(killer.Party, Is.Null);

        npc.ReleaseDelay();
        var droppedItem = await deathMapDropAdded.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(droppedItem.CurrentMap, Is.SameAs(deathMap));
        Assert.That(droppedItem.Position, Is.EqualTo(deathPosition));
        Assert.That(droppedItem.Item.Definition, Is.EqualTo(deathMapItem));
        Assert.That(townMapDropCount, Is.EqualTo(0));

        // Non-party stranger is blocked during owner priority; original teammate keeps ownership.
        var strangerPickup = await droppedItem.TryPickUpByAsync(stranger).ConfigureAwait(false);
        Assert.That(strangerPickup.Success, Is.False);

        var teammatePickup = await droppedItem.TryPickUpByAsync(teammate).ConfigureAwait(false);
        Assert.That(teammatePickup.Success, Is.True);
    }

    /// <summary>
    /// Verifies that delayed Zen drops land at the snapshotted death coordinates on the death map
    /// even if the monster respawns at new coordinates during the delay.
    /// </summary>
    [Test]
    public async Task DelayedMoneyDrop_UsesSnapshottedPositionAndMap_WhenNpcMovesDuringDelayAsync()
    {
        var killer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = killer.GameContext;
        gameContext.Configuration.ShouldDropMoney = true;

        var deathMap = killer.CurrentMap!;
        deathMap.Definition.DropItemGroups.Add(CreateGuaranteedMoneyGroup());

        var deathPosition = new Point(33, 44);
        var dropGenerator = new DefaultDropGenerator(gameContext.Configuration, CreateZeroRandomizer());
        var npc = CreateGatedNpc(deathMap, deathPosition, dropGenerator, gameContext.PlugInManager, numberOfDrops: 1);

        var droppedMoneyTcs = new TaskCompletionSource<DroppedMoney>(TaskCreationOptions.RunContinuationsAsynchronously);
        deathMap.ObjectAdded += args =>
        {
            if (args.Object is DroppedMoney money)
            {
                droppedMoneyTcs.TrySetResult(money);
            }

            return ValueTask.CompletedTask;
        };

        await npc.TriggerDeathAsync(killer).ConfigureAwait(false);
        await npc.DelayEntered.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        npc.Position = new Point(150, 160);
        npc.ReleaseDelay();

        var droppedMoney = await droppedMoneyTcs.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(droppedMoney.CurrentMap, Is.SameAs(deathMap));
        Assert.That(droppedMoney.Position, Is.EqualTo(deathPosition));
        Assert.That(droppedMoney.Amount, Is.GreaterThan(0u));
    }

    /// <summary>
    /// Verifies that five 600,000,000 experience shares saturate to <see cref="int.MaxValue"/>
    /// instead of wrapping negative in unchecked 32-bit addition.
    /// </summary>
    [Test]
    public async Task SumClampedExperience_FiveHighRatePartyShares_SaturatesToIntMaxValueAsync()
    {
        var killer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        const int shareExperience = 600_000_000;
        var shares = new ExperienceShare[]
        {
            new(killer, shareExperience),
            new(killer, shareExperience),
            new(killer, shareExperience),
            new(killer, shareExperience),
            new(killer, shareExperience),
        };

        // Confirm the legacy unchecked int sum would have wrapped negative.
        var uncheckedSum = unchecked(shareExperience * 5);
        Assert.That(uncheckedSum, Is.EqualTo(-1_294_967_296));

        var clamped = AttackableNpcBase.SumClampedExperience(shares);
        Assert.That(clamped, Is.EqualTo(int.MaxValue));

        // Verify negative totals clamp to 0 and normal totals remain exact.
        var negativeShares = new ExperienceShare[] { new(killer, -100) };
        Assert.That(AttackableNpcBase.SumClampedExperience(negativeShares), Is.EqualTo(0));

        var normalShares = new ExperienceShare[] { new(killer, 1200), new(killer, 800) };
        Assert.That(AttackableNpcBase.SumClampedExperience(normalShares), Is.EqualTo(2000));
    }

    /// <summary>
    /// Verifies that feeding saturated high-rate party XP into <see cref="DefaultDropGenerator"/>
    /// produces saturated Zen rather than collapsing to 1 Zen from negative wrap-around.
    /// </summary>
    [Test]
    public async Task HighRatePartyZenDrop_WithSaturatedExperience_DoesNotCollapseAsync()
    {
        var killer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        killer.CurrentMap!.Definition.DropItemGroups.Add(CreateGuaranteedMoneyGroup());

        var shares = Enumerable.Repeat(new ExperienceShare(killer, 600_000_000), 5).ToArray();
        var totalExperience = AttackableNpcBase.SumClampedExperience(shares);

        var generator = new DefaultDropGenerator(killer.GameContext.Configuration, CreateZeroRandomizer());
        var monster = CreateMonsterDefinition(numberOfDrops: 1, level: 50);
        var (_, money) = await generator.GenerateItemDropsAsync(
            monster,
            totalExperience,
            killer,
            killer.CurrentMap.Definition).ConfigureAwait(false);

        Assert.That(money, Is.EqualTo((uint)((long)int.MaxValue + 7)));
    }

    /// <summary>
    /// Verifies that <see cref="DefaultDropGenerator.GenerateItemDropsAsync(MonsterDefinition, int, Player, GameMapDefinition?)"/>
    /// uses the supplied death map definition even when the player has warped to another map.
    /// </summary>
    [Test]
    public async Task GenerateItemDropsAsync_UsesExplicitMapDefinition_OverKillerCurrentMapAsync()
    {
        var killer = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var deathMapItem = CreateItemDefinition(group: 14, number: 13, dropLevel: 1);
        var currentMapItem = CreateItemDefinition(group: 14, number: 14, dropLevel: 1);

        var deathMapDefinition = CreateMapDefinition(number: 2);
        deathMapDefinition.DropItemGroups.Add(CreateGuaranteedItemGroup(deathMapItem));
        killer.CurrentMap!.Definition.DropItemGroups.Add(CreateGuaranteedItemGroup(currentMapItem));

        var generator = new DefaultDropGenerator(killer.GameContext.Configuration, CreateZeroRandomizer());
        var monster = CreateMonsterDefinition(numberOfDrops: 1, level: 10);
        var (items, _) = await generator.GenerateItemDropsAsync(
            monster,
            100,
            killer,
            deathMapDefinition).ConfigureAwait(false);

        var dropped = items.SingleOrDefault();
        Assert.That(dropped, Is.Not.Null);
        Assert.That(dropped!.Definition, Is.EqualTo(deathMapItem));
    }

    private static IRandomizer CreateZeroRandomizer()
    {
        var randomizer = new Mock<IRandomizer>();
        randomizer.Setup(r => r.NextInt(It.IsAny<int>(), It.IsAny<int>()))
            .Returns((int min, int _) => min);
        randomizer.Setup(r => r.NextDouble()).Returns(0.0);
        return randomizer.Object;
    }

    private static GameMapDefinition CreateMapDefinition(short number)
    {
        var map = new Mock<GameMapDefinition>();
        map.SetupAllProperties();
        map.Setup(m => m.DropItemGroups).Returns(new List<DropItemGroup>());
        map.Setup(m => m.MonsterSpawns).Returns(new List<MonsterSpawnArea>());
        map.Setup(m => m.ExitGates).Returns(new List<ExitGate>());
        map.Object.Number = number;
        map.Object.Name = $"TestMap{number}";
        map.Object.TerrainData = new byte[ushort.MaxValue + 3];
        return map.Object;
    }

    private static ItemDefinition CreateItemDefinition(byte group, short number, byte dropLevel)
    {
        var item = new Mock<ItemDefinition>();
        item.SetupAllProperties();
        item.Setup(i => i.PossibleItemOptions).Returns(new List<ItemOptionDefinition>());
        item.Setup(i => i.PossibleItemSetGroups).Returns(new List<ItemSetGroup>());
        item.Setup(i => i.BasePowerUpAttributes).Returns(new List<ItemBasePowerUpDefinition>());
        item.Setup(i => i.Requirements).Returns(new List<AttributeRequirement>());
        item.Object.Group = group;
        item.Object.Number = number;
        item.Object.DropLevel = dropLevel;
        item.Object.Width = 1;
        item.Object.Height = 1;
        item.Object.Durability = 1;
        item.Object.DropsFromMonsters = true;
        return item.Object;
    }

    private static DropItemGroup CreateGuaranteedItemGroup(ItemDefinition item)
    {
        var group = new Mock<DropItemGroup>();
        group.SetupAllProperties();
        group.Object.Chance = 1.0;
        group.Object.ItemType = SpecialItemType.RandomItem;
        group.Setup(g => g.PossibleItems).Returns(new List<ItemDefinition> { item });
        return group.Object;
    }

    private static DropItemGroup CreateGuaranteedMoneyGroup()
    {
        var group = new Mock<DropItemGroup>();
        group.SetupAllProperties();
        group.Object.Chance = 1.0;
        group.Object.ItemType = SpecialItemType.Money;
        group.Setup(g => g.PossibleItems).Returns(new List<ItemDefinition>());
        return group.Object;
    }

    private static MonsterDefinition CreateMonsterDefinition(int numberOfDrops, byte level)
    {
        var monster = new Mock<MonsterDefinition>();
        monster.SetupAllProperties();
        monster.Setup(m => m.DropItemGroups).Returns(new List<DropItemGroup>());
        monster.Setup(m => m.Attributes).Returns(new List<MonsterAttribute>
        {
            new() { AttributeDefinition = Stats.Level, Value = level },
            new() { AttributeDefinition = Stats.MaximumHealth, Value = 100 },
        });
        monster.Object.ObjectKind = NpcObjectKind.Monster;
        monster.Object.NumberOfMaximumItemDrops = numberOfDrops;
        return monster.Object;
    }

    private static GatedDropNpc CreateGatedNpc(
        GameMap map,
        Point position,
        IDropGenerator dropGenerator,
        PlugInManager plugInManager,
        int numberOfDrops)
    {
        var spawnArea = new MonsterSpawnArea
        {
            X1 = position.X,
            X2 = position.X,
            Y1 = position.Y,
            Y2 = position.Y,
        };
        var definition = CreateMonsterDefinition(numberOfDrops, level: 10);
        var npc = new GatedDropNpc(spawnArea, definition, map, dropGenerator, plugInManager);
        npc.Position = position;
        return npc;
    }

    private sealed class GatedDropNpc : AttackableNpcBase
    {
        private readonly TaskCompletionSource _delayEntered = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly TaskCompletionSource _releaseDelay = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public GatedDropNpc(
            MonsterSpawnArea spawnInfo,
            MonsterDefinition stats,
            GameMap map,
            IDropGenerator dropGenerator,
            PlugInManager plugInManager)
            : base(spawnInfo, stats, map, null, dropGenerator, plugInManager)
        {
        }

        public Task DelayEntered => this._delayEntered.Task;

        public void ReleaseDelay() => this._releaseDelay.TrySetResult();

        public ValueTask TriggerDeathAsync(IAttacker attacker) => this.OnDeathAsync(attacker);

        public override ValueTask ReflectDamageAsync(IAttacker reflector, uint damage) => ValueTask.CompletedTask;

        public override ValueTask ApplyPoisonDamageAsync(IAttacker initialAttacker, uint damage) => ValueTask.CompletedTask;

        public override ValueTask ApplyBleedingDamageAsync(IAttacker initialAttacker, uint damage) => ValueTask.CompletedTask;

        protected override ValueTask WaitForDropDelayAsync()
        {
            this._delayEntered.TrySetResult();
            return new ValueTask(this._releaseDelay.Task);
        }
    }
}

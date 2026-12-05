// <copyright file="CombatPipelineTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using Basic = MUnique.OpenMU.Persistence.BasicModel;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.ItemConsumeActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.PlugIns;

[TestFixture]
public class CombatPipelineTests
{
    [Test]
    public async Task FiftyPlayersContendForEightDropsWithoutCreatingMoneyAsync()
    {
        var first = await PlayerTestHelper.CreatePlayerAsync();
        first.GameContext.Configuration.MaximumInventoryMoney = int.MaxValue;
        var players = new List<Player> { first };
        for (int i = 1; i < 50; i++) players.Add(await PlayerTestHelper.CreatePlayerAsync(first.GameContext));
        foreach (var p in players) p.Money = 0;
        var map = first.CurrentMap!;
        var drops = new List<DroppedMoney>();
        for (uint i = 1; i <= 8; i++)
        {
            var drop = new DroppedMoney(100 * i, first.Position, map);
            await map.AddAsync(drop);
            drops.Add(drop);
        }

        var gear = new List<DroppedItem>();
        for (int i = 0; i < 6; i++)
        {
            var item = new Basic.Item { Id = Guid.NewGuid(), Definition = new Basic.ItemDefinition { Width = 1, Height = 1, Durability = 1 }, Durability = 1 };
            var drop = new DroppedItem(item, first.Position, map, null, null);
            await map.AddAsync(drop);
            gear.Add(drop);
        }

        var action = new PickupItemAction();
        var go = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var jobs = players.Select(async player =>
        {
            await go.Task;
            foreach (var drop in drops) await action.PickupItemAsync(player, drop.Id);
            foreach (var drop in gear) await action.PickupItemAsync(player, drop.Id);
        }).ToArray();
        go.SetResult();
        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromSeconds(15));
        Assert.That(players.Sum(p => p.Money), Is.EqualTo(3600));
        foreach (var drop in gear)
        {
            Assert.That(players.Sum(p => p.Inventory!.Items.Count(i => ReferenceEquals(i, drop.Item))), Is.EqualTo(1));
            Assert.That(map.GetDrop(drop.Id), Is.Null);
        }

        Assert.That(drops.All(d => map.GetDrop(d.Id) is null), Is.True);
    }

    private sealed class Wearable : Basic.ItemDefinition
    {
        public override ICollection<CharacterClass> QualifiedCharacters { get; protected set; } = new List<CharacterClass>();
    }

    [Test]
    public async Task ConcurrentEquipmentMovesPotionAndProgressSaveConserveInventoryAndAttributesAsync()
    {
        var game = GameContextTestHelper.CreateGameContext([new PlugInConfiguration { TypeId = typeof(SmallHealthPotionConsumeHandlerPlugIn).GUID, IsActive = true }]);
        var p = await PlayerTestHelper.CreatePlayerAsync(game);
        var slot = new Basic.ItemSlotType();
        slot.ItemSlots.Add(2);
        var def = new Wearable { Width = 1, Height = 1, Durability = 1, ItemSlot = slot };
        def.QualifiedCharacters.Add(p.SelectedCharacter!.CharacterClass!);
        def.BasePowerUpAttributes.Add(new Basic.ItemBasePowerUpDefinition { TargetAttribute = Stats.TotalStrength, BaseValue = 7, AggregateType = AggregateType.AddRaw });
        var helm = new Basic.Item { Definition = def, Durability = 1 };
        var potion = new Basic.Item { Definition = new Basic.ItemDefinition { Group = 14, Number = 1, Width = 1, Height = 1, Durability = 64 }, Durability = 32 };
        Assert.That(await p.Inventory!.AddItemAsync(20, helm), Is.True);
        Assert.That(await p.Inventory.AddItemAsync(21, potion), Is.True);
        var strength = p.Attributes![Stats.TotalStrength];
        var move = new MoveItemAction();
        var consume = new ItemConsumeAction();
        await move.MoveItemAsync(p, 20, Storages.Inventory, 2, Storages.Inventory);
        Assert.That(p.Inventory.GetItem(2), Is.SameAs(helm));
        Assert.That(p.Attributes[Stats.TotalStrength], Is.EqualTo(strength + 7));
        var go = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var jobs = Enumerable.Range(0, 96).Select(async i =>
        {
            await go.Task;
            switch (i % 4)
            {
                case 0: await move.MoveItemAsync(p, 2, Storages.Inventory, 20, Storages.Inventory); break;
                case 1: await move.MoveItemAsync(p, 20, Storages.Inventory, 2, Storages.Inventory); break;
                case 2: await consume.HandleConsumeRequestAsync(p, 21, 0, FruitUsage.Undefined); break;
                default: Assert.That(await p.SaveProgressAsync(), Is.True); break;
            }
        }).ToArray();
        go.SetResult();
        await Task.WhenAll(jobs).WaitAsync(TimeSpan.FromSeconds(10));
        if (p.Inventory.GetItem(2) is not null) await move.MoveItemAsync(p, 2, Storages.Inventory, 20, Storages.Inventory);
        Assert.That(p.Inventory.GetItem(20), Is.SameAs(helm));
        Assert.That(p.Inventory.Items.Count(i => ReferenceEquals(i, helm)), Is.EqualTo(1));
        Assert.That(p.Attributes[Stats.TotalStrength], Is.EqualTo(strength));
        Assert.That(potion.Durability, Is.InRange(8, 31));
        Assert.That(p.Attributes[Stats.CurrentHealth], Is.InRange(0f, p.Attributes[Stats.MaximumHealth]));
    }

    [Test]
    public async Task PotionStepDoesNotHealAnActorThatDiedDuringItsDelayAsync()
    {
        var p = await PlayerTestHelper.CreatePlayerAsync();
        p.Attributes![Stats.CurrentHealth] = 1;
        var config = new RecoverConsumeHandlerConfiguration { RecoverSteps = { new RecoverStep { Delay = TimeSpan.FromMilliseconds(20), RecoverPercentage = 100 } } };
        var delayed = new SmallHealthPotionConsumeHandlerPlugIn().RecoverByStepsAsync(p, p.SelectedCharacter, new SkillHitLifetime(p), 0, config, 25);
        p.IsAlive = false;
        await delayed;
        Assert.That(p.Attributes[Stats.CurrentHealth], Is.EqualTo(1));
    }

    [Test]
    public async Task InFlightMultiHitsCannotStrikeTheNextLifeAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync();
        var monster = new Mock<IAttackable>();
        monster.SetupGet(m => m.CurrentMap).Returns(player.CurrentMap);
        monster.SetupGet(m => m.IsAlive).Returns(true);
        var entry = new SkillEntry { Skill = new Skill { Number = 125, NumberOfHitsPerAttack = 4 } };
        var arrived = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var respawned = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        int count = 0;
        DeathInformation? life = null;
        monster.SetupGet(m => m.LastDeath).Returns(() => Volatile.Read(ref life));
        async ValueTask<HitInfo?> Strike()
        {
            if (Interlocked.Increment(ref count) == 16) arrived.SetResult();
            await respawned.Task;
            return new HitInfo(1, 0, default);
        }

        monster.Setup(m => m.AttackByAsync(player, entry, false, 0.25, It.IsAny<bool?>())).Returns(Strike);
        var action = new AreaSkillAttackAction();
        var inFlight = Enumerable.Range(0, 16).Select(_ => action.ApplySkillAsync(player, entry, monster.Object, player.Position, false).AsTask()).ToArray();
        await arrived.Task.WaitAsync(TimeSpan.FromSeconds(3));
        Volatile.Write(ref life, new DeathInformation(1, "arena", new HitInfo(1, 0, default), 125));
        respawned.SetResult();
        await Task.WhenAll(inFlight);
        Assert.That(count, Is.EqualTo(16), "The other 48 streak hits must not carry over to the respawn.");
    }

    [Test]
    public async Task SameMapRespawnChangesLifetimeEvenWithIdenticalKillRecordsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync();
        var target = new Mock<IAttackable>();
        target.SetupGet(a => a.CurrentMap).Returns(player.CurrentMap);
        target.SetupGet(a => a.IsAlive).Returns(true);
        var first = new DeathInformation(1, "normal hit", default, 2);
        target.SetupGet(a => a.LastDeath).Returns(first);
        var selected = new SkillHitLifetime(target.Object);
        Assert.That(selected.IsCurrent(target.Object), Is.True);
        target.SetupGet(a => a.IsAlive).Returns(false);
        Assert.That(selected.IsCurrent(target.Object), Is.False);
        target.SetupGet(a => a.IsAlive).Returns(true);
        target.SetupGet(a => a.LastDeath).Returns(first with { });
        Assert.That(selected.IsCurrent(target.Object), Is.False);
    }
}

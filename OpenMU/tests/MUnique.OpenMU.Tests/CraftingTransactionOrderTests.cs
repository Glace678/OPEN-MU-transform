// <copyright file="CraftingTransactionOrderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration.ItemCrafting;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.Craftings;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.NPC;
using MUnique.OpenMU.Tests.Economy;

/// <summary>
/// Tests for 70-01: synthesis must not charge/destroy materials before confirming
/// success, and any failure path (exception OR empty result) must refund the player
/// with no net asset loss.
/// </summary>
[TestFixture]
public class CraftingTransactionOrderTests
{
    private class ThrowingCraftingHandler : BaseItemCraftingHandler
    {
        private readonly int _price;

        public ThrowingCraftingHandler(int price = 1000)
        {
            this._price = price;
        }

        public Item? ConsumedItem { get; private set; }

        public override CraftingResult? TryGetRequiredItems(Player player, out IList<CraftingRequiredItemLink> items, out byte successRate)
        {
            successRate = 100;
            var storage = player.TemporaryStorage!;
            this.ConsumedItem = storage.Items.First();

            var req = new ItemCraftingRequiredItem
            {
                Reference = 1,
                MinimumAmount = 1,
                MaximumAmount = 1,
                SuccessResult = MixResult.Disappear,
                FailResult = MixResult.StaysAsIs,
            };

            items = new List<CraftingRequiredItemLink>
            {
                new(new List<Item> { this.ConsumedItem }, req),
            };
            return null;
        }

        protected override int GetPrice(byte successRate, IList<CraftingRequiredItemLink> requiredItems)
        {
            return this._price;
        }

        protected override async ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
            IList<CraftingRequiredItemLink> requiredItems, Player player, byte socketSlot, byte successRate)
        {
            throw new InvalidOperationException("Simulated mid-synthesis failure");
        }
    }

    /// <summary>
    /// A crafting handler that returns an EMPTY list from CreateOrModifyResultItemsAsync
    /// (no exception, just no result produced). This is the corner case where the old
    /// code would still destroy materials and keep the zen.
    /// </summary>
    private class EmptyResultCraftingHandler : BaseItemCraftingHandler
    {
        private readonly int _price;

        public EmptyResultCraftingHandler(int price = 1000)
        {
            this._price = price;
        }

        public Item? ConsumedItem { get; private set; }

        public override CraftingResult? TryGetRequiredItems(Player player, out IList<CraftingRequiredItemLink> items, out byte successRate)
        {
            successRate = 100;
            var storage = player.TemporaryStorage!;
            this.ConsumedItem = storage.Items.First();

            var req = new ItemCraftingRequiredItem
            {
                Reference = 1,
                MinimumAmount = 1,
                MaximumAmount = 1,
                SuccessResult = MixResult.Disappear,
                FailResult = MixResult.StaysAsIs,
            };

            items = new List<CraftingRequiredItemLink>
            {
                new(new List<Item> { this.ConsumedItem }, req),
            };
            return null;
        }

        protected override int GetPrice(byte successRate, IList<CraftingRequiredItemLink> requiredItems)
        {
            return this._price;
        }

        protected override ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
            IList<CraftingRequiredItemLink> requiredItems, Player player, byte socketSlot, byte successRate)
        {
            // Return an empty list: no result produced, no exception thrown.
            return ValueTask.FromResult(new List<Item>());
        }
    }

    [Test]
    public async Task MidSynthesisException_RefundsPriceAndKeepsItems()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        player.Money = 10000;
        var initialMoney = player.Money;

        var item = new Item
        {
            Definition = new MUnique.OpenMU.DataModel.Configuration.Items.ItemDefinition { Width = 1, Height = 1 },
            Durability = 1,
        };
        await player.TemporaryStorage!.AddItemAsync(item).ConfigureAwait(false);

        var handler = new ThrowingCraftingHandler(price: 1000);
        var (result, _) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Failed),
            "Mid-synthesis exception must result in CraftingResult.Failed, not an unhandled exception.");

        Assert.That(player.Money, Is.EqualTo(initialMoney),
            "Player money must be refunded to its original value after a mid-synthesis exception.");

        var remainingItems = player.TemporaryStorage!.Items.ToList();
        Assert.That(remainingItems, Has.Count.EqualTo(1),
            "Input items must not be destroyed when CreateOrModify throws.");
        Assert.That(remainingItems.First(), Is.SameAs(item),
            "The original item must still be present.");
    }

    [Test]
    public async Task EmptyResultProduced_RefundsPriceAndKeepsItems()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        player.Money = 10000;
        var initialMoney = player.Money;

        var item = new Item
        {
            Definition = new MUnique.OpenMU.DataModel.Configuration.Items.ItemDefinition { Width = 1, Height = 1 },
            Durability = 1,
        };
        await player.TemporaryStorage!.AddItemAsync(item).ConfigureAwait(false);

        var handler = new EmptyResultCraftingHandler(price: 1000);
        var (result, _) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Failed),
            "Empty result must return CraftingResult.Failed.");

        Assert.That(player.Money, Is.EqualTo(initialMoney),
            "Player money must be refunded when CreateOrModify produces an empty result.");

        var remainingItems = player.TemporaryStorage!.Items.ToList();
        Assert.That(remainingItems, Has.Count.EqualTo(1),
            "Input items must not be destroyed when CreateOrModify returns an empty list.");
        Assert.That(remainingItems.First(), Is.SameAs(item),
            "The original item must still be present.");
    }

    [Test]
    public async Task ChaosWeaponCrafting_ConsumesAllPlacedBoostAndChaosItems()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.Money = 20_000_000;

        var chaosDef = CreateDefinition(player, "Jewel of Chaos", group: 12, number: 15, value: 810_000);
        var weaponDef = CreateWearableDefinition(
            player, "Kris", group: 0, number: 0, Stats.AttackSpeedByWeapon, value: 400_000);
        var resultDef = CreateDefinition(player, "Chaos Dragon Axe", group: 1, number: 6, value: 1_000_000);

        var settings = player.PersistenceContext.CreateNew<SimpleCraftingSettings>();
        settings.MoneyPerFinalSuccessPercentage = 10_000;
        settings.NpcPriceDivisor = 20_000;
        settings.ResultItemSelect = ResultItemSelection.Any;

        var randomReq = player.PersistenceContext.CreateNew<ItemCraftingRequiredItem>();
        randomReq.MinimumAmount = 1;
        randomReq.MinimumItemLevel = 4;
        randomReq.MaximumItemLevel = 15;
        randomReq.SuccessResult = MixResult.Disappear;
        randomReq.FailResult = MixResult.ChaosWeaponAndFirstWingsDowngradedRandom;
        randomReq.RequiredItemOptions.Add(CreateOptionType(ItemOptionTypes.Option));
        settings.RequiredItems.Add(randomReq);

        var chaosReq = player.PersistenceContext.CreateNew<ItemCraftingRequiredItem>();
        chaosReq.MinimumAmount = 1;
        chaosReq.SuccessResult = MixResult.Disappear;
        chaosReq.FailResult = MixResult.Disappear;
        chaosReq.PossibleItems.Add(chaosDef);
        settings.RequiredItems.Add(chaosReq);

        var resultItem = player.PersistenceContext.CreateNew<ItemCraftingResultItem>();
        resultItem.ItemDefinition = resultDef;
        settings.ResultItems.Add(resultItem);

        await player.TemporaryStorage!.AddItemAsync(CreateItem(player, weaponDef, level: 4, withOption: true))
            .ConfigureAwait(false);
        await player.TemporaryStorage.AddItemAsync(CreateItem(player, weaponDef, level: 5, withOption: true))
            .ConfigureAwait(false);
        await player.TemporaryStorage.AddItemAsync(CreateItem(player, chaosDef)).ConfigureAwait(false);
        await player.TemporaryStorage.AddItemAsync(CreateItem(player, chaosDef)).ConfigureAwait(false);

        var handler = new ChaosWeaponAndFirstWingsCrafting(settings)
        {
            Randomizer = new SeededRandomizer(seed: 1),
        };
        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.Not.Null);
        Assert.That(output!.Definition, Is.SameAs(resultDef));
        Assert.That(player.TemporaryStorage.Items.ToList(), Is.EqualTo(new[] { output }));
    }

    [Test]
    public async Task FenrirUpgradeCrafting_ConsumesAllBoostWeapons()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.Money = 20_000_000;

        var fenrir = await PopulateFenrirMixAsync(player, level: 4, excellent: false, boostCount: 2)
            .ConfigureAwait(false);
        var handler = new FenrirUpgradeCrafting
        {
            Randomizer = new SeededRandomizer(seed: 1),
        };

        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.SameAs(fenrir));
        Assert.That(fenrir.ItemOptions.Any(o => o.ItemOption?.OptionType == ItemOptionTypes.BlackFenrir), Is.True);
        Assert.That(player.TemporaryStorage!.Items.ToList(), Is.EqualTo(new[] { fenrir }));
    }

    [Test]
    public async Task FenrirUpgradeCraftingGold_ConsumesAllGoldBoostWeapons()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.Money = 20_000_000;

        var fenrir = await PopulateFenrirMixAsync(player, level: 11, excellent: true, boostCount: 2)
            .ConfigureAwait(false);
        var handler = new FenrirUpgradeCraftingGold
        {
            Randomizer = new SeededRandomizer(seed: 1),
        };

        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.SameAs(fenrir));
        Assert.That(fenrir.ItemOptions.Any(o => o.ItemOption?.OptionType == ItemOptionTypes.GoldFenrir), Is.True);
        Assert.That(player.TemporaryStorage!.Items.ToList(), Is.EqualTo(new[] { fenrir }));
    }

    [Test]
    public async Task BatchCrafting_CapsConsumptionAndDecrementsStackDurability()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var durabilityPlugIn = Mock.Get(player.ViewPlugIns.GetPlugIn<IItemDurabilityChangedPlugIn>()!);

        var inputDef = CreateDefinition(player, "Jewel of Bless", group: 14, number: 13, durability: 20);
        var outputDef = CreateDefinition(player, "Potion of Bless", group: 14, number: 7, durability: 1);
        var settings = player.PersistenceContext.CreateNew<SimpleCraftingSettings>();
        settings.MultipleAllowed = true;
        settings.SuccessPercent = 100;

        var req = player.PersistenceContext.CreateNew<ItemCraftingRequiredItem>();
        req.Reference = 1;
        req.MinimumAmount = 10;
        req.MaximumAmount = 0;
        req.SuccessResult = MixResult.Disappear;
        req.FailResult = MixResult.Disappear;
        req.PossibleItems.Add(inputDef);
        settings.RequiredItems.Add(req);

        var resultItem = player.PersistenceContext.CreateNew<ItemCraftingResultItem>();
        resultItem.ItemDefinition = outputDef;
        resultItem.Durability = 1;
        settings.ResultItems.Add(resultItem);

        var stack = CreateItem(player, inputDef, durability: 15);
        await player.TemporaryStorage!.AddItemAsync(stack).ConfigureAwait(false);

        var handler = new SimpleItemCraftingHandler(settings)
        {
            Randomizer = new SeededRandomizer(seed: 1),
        };
        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.Not.Null);
        Assert.That(stack.Durability, Is.EqualTo(5));
        Assert.That(player.TemporaryStorage.Items.ToList(), Has.Count.EqualTo(2));
        durabilityPlugIn.Verify(p => p.ItemDurabilityChangedAsync(stack, false), Times.Once);
    }

    [Test]
    public async Task FixedAmountCrafting_CapsConsumptionAndDecrementsStackDurability()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var durabilityPlugIn = Mock.Get(player.ViewPlugIns.GetPlugIn<IItemDurabilityChangedPlugIn>()!);

        var inputDef = CreateDefinition(player, "Stacked Material", group: 14, number: 14, durability: 20);
        var outputDef = CreateDefinition(player, "Fixed Output", group: 14, number: 8, durability: 1);
        var stack = CreateItem(player, inputDef, durability: 10);
        await player.TemporaryStorage!.AddItemAsync(stack).ConfigureAwait(false);

        var handler = new FixedAmountStackCraftingHandler(outputDef, requiredAmount: 3)
        {
            Randomizer = new SeededRandomizer(seed: 1),
        };
        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.Not.Null);
        Assert.That(stack.Durability, Is.EqualTo(7));
        Assert.That(player.TemporaryStorage.Items.ToList(), Has.Count.EqualTo(2));
        durabilityPlugIn.Verify(p => p.ItemDurabilityChangedAsync(stack, false), Times.Once);
    }

    [Test]
    public async Task RefineStoneCrafting_AllRollsMiss_ConsumesInputsAndRetainsZen()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.Money = 2_000_000;
        var settings = ConfigureRefineStone(player, mixCost: 500_000);
        var armorDef = CreateWearableDefinition(player, "Dragon Armor", group: 8, number: 1, Stats.DefenseBase);

        await player.TemporaryStorage!.AddItemAsync(CreateItem(player, armorDef, level: 4)).ConfigureAwait(false);
        await player.TemporaryStorage.AddItemAsync(CreateItem(player, armorDef, level: 4)).ConfigureAwait(false);

        // Seed 2 produces values >= 20 for both 20% lower refine stone rolls.
        var handler = new RefineStoneCrafting(settings)
        {
            Randomizer = new SeededRandomizer(seed: 2),
        };
        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Failed));
        Assert.That(output, Is.Null);
        Assert.That(player.TemporaryStorage.Items.ToList(), Is.Empty);
        Assert.That(player.Money, Is.EqualTo(1_500_000));
    }

    [Test]
    public async Task RefineStoneCrafting_RollHits_ReturnsCreatedStoneAndConsumesInputs()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        player.Money = 2_000_000;
        var settings = ConfigureRefineStone(player, mixCost: 500_000);
        var armorDef = CreateWearableDefinition(player, "Dragon Armor", group: 8, number: 1, Stats.DefenseBase);

        await player.TemporaryStorage!.AddItemAsync(
            CreateItem(player, armorDef, level: 4, excellent: true)).ConfigureAwait(false);

        // Seed 1 produces 24 (< 50), so the 50% higher refine stone roll succeeds.
        var handler = new RefineStoneCrafting(settings)
        {
            Randomizer = new SeededRandomizer(seed: 1),
        };
        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.Not.Null);
        Assert.That(output!.Definition!.Group, Is.EqualTo(14));
        Assert.That(output.Definition.Number, Is.EqualTo(44));
        Assert.That(player.TemporaryStorage.Items.ToList(), Is.EqualTo(new[] { output }));
        Assert.That(player.Money, Is.EqualTo(1_500_000));
    }

    [Test]
    public async Task RefineStoneCrafting_AllMissWithPersistenceFailure_RollsBackInputsAndZen()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        player.Money = 2_000_000;
        var settings = ConfigureRefineStone(player, mixCost: 500_000);
        var armorDef = CreateWearableDefinition(player, "Dragon Armor", group: 8, number: 1, Stats.DefenseBase);

        var first = CreateItem(player, armorDef, level: 4);
        var second = CreateItem(player, armorDef, level: 4);
        await player.TemporaryStorage!.AddItemAsync(first).ConfigureAwait(false);
        await player.TemporaryStorage.AddItemAsync(second).ConfigureAwait(false);
        fixture.Players[0].FailSave = true;

        var handler = new RefineStoneCrafting(settings)
        {
            Randomizer = new SeededRandomizer(seed: 2),
        };
        var (result, output) = await handler.DoMixAsync(player, socketSlot: 0).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Failed));
        Assert.That(output, Is.Null);
        Assert.That(player.Money, Is.EqualTo(2_000_000));
        Assert.That(player.TemporaryStorage.Items.ToList(), Is.EquivalentTo(new[] { first, second }));
    }

    private static SimpleCraftingSettings ConfigureRefineStone(Player player, int mixCost)
    {
        var lowerStone = CreateDefinition(player, "Lower Refining Stone", group: 14, number: 43);
        var higherStone = CreateDefinition(player, "Higher Refining Stone", group: 14, number: 44);
        player.GameContext.Configuration.Items.Add(lowerStone);
        player.GameContext.Configuration.Items.Add(higherStone);

        var settings = player.PersistenceContext.CreateNew<SimpleCraftingSettings>();
        settings.Money = mixCost;
        settings.SuccessPercent = 100;

        var higherReq = player.PersistenceContext.CreateNew<ItemCraftingRequiredItem>();
        higherReq.MinimumAmount = 0;
        higherReq.MaximumAmount = 32;
        higherReq.MaximumItemLevel = 15;
        higherReq.Reference = RefineStoneCrafting.HigherRefineStoneReference;
        higherReq.RequiredItemOptions.Add(CreateOptionType(ItemOptionTypes.Excellent));
        settings.RequiredItems.Add(higherReq);

        var lowerReq = player.PersistenceContext.CreateNew<ItemCraftingRequiredItem>();
        lowerReq.MinimumAmount = 0;
        lowerReq.MaximumAmount = 32;
        lowerReq.MaximumItemLevel = 15;
        lowerReq.Reference = RefineStoneCrafting.LowerRefineStoneReference;
        settings.RequiredItems.Add(lowerReq);

        return settings;
    }

    private static async Task<Item> PopulateFenrirMixAsync(Player player, byte level, bool excellent, int boostCount)
    {
        var fenrirDef = CreateDefinition(player, "Horn of Fenrir", group: 13, number: 37);
        var fenrirOptDef = player.PersistenceContext.CreateNew<ItemOptionDefinition>();
        fenrirOptDef.PossibleOptions.Add(CreateOption(ItemOptionTypes.BlackFenrir));
        fenrirOptDef.PossibleOptions.Add(CreateOption(ItemOptionTypes.BlueFenrir));
        fenrirOptDef.PossibleOptions.Add(CreateOption(ItemOptionTypes.GoldFenrir));
        fenrirDef.PossibleItemOptions.Add(fenrirOptDef);

        var chaosDef = CreateDefinition(player, "Jewel of Chaos", group: 12, number: 15);
        var lifeDef = CreateDefinition(player, "Jewel of Life", group: 14, number: 16);
        var weaponDef = CreateWearableDefinition(
            player, "Chaos Dragon Axe", group: 1, number: 6, Stats.AttackSpeedByWeapon, value: 900_000);

        var fenrir = CreateItem(player, fenrirDef);
        await player.TemporaryStorage!.AddItemAsync(fenrir).ConfigureAwait(false);
        await player.TemporaryStorage.AddItemAsync(CreateItem(player, chaosDef)).ConfigureAwait(false);
        for (int i = 0; i < 5; i++)
        {
            await player.TemporaryStorage.AddItemAsync(CreateItem(player, lifeDef)).ConfigureAwait(false);
        }

        for (int i = 0; i < boostCount; i++)
        {
            var weapon = CreateItem(player, weaponDef, level: level, withOption: true, excellent: excellent);
            await player.TemporaryStorage.AddItemAsync(weapon).ConfigureAwait(false);
        }

        return fenrir;
    }

    private static ItemOptionType CreateOptionType(ItemOptionType source)
    {
        return new MUnique.OpenMU.Persistence.BasicModel.ItemOptionType
        {
            Id = source.Id,
            Name = source.Name,
        };
    }

    private static IncreasableItemOption CreateOption(ItemOptionType optionType)
    {
        return new MUnique.OpenMU.Persistence.BasicModel.IncreasableItemOption
        {
            OptionType = CreateOptionType(optionType),
        };
    }

    private static ItemDefinition CreateDefinition(
        Player player, string name, byte group, short number, byte durability = 1, int value = 100_000)
    {
        var def = player.PersistenceContext.CreateNew<ItemDefinition>();
        def.Name = name;
        def.Group = group;
        def.Number = number;
        def.Width = 1;
        def.Height = 1;
        def.DropLevel = 80;
        def.Durability = durability;
        def.Value = value;
        return def;
    }

    private static ItemDefinition CreateWearableDefinition(
        Player player, string name, byte group, short number, AttributeDefinition targetAttribute, int value = 100_000)
    {
        var definition = CreateDefinition(player, name, group, number, value: value);
        var slotType = player.PersistenceContext.CreateNew<ItemSlotType>();
        slotType.ItemSlots.Add(0);
        definition.ItemSlot = slotType;
        var powerUp = player.PersistenceContext.CreateNew<ItemBasePowerUpDefinition>();
        powerUp.TargetAttribute = targetAttribute;
        definition.BasePowerUpAttributes.Add(powerUp);
        return definition;
    }

    private static Item CreateItem(
        Player player,
        ItemDefinition definition,
        byte level = 0,
        byte durability = 1,
        bool withOption = false,
        bool excellent = false)
    {
        var item = player.PersistenceContext.CreateNew<Item>();
        item.Definition = definition;
        item.Level = level;
        item.Durability = durability;
        if (withOption)
        {
            var link = player.PersistenceContext.CreateNew<ItemOptionLink>();
            link.ItemOption = CreateOption(ItemOptionTypes.Option);
            link.Level = 1;
            item.ItemOptions.Add(link);
        }

        if (excellent)
        {
            var link = player.PersistenceContext.CreateNew<ItemOptionLink>();
            link.ItemOption = CreateOption(ItemOptionTypes.Excellent);
            link.Level = 1;
            item.ItemOptions.Add(link);
        }

        return item;
    }

    private sealed class FixedAmountStackCraftingHandler(ItemDefinition outputDef, byte requiredAmount)
        : BaseItemCraftingHandler
    {
        public override CraftingResult? TryGetRequiredItems(
            Player player, out IList<CraftingRequiredItemLink> items, out byte successRateByItems)
        {
            successRateByItems = 100;
            var stack = player.TemporaryStorage!.Items.First();
            var requirement = new ItemCraftingRequiredItem
            {
                MinimumAmount = requiredAmount,
                MaximumAmount = requiredAmount,
                AddPercentage = 0,
                SuccessResult = MixResult.Disappear,
                FailResult = MixResult.Disappear,
            };
            items = [new CraftingRequiredItemLink([stack], requirement)];
            return null;
        }

        protected override int GetPrice(byte successRate, IList<CraftingRequiredItemLink> requiredItems) => 0;

        protected override ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
            IList<CraftingRequiredItemLink> requiredItems, Player player, byte socketSlot, byte successRate)
        {
            var created = CreateMixEntity<Item>(player);
            created.Definition = outputDef;
            created.Durability = 1;
            return ValueTask.FromResult(new List<Item> { created });
        }
    }

    private sealed class SeededRandomizer(int seed) : IRandomizer
    {
        private readonly Random _random = new(seed);

        public bool NextRandomBool() => this._random.Next(0, 2) == 1;

        public bool NextRandomBool(int percent)
        {
            if (percent <= 0)
            {
                return false;
            }

            if (percent >= 100)
            {
                return true;
            }

            return this._random.Next(0, 100) < percent;
        }

        public bool NextRandomBool(int chance, int basis) => this._random.Next(0, basis) < chance;

        public bool NextRandomBool(double chance) => chance > 0.0 && this._random.NextDouble() <= chance;

        public int NextInt(int min, int max) => this._random.Next(min, max);

        public int NextInt(uint min, uint max) => min == max ? (int)min : (int)this._random.NextInt64(min, max);

        public uint NextUInt(uint min, uint max) => min == max ? min : (uint)this._random.NextInt64(min, max);

        public double NextDouble() => this._random.NextDouble();
    }
}
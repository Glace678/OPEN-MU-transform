// <copyright file="SpecialItemPriceRules.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Price classic fixed and level-based item families.
// Entry: GetPrice and GetLegacyCraftingPrice.
// Collaborators: ItemPriceCalculator and the item definition.
// Invariant: A known zero price is distinct from no special rule.
namespace MUnique.OpenMU.GameLogic;

/// <summary>Price classic fixed and level-based item families.</summary>
internal static class SpecialItemPriceRules
{
    private enum SpecialItems
    {
        Arrow = 0xF04, // getId(4, 15),
        Bolt = 0x704, // getId(4, 7),
        Bless = 0xD0E, // getId(14,13),
        Soul = 0xE0E, // getId(14,14),
        Chaos = 0xF0C, // getId(12,15),
        Life = 0x100E, // getId(14,16),
        Creation = 0x160E, // getId(14,22),
        Guardian = 0x1F0E, // getId(14,31),
        Gemstone = 0x290E,
        Harmony = 0x2A0E,
        LowerRefineStone = 0x2B0E,
        HigherRefineStone = 0x2C0E,
        PackedBless = 0x1E0C, // getId(12,30),
        PackedSoul = 0x1F0C, // getId(12,31),
        PackedChaos = 0x8D0C,
        PackedLife = 0x880C,
        PackedCreation = 0x890C,
        PackedGuardian = 0x8A0C,
        PackedGemstone = 0x8B0C,
        PackedHarmony = 0x8C0C,
        PackedLowerRefineStone = 0x8E0C,
        PackedHigherRefineStone = 0x8F0C,
        Fruits = 0xF0D, // getId(13,15),
        LochFeather = 0xE0D, // getId(13,14),
        LargeHealPotion = 0x030E,
        LargeManaPotion = 0x060E,
        SiegePotion = 0x70E, // getId(14,7),
        OrderGuardianLifeStone = 0xB0D, // getId(13,11),
        ContractSummon = 0x70D, // getId(13,7),
        SplinterOfArmor = 0x200D, // getId(13,32),
        BlessOfGuardian = 0x210D, // getId(13,33),
        ClawOfBeast = 0x220D, // getId(13,34),
        FragmentOfHorn = 0x230D, // getId(13,35),
        BrokenHorn = 0x240D, // getId(13,36),
        HornFenrir = 0x250D, // getId(13,37),
        SmallSdPotion = 0x230E, // getId(14,35),
        SdPotion = 0x240E, // getId(14, 36),
        LargeSdPotion = 0x250E, // getId(14,37),
        SmallComplexPotion = 0x260E, // getId(14,38),
        ComplexPotion = 0x270E, // getId(14,39),
        LargeComplexPotion = 0x280E, // getId(14,40),
        Dinorant = 0x30D, // getId(13,3),
        DevilEye = 0x110E, // getId(14,17),
        DevilKey = 0x120E, // getId(14,18),
        DevilInvitation = 0x130E, // getId(14,19),
        RemedyOfLove = 0x140E, // getId(14,20),
        Rena = 0x150E, // getId(14,21),
        Ale = 0x90E, // getId(14,9),
        InvisibleCloak = 0x120D, // getId(13,18),
        ScrollOfArchangel = 0x100D, // getId(13, 16),
        BloodBone = 0x110D, // getId(13,17),
        ArmorGuardman = 0x1D0D, // getId(13,29),
        WizardsRing = 0x140D, // getId(13,20),
        SpiritPet = 0x1F0D, // getId(13,31),
        LostMap = 0x1C0E, // getId(14,28),
        SymbolKundun = 0x1D0E, // getId(14,29),
        Halloween1 = 0x2D0E, // getId(14, 45),
        Halloween2 = 0x2E0E, // getId(14, 46),
        Halloween3 = 0x2F0E, // getId(14, 47),
        Halloween4 = 0x300E, // getId(14, 48),
        Halloween5 = 0x310E, // getId(14, 49),
        Halloween6 = 0x320E, // getId(14, 50),
        GemOfSecret = 0x1A0C, // getId(12,26),
        OldScroll = 0x310D,
        IllusionSorcererCovenant = 0x320D,
        ScrollOfBlood = 0x330D,
        FlameOfCondor = 0x340D,
        FeatherOfCondor = 0x350D,
        SuspiciousScrapOfPaper = 0x650E,
        GaionsOrder = 0x660E,
        FirstSecromiconFragment = 0x670E,
        SecondSecromiconFragment = 0x680E,
        ThirdSecromiconFragment = 0x690E,
        FourthSecromiconFragment = 0x6A0E,
        FifthSecromiconFragment = 0x6B0E,
        SixthSecromiconFragment = 0x6C0E,
        CompleteSecromicon = 0x6D0E,
        ChristmasStar = 0x330E,
        Firecracker = 0x3F0E,
        CherryBlossomWine = 0x550E,
        CherryBlossomRiceCake = 0x560E,
        CherryBlossomFlowerPetal = 0x570E,
        GoldenCherryBlossomBranch = 0x5A0E,
    }

    /// <summary>Returns the exact special-item rule, or null when there is no rule.</summary>
    /// <param name="item">The item.</param>
    /// <param name="regularOptions">The number of regular options.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal static long? GetPrice(Item item, int regularOptions)
    {
        var type = (SpecialItems)((item.Definition!.Number << 8) + item.Definition.Group);
        return Commodities(type, item) ?? Supplies(type, item, regularOptions) ?? EventItems(type, item);
    }

    /// <summary>Returns the original jewel valuation used by crafting.</summary>
    /// <param name="item">The evaluated crafting material.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal static long? GetLegacyCraftingPrice(Item item)
    {
        var type = (SpecialItems)((item.Definition!.Number << 8) + item.Definition.Group);
        return type switch
        {
            SpecialItems.Bless => 100_000,
            SpecialItems.Soul => 70_000,
            SpecialItems.Chaos => 40_000,
            SpecialItems.Life or SpecialItems.Creation => 450_000,
            _ => null,
        };
    }

    private static long Ammunition(Item item, int basePrice)
    {
        if (!(item.Durability > 0))
        {
            return 0;
        }

        return (basePrice * item.Durability() / item.Definition?.Durability) ?? 1;
    }

    private static int AdmissionPart(int level, bool includesLevelEight)
        => level switch
        {
            2 => 50_000,
            3 => 100_000,
            4 => 300_000,
            5 => 500_000,
            6 => 800_000,
            7 => 1_000_000,
            8 when includesLevelEight => 1_200_000,
            _ => 10_000,
        };

    private static long? Commodities(SpecialItems type, Item item)
        => type switch
        {
            SpecialItems.Arrow => Ammunition(item, item.Level switch { 1 => 1200, 2 => 2000, 3 => 2800, _ => 70 }),
            SpecialItems.Bolt => Ammunition(item, item.Level switch { 1 => 1400, 2 => 2200, 3 => 3000, _ => 100 }),
            SpecialItems.Bless => 1480,
            SpecialItems.Soul => 1120,
            SpecialItems.Chaos => 385,
            SpecialItems.Life => 2950,
            SpecialItems.Creation => 2360,
            SpecialItems.Guardian => 3900,
            SpecialItems.Gemstone => 18600,
            SpecialItems.Harmony => 18600,
            SpecialItems.LowerRefineStone => 18600,
            SpecialItems.HigherRefineStone => 18600,
            SpecialItems.PackedBless => (long)(item.Level + 1) * 1480L * 10L,
            SpecialItems.PackedSoul => (long)(item.Level + 1) * 1120L * 10L,
            SpecialItems.PackedChaos => (long)(item.Level + 1) * 385L * 10L,
            SpecialItems.PackedLife => (long)(item.Level + 1) * 2950L * 10L,
            SpecialItems.PackedCreation => (long)(item.Level + 1) * 2360L * 10L,
            SpecialItems.PackedGuardian => (long)(item.Level + 1) * 3900L * 10L,
            SpecialItems.PackedGemstone => (long)(item.Level + 1) * 18600L * 10L,
            SpecialItems.PackedHarmony => (long)(item.Level + 1) * 18600L * 10L,
            SpecialItems.PackedLowerRefineStone => (long)(item.Level + 1) * 18600L * 10L,
            SpecialItems.PackedHigherRefineStone => (long)(item.Level + 1) * 18600L * 10L,
            _ => null,
        };

    private static long? Supplies(SpecialItems type, Item item, int regularOptions)
        => type switch
        {
            SpecialItems.Fruits => 33000000,
            SpecialItems.LochFeather => item.Level == 1 ? 7500000 : 180000,
            SpecialItems.SiegePotion => item.Durability() * (item.Level == 0 ? 900000 : 450000),
            SpecialItems.OrderGuardianLifeStone => item.Level == 1 ? 2400000 : 1000000,
            SpecialItems.ContractSummon => item.Level switch { 0 => 1_500_000, 1 => 1_200_000, _ => 0 },
            SpecialItems.SplinterOfArmor => item.Durability() * 150,
            SpecialItems.BlessOfGuardian => item.Durability() * 300,
            SpecialItems.ClawOfBeast => item.Durability() * 3000,
            SpecialItems.FragmentOfHorn => 30000,
            SpecialItems.BrokenHorn => 90000,
            SpecialItems.HornFenrir => 150000,
            SpecialItems.SmallSdPotion => item.Durability() * 2000,
            SpecialItems.SdPotion => item.Durability() * 4000,
            SpecialItems.LargeSdPotion => item.Durability() * 6000,
            SpecialItems.LargeHealPotion => item.Durability() * 1500 * (item.Level + 1),
            SpecialItems.LargeManaPotion => item.Durability() * 1500 * (item.Level + 1),
            SpecialItems.SmallComplexPotion => item.Durability() * 2500,
            SpecialItems.ComplexPotion => item.Durability() * 5000,
            SpecialItems.LargeComplexPotion => item.Durability() * 7500,
            SpecialItems.Dinorant => 960000 + (300000 * regularOptions),
            _ => null,
        };

    private static long? EventItems(SpecialItems type, Item item)
        => type switch
        {
            SpecialItems.DevilEye => AdmissionPart(item.Level, false),
            SpecialItems.DevilKey => AdmissionPart(item.Level, false) * 3 / 2,
            SpecialItems.DevilInvitation =>
                item.Level switch { 1 => 60_000, 2 => 84_000, _ => (item.Level - 1) * 60_000, },
            SpecialItems.RemedyOfLove => 900,
            SpecialItems.Rena => item.Level == 3 ? item.Durability() * 3900 : 9000,
            SpecialItems.Ale => 750,
            SpecialItems.InvisibleCloak => item.Level == 1 ? 150000 : 600000 + ((item.Level - 1) * 60000),
            SpecialItems.ScrollOfArchangel => AdmissionPart(item.Level, true),
            SpecialItems.BloodBone => AdmissionPart(item.Level, true),
            SpecialItems.OldScroll => item.Level == 1 ? 500000 : (item.Level + 1) * 200000,
            SpecialItems.IllusionSorcererCovenant => item.Level == 1 ? 500000 : (item.Level + 1) * 200000,
            SpecialItems.ScrollOfBlood => item.Level == 1 ? 500000 : (item.Level + 1) * 200000,
            SpecialItems.FlameOfCondor => 3000000,
            SpecialItems.FeatherOfCondor => 3000000,
            SpecialItems.ArmorGuardman => 5000,
            SpecialItems.WizardsRing => item.Level == 0 ? 30000 : 0,
            SpecialItems.SpiritPet => item.Level switch { 0 => 30_000_000, 1 => 15_000_000, _ => 0 },
            SpecialItems.LostMap => 600000,
            SpecialItems.SymbolKundun => 30000 * item.Durability(),
            SpecialItems.Halloween1 => 150 * item.Durability(),
            SpecialItems.Halloween2 => 150 * item.Durability(),
            SpecialItems.Halloween3 => 150 * item.Durability(),
            SpecialItems.Halloween4 => 150 * item.Durability(),
            SpecialItems.Halloween5 => 150 * item.Durability(),
            SpecialItems.Halloween6 => 150 * item.Durability(),
            SpecialItems.GemOfSecret => item.Level == 0 ? 60000 : 0,
            SpecialItems.SuspiciousScrapOfPaper => 30000 * item.Durability(),
            SpecialItems.GaionsOrder => 30000 * item.Durability(),
            SpecialItems.FirstSecromiconFragment => 30000 * item.Durability(),
            SpecialItems.SecondSecromiconFragment => 30000 * item.Durability(),
            SpecialItems.ThirdSecromiconFragment => 30000 * item.Durability(),
            SpecialItems.FourthSecromiconFragment => 30000 * item.Durability(),
            SpecialItems.FifthSecromiconFragment => 30000 * item.Durability(),
            SpecialItems.SixthSecromiconFragment => 30000 * item.Durability(),
            SpecialItems.CompleteSecromicon => 30000 * item.Durability(),
            SpecialItems.ChristmasStar => 200000,
            SpecialItems.Firecracker => 200000,
            SpecialItems.CherryBlossomWine => 300 * item.Durability(),
            SpecialItems.CherryBlossomRiceCake => 300 * item.Durability(),
            SpecialItems.CherryBlossomFlowerPetal => 300 * item.Durability(),
            SpecialItems.GoldenCherryBlossomBranch => 300 * item.Durability(),
            _ => null,
        };
}

// <copyright file="SoloTidesEquipmentAndSkillBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// Changes the authoritative Season 6 class, gear, and skill configuration once
/// without replacing any character inventory, allocated attributes, or effect IDs.
/// </summary>
internal static class SoloTidesEquipmentAndSkillBudget
{
    private static readonly Guid Stamp = new("b06698ab-ae95-4425-a7a8-6408a17f4b29");

    private static readonly HashSet<AttributeDefinition> CombatAdditions =
    [
        Stats.MinimumPhysBaseDmg,
        Stats.MaximumPhysBaseDmg,
        Stats.MinimumPhysBaseDmgByWeapon,
        Stats.MaximumPhysBaseDmgByWeapon,
        Stats.MinimumWizBaseDmg,
        Stats.MaximumWizBaseDmg,
        Stats.PhysicalBaseDmg,
        Stats.WizardryBaseDmg,
        Stats.DefenseBase,
        Stats.DefenseRatePvm,
        Stats.AttackRatePvm,
        Stats.MaximumHealth,
        Stats.MaximumMana,
        Stats.MaximumAbility,
        Stats.MaximumShield,
    ];

    private static readonly HashSet<AttributeDefinition> EquipmentRequirements =
    [
        Stats.TotalStrength, Stats.TotalAgility, Stats.TotalVitality, Stats.TotalEnergy, Stats.TotalLeadership,
    ];

    private static readonly HashSet<AttributeDefinition> ScalingEquipmentRequirements =
    [
        Stats.TotalStrengthRequirementValue,
        Stats.TotalAgilityRequirementValue,
        Stats.TotalVitalityRequirementValue,
        Stats.TotalEnergyRequirementValue,
        Stats.TotalLeadershipRequirementValue,
    ];

    /// <summary>Runs once after legacy update multipliers and only inside the caller's configuration transaction.</summary>
    /// <param name="context">The caller's writable configuration context.</param>
    /// <param name="configuration">The initialized Season 6 configuration.</param>
    /// <returns>Whether the numeric data and version stamp were installed.</returns>
    internal static bool TryInstall(IContext context, GameConfiguration configuration)
    {
        if (configuration.Attributes.Any(a => a.Id == Stamp))
        {
            return false;
        }

        TuneClassGrowth(configuration);
        TuneGear(configuration);
        TuneSkillResources(configuration);
        configuration.Attributes.Add(context.CreateNew<AttributeDefinition>(
            Stamp, "Solo equipment and skill balance version 1", "Installed only after legacy Season 6 gameplay updates."));
        return true;
    }

    private static void TuneClassGrowth(GameConfiguration configuration)
    {
        foreach (var characterClass in configuration.CharacterClasses)
        {
            var lineage = (characterClass.Number / 4) * 4;
            var vitalityScale = lineage switch
            {
                4 => 0.82f, // Knight retains the largest frontline safety margin.
                8 => 0.76f, // Elf sustain depends more on spacing and equipment.
                16 => 0.80f,
                24 => 0.83f,
                _ => 0.74f,
            };

            foreach (var rule in characterClass.AttributeCombinations)
            {
                if (rule.OperandAttribute is not null || rule.InputOperator != InputOperator.Multiply
                    || !IsAddition(rule.AggregateType) || rule.InputOperand <= 0 || !float.IsFinite(rule.InputOperand))
                {
                    continue;
                }

                if (rule.TargetAttribute == Stats.MaximumHealth
                    && (rule.InputAttribute == Stats.TotalLevel || rule.InputAttribute == Stats.TotalVitality))
                {
                    rule.InputOperand *= vitalityScale;
                }
                else if ((rule.TargetAttribute == Stats.MaximumShield || rule.TargetAttribute == Stats.DefenseRatePvm)
                         && (rule.InputAttribute == Stats.TotalLevel || rule.InputAttribute == Stats.TotalAgility))
                {
                    rule.InputOperand *= 0.82f;
                }
            }
        }
    }

    private static void TuneGear(GameConfiguration configuration)
    {
        var bindings = configuration.Items.SelectMany(item => item.BasePowerUpAttributes).Distinct().ToArray();
        var tables = bindings.Where(b => b.BonusPerLevelTable is not null)
            .GroupBy(b => b.BonusPerLevelTable!);
        foreach (var table in tables.Where(group => group.All(IsAdditiveCombatBinding)))
        {
            foreach (var bonus in table.Key.BonusPerLevel)
            {
                bonus.AdditionalValue = RetainSlope(bonus.AdditionalValue, 7, 0.86f);
            }
        }

        foreach (var binding in bindings.Where(IsAdditiveCombatBinding))
        {
            binding.BaseValue = RetainSlope(binding.BaseValue, 13, 0.72f);
        }

        foreach (var requirement in configuration.Items.Where(i => !i.IsQuestItem
                     && (i.ItemSlot is not null || (i.Skill is not null && i.Group is 12 or 15)))
                     .SelectMany(i => i.Requirements).Distinct())
        {
            if (requirement.Attribute is not { } attribute)
            {
                continue;
            }

            if (ScalingEquipmentRequirements.Contains(attribute))
            {
                requirement.MinimumValue = (int)Math.Floor(Lower(requirement.MinimumValue, 60, 132));
            }
            else if (EquipmentRequirements.Contains(attribute))
            {
                requirement.MinimumValue = (int)Math.Floor(Lower(requirement.MinimumValue, 75, 320));
            }
        }

        var options = configuration.ItemOptions
            .Concat(configuration.ItemSetGroups.Select(s => s.Options).OfType<ItemOptionDefinition>())
            .SelectMany(d => d.PossibleOptions)
            .Concat(configuration.ItemSetGroups.SelectMany(s => s.Items).Select(i => i.BonusOption).OfType<IncreasableItemOption>())
            .Distinct();
        var boosts = options.SelectMany(option =>
                option.LevelDependentOptions.Select(level => level.PowerUpDefinition).Append(option.PowerUpDefinition))
            .Concat(configuration.ItemOptionCombinationBonuses.Select(b => b.Bonus))
            .OfType<PowerUpDefinition>()
            .Where(boost => boost.TargetAttribute is { } target && CombatAdditions.Contains(target))
            .Select(boost => boost.Boost)
            .OfType<PowerUpDefinitionValue>()
            .Distinct();
        foreach (var boost in boosts)
        {
            if (boost.ConstantValue is { } value && IsAddition(value.AggregateType))
            {
                value.Value = RetainSlope(value.Value, 9, 0.90f);
                if (boost.MaximumValue is { } maximum && maximum > 0)
                {
                    boost.MaximumValue = RetainSlope(maximum, 9, 0.90f);
                }
            }
        }
    }

    private static void TuneSkillResources(GameConfiguration configuration)
    {
        foreach (var skill in configuration.Skills)
        {
            // Skill identity, hit count, target/range and animation dispatch keep their stock semantics.
            skill.AttackDamage = (int)Math.Floor(RetainSlope(skill.AttackDamage, 10, 0.68f));
            if (skill.CooldownSeconds > 4)
            {
                skill.CooldownSeconds = (int)Math.Ceiling(Lower(skill.CooldownSeconds, 4, 42));
            }
        }

        foreach (var cost in configuration.Skills.SelectMany(s => s.ConsumeRequirements).Distinct())
        {
            if (cost.Attribute == Stats.CurrentMana)
            {
                cost.MinimumValue = (int)Math.Floor(Lower(cost.MinimumValue, 5, 37));
            }
            else if (cost.Attribute == Stats.CurrentAbility)
            {
                cost.MinimumValue = (int)Math.Floor(Lower(cost.MinimumValue, 4, 24));
            }
        }
    }

    private static bool IsAdditiveCombatBinding(ItemBasePowerUpDefinition binding) =>
        binding.TargetAttribute is { } target && CombatAdditions.Contains(target) && IsAddition(binding.AggregateType);

    private static bool IsAddition(AggregateType type) => type is AggregateType.AddRaw or AggregateType.AddFinal;

    // Keep a nonzero marginal benefit beyond the opening equipment budget.
    private static float RetainSlope(float original, float knee, float slope) =>
        original <= knee || !float.IsFinite(original) ? original : knee + ((original - knee) * slope);

    private static float Lower(float original, float knee, float width)
    {
        if (!float.IsFinite(original) || original <= knee)
        {
            return original;
        }

        var extra = original - knee;
        return knee + (width * extra / (width + extra));
    }
}

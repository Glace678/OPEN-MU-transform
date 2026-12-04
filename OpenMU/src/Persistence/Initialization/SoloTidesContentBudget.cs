// <copyright file="SoloTidesContentBudget.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration.Quests;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Applies the authored economic, optional route, and master/buff ceilings once.</summary>
internal static class SoloTidesContentBudget
{
    private static readonly Guid Stamp = new("64d07796-8718-436b-8ed4-282af537acfe");

    private static readonly HashSet<AttributeDefinition> BoundedBonuses =
    [
        Stats.MinimumPhysBaseDmg, Stats.MaximumPhysBaseDmg, Stats.PhysicalBaseDmg,
        Stats.MinimumWizBaseDmg, Stats.MaximumWizBaseDmg, Stats.WizardryBaseDmg,
        Stats.MaximumHealth, Stats.MaximumMana, Stats.MaximumAbility, Stats.MaximumShield,
        Stats.DefenseBase, Stats.AttackRatePvm, Stats.DefenseRatePvm,
        Stats.GreaterDamageBonus, Stats.GreaterDefenseBonus, Stats.FinalDamageBonus,
    ];

    /// <summary>Changes only the selected local Season 6 configuration graph.</summary>
    internal static bool TryInstall(IContext context, GameConfiguration configuration)
    {
        if (configuration.Attributes.Any(a => a.Id == Stamp))
        {
            return false;
        }

        var quests = configuration.Monsters.SelectMany(m => m.Quests).Distinct().ToArray();
        TuneTravelAndEvents(configuration);
        TuneQuestsAndDrops(quests, configuration);
        TuneBuffsAndMastery(configuration);
        configuration.Attributes.Add(context.CreateNew<AttributeDefinition>(
            Stamp, "Solo open-content balance version 1", "Solo conditions, currency, optional events and master effects."));
        return true;
    }

    private static void TuneTravelAndEvents(GameConfiguration configuration)
    {
        foreach (var warp in configuration.WarpList)
        {
            warp.Costs = LimitCharge(warp.Costs, 8, 48);
            // The original level-240 finale and level-400 postgame still use their intended keys.
            warp.LevelRequirement = TravelLevel(warp.LevelRequirement);
        }

        foreach (var gate in configuration.Maps.Where(map => map.Discriminator == 0)
                     .SelectMany(map => map.EnterGates).Distinct())
        {
            gate.LevelRequirement = (short)TravelLevel(gate.LevelRequirement);
        }

        foreach (var instance in configuration.MiniGameDefinitions)
        {
            instance.EntranceFee = LimitCharge(instance.EntranceFee, 10, 52);
            var rank = Math.Clamp(instance.MinimumCharacterLevel, 1, 400);
            var singleClearXp = Math.Max(150, (int)(34L * rank * rank));
            var duration = Math.Max(1, instance.GameDuration.TotalSeconds);
            foreach (var reward in instance.Rewards)
            {
                if (reward.RewardAmount <= 0)
                {
                    continue;
                }

                reward.RewardAmount = reward.RewardType switch
                {
                    MiniGameRewardType.Money => Math.Min(reward.RewardAmount, 25 + (rank * 2)),
                    MiniGameRewardType.Experience => Math.Min(reward.RewardAmount, singleClearXp),
                    MiniGameRewardType.ExperiencePerRemainingSeconds => Math.Min(reward.RewardAmount, Math.Max(1, (int)(singleClearXp / duration))),
                    _ => reward.RewardAmount,
                };
            }
        }

        if (configuration.DuelConfiguration is { } duel)
        {
            duel.EntranceFee = (int)LimitCharge(duel.EntranceFee / 1000L, 18, 100);
            if (duel.MaximumScore > 7)
            {
                duel.MaximumScore = 7;
            }
        }
    }

    private static void TuneQuestsAndDrops(IReadOnlyList<QuestDefinition> quests, GameConfiguration configuration)
    {
        var dropGroups = quests.SelectMany(q => q.RequiredItems).Select(r => r.DropItemGroup)
            .OfType<DropItemGroup>().ToHashSet();
        foreach (var quest in quests)
        {
            quest.RequiredStartMoney = LimitCharge(quest.RequiredStartMoney, 10, 72);
        }

        foreach (var requirement in quests.SelectMany(q => q.RequiredMonsterKills).Distinct())
        {
            requirement.MinimumNumber = (int)Math.Round(Lower(requirement.MinimumNumber, 8, 31));
        }

        foreach (var requirement in quests.SelectMany(q => q.RequiredItems).Distinct())
        {
            requirement.MinimumNumber = (int)Math.Round(Lower(requirement.MinimumNumber, 3, 9));
        }

        // Leave scripted guaranteed entries and disabled groups alone. Ordinary random groups
        // still use the original slot, eligible levels, item types, and number of drop rolls.
        foreach (var group in configuration.DropItemGroups.Distinct())
        {
            if (group.Chance is <= 0 or >= 1 || !double.IsFinite(group.Chance))
            {
                continue;
            }

            if (dropGroups.Contains(group))
            {
                group.Chance = Math.Max(group.Chance, 0.055);
                continue;
            }

            group.Chance = group.ItemType switch
            {
                SpecialItemType.Ancient => Lower(group.Chance, 0.035, 0.052),
                SpecialItemType.Excellent => Lower(group.Chance, 0.02, 0.043),
                SpecialItemType.SocketItem => Lower(group.Chance, 0.015, 0.033),
                SpecialItemType.Jewel => Lower(group.Chance, 0.027, 0.062),
                SpecialItemType.Money => Lower(group.Chance, 0.13, 0.23),
                _ => Lower(group.Chance, 0.50, 0.37),
            };
        }
    }

    private static void TuneBuffsAndMastery(GameConfiguration configuration)
    {
        var effects = configuration.MagicEffects.SelectMany(e => e.PowerUpDefinitions.Concat(e.PowerUpDefinitionsPvp ?? []))
            .Where(p => p.TargetAttribute is { } target && BoundedBonuses.Contains(target))
            .Select(p => p.Boost).OfType<PowerUpDefinitionValue>().Distinct();
        foreach (var effect in effects)
        {
            if (effect.ConstantValue is { AggregateType: AggregateType.AddRaw or AggregateType.AddFinal } value)
            {
                value.Value = (float)Lower(value.Value, 17, 66);
            }
        }

        foreach (var master in configuration.Skills
                     .Select(s => s.MasterDefinition).OfType<MasterSkillDefinition>().Distinct()
                     .Where(m => !m.ExtendsDuration && !string.IsNullOrWhiteSpace(m.ValueFormula)))
        {
            if ((master.TargetAttribute is { } target && BoundedBonuses.Contains(target))
                || (master.ReplacedSkill is { AttackDamage: > 0 } replacement &&
                    replacement.SkillType is SkillType.DirectHit or SkillType.AreaSkillAutomaticHits or SkillType.AreaSkillExplicitHits))
            {
                master.ValueFormula = $"({master.ValueFormula}) * 0.74";
                if (!string.IsNullOrWhiteSpace(master.DisplayValueFormula))
                {
                    master.DisplayValueFormula = $"({master.DisplayValueFormula}) * 0.74";
                }
            }
        }
    }

    private static int TravelLevel(int level)
    {
        if (level is <= 45 or >= 240)
        {
            return level;
        }

        var difference = level - 45;
        return level - (int)Math.Round(12 * Math.Sin(Math.PI * difference / 195));
    }

    private static int LimitCharge(long value, double knee, double width) =>
        value <= 0 ? (int)value : Math.Max(1, (int)Math.Round(Lower(value, knee, width)));

    private static double Lower(double original, double knee, double width)
    {
        if (original <= knee || !double.IsFinite(original))
        {
            return original;
        }

        var extra = original - knee;
        return knee + (width * extra / (width + extra));
    }
}

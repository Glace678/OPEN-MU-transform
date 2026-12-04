// <copyright file="AttackableExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Extensions for <see cref="IAttackable"/>s. Contains the damage calculation.
/// </summary>
public static class AttackableExtensions
{
    private const short ExplosionMagicEffectNumber = 75;   // 0x4B
    private const short StunnedMagicEffectNumber = 61;     // 0x3D

    private static readonly IDictionary<AttributeDefinition, AttributeDefinition> ReductionModifiers =
        new Dictionary<AttributeDefinition, AttributeDefinition>
        {
            { Stats.CurrentMana, Stats.ManaUsageReduction },
            { Stats.CurrentAbility, Stats.AbilityUsageReduction },
        };

    extension(IAttackable attackable)
    {
        /// <summary>
        /// Gets a value indicating whether this instance is a summoned monster.
        /// </summary>
        public bool IsSummonedMonster => attackable is Monster { SummonedBy: not null };
    }

    /// <summary>
    /// Determines whether an attack is blocked because the target or the player attacker is in a safezone.
    /// </summary>
    /// <param name="target">The attack target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <returns><c>true</c>, if the attack is blocked; otherwise, <c>false</c>.</returns>
    public static bool IsAttackBlockedBySafezone(this IAttackable target, IAttacker attacker)
    {
        if (target.IsAtSafezone())
        {
            return true;
        }

        var attackerPlayer = attacker as Player ?? (attacker as IPlayerSurrogate)?.Owner;
        return attackerPlayer?.IsAtSafezone() is true;
    }

    /// <summary>
    /// Calculates the damage using a skill.
    /// </summary>
    /// <param name="attacker">The object that is attacking.</param>
    /// <param name="defender">The object that is defending.</param>
    /// <param name="skill">The skill that is used.</param>
    /// <param name="isCombo">If set to <c>true</c>, the damage gets increased by a combo bonus.</param>
    /// <param name="damageFactor">The damage factor.</param>
    /// <returns>
    /// The hit information.
    /// </returns>
    public static async ValueTask<HitInfo> CalculateDamageAsync(this IAttacker attacker, IAttackable defender, SkillEntry? skill, bool isCombo, double damageFactor = 1.0)
    {
        if (!attacker.IsAttackSuccessfulTo(defender))
        {
            return new HitInfo(0, 0, DamageAttributes.Undefined);
        }

        Player? attackerPlayer = attacker is AttackerSurrogate surrogate ? surrogate.Owner : (attacker is Player player ? player : null);
        var balanceV1Enabled = IsBalanceV1Enabled(attacker, defender);
        bool isPvp = attackerPlayer is not null && defender is Player;
        bool isClassicPvp = isPvp && defender.Attributes[Stats.MaximumShield] == 0;
        bool isClassicPvpDuel = isClassicPvp && attackerPlayer!.DuelRoom?.Opponent == defender;
        var duelDmgDec = isClassicPvpDuel ? 0.6 : 1;

        DamageAttributes attributes = DamageAttributes.Undefined;
        bool isCriticalHit = Rand.NextRandomBool(attacker.Attributes[Stats.CriticalDamageChance]);
        bool isExcellentHit = Rand.NextRandomBool(attacker.Attributes[Stats.ExcellentDamageChance]);
        bool isIgnoringDefense = Rand.NextRandomBool(attacker.Attributes[Stats.DefenseIgnoreChance]);

        var defense = 0;
        var balanceDamageMultiplier = 1.0;
        if (isIgnoringDefense)
        {
            attributes |= DamageAttributes.IgnoreDefense;
        }
        else
        {
            var defenseAttribute = defender.GetDefenseAttribute(attacker);
            defense = (int)((defender.Attributes[defenseAttribute] + defender.Attributes[Stats.GreaterDefenseBonus]) * defender.Attributes[Stats.DefenseDecrement]);
            if (defense < 0)
            {
                defense = 0;
            }

            var attackerRank = GetBalanceCombatRank(attacker);
            double reduction = balanceV1Enabled
                ? BalanceV1.CalculateDamageReduction(defense, attackerRank)
                : CalculateArmorMitigation(defense, attackerRank);
            balanceDamageMultiplier = 1.0 - reduction;
            defense = 0;
        }

        attacker.GetBaseDmg(skill, out int baseMinDamage, out int baseMaxDamage, out DamageType damageType);
        int dmg;
        if (damageType == DamageType.Physical)
        {
            if (isExcellentHit)
            {
                dmg = (int)((baseMaxDamage * 1.2) + attacker.Attributes[Stats.ExcellentDamageBonus]);
                dmg += (int)(attacker.Attributes[Stats.CriticalDamageBonus] + attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus]);
                attributes |= DamageAttributes.Excellent;
            }
            else if (isCriticalHit)
            {
                dmg = baseMaxDamage + (int)(attacker.Attributes[Stats.CriticalDamageBonus] + attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus]);
                attributes |= DamageAttributes.Critical;
            }
            else
            {
                baseMinDamage += (int)attacker.Attributes[Stats.BerserkerMinPhysDmgBonus];
                baseMaxDamage += (int)attacker.Attributes[Stats.BerserkerMaxPhysDmgBonus];

                if (baseMaxDamage <= baseMinDamage)
                {
                    dmg = baseMinDamage;
                }
                else
                {
                    dmg = Rand.NextInt(baseMinDamage, baseMaxDamage);
                }
            }

            if (attacker.Attributes[Stats.HasDoubleWield] > 0)
            {
                // Double wield => 110% dmg. The attribute system already scaled the base
                // damage down to 55% (see AddDoubleWieldAttributeRelationships, which
                // multiplies PhysicalBaseDmgIncrease by 0.55), so doubling here restores
                // 110%. Do not "fix" this to a 1.1 factor without raising that 0.55 first.
                dmg += dmg;
            }

            dmg = (int)(dmg * duelDmgDec * balanceDamageMultiplier);
            dmg += GetMasterSkillTreePhysicalPassiveDamageBonus(attacker, true);

            if (attacker.Attributes[Stats.IsTwoHandedWeaponEquipped] > 0)
            {
                dmg += (int)(dmg * attacker.Attributes[Stats.TwoHandedWeaponDamageIncrease]);
            }

            if (attacker is AttackerSurrogate)
            {
                dmg += (int)attacker.Attributes[Stats.RavenBonusDamage];

                if ((attributes & (DamageAttributes.Excellent | DamageAttributes.Critical)) == DamageAttributes.Undefined)
                {
                    dmg = (int)(dmg / 1.5);
                }
            }
        }
        else
        {
            // Wizardry, Curse, and Fenrir.
            if (isExcellentHit)
            {
                dmg = (int)(baseMaxDamage * duelDmgDec * balanceDamageMultiplier);
                dmg = (int)((dmg * 1.2) + attacker.Attributes[Stats.ExcellentDamageBonus]);
                attributes |= DamageAttributes.Excellent;
            }
            else if (isCriticalHit)
            {
                dmg = (int)(baseMaxDamage * duelDmgDec * balanceDamageMultiplier);
                dmg += (int)attacker.Attributes[Stats.CriticalDamageBonus];
                attributes |= DamageAttributes.Critical;
            }
            else
            {
                if (baseMaxDamage <= baseMinDamage)
                {
                    dmg = baseMinDamage;
                }
                else
                {
                    dmg = Rand.NextInt(baseMinDamage, baseMaxDamage);
                }

                dmg = (int)(dmg * duelDmgDec * balanceDamageMultiplier);
            }
        }

        dmg += (int)attacker.Attributes[Stats.GreaterDamageBonus];

        /*Scroll of Wrath/Wizardry and Remedy of Love go here (but for now they don't exist)*/

        if (damageType == DamageType.Wizardry || damageType == DamageType.Curse)
        {
            dmg += (int)(dmg * attacker.Attributes[Stats.BerserkerProficiencyMultiplier]);
        }
        else if (damageType == DamageType.Physical)
        {
            dmg -= (int)(dmg * attacker.Attributes[Stats.WeaknessPhysDmgDecrement]);
            dmg += GetMasterSkillTreePhysicalPassiveDamageBonus(attacker, false);
        }
        else
        {
            // nothing to do
        }

        /*Scroll of Battle (crit dmg)/Strengthener (exc dmg) go here (but for now they don't exist)*/

        if (!balanceV1Enabled && !isPvp && defender.Overrates(attacker))
        {
            var overrateMultiplier = EarlyGameBalance.GetOverrateMultiplier(
                EarlyGameBalance.GetAttackerLevel(attacker));
            dmg = (int)(dmg * overrateMultiplier);
        }

        dmg -= (int)(dmg * defender.Attributes[Stats.ArmorDamageDecrease]);

        var attackerLevel = attacker is Player ? attacker.Attributes[Stats.TotalLevel] :
            attacker is AttackerSurrogate ? attackerPlayer!.Attributes![Stats.Level] : attacker.Attributes[Stats.Level];
        // Early-game minimum-damage guarantee. The legacy floor (max(1, level/10) = 1 at level 1)
        // let an attacker whose computed damage collapsed to ~0 -- e.g. a fresh character whose
        // stat->damage attribute relationships are missing after a profile marker migration mismatch
        // -- tick a newbie mob for exactly 1 damage (the "can't kill" report). Raise only the low
        // end to 4 (max(4, level/10)) so level 1 gets a real safety net while the late-game floor stays
        // identical to the legacy level/10 ramp (40 at level 400), preserving tuned late-game TTK.
        var minLevelDmg = Math.Max(1, (int)Math.Max(4.0, attackerLevel / 10.0));
        if (dmg < minLevelDmg)
        {
            dmg = minLevelDmg;
        }

        dmg = (int)(dmg * attacker.Attributes[Stats.AttackDamageIncrease]);
        if (dmg > 1)
        {
            dmg = (int)(dmg * defender.Attributes[Stats.DamageReceiveDecrement]);
        }

        if (skill != null)
        {
            var multiplier = attacker.Attributes[Stats.SkillMultiplier];

            if (skill.EnsureSkillAttributes(attacker.Attributes) is { } skillAttributes)
            {
                dmg += (int)skillAttributes[Stats.SkillFinalDamageBonus];

                var skillMultiplier = skillAttributes[Stats.SkillFinalMultiplier];
                if (skillMultiplier > 0)
                {
                    multiplier = skillMultiplier;

                    // DragonSlasher.
                    if (skill.Skill!.Number == 265 && !isPvp)
                    {
                        multiplier *= 3;
                    }
                }
            }

            dmg = (int)(dmg * multiplier * damageFactor);
        }
        else if (attacker.Attributes[Stats.IsDinorantEquipped] > 0)
        {
            dmg = (int)(dmg * 1.3);
        }
        else
        {
            // Nothing to do
        }

        float manaToll = 0;
        var soulBarrierManaToll = defender.Attributes[Stats.SoulBarrierManaTollPerHit];
        if (soulBarrierManaToll > 0 && defender.Attributes[Stats.CurrentMana] > soulBarrierManaToll)
        {
            manaToll = soulBarrierManaToll;
            float soulBarrierReduction = defender.Attributes[Stats.SoulBarrierReceiveDecrement];
            soulBarrierReduction = Math.Clamp(soulBarrierReduction, 0f, 0.9f);
            dmg -= (int)(dmg * soulBarrierReduction);
        }

        dmg += (int)attacker.Attributes[Stats.FinalDamageBonus];

        if (isPvp && attacker is not AttackerSurrogate)
        {
            dmg += (int)attacker.Attributes[Stats.FinalDamageIncreasePvp];
            dmg += GetMasterSkillTreeMasteryPvpDamageBonus(attacker);

            if (attackerPlayer!.CurrentMiniGame?.Definition.Type == MiniGameType.ChaosCastle)
            {
                // In Chaos Castle PvP damage is halved (except for raven)
                dmg /= 2;
            }
        }

        if (dmg > 0)
        {
            // To-do: Ice arrow magic effect duration is reduced by 1s for every successful hit (dmg >0)
            //        Sleep magic effect is canceled for successful hit (dmg > 0)
            if (isCombo)
            {
                dmg += (int)attacker.Attributes[Stats.ComboBonus];
                attributes |= DamageAttributes.Combo;
            }

            bool isDoubleDamage = Rand.NextRandomBool(attacker.Attributes[Stats.DoubleDamageChance]);
            if (isDoubleDamage)
            {
                dmg *= 2;
                attributes |= DamageAttributes.Double;
            }

            if (isClassicPvp && attackerPlayer!.CurrentMiniGame?.Definition.Type == MiniGameType.ChaosCastle)
            {
                // Further halve damage in Chaos Castle for classic PvP
                dmg /= 2;
            }
        }

        if (isPvp && SoloTides.IsEnabled(attackerPlayer!.GameContext.Configuration))
        {
            dmg = SoloTidesWorldBudget.CompactPlayerVersusPlayerHit(dmg,
                defender.Attributes[Stats.MaximumHealth], defender.Attributes[Stats.MaximumShield]);
        }
        else if (defender is Player && attacker is Monster worldAttacker)
        {
            if (worldAttacker.WorldBudget is { } budget)
            {
                dmg = SoloTidesWorldBudget.CompactIncomingHit(dmg, defender.Attributes[Stats.MaximumHealth], budget.Elite, budget.Boss);
            }
            else if (worldAttacker.FinaleBudget is { IsFinalBoss: true })
            {
                dmg = SoloTidesWorldBudget.CompactIncomingHit(dmg, defender.Attributes[Stats.MaximumHealth], false, true);
            }
            else if (worldAttacker.EventBudget is { } eventBudget)
            {
                dmg = SoloTidesWorldBudget.CompactIncomingHit(dmg, defender.Attributes[Stats.MaximumHealth], !eventBudget.Heavy, eventBudget.Heavy);
            }
        }
        else if ((attackerPlayer is not null || attacker is Monster { SummonedBy: not null }) && defender is Monster tideTarget)
        {
            if (tideTarget.StarterBudget is not null)
            {
                dmg = skill is null && !isCombo && attacker is Player
                    ? SoloTidesStarterBudget.CompactBasicHit(dmg, attacker.Attributes[Stats.Level])
                    : SoloTidesWorldBudget.CompactHit(dmg, 13 + (0.82 * Math.Clamp(attacker.Attributes[Stats.Level], 1, 40)));
            }
            else if (tideTarget.WorldBudget.HasValue || tideTarget.FinaleBudget is { IsFinalBoss: true })
            {
                dmg = SoloTidesWorldBudget.CampaignHit(dmg, attackerPlayer?.Level ?? attacker.Attributes[Stats.Level], SoloTidesWorldBudget.ActionCadence(attackerPlayer));
            }
            else if (tideTarget.EventBudget is { } eventBudget)
            {
                dmg = SoloTidesWorldBudget.CompactHit(dmg, eventBudget.DamageCeiling);
            }
        }

        // Clamp before the unsigned cast. A negative result (e.g. heavy reduction
        // or combo adjustment) would otherwise wrap unchecked into a huge uint and
        // apply massive damage; mana toll must not be negative either.
        dmg = Math.Max(0, dmg);
        manaToll = Math.Max(0, manaToll);
        return defender.GetHitInfo((uint)dmg, attributes, attacker, (uint)manaToll);
    }

    /// <summary>Neutral-target, noncritical base ranges for the campaign sheet. A monster's armor,
    /// skill multiplier and random hit modifiers are deliberately not claimed as a universal per-hit result.</summary>
    public static (int PhysMin, int PhysMax, int MagicMin, int MagicMax, int CurseMin, int CurseMax) GetSoloTidesPanelRanges(this Player player)
    {
        var a = player.Attributes!;
        int Scale(double raw) => SoloTidesWorldBudget.CampaignHit((int)Math.Clamp(raw, 0, int.MaxValue),
            player.Level, SoloTidesWorldBudget.ActionCadence(player));
        var all = a[Stats.AttackDamageIncrease];
        var phys = all * (a[Stats.HasDoubleWield] > 0 ? 2.0 : 1.0);
        var magic = all * a[Stats.WizardryAttackDamageIncrease];
        var curse = all * a[Stats.CurseAttackDamageIncrease];
        return (Scale(a[Stats.MinimumPhysBaseDmg] * phys), Scale(a[Stats.MaximumPhysBaseDmg] * phys),
                Scale(a[Stats.MinimumWizBaseDmg] * magic), Scale(a[Stats.MaximumWizBaseDmg] * magic),
                Scale(a[Stats.MinimumCurseBaseDmg] * curse), Scale(a[Stats.MaximumCurseBaseDmg] * curse));
    }

    /// <summary>
    /// Gets the hit information, calculates which part of the damage damages the shield and which the health.
    /// </summary>
    /// <param name="defender">The defender.</param>
    /// <param name="damage">The damage.</param>
    /// <param name="attributes">The attributes.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="manaToll">The mana reduction amount that is traded for damage (e.g. from Soul Barrier).</param>
    /// <returns>The calculated hit info.</returns>
    public static HitInfo GetHitInfo(this IAttackable defender, uint damage, DamageAttributes attributes, IAttacker attacker, uint manaToll = 0)
    {
        var shieldBypass = Rand.NextRandomBool(attacker.Attributes[Stats.ShieldBypassChance]);
        if (shieldBypass || defender.Attributes[Stats.CurrentShield] < 1)
        {
            return new HitInfo(damage, 0, attributes, manaToll);
        }

        var shieldRatio = 0.90;
        shieldRatio -= attacker.Attributes[Stats.ShieldDecreaseRateIncrease];
        shieldRatio += defender.Attributes[Stats.ShieldRateIncrease];
        shieldRatio = Math.Max(0, shieldRatio);
        shieldRatio = Math.Min(1, shieldRatio);
        return new HitInfo((uint)(damage * (1 - shieldRatio)), (uint)(damage * shieldRatio), attributes, manaToll);
    }

    /// <summary>
    /// Applies the magic effect of the player's skill to the target.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="skillEntry">The skill entry.</param>
    /// <param name="hitInfo">The hit information.</param>
    public static async ValueTask ApplyMagicEffectAsync(this IAttackable target, IAttacker attacker, SkillEntry skillEntry, HitInfo? hitInfo = null)
    {
        if (skillEntry.PowerUps is null && attacker is Player player)
        {
            player.CreateMagicEffectPowerUp(skillEntry);
        }

        float chance = target is Player ? skillEntry.PowerUpChancePvp!.Value : skillEntry.PowerUpChance!.Value;
        if (!Rand.NextRandomBool(chance))
        {
            return;
        }

        var duration = target is Player ? skillEntry.PowerUpDurationPvp! : skillEntry.PowerUpDuration!;
        var powerUps = target is Player ? skillEntry.PowerUpsPvp! : skillEntry.PowerUps!;
        await target.ApplyMagicEffectAsync(attacker, skillEntry.Skill!.MagicEffectDef!, duration, hitInfo, powerUps).ConfigureAwait(false);
    }

    /// <summary>
    /// Applies the regeneration of the player's skill to the target.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="player">The player.</param>
    /// <param name="skillEntry">The skill entry.</param>
    public static async ValueTask ApplyRegenerationAsync(this IAttackable target, Player player, SkillEntry skillEntry)
    {
        if (player.Attributes is null)
        {
            return;
        }

        skillEntry.ThrowNotInitializedProperty(skillEntry.Skill is null, nameof(skillEntry.Skill));

        var skill = skillEntry.Skill;
        foreach (var powerUpDefinition in skill.MagicEffectDef?.PowerUpDefinitions ?? Enumerable.Empty<PowerUpDefinition>())
        {
            var regeneration = Stats.IntervalRegenerationAttributes.FirstOrDefault(r => r.CurrentAttribute == powerUpDefinition.TargetAttribute);
            if (regeneration != null)
            {
                var regenerationValue = player.Attributes.CreateElement(powerUpDefinition);
                var value = regenerationValue.Value + (skillEntry.Level == 0 ? 0 : regenerationValue.Value * skillEntry.CalculateValue() / 100);
                target.Attributes[regeneration.CurrentAttribute] = Math.Min(
                    target.Attributes[regeneration.CurrentAttribute] + value,
                    target.Attributes[regeneration.MaximumAttribute]);
            }
            else
            {
                player.Logger.LogWarning(
                    $"Regeneration skill {skill.Name} is configured to regenerate a non-regeneration-able target attribute {powerUpDefinition.TargetAttribute}.");
            }
        }
    }

    /// <summary>
    /// Applies the elemental effects of a player's skill to the target.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="skillEntry">The skill entry.</param>
    /// <param name="hitInfo">The hit information.</param>
    /// <returns>The success of the appliance.</returns>
    /// <summary>
    /// Elemental resistances are initialized on a normalized 0..1 scale (e.g. 253.2 / 255 for a
    /// boss). A resistance of 1 means immunity; otherwise the chance to apply the effect is
    /// 1 / (resistance * 255 + 1), which reproduces the legacy raw 0..255 curve.
    /// </summary>
    /// <param name="resistance">The normalized resistance value.</param>
    /// <returns>True if the elemental effect should be applied.</returns>
    private static bool IsElementalEffectApplied(float resistance)
    {
        var normalizedResistance = Math.Clamp(resistance, 0f, 1f);
        return normalizedResistance < 1f
            && Rand.NextRandomBool(1 / ((normalizedResistance * 255f) + 1));
    }

    public static async ValueTask<bool> TryApplyElementalEffectsAsync(this IAttackable target, IAttacker attacker, SkillEntry skillEntry, HitInfo? hitInfo = null)
    {
        if (!target.IsAlive)
        {
            return false;
        }

        skillEntry.ThrowNotInitializedProperty(skillEntry.Skill is null, nameof(skillEntry.Skill));
        var modifier = skillEntry.Skill.ElementalModifierTarget;
        var skipModifier = skillEntry.Skill.SkipElementalModifier;

        if (modifier is not null && !skipModifier)
        {
            if (!IsElementalEffectApplied(target.Attributes[modifier]))
            {
                return false;
            }
        }

        var applied = false;

        if (skillEntry.Skill.MagicEffectDef is { } effectDefinition
            && !target.MagicEffectList.ActiveEffects.ContainsKey(effectDefinition.Number))
        {
            // power-up is the wrong term here... it's more like a power-down ;-)
            await target.ApplyMagicEffectAsync(attacker, skillEntry, hitInfo).ConfigureAwait(false);
            applied = true;
        }

        if (modifier == Stats.LightningResistance && !skipModifier)
        {
            await target.MoveRandomlyAsync().ConfigureAwait(false);
            applied = true;
        }

        return applied;
    }

    /// <summary>
    /// Applies the elemental effects of a monster's skill to the target.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="skill">The skill.</param>
    /// <param name="powerUps">The power ups.</param>
    /// <param name="duration">The duration.</param>
    /// <param name="hitInfo">The hit information.</param>
    /// <returns>The success of the appliance.</returns>
    public static async ValueTask<bool> TryApplyElementalEffectsAsync(this IAttackable target, IAttacker attacker, Skill skill, IReadOnlyCollection<(AttributeDefinition Target, IElement Boost)> powerUps, IElement? duration, HitInfo? hitInfo)
    {
        if (!target.IsAlive)
        {
            return false;
        }

        var modifier = skill.ElementalModifierTarget;
        if (modifier is null)
        {
            return false;
        }

        if (!IsElementalEffectApplied(target.Attributes[modifier]))
        {
            return false;
        }

        var applied = false;

        if (skill.MagicEffectDef is { } effectDefinition
            && !target.MagicEffectList.ActiveEffects.ContainsKey(effectDefinition.Number)
            && duration is not null
            && powerUps.Count > 0)
        {
            // power-up is the wrong term here... it's more like a power-down ;-)
            await target.ApplyMagicEffectAsync(attacker, effectDefinition, duration, hitInfo, [.. powerUps]).ConfigureAwait(false);
            applied = true;
        }

        if (modifier == Stats.LightningResistance)
        {
            await target.MoveRandomlyAsync().ConfigureAwait(false);
            applied = true;
        }

        return applied;
    }

    /// <summary>
    /// Applies the ammunition consumption.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="hitInfo">The hit information.</param>
    public static void ApplyAmmunitionConsumption(this IAttacker attacker, HitInfo hitInfo)
    {
        if (!hitInfo.Attributes.HasFlag(DamageAttributes.Reflected) && attacker.Attributes[Stats.AmmunitionConsumptionRate] > 0.0)
        {
            // Every hit needs ammo, missed or not
            if (attacker.Attributes[Stats.AmmunitionAmount] < attacker.Attributes[Stats.AmmunitionConsumptionRate])
            {
                return;
            }

            attacker.Attributes[Stats.AmmunitionAmount] -= attacker.Attributes[Stats.AmmunitionConsumptionRate];
        }
    }

    /// <summary>
    /// Checks if the target can be attacked by the player, based on the target restrictions of the skill.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="player">The player.</param>
    /// <param name="skill">The skill.</param>
    /// <returns><c>True</c>, if the target can be attacked; Otherwise, <c>false</c>.</returns>
    public static bool CheckSkillTargetRestrictions(this IAttackable target, Player player, Skill skill)
    {
        var result = true;
        if (skill.TargetRestriction == SkillTargetRestriction.Self && target != player)
        {
            player.Logger.LogWarning($"Player '{player.Name}' tried to perform Skill '{skill.Name}' on target '{target}', but the skill is restricted to himself.");
            result = false;
        }
        else if (skill.TargetRestriction == SkillTargetRestriction.Party && target != player && target is IPartyMember partyMember && (player.Party is null || !player.Party.PartyList.Contains(partyMember)))
        {
            player.Logger.LogWarning($"Player '{player.Name}' tried to perform Skill '{skill.Name}' on target '{target}', but the skill is restricted to his party.");
            result = false;
        }
        else if (skill.TargetRestriction == SkillTargetRestriction.Player && target is not Player && target is Monster { SummonedBy: null })
        {
            player.Logger.LogWarning($"Player '{player.Name}' tried to perform Skill '{skill.Name}' on target '{target}', but the skill is restricted to players.");
            result = false;
        }
        else
        {
            // everything fine
        }

        return result;
    }

    /// <summary>Moves the target randomly.</summary>
    /// <param name="target">The target.</param>
    public static async ValueTask MoveRandomlyAsync(this IAttackable target)
    {
        if (target is IMovable movable && target.CurrentMap is { } map)
        {
            var terrain = map.Terrain;
            var newX = target.Position.X + Rand.NextInt(-1, 2);
            var newY = target.Position.Y + Rand.NextInt(-1, 2);
            var isNewXAllowed = newX is >= byte.MinValue and <= byte.MaxValue;
            var isNewYAllowed = newY is >= byte.MinValue and <= byte.MaxValue;
            if (isNewXAllowed && isNewYAllowed && terrain.AIgrid[newX, newY] == 1)
            {
                await movable.MoveAsync(new Point((byte)newX, (byte)newY)).ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// Gets the required value of the <see cref="AttributeRequirement"/>.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="attributeRequirement">The attribute requirement, e.g. of a skill.</param>
    /// <param name="skillEntry">The skill entry, if there is one.</param>
    /// <returns>The required value.</returns>
    public static int GetRequiredValue(this IAttacker attacker, AttributeRequirement attributeRequirement, SkillEntry? skillEntry = null)
    {
        var modifier = 1.0f;
        if (ReductionModifiers.TryGetValue(
                attributeRequirement.Attribute ?? throw Error.NotInitializedProperty(attributeRequirement, nameof(attributeRequirement.Attribute)),
                out var reductionAttribute))
        {
            modifier -= attacker.Attributes[reductionAttribute];
        }

        var extraCost = 0;
        if (attributeRequirement.Attribute == Stats.CurrentMana)
        {
            if (skillEntry?.Level > 0)
            {
                extraCost += (int)(attributeRequirement.MinimumValue * MasterSkillExtensions.CalculateManaRateValue(skillEntry.Level));
            }

            if (skillEntry?.EnsureSkillAttributes(attacker.Attributes) is { } skillAttributes)
            {
                extraCost += (int)skillAttributes[Stats.SkillExtraManaCost];
            }
        }

        if (BalanceV1SkillResources.TryGetAbilityCost(attacker, attributeRequirement, skillEntry, out var routineAbilityCost))
        {
            // A positive reviewed AP cost remains positive even with stacked reduction effects.
            return Math.Max(1, (int)(routineAbilityCost * Math.Clamp(float.IsFinite(modifier) ? modifier : 1, 0, 1)));
        }

        return (int)((attributeRequirement.MinimumValue + extraCost) * modifier);
    }

    /// <summary>
    /// Calculates the base experience for a killed target object.
    /// </summary>
    /// <param name="killedObject">The killed target object.</param>
    /// <param name="killerLevel">The level of the killer.</param>
    /// <returns>The calculated base experience.</returns>
    public static double CalculateBaseExperience(this IAttackable killedObject, float killerLevel)
    {
        if (killedObject.IsSummonedMonster)
        {
            // Summoned monsters should not yield experience.
            return 0;
        }

        var targetLevel = killedObject.Attributes[Stats.Level];
        var tempExperience = (targetLevel + 25) * targetLevel / 3.0;

        if (killerLevel > targetLevel + 10)
        {
            tempExperience *= (targetLevel + 10) / killerLevel;
        }

        if (killedObject.Attributes[Stats.Level] >= 65)
        {
            tempExperience += (targetLevel - 64) * (targetLevel / 4);
        }

        return Math.Max(tempExperience, 0) * 1.25;
    }

    /// <summary>Calculates a kill reward using the active configuration's experience rules.</summary>
    /// <param name="killedObject">The killed target object.</param>
    /// <param name="killerRank">The killer's content rank or legacy level.</param>
    /// <param name="configuration">The active game configuration.</param>
    /// <returns>The base experience before experience rates.</returns>
    public static double CalculateBaseExperience(this IAttackable killedObject, double killerRank, GameConfiguration configuration)
    {
        if (!BalanceV1.IsEnabled(configuration))
        {
            return killedObject.CalculateBaseExperience((float)killerRank);
        }

        if (killedObject.IsSummonedMonster)
        {
            return 0;
        }

        var monsterNumber = killedObject is NonPlayerCharacter npc ? npc.Definition.Number : (short)-1;
        return BalanceV1.CalculateKillExperience(BalanceV1ContentRank.ResolveRank(killedObject), monsterNumber, killerRank);
    }

    /// <summary>
    /// Applies the mace mastery stun effect to the specified attackable.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="attackable">The attackable.</param>
    /// <returns>A task representing the asynchronous operation.</returns>
    public static async ValueTask ApplyMaceMasteryStunEffectAsync(this Player attacker, IAttackable attackable)
    {
        var stunEffectDefinition = attacker.GameContext.Configuration.MagicEffects.First(m => m.Number == StunnedMagicEffectNumber);
        var powerUp = attackable.Attributes.CreateElement(stunEffectDefinition.PowerUpDefinitions.First(pu => pu.TargetAttribute == Stats.IsStunned));
        var magicEffect = new MagicEffect(TimeSpan.FromSeconds(2), stunEffectDefinition, [new MagicEffect.ElementWithTarget(powerUp, Stats.IsStunned)]);
        await attackable.MagicEffectList.AddEffectAsync(magicEffect).ConfigureAwait(false);
    }

    /// <summary>
    /// Ensures the skill attributes of the specified skill entry are set up.
    /// </summary>
    /// <param name="skillEntry">The skill entry.</param>
    /// <param name="attackerSystem">The attacker's attribute system.</param>
    /// <returns>The skill attributes.</returns>
    public static IAttributeSystem? EnsureSkillAttributes(this SkillEntry skillEntry, IAttributeSystem attackerSystem)
    {
        var skillAttributes = skillEntry.Attributes;
        if (skillAttributes is not null)
        {
            return skillAttributes;
        }

        if (skillEntry.Skill is not { } skill)
        {
            return skillAttributes;
        }

        var baseSkills = new List<Skill> { skill };
        baseSkills.AddRange(skillEntry.Skill.GetBaseSkills());

        if (baseSkills.All(s => s.AttributeRelationships.Count == 0))
        {
            return skillAttributes;
        }

        skillAttributes = skillEntry.Attributes = new AttributeSystem([], [], []);
        var levelElement = new SimpleElement(skillEntry.Level, AggregateType.AddRaw);
        skillEntry.PropertyChanged += (_, _) => levelElement.Value = skillEntry.Level;
        skillAttributes.AddElement(levelElement, Stats.SkillLevel);
        foreach (var relationship in baseSkills.SelectMany(s => s.AttributeRelationships))
        {
            skillAttributes.AddAttributeRelationship(relationship, attackerSystem, relationship.AggregateType);
        }

        return skillAttributes;
    }

    /// <summary>
    /// Gets the total effective defense rate for PvM (Player versus Monster) encounters.
    /// </summary>
    /// <param name="defender">The defender.</param>
    /// <returns>The defense rate.</returns>
    public static float GetDefenseRatePvm(this IAttackable defender)
    {
        return defender.Attributes[Stats.DefenseRatePvm] + defender.Attributes[Stats.IncreaseBlockBonus];
    }

    private static bool IsAttackSuccessfulTo(this IAttacker attacker, IAttackable defender)
    {
        var hitChance = attacker.GetHitChanceTo(defender);
        return Rand.NextRandomBool(hitChance);
    }

    private static float GetHitChanceTo(this IAttacker attacker, IAttackable defender)
    {
        float defenseRate;
        float attackRate;
        if (defender is Player && attacker is Player)
        {
            defenseRate = defender.Attributes[Stats.DefenseRatePvp];
            attackRate = attacker.Attributes[Stats.AttackRatePvp];
        }
        else
        {
            defenseRate = defender.GetDefenseRatePvm();
            attackRate = attacker.Attributes[Stats.AttackRatePvm];
        }

        if (IsBalanceV1Enabled(attacker, defender))
        {
            return (float)BalanceV1.CalculateHitChance(attackRate, defenseRate);
        }

        var hitChance = CalculateHitChance(attackRate, defenseRate);

        var isPlayerVersusMonster = attacker is Player && defender is not Player;
        if (!isPlayerVersusMonster)
        {
            return hitChance;
        }

        var attackerLevel = EarlyGameBalance.GetAttackerLevel(attacker);
        return EarlyGameBalance.AdjustHitChance(attackerLevel, hitChance);
    }

    /// <summary>
    /// Calculates the hyperbolic armor mitigation fraction: Armor / (Armor + 70 + 2.4 * rank).
    /// </summary>
    /// <param name="armor">The defender's effective armor/defense.</param>
    /// <param name="attackerRank">The attacker's combat rank or level.</param>
    /// <returns>Damage reduction fraction in [0, 0.70].</returns>
    public static double CalculateArmorMitigation(double armor, double attackerRank)
    {
        var safeArmor = Math.Max(0, double.IsFinite(armor) ? armor : 0);
        var safeRank = Math.Max(1, double.IsFinite(attackerRank) ? attackerRank : 1);
        var armorReduction = safeArmor / (safeArmor + 70.0 + (2.4 * safeRank));
        return Math.Clamp(armorReduction, 0.0, 0.60);
    }

    /// <summary>
    /// Calculates the damage after hyperbolic armor mitigation.
    /// </summary>
    /// <param name="baseDamage">The incoming base damage.</param>
    /// <param name="armor">The defender's effective armor/defense.</param>
    /// <param name="attackerRank">The attacker's combat rank or level.</param>
    /// <returns>Mitigated damage amount.</returns>
    public static double CalculateDamage(double baseDamage, double armor, double attackerRank)
    {
        var mitigation = CalculateArmorMitigation(armor, attackerRank);
        return Math.Max(1.0, baseDamage * (1.0 - mitigation));
    }

    /// <summary>
    /// Calculates a continuous monotonic hit rate bounded between 0.05 and 0.95.
    /// </summary>
    /// <param name="attackRate">The attacker's accuracy/attack rate.</param>
    /// <param name="defenseRate">The defender's evasion/defense rate.</param>
    /// <returns>Hit rate bounded in [0.05, 0.95].</returns>
    public static float CalculateHitChance(float attackRate, float defenseRate)
    {
        var safeAttack = Math.Max(1.0f, float.IsFinite(attackRate) ? attackRate : 1.0f);
        var safeDefense = Math.Max(1.0f, float.IsFinite(defenseRate) ? defenseRate : 1.0f);
        var ratio = safeAttack / (safeAttack + safeDefense);
        return Math.Clamp(ratio, 0.05f, 0.95f);
    }

    /// <summary>
    /// Calculates a continuous monotonic hit rate bounded between 0.05 and 0.95.
    /// </summary>
    /// <param name="attackRate">The attacker's accuracy/attack rate.</param>
    /// <param name="defenseRate">The defender's evasion/defense rate.</param>
    /// <returns>Hit rate bounded in [0.05, 0.95].</returns>
    public static double CalculateHitChance(double attackRate, double defenseRate) =>
        (double)CalculateHitChance((float)attackRate, (float)defenseRate);

    private static bool IsBalanceV1Enabled(IAttacker attacker, IAttackable defender)
    {
        var attackerPlayer = attacker as Player ?? (attacker as IPlayerSurrogate)?.Owner;
        var defenderPlayer = defender as Player;
        var configuration = attackerPlayer?.GameContext.Configuration ?? defenderPlayer?.GameContext.Configuration;
        return configuration is not null && BalanceV1.IsEnabled(configuration);
    }

    private static double GetBalanceCombatRank(IAttacker attacker)
    {
        if (attacker is NonPlayerCharacter and IAttackable target && !target.IsSummonedMonster)
        {
            return BalanceV1ContentRank.ResolveRank(target);
        }

        var level = attacker.Attributes[Stats.Level];
        if (level < 1)
        {
            level = attacker.Attributes[Stats.TotalLevel];
        }

        return BalanceV1.GetCombatRank(level, attacker.Attributes[Stats.MasterLevel]);
    }

    private static AttributeDefinition GetDefenseAttribute(this IAttackable defender, IAttacker attacker)
    {
        if (attacker is Player or AttackerSurrogate && defender is Player)
        {
            return Stats.DefensePvp;
        }

        return Stats.DefensePvm;
    }

    private static bool Overrates(this IAttackable defender, IAttacker attacker)
    {
        return defender.GetDefenseRatePvm() > attacker.Attributes[Stats.AttackRatePvm];
    }

    private static int GetDamage(this SkillEntry skillEntry, IAttacker attacker)
    {
        skillEntry.ThrowNotInitializedProperty(skillEntry.Skill is null, nameof(skillEntry.Skill));
        var skill = skillEntry.Skill;

        var result = skill.AttackDamage;
        if (attacker is Player { } player && skill.MasterDefinition is { } masterDefinition)
        {
            if (masterDefinition.TargetAttribute is null)
            {
                result += (int)skillEntry.CalculateValue();
            }

            foreach (var masterSkill in skill.GetBaseSkills(true))
            {
                if (masterSkill.MasterDefinition!.TargetAttribute is null
                    && player.SkillList!.GetSkill((ushort)masterSkill.Number) is { } masterSkillEntry)
                {
                    result += (int)masterSkillEntry.CalculateValue();
                }
            }
        }

        return result;
    }

    private static void GetSkillDmg(this IAttacker attacker, SkillEntry? skillEntry, out int skillMinimumDamage, out int skillMaximumDamage, out DamageType damageType, out bool isSummonerSkill)
    {
        skillMinimumDamage = 0;
        skillMaximumDamage = 0;
        var attackerStats = attacker.Attributes;
        damageType = DamageType.Physical;
        isSummonerSkill = attackerStats[Stats.MinimumCurseBaseDmg] > 0 && damageType != DamageType.Fenrir;

        if (skillEntry?.Skill is not { } skill)
        {
            return;
        }

        damageType = skill.DamageType;
        var skillDamage = skillEntry.GetDamage(attacker);
        skillMinimumDamage += skillDamage;
        skillMaximumDamage += skillDamage + (skillDamage / 2);

        if (skill.ElementalModifierTarget is { } resistance
            && Stats.ElementResistanceToDamageBonus.TryGetValue(resistance, out var dmgBonus))
        {
            skillMinimumDamage += (int)attackerStats[dmgBonus];
            skillMaximumDamage += (int)attackerStats[dmgBonus];
        }

        if (!isSummonerSkill && damageType != DamageType.Fenrir)
        {
            // For Summoner, the skill bonus gets added last
            skillMinimumDamage += (int)attackerStats[Stats.SkillDamageBonus];
            skillMaximumDamage += (int)attackerStats[Stats.SkillDamageBonus];
        }

        if (skillEntry.EnsureSkillAttributes(attackerStats) is { } skillAttributes)
        {
            skillMinimumDamage += (int)skillAttributes[Stats.SkillBaseDamageBonus];
            skillMaximumDamage += (int)skillAttributes[Stats.SkillBaseDamageBonus];

            var multiplier = skillAttributes[Stats.SkillBaseMultiplier];
            if (multiplier > 0)
            {
                skillMinimumDamage = (int)(skillMinimumDamage * multiplier);
                skillMaximumDamage = (int)(skillMaximumDamage * multiplier);
            }
        }

        if (damageType == DamageType.Physical && attackerStats[Stats.HasDoubleWield] > 0)
        {
            // Because double wield dmg will be doubled later, we only take half of the skill dmg here (the skill is from a single weapon)
            skillMinimumDamage /= 2;
            skillMaximumDamage /= 2;
        }

        if (isSummonerSkill)
        {
            skillMinimumDamage += (int)(attackerStats[Stats.WizardryAndCurseBaseDmgBonus] + attackerStats[Stats.MinWizardryAndCurseDmgBonus]);
            skillMaximumDamage += (int)attackerStats[Stats.WizardryAndCurseBaseDmgBonus];

            if (damageType == DamageType.Wizardry)
            {
                skillMinimumDamage += (int)attackerStats[Stats.BerserkerMinWizDmgBonus];
                skillMaximumDamage += (int)attackerStats[Stats.BerserkerMaxWizDmgBonus];
            }
            else
            {
                skillMinimumDamage += (int)attackerStats[Stats.BerserkerMinCurseDmgBonus];
                skillMaximumDamage += (int)attackerStats[Stats.BerserkerMaxCurseDmgBonus];
            }
        }
    }

    /// <summary>
    /// Returns the base damage of the attacker, using a specific skill.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="skill">Skill which is used.</param>
    /// <param name="minimumBaseDamage">Minimum base damage.</param>
    /// <param name="maximumBaseDamage">Maximum base damage.</param>
    /// <param name="damageType">The damage type.</param>
    private static void GetBaseDmg(this IAttacker attacker, SkillEntry? skill, out int minimumBaseDamage, out int maximumBaseDamage, out DamageType damageType)
    {
        minimumBaseDamage = 0;
        maximumBaseDamage = 0;
        var attackerStats = attacker.Attributes;
        GetSkillDmg(attacker, skill, out var skillMinimumDamage, out var skillMaximumDamage, out damageType, out var isSummonerSkill);

        switch (damageType)
        {
            // Common damage types
            case DamageType.Wizardry:
                minimumBaseDamage = (int)((attackerStats[Stats.MinimumWizBaseDmg] + skillMinimumDamage) * attackerStats[Stats.WizardryAttackDamageIncrease]);
                maximumBaseDamage = (int)((attackerStats[Stats.MaximumWizBaseDmg] + skillMaximumDamage) * attackerStats[Stats.WizardryAttackDamageIncrease]);
                break;
            case DamageType.Curse:
                minimumBaseDamage = (int)((attackerStats[Stats.MinimumCurseBaseDmg] + skillMinimumDamage) * attackerStats[Stats.CurseAttackDamageIncrease]);
                maximumBaseDamage = (int)((attackerStats[Stats.MaximumCurseBaseDmg] + skillMaximumDamage) * attackerStats[Stats.CurseAttackDamageIncrease]);
                break;
            case DamageType.Physical:
                minimumBaseDamage = (int)attackerStats[Stats.MinimumPhysBaseDmg] + skillMinimumDamage;
                maximumBaseDamage = (int)attackerStats[Stats.MaximumPhysBaseDmg] + skillMaximumDamage;
                break;
            case DamageType.Fenrir:
                minimumBaseDamage = (int)attackerStats[Stats.FenrirBaseDmg] + skillMinimumDamage;
                maximumBaseDamage = (int)attackerStats[Stats.FenrirBaseDmg] + skillMaximumDamage;
                break;
            default:
                // The skill has some other damage type defined that is not applicable to this calculation.
                break;
        }

        if (isSummonerSkill)
        {
            minimumBaseDamage += (int)attackerStats[Stats.SkillDamageBonus];
            maximumBaseDamage += (int)attackerStats[Stats.SkillDamageBonus];
        }
    }

    /// <summary>
    /// Applies the magic effect of the attacker's skill to the target.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="magicEffectDefinition">The magic effect definition.</param>
    /// <param name="duration">The duration.</param>
    /// <param name="hitInfo">The hit information.</param>
    /// <param name="powerUps">The power ups of the effect.</param>
    private static async ValueTask ApplyMagicEffectAsync(this IAttackable target, IAttacker attacker, MagicEffectDefinition magicEffectDefinition, IElement duration, HitInfo? hitInfo, params (AttributeDefinition Target, IElement Boost)[] powerUps)
    {
        float finalDuration = duration.Value;

        if (magicEffectDefinition.DurationDependsOnTargetLevel)
        {
            var divisor = target is Player ? magicEffectDefinition.PlayerTargetLevelDivisor : magicEffectDefinition.MonsterTargetLevelDivisor;
            if (divisor != 0)
            {
                finalDuration -= target.Attributes[Stats.Level] / divisor;
            }
        }

        TimeSpan durationSpan = TimeSpan.FromSeconds(finalDuration);
        if (durationSpan < TimeSpan.FromSeconds(1))
        {
            return;
        }

        MagicEffect magicEffect;
        if (magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsPoisoned))
        {
            magicEffect = new PoisonMagicEffect(powerUps[0].Boost, magicEffectDefinition, durationSpan, attacker, target);
        }
        else if (magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsBleeding))
        {
            if (hitInfo is not { } hit || hit.HealthDamage + hit.ShieldDamage < 1)
            {
                return;
            }

            var multiplier = magicEffectDefinition.Number == ExplosionMagicEffectNumber ? attacker.Attributes[Stats.BleedingDamageMultiplier] : 0.6f;
            var damage = (hit.HealthDamage + hit.ShieldDamage) * multiplier;
            magicEffect = new BleedingMagicEffect(powerUps[0].Boost, magicEffectDefinition, durationSpan, attacker, target, damage);
        }
        else if (magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsStunned))
        {
            var stunChancePowerUp = powerUps.FirstOrDefault(p => p.Target == Stats.MasteryStunChance);
            if (stunChancePowerUp.Boost is null || !Rand.NextRandomBool(stunChancePowerUp.Boost.Value))
            {
                return;
            }

            magicEffect = new MagicEffect(durationSpan, magicEffectDefinition, [.. powerUps.Where(p => p != stunChancePowerUp).Select(p => new MagicEffect.ElementWithTarget(p.Boost, p.Target))]);
        }
        else
        {
            magicEffect = new MagicEffect(durationSpan, magicEffectDefinition, [.. powerUps.Select(p => new MagicEffect.ElementWithTarget(p.Boost, p.Target))]);
        }

        if (magicEffect.Definition.SubType > 0
            && await target.MagicEffectList.TryGetActiveEffectOfSubTypeAsync(magicEffect.Definition.SubType).ConfigureAwait(false) is { } existingEffect
            && existingEffect.Id != magicEffect.Id)
        {
            // The new effect replaces an existing effect with a different number
            await existingEffect.DisposeAsync().ConfigureAwait(false);
        }

        await target.MagicEffectList.AddEffectAsync(magicEffect).ConfigureAwait(false);
        if (target is ISupportWalk walkSupporter
            && walkSupporter.IsWalking
            && magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsFrozen || e.TargetAttribute == Stats.IsStunned || e.TargetAttribute == Stats.IsAsleep))
        {
            await walkSupporter.StopWalkingAsync().ConfigureAwait(false);

            // Since the actual coordinates could be out of sync with the client
            // coordinates, we simply update the position on the client side.
            if (walkSupporter is IObservable observable)
            {
                await observable.ForEachWorldObserverAsync<IObjectMovedPlugIn>(p => p.ObjectMovedAsync(walkSupporter, MoveType.Instant), true).ConfigureAwait(false);
            }
        }
    }

    private static int GetMasterSkillTreePhysicalPassiveDamageBonus(IAttacker attacker, bool preBuffsStage)
    {
        if (preBuffsStage)
        {
            if (attacker.Attributes[Stats.IsBowEquipped] > 0)
            {
                return (int)attacker.Attributes[Stats.BowStrBonusDamage];
            }
            else if (attacker.Attributes[Stats.IsCrossBowEquipped] > 0)
            {
                return (int)attacker.Attributes[Stats.CrossBowStrBonusDamage];
            }
            else if (attacker.Attributes[Stats.IsTwoHandedSwordEquipped] > 0)
            {
                return (int)attacker.Attributes[Stats.TwoHandedSwordStrBonusDamage];
            }
            else
            {
                return 0;
            }
        }
        else
        {
            int bonusDamage = 0;

            if (attacker.Attributes[Stats.IsSpearEquipped] > 0)
            {
                bonusDamage = (int)attacker.Attributes[Stats.SpearBonusDamage];
            }
            else if (attacker.Attributes[Stats.IsScepterEquipped] > 0)
            {
                bonusDamage = (int)attacker.Attributes[Stats.ScepterStrBonusDamage];
            }
            else if (attacker.Attributes[Stats.IsGloveWeaponEquipped] > 0)
            {
                bonusDamage = (int)attacker.Attributes[Stats.GloveWeaponBonusDamage];
            }
            else
            {
                if (attacker.Attributes[Stats.IsOneHandedSwordEquipped] > 0)
                {
                    bonusDamage = (int)attacker.Attributes[Stats.OneHandedSwordBonusDamage];
                }

                if (attacker.Attributes[Stats.IsMaceEquipped] > 0)
                {
                    // In case of a double wielding with different possible bonuses, take the average.
                    bonusDamage = (int)(bonusDamage == 0
                        ? attacker.Attributes[Stats.MaceBonusDamage]
                        : (bonusDamage + attacker.Attributes[Stats.MaceBonusDamage]) / 2);
                }
            }

            return bonusDamage + (int)attacker.Attributes[Stats.MasterSkillPhysBonusDmg];
        }
    }

    private static int GetMasterSkillTreeMasteryPvpDamageBonus(IAttacker attacker)
    {
        if (attacker.Attributes[Stats.IsTwoHandedSwordEquipped] > 0)
        {
            return (int)attacker.Attributes[Stats.TwoHandedSwordMasteryBonusDamage];
        }
        else if (attacker.Attributes[Stats.IsTwoHandedStaffEquipped] > 0)
        {
            return (int)attacker.Attributes[Stats.TwoHandedStaffMasteryBonusDamage];
        }
        else if (attacker.Attributes[Stats.IsCrossBowEquipped] > 0)
        {
            return (int)attacker.Attributes[Stats.CrossBowMasteryBonusDamage];
        }
        else if (attacker.Attributes[Stats.IsStickEquipped] > 0)
        {
            return (int)attacker.Attributes[Stats.StickMasteryBonusDamage];
        }
        else if (attacker.Attributes[Stats.IsScepterEquipped] > 0)
        {
            return (int)attacker.Attributes[Stats.ScepterMasteryBonusDamage];
        }
        else
        {
            return 0;
        }
    }
}

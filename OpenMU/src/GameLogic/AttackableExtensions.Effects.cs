// <copyright file="AttackableExtensions.Effects.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 元素抵抗、恢复和魔法效果生效。
// 入口：TryApplyElementalEffectsAsync、ApplyMagicEffectAsync。
// 协作：共享 AttackableExtensions.cs 持有的状态和依赖。
// 每种效果的随机判断和持续时间来源不可交换。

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

public static partial class AttackableExtensions
{
    /// <summary>
    /// Applies the magic effect of the player's skill to the target.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="skillEntry">The skill entry.</param>
    /// <param name="hitInfo">The hit information.</param>
    public static async ValueTask ApplyMagicEffectAsync(this IAttackable target, IAttacker attacker,
        SkillEntry skillEntry, HitInfo? hitInfo = null)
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
        await target.ApplyMagicEffectAsync(attacker, skillEntry.Skill!.MagicEffectDef!, duration, hitInfo, powerUps)
            .ConfigureAwait(false);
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
        foreach (var powerUpDefinition in skill.MagicEffectDef?.PowerUpDefinitions
            ?? Enumerable.Empty<PowerUpDefinition>())
        {
            var regeneration = Stats.IntervalRegenerationAttributes.FirstOrDefault(r
                => r.CurrentAttribute == powerUpDefinition.TargetAttribute);
            if (regeneration != null)
            {
                var regenerationValue = player.Attributes.CreateElement(powerUpDefinition);
                var value = regenerationValue.Value + (skillEntry.Level == 0 ? 0
                    : regenerationValue.Value * skillEntry.CalculateValue() / 100);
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

    public static async ValueTask<bool> TryApplyElementalEffectsAsync(this IAttackable target, IAttacker attacker,
        SkillEntry skillEntry, HitInfo? hitInfo = null)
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
    public static async ValueTask<bool> TryApplyElementalEffectsAsync(this IAttackable target, IAttacker attacker,
        Skill skill, IReadOnlyCollection<(AttributeDefinition Target, IElement Boost)> powerUps, IElement? duration,
        HitInfo? hitInfo)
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
            await target.ApplyMagicEffectAsync(attacker, effectDefinition, duration, hitInfo, [.. powerUps])
                .ConfigureAwait(false);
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
    /// Applies the mace mastery stun effect to the specified attackable.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <param name="attackable">The attackable.</param>
    /// <returns>A task representing the asynchronous operation.</returns>
    public static async ValueTask ApplyMaceMasteryStunEffectAsync(this Player attacker, IAttackable attackable)
    {
        var stunEffectDefinition = attacker.GameContext.Configuration.MagicEffects.First(m
            => m.Number == StunnedMagicEffectNumber);
        var powerUp = attackable.Attributes.CreateElement(stunEffectDefinition.PowerUpDefinitions.First(pu
            => pu.TargetAttribute == Stats.IsStunned));
        var magicEffect = new MagicEffect(TimeSpan.FromSeconds(2), stunEffectDefinition,
            [new MagicEffect.ElementWithTarget(powerUp, Stats.IsStunned)]);
        await attackable.MagicEffectList.AddEffectAsync(magicEffect).ConfigureAwait(false);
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
    private static async ValueTask ApplyMagicEffectAsync(this IAttackable target, IAttacker attacker,
        MagicEffectDefinition magicEffectDefinition, IElement duration, HitInfo? hitInfo,
        params (AttributeDefinition Target, IElement Boost)[] powerUps)
    {
        float finalDuration = duration.Value;

        if (magicEffectDefinition.DurationDependsOnTargetLevel)
        {
            var divisor = target is Player ? magicEffectDefinition.PlayerTargetLevelDivisor
                : magicEffectDefinition.MonsterTargetLevelDivisor;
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

        var effectClock = ResolveEffectClock(target, attacker);
        MagicEffect magicEffect;
        if (magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsPoisoned))
        {
            magicEffect = new PoisonMagicEffect(
                effectClock, powerUps[0].Boost, magicEffectDefinition, durationSpan, attacker, target);
        }
        else if (magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsBleeding))
        {
            if (hitInfo is not { } hit || hit.HealthDamage + hit.ShieldDamage < 1)
            {
                return;
            }

            var multiplier = magicEffectDefinition.Number == ExplosionMagicEffectNumber
                ? attacker.Attributes[Stats.BleedingDamageMultiplier] : 0.6f;
            var damage = (hit.HealthDamage + hit.ShieldDamage) * multiplier;
            magicEffect = new BleedingMagicEffect(
                effectClock, powerUps[0].Boost, magicEffectDefinition, durationSpan, attacker, target, damage);
        }
        else if (magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsStunned))
        {
            var stunChancePowerUp = powerUps.FirstOrDefault(p => p.Target == Stats.MasteryStunChance);
            if (stunChancePowerUp.Boost is null || !Rand.NextRandomBool(stunChancePowerUp.Boost.Value))
            {
                return;
            }

            magicEffect = new MagicEffect(durationSpan, magicEffectDefinition, [.. powerUps.Where(p
                => p != stunChancePowerUp).Select(p => new MagicEffect.ElementWithTarget(p.Boost, p.Target))]);
        }
        else
        {
            magicEffect = new MagicEffect(durationSpan, magicEffectDefinition, [.. powerUps.Select(p
                => new MagicEffect.ElementWithTarget(p.Boost, p.Target))]);
        }

        if (magicEffect.Definition.SubType > 0
            && await target.MagicEffectList.TryGetActiveEffectOfSubTypeAsync(magicEffect.Definition.SubType)
                .ConfigureAwait(false) is { } existingEffect
            && existingEffect.Id != magicEffect.Id)
        {
            // The new effect replaces an existing effect with a different number
            await existingEffect.DisposeAsync().ConfigureAwait(false);
        }

        await target.MagicEffectList.AddEffectAsync(magicEffect).ConfigureAwait(false);
        await StopMovementForControlEffectAsync(target, magicEffectDefinition).ConfigureAwait(false);
    }

    private static async ValueTask StopMovementForControlEffectAsync(
        IAttackable target, MagicEffectDefinition magicEffectDefinition)
    {
        if (target is ISupportWalk walkSupporter
            && walkSupporter.IsWalking
            && magicEffectDefinition.PowerUpDefinitions.Any(e => e.TargetAttribute == Stats.IsFrozen
                || e.TargetAttribute == Stats.IsStunned || e.TargetAttribute == Stats.IsAsleep))
        {
            await walkSupporter.StopWalkingAsync().ConfigureAwait(false);

            // Since the actual coordinates could be out of sync with the client
            // coordinates, we simply update the position on the client side.
            if (walkSupporter is IObservable observable)
            {
                await observable.ForEachWorldObserverAsync<IObjectMovedPlugIn>(p => p.ObjectMovedAsync(walkSupporter,
                    MoveType.Instant), true).ConfigureAwait(false);
            }
        }
    }

    private static TimeProvider ResolveEffectClock(IAttackable target, IAttacker attacker)
    {
        if (target is Player targetPlayer)
        {
            return targetPlayer.TimeProvider;
        }

        if (attacker is Player attackerPlayer)
        {
            return attackerPlayer.TimeProvider;
        }

        return TimeProvider.System;
    }
}

// <copyright file="SoloTidesRecovery.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>Compact, ordinary-Zen recovery supplies for the campaign, with independent per-resource cooldowns.</summary>
internal static class SoloTidesRecovery
{
    /// <summary>Gets the applicable healing limit for a supported resource and deployed item.</summary>
    internal static bool TryGetRule(GameConfiguration config, Item item, AttributeDefinition resource, out Rule rule)
    {
        rule = default;
        if (!SoloTides.IsEnabled(config) || item.Definition is not { Group: 14 } definition)
        {
            return false;
        }

        var number = definition.Number;
        var level = Math.Clamp(item.Level, (byte)0, (byte)3);
        var complex = number is >= 38 and <= 40;
        if (resource == Stats.CurrentHealth && (number is >= 0 and <= 3 || complex))
        {
            var tier = complex ? number - 37 : number;
            var (fraction, limit) = tier switch
            {
                0 => (0.09, 38),
                1 => (0.23, 145),
                2 => (0.31, 290),
                _ => (0.41, 480),
            };
            rule = new Rule((fraction + (level * 0.012)) * (complex ? 0.78 : 1), limit, complex ? 2.25 : 1.5,
                complex ? BalanceV1.PotionGroup.Complex : BalanceV1.PotionGroup.Health);
            return true;
        }

        if (resource == Stats.CurrentMana && number is >= 4 and <= 6)
        {
            var (fraction, limit) = number switch
            {
                4 => (0.28, 92),
                5 => (0.37, 210),
                _ => (0.47, 365),
            };
            rule = new Rule(fraction + (level * 0.012), limit, 1.2, BalanceV1.PotionGroup.Mana);
            return true;
        }

        if (resource == Stats.CurrentShield && number is >= 35 and <= 40)
        {
            var tier = number is >= 38 ? number - 38 : number - 35;
            rule = new Rule((0.13 + (tier * 0.047) + (level * 0.01)) * (complex ? 0.78 : 1),
                125 + (tier * 111), complex ? 2.25 : 1.35, complex ? BalanceV1.PotionGroup.Complex : BalanceV1.PotionGroup.Shield);
            return true;
        }

        return false;
    }

    /// <summary>Reserves only this potion family. Both parts of a combined potion use one reservation.</summary>
    internal static bool TryBegin(Player player, Rule rule) =>
        player.IsAlive && player.BalanceV1PotionCooldowns.TryBegin(
            rule.Group, TimeSpan.FromSeconds(rule.CooldownSeconds), DateTime.UtcNow);

    /// <summary>Defines an instant, bounded restoration and its cooldown.</summary>
    internal readonly record struct Rule(double Fraction, int Cap, double CooldownSeconds, BalanceV1.PotionGroup Group)
    {
        /// <summary>Returns the resulting current value; nothing can exceed the actual resource maximum.</summary>
        internal float Apply(float current, float maximum)
        {
            if (!(maximum > 0) || !float.IsFinite(maximum) || !float.IsFinite(current))
            {
                return current;
            }

            return (float)Math.Min(maximum, Math.Max(0, current) + Math.Min(this.Cap, maximum * this.Fraction));
        }
    }
}

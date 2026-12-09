// <copyright file="TransitionTestData.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Persistence;

/// <summary>Configuration objects shared by session and map lifecycle fixtures, created by the real provider.</summary>
internal static class TransitionTestData
{
    /// <summary>Creates the persistent class and all attributes used by a transition fixture.</summary>
    /// <param name="ctx">The configuration context.</param>
    /// <param name="map">The class home map.</param>
    /// <param name="knight">Whether to use the offline-helper knight rather than the map-test wizard.</param>
    /// <returns>The class with its provider-owned collections populated.</returns>
    internal static CharacterClass CreateClass(IContext ctx, GameMapDefinition map, bool knight)
    {
        var role = ctx.CreateNew<CharacterClass>();
        role.Name = knight ? "Dark Knight" : "Dark Wizard";
        role.HomeMap = map;
        Stat(Stats.Level, knight ? 10 : 1, false);
        Stat(Stats.MasterLevel, 0, false);
        Stat(Stats.BaseStrength, 28, true);
        Stat(Stats.BaseAgility, 20, true);
        Stat(Stats.BaseVitality, 25, true);
        Stat(Stats.BaseEnergy, knight ? 10 : 30, true);
        Stat(Stats.CurrentHealth, knight ? 120 : 100, false);
        Stat(Stats.CurrentMana, knight ? 60 : 100, false);
        Stat(Stats.CurrentShield, 50, false);
        Link(Stats.TotalStrength, 1, Stats.BaseStrength);
        Link(Stats.TotalAgility, 1, Stats.BaseAgility);
        Link(Stats.TotalVitality, 1, Stats.BaseVitality);
        Link(Stats.TotalEnergy, 1, Stats.BaseEnergy);
        Link(Stats.MaximumHealth, 3, Stats.TotalVitality);
        Link(Stats.MaximumMana, 2, Stats.TotalEnergy);
        Link(Stats.MaximumShield, 1, Stats.TotalEnergy);
        foreach (var maximum in new[] { Stats.MaximumHealth, Stats.MaximumMana })
        {
            role.BaseAttributeValues.Add(ctx.CreateNew<ConstValueAttribute>(50, maximum, AggregateType.AddRaw));
        }

        return role;

        void Stat(AttributeDefinition attribute, float value, bool canIncrease)
            => role.StatAttributes.Add(ctx.CreateNew<StatAttributeDefinition>(attribute, value, canIncrease));

        void Link(AttributeDefinition target, float multiplier, AttributeDefinition source)
            => role.AttributeCombinations.Add(ctx.CreateNew<AttributeRelationship>(
                target, multiplier, source, AggregateType.AddRaw));
    }
}

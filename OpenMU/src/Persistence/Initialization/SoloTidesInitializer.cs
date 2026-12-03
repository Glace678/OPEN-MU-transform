// <copyright file="SoloTidesInitializer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic;

/// <summary>
/// Installs campaign configuration after the old updates. Existing character, item instances,
/// account ledgers, legacy quests and the cumulative experience table are not rewritten.
/// </summary>
public static class SoloTidesInitializer
{
    /// <summary>Installs the marker once, in the configuration transaction owned by the caller.</summary>
    /// <param name="context">The writable configuration context.</param>
    /// <param name="configuration">The Season 6 configuration after all required updates.</param>
    /// <returns><c>true</c> if the caller has a change to persist.</returns>
    public static bool TryInstall(IContext context, GameConfiguration configuration)
    {
        BalanceV1.ValidateProfileMarkers(configuration);
        if (!SoloBalance.IsEnabled(configuration))
        {
            return false;
        }

        var definitions = configuration.Attributes.Where(a => a.Id == SoloTides.ProfileAttributeId).ToArray();
        var versionValues = configuration.GlobalBaseAttributeValues
            .Where(v => v.Definition.Id == SoloTides.ProfileAttributeId)
            .ToArray();

        if (definitions.Length != 0 || versionValues.Length != 0)
        {
            if (definitions.Length == 1 && versionValues.Length == 1
                && versionValues[0].Value == 1 && versionValues[0].AggregateType == AggregateType.AddRaw)
            {
                var finaleChanged = InstallStockFinale(context, configuration);
                var equipmentChanged = SoloTidesEquipmentAndSkillBudget.TryInstall(context, configuration);
                return SoloTidesContentBudget.TryInstall(context, configuration) || finaleChanged || equipmentChanged;
            }

            throw new InvalidOperationException("Unexpected solo campaign version marker; refusing to replace it.");
        }

        var marker = context.CreateNew<AttributeDefinition>(
            SoloTides.ProfileAttributeId, "Solo campaign version", "Local Season 6 campaign balance.");
        configuration.Attributes.Add(marker);
        configuration.GlobalBaseAttributeValues.Add(context.CreateNew<ConstValueAttribute>(1f, marker, AggregateType.AddRaw));
        _ = InstallStockFinale(context, configuration);
        _ = SoloTidesEquipmentAndSkillBudget.TryInstall(context, configuration);
        _ = SoloTidesContentBudget.TryInstall(context, configuration);
        return true;
    }

    private static bool InstallStockFinale(IContext context, GameConfiguration configuration)
    {
        if (configuration.Attributes.Any(a => a.Id == SoloTidesFinale.CompletionAttributeId))
        {
            return false;
        }

        configuration.Attributes.Add(context.CreateNew<AttributeDefinition>(
            SoloTidesFinale.CompletionAttributeId, "Solo campaign finished", "First clear of the original Selupan chamber."));

        // Align direct travel with the existing walking entrance. Don't overwrite a custom gate.
        foreach (var warp in configuration.WarpList.Where(w =>
                     w.Index is 34 or 48 && w.Gate?.Map?.Number == 57 && w.LevelRequirement == 280))
        {
            warp.LevelRequirement = 240;
        }

        var chamber = configuration.Maps.FirstOrDefault(m => m.Number == SoloTidesFinale.ChamberMapNumber && m.Discriminator == 0);
        if (chamber is not null)
        {
            ShapeStockChamber(chamber);
        }

        return true;
    }

    private static void ShapeStockChamber(GameMapDefinition chamber)
    {
        // Keep the original chamber, roof, and retreat path. Restrict the initial side packs to
        // six eggs and four guards so that the player isn't forced to use a wide early AoE.
        var remove = new HashSet<(short Number, byte X, byte Y)>
        {
            (461, 141, 28), (461, 146, 33), (460, 152, 30), (462, 146, 30), (460, 144, 24),
            (460, 146, 34), (462, 146, 29), (462, 147, 34), (461, 144, 25),
            (457, 144, 29), (457, 144, 35), (457, 144, 38),
            (457, 153, 24), (457, 153, 32), (457, 153, 38),
        };

        foreach (var spawn in chamber.MonsterSpawns)
        {
            if (spawn.MonsterDefinition is { } definition && spawn.SpawnTrigger == SpawnTrigger.Automatic
                && !spawn.MaximumHealthOverride.HasValue && spawn.Quantity == 1
                && spawn.X1 == spawn.X2 && spawn.Y1 == spawn.Y2
                && remove.Contains((definition.Number, spawn.X1, spawn.Y1)))
            {
                spawn.Quantity = 0;
            }
        }
    }
}

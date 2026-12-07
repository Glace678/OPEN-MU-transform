// <copyright file="DropCatalogIndex.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Index configuration-owned drop candidates by level and item identity.
// Entry: GetTier and GetOptions.
// Collaborators: DefaultDropGenerator and its configuration snapshot.
// Invariant: Published arrays never change; their order is the configuration's enumeration order.
namespace MUnique.OpenMU.GameLogic;

using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration.Items;

/// <summary>Index configuration-owned drop candidates by level and item identity.</summary>
internal sealed class DropCatalogIndex
{
    private const int DropLevelMaxGap = 12;

    private readonly ConditionalWeakTable<ItemDefinition, DropOptionCatalog> _options = new();
    private readonly ConditionalWeakTable<ItemDefinition, DropOptionCatalog>.CreateValueCallback _createOptions;
    private readonly ItemDefinition[] _droppable;
    private readonly DropTier?[] _tiers = new DropTier?[byte.MaxValue + 1];

    /// <summary>Initializes a new instance of the <see cref="DropCatalogIndex"/> class.</summary>
    /// <param name="definitions">Configured item definitions.</param>
    /// <param name="maximumOptionLevel">The maximum random option level.</param>
    internal DropCatalogIndex(ICollection<ItemDefinition> definitions, byte maximumOptionLevel)
    {
        this._createOptions = definition => new DropOptionCatalog(definition, maximumOptionLevel);
        this._droppable = definitions.Where(definition => definition.DropsFromMonsters).ToArray();
        this.Ancient = this._droppable.Where(definition => this.GetOptions(definition).Ancient.Length != 0).ToArray();
    }

    /// <summary>Gets ancient candidates in the original configuration order.</summary>
    internal ItemDefinition[] Ancient { get; }

    /// <summary>Checks both the inclusive level range and the rarity-specific gap.</summary>
    /// <param name="definition">The candidate item.</param>
    /// <param name="monsterLevel">The original monster level.</param>
    /// <param name="jewel">Whether the group is a jewel group.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal static bool IsWithinGenericGroupLevel(ItemDefinition definition, int monsterLevel, bool jewel)
        => IsWithinConfiguredLevel(definition, monsterLevel)
           && (jewel || definition.DropLevel == 0 || definition.DropLevel > monsterLevel - DropLevelMaxGap);

    /// <summary>Returns the cached descriptor for the given item definition.</summary>
    /// <param name="definition">The item definition.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal DropOptionCatalog GetOptions(ItemDefinition definition)
        => this._options.GetValue(definition, this._createOptions);

    /// <summary>Gets or publishes the shared item tier for one legacy monster level.</summary>
    /// <param name="monsterLevel">The original monster level.</param>
    /// <returns>The evaluated result for the supplied input.</returns>
    internal DropTier? GetTier(int monsterLevel)
    {
        if ((uint)monsterLevel > byte.MaxValue)
        {
            return null;
        }

        var existing = Volatile.Read(ref this._tiers[monsterLevel]);
        if (existing is not null)
        {
            return existing;
        }

        var tier = this.BuildTier(monsterLevel);
        return Interlocked.CompareExchange(ref this._tiers[monsterLevel], tier, null) ?? tier;
    }

    private static bool IsWithinConfiguredLevel(ItemDefinition definition, int monsterLevel)
        => definition.DropLevel <= monsterLevel
           && (definition.MaximumDropLevel is not { } maximum || monsterLevel <= maximum);

    private DropTier BuildTier(int monsterLevel)
    {
        var common = new List<ItemDefinition>();
        var sockets = new List<ItemDefinition>();
        var excellent = new List<ItemDefinition>();
        foreach (var definition in this._droppable)
        {
            if (!IsWithinConfiguredLevel(definition, monsterLevel)
                || definition.DropLevel <= monsterLevel - DropLevelMaxGap)
            {
                continue;
            }

            common.Add(definition);
            if (definition.MaximumSockets > 0)
            {
                sockets.Add(definition);
            }

            if (this.GetOptions(definition).Excellent is not null)
            {
                excellent.Add(definition);
            }
        }

        return new DropTier(common.ToArray(), sockets.ToArray(), excellent.ToArray());
    }

    /// <summary>Contains the ordered candidate arrays selected by quality.</summary>
    /// <param name="Common">Common candidates.</param>
    /// <param name="Socket">Socket candidates.</param>
    /// <param name="Excellent">Excellent candidates.</param>
    internal sealed record DropTier(ItemDefinition[] Common, ItemDefinition[] Socket, ItemDefinition[] Excellent);
}

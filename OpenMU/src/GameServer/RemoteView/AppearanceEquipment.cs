// <copyright file="AppearanceEquipment.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView;

using System.Runtime.CompilerServices;
using MUnique.OpenMU.DataModel.Entities;

/// <summary>A stack-resident index of the twelve playable equipment slots for one serialization.</summary>
[InlineArray(Count)]
internal struct AppearanceEquipment
{
    private const int Count = 12;
    private ItemAppearance? _first;

    /// <summary>Indexes occupied slots in encounter order; the first item at a slot wins.</summary>
    /// <param name="appearance">The character appearance to index.</param>
    /// <returns>The indexed slots.</returns>
    internal static AppearanceEquipment Collect(IAppearanceData appearance)
    {
        AppearanceEquipment result = default;
        foreach (var item in appearance.EquippedItems)
        {
            if (item.ItemSlot < Count)
            {
                result[item.ItemSlot] ??= item;
            }
        }

        return result;
    }
}

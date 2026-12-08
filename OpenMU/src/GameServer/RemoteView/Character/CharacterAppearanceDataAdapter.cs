// <copyright file="CharacterAppearanceDataAdapter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView.Character;

using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;

/// <summary>
/// Adapter which implements <see cref="IAppearanceData"/> and takes a <see cref="Character"/>.
/// </summary>
internal class CharacterAppearanceDataAdapter : IAppearanceData
{
    private readonly Character _character;

    /// <summary>
    /// Initializes a new instance of the <see cref="CharacterAppearanceDataAdapter"/> class.
    /// </summary>
    /// <param name="character">The character.</param>
    public CharacterAppearanceDataAdapter(Character character)
    {
        this._character = character;
    }

    /// <summary>
    /// Occurs when the appearance of the player changed.
    /// </summary>
    /// <remarks>This never happens in this transient adapter implementation.</remarks>
    public event EventHandler? AppearanceChanged
    {
        add
        {
        }

        remove
        {
        }
    }

    /// <inheritdoc/>
    public CharacterClass? CharacterClass => this._character?.CharacterClass;

    /// <inheritdoc/>
    public CharacterStatus CharacterStatus => this._character?.CharacterStatus ?? default;

    /// <inheritdoc />
    public CharacterPose Pose => CharacterPose.Standing;

    /// <inheritdoc />
    public bool FullAncientSetEquipped => this._character.HasFullAncientSetEquipped();

    /// <inheritdoc />
    public IEnumerable<ItemAppearance> EquippedItems
    {
        get
        {
            if (this._character.Inventory is not { } inventory)
            {
                yield break;
            }

            foreach (var item in inventory.Items)
            {
                if (item.Definition is not null && item.ItemSlot <= InventoryConstants.LastEquippableItemSlotIndex)
                {
                    yield return item.GetAppearance();
                }
            }
        }
    }
}

// <copyright file="SoloTidesItemSheet.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView.Character;

using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Network.PlugIns;

/// <summary>Quote real visible instances, including their upgrade, excellent, set, option and harmony rolls.</summary>
internal static partial class SoloTidesBudgetSheet
{
    internal const int ItemFields = 12;
    private static readonly ItemPowerUpFactory Power = new(NullLogger<ItemPowerUpFactory>.Instance);

    internal static async ValueTask SendItemsAsync(RemotePlayer player, IEnumerable<Item> items)
    {
        if (!Applies(player) || player.SelectedCharacter?.CharacterClass is not { } profession) return;
        foreach (var batch in items.Where(i => i.Definition is not null).Chunk(Batch))
        {
            var packet = CreateItems(batch, player.ItemSerializer, profession);
            await SendAsync(player, packet).ConfigureAwait(false);
        }
    }

    internal static byte[] CreateItems(IReadOnlyList<Item> items, IItemSerializer serializer, CharacterClass profession)
    {
        if (items.Count > Batch || serializer.NeededSpace is < 5 or > 32) throw new ArgumentOutOfRangeException(nameof(items));
        var buffer = new List<byte>(items.Count * 44);
        foreach (var item in items)
        {
            var key = new byte[serializer.NeededSpace];
            var length = serializer.SerializeItem(key, item);
            if (length < 5 || length > key.Length) throw new InvalidOperationException("Invalid extended item key.");
            buffer.Add((byte)length);
            buffer.AddRange(key.Take(length));
            foreach (var value in ItemValues(item, profession))
            {
                var quantity = ushort.CreateSaturating(value);
                buffer.Add((byte)(quantity & 255));
                buffer.Add((byte)(quantity >> 8));
            }
        }

        var data = Start(3, items.Count, 0, items.Count, buffer.Count);
        buffer.CopyTo(data, Header);
        return data;
    }

    internal static int[] ItemValues(Item item, CharacterClass profession)
    {
        var definition = item.Definition ?? throw new ArgumentException("Cannot quote an undefined item.", nameof(item));
        var values = new int[ItemFields];
        // Use the same mapped requirements as CompliesRequirements: not just coefficients from BMD.
        foreach (var (attribute, value) in definition.Requirements.Select(item.GetRequirement))
        {
            for (int i = 0; i < RequirementStats.Length; ++i)
                if (attribute == RequirementStats[i] || (i == 0 && attribute == Stats.TotalLevel))
                    values[3 + i] = Math.Max(values[3 + i], value);
        }

        values[9] = definition.QualifiedCharacters.Contains(profession) ? 1 : 0;
        uint classes = 0;
        foreach (var cls in definition.QualifiedCharacters.Where(c => c.Number is >= 0 and < 32))
            classes |= 1U << cls.Number;
        values[10] = (int)(classes & 0xFFFFU);
        values[11] = (int)(classes >> 16);
        if (definition.ItemSlot?.ItemSlots.FirstOrDefault() is not { } slot)
        {
            if (definition.Group is 12 or 15 && definition.Skill is { } learned)
            {
                values[0] = learned.AttackDamage;
                values[1] = learned.AttackDamage + learned.AttackDamage / 2;
            }
            return values;
        }

        // Use an untracked view wearing the item in its natural slot (rather than its bag/shop cell).
        // Running the real item factory keeps reinforcement tables and exceptional base bonuses identical.
        var preview = new DisplayItem(item, (byte)slot);
        var attrs = new AttributeSystem([], [], []);
        var applied = new List<PowerUpWrapper>();
        try
        {
            foreach (var power in Power.GetPowerUps(preview, attrs)) applied.Add(power);
            var common = attrs[Stats.PhysicalBaseDmg];
            values[0] = (int)(common + attrs[Stats.MinimumPhysBaseDmgByWeapon]
                + attrs[Stats.MinPhysBaseDmgByRightWeapon] + attrs[Stats.MinimumPhysBaseDmg]);
            values[1] = (int)(common + attrs[Stats.MaximumPhysBaseDmgByWeapon]
                + attrs[Stats.MaxPhysBaseDmgByRightWeapon] + attrs[Stats.MaximumPhysBaseDmg]);
            values[2] = (int)(attrs[Stats.DefenseBase] + attrs[Stats.DefenseShield]);
        }
        finally
        {
            foreach (var power in applied) power.Dispose();
        }

        return values;
    }

    private sealed class DisplayItem : Item
    {
        internal DisplayItem(Item item, byte slot)
        {
            this.Definition = item.Definition;
            this.ItemSlot = slot;
            this.Level = item.Level;
            this.Durability = Math.Max(1, item.Durability);
            this.ItemOptions = item.ItemOptions;
            this.ItemSetGroups = item.ItemSetGroups;
            this.PetExperience = item.PetExperience;
            this.HasSkill = item.HasSkill;
            this.SocketCount = item.SocketCount;
        }
    }
}

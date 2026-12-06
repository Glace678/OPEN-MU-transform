// <copyright file="AttributeTable.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 角色的属性表只增不删。热读直接寻址；写者串行登记并发布数组，超额自定义定义按 GUID 回退。
namespace MUnique.OpenMU.AttributeSystem;

using System.Runtime.CompilerServices;
using System.Threading;

internal sealed class AttributeTable
{
    private readonly Dictionary<Guid, IAttribute> _byId = new();
    private IAttribute?[] _slots = [];

    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    internal IAttribute? Find(AttributeDefinition? definition)
    {
        if (definition is null)
        {
            return null;
        }

        var identity = definition.Identity;
        var slot = identity.Slot;
        return slot >= 0 ? this.ReadSlot(slot) : this.Resolve(identity);
    }

    internal void Add(IAttribute attribute)
    {
        lock (this._byId)
        {
            this.Insert(attribute.Definition.Identity, attribute);
        }
    }

    internal IAttribute GetOrCreate(AttributeDefinition definition, out bool created)
    {
        ArgumentNullException.ThrowIfNull(definition);
        if (this.Find(definition) is { } present)
        {
            created = false;
            return present;
        }

        var identity = definition.Identity;
        lock (this._byId)
        {
            if (this._byId.TryGetValue(identity.Id, out var existing))
            {
                created = false;
                return existing;
            }

            var attribute = new ComposableAttribute(definition);
            this.Insert(identity, attribute);
            created = true;
            return attribute;
        }
    }

    internal IAttribute[] Snapshot()
    {
        lock (this._byId)
        {
            return this._byId.Values.ToArray();
        }
    }

    private IAttribute? ReadSlot(int slot)
    {
        var slots = Volatile.Read(ref this._slots);
        return (uint)slot < (uint)slots.Length ? Volatile.Read(ref slots[slot]) : null;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private IAttribute? Resolve(AttributeIdentity identity)
    {
        var slot = identity.FindSlot();
        if (slot >= 0)
        {
            return this.ReadSlot(slot);
        }

        lock (this._byId)
        {
            return this._byId.GetValueOrDefault(identity.Id);
        }
    }

    private void Insert(AttributeIdentity identity, IAttribute attribute)
    {
        this._byId.Add(identity.Id, attribute);
        var slot = identity.Register();
        if (slot < 0)
        {
            return;
        }

        var slots = this._slots;
        if (slot < slots.Length)
        {
            Volatile.Write(ref slots[slot], attribute);
            return;
        }

        var capacity = Math.Max(8, (int)System.Numerics.BitOperations.RoundUpToPowerOf2((uint)slot + 1));
        Array.Resize(ref slots, capacity);
        slots[slot] = attribute;
        Volatile.Write(ref this._slots, slots);
    }
}

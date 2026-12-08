// <copyright file="AttributeTable.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 角色表按需分配：常用低位直接寻址；高位仅创建实际用到的分页，热读不持锁。
namespace MUnique.OpenMU.AttributeSystem;

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using System.Threading;

/// <summary>Stores one set of attributes with lock-free reads from densely or sparsely occupied slots.</summary>
internal sealed class AttributeTable
{
    private const int DenseLimit = 1024;
    private const int PageBits = 5;
    private const int PageSize = 1 << PageBits;
    private readonly Dictionary<Guid, IAttribute> _byId = new();
    private IAttribute?[] _slots = [];
    private ConcurrentDictionary<int, IAttribute?[]>? _pages;

    /// <summary>Looks up an attribute without registering the definition.</summary>
    /// <param name="definition">The definition to find.</param>
    /// <returns>The stored attribute, if present.</returns>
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

    /// <summary>Publishes one new attribute after validating its identifier is unique.</summary>
    /// <param name="attribute">The attribute to add.</param>
    internal void Add(IAttribute attribute)
    {
        lock (this._byId)
        {
            this.Insert(attribute.Definition.Identity, attribute);
        }
    }

    /// <summary>Finds or installs a composable attribute under the table write lock.</summary>
    /// <param name="definition">The attribute definition.</param>
    /// <param name="created">Whether this call installed the instance.</param>
    /// <returns>The stored instance.</returns>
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

    /// <summary>Captures the currently attached attributes under the write lock.</summary>
    /// <returns>A stable copy of the table.</returns>
    internal IAttribute[] Snapshot()
    {
        lock (this._byId)
        {
            return this._byId.Values.ToArray();
        }
    }

    private IAttribute? ReadSlot(int slot)
    {
        if (slot < DenseLimit)
        {
            var slots = Volatile.Read(ref this._slots);
            return (uint)slot < (uint)slots.Length ? Volatile.Read(ref slots[slot]) : null;
        }

        var pages = Volatile.Read(ref this._pages);
        return pages is not null && pages.TryGetValue(slot >> PageBits, out var page)
            ? Volatile.Read(ref page[slot & (PageSize - 1)])
            : null;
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
        if (slot >= DenseLimit)
        {
            var pages = this._pages;
            if (pages is null)
            {
                pages = new();
                Volatile.Write(ref this._pages, pages);
            }

            var page = pages.GetOrAdd(slot >> PageBits, static _ => new IAttribute?[PageSize]);
            Volatile.Write(ref page[slot & (PageSize - 1)], attribute);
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

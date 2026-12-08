// <copyright file="AttributeTable.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 角色的属性表只增不删。二级分页按需分配；超额自定义定义通过不可变快照无锁回退。
namespace MUnique.OpenMU.AttributeSystem;

using System.Numerics;
using System.Runtime.CompilerServices;
using System.Threading;

internal sealed class AttributeTable
{
    private const int PageBits = 6;
    private const int PageSize = 1 << PageBits;
    private const int PageMask = PageSize - 1;

    private readonly Dictionary<Guid, IAttribute> _byId = new();
    private IAttribute?[]?[] _pages = [];
    private Dictionary<Guid, IAttribute>? _overflow;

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
        var pages = Volatile.Read(ref this._pages);
        var pageIndex = slot >> PageBits;
        if ((uint)pageIndex >= (uint)pages.Length)
        {
            return null;
        }

        var page = Volatile.Read(ref pages[pageIndex]);
        return page is null ? null : Volatile.Read(ref page[slot & PageMask]);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private IAttribute? Resolve(AttributeIdentity identity)
    {
        var slot = identity.FindSlot();
        if (slot >= 0)
        {
            return this.ReadSlot(slot);
        }

        var overflow = Volatile.Read(ref this._overflow);
        return overflow is not null && overflow.TryGetValue(identity.Id, out var found) ? found : null;
    }

    private void Insert(AttributeIdentity identity, IAttribute attribute)
    {
        this._byId.Add(identity.Id, attribute);
        var slot = identity.Register();
        if (slot < 0)
        {
            this.PublishOverflow(identity.Id, attribute);
            return;
        }

        var pageIndex = slot >> PageBits;
        var pages = this._pages;
        var resized = false;
        if (pageIndex >= pages.Length)
        {
            var capacity = Math.Max(4, (int)BitOperations.RoundUpToPowerOf2((uint)pageIndex + 1));
            Array.Resize(ref pages, capacity);
            resized = true;
        }

        var page = pages[pageIndex];
        if (page is null)
        {
            page = new IAttribute?[PageSize];
            page[slot & PageMask] = attribute;
            Volatile.Write(ref pages[pageIndex], page);
        }
        else
        {
            Volatile.Write(ref page[slot & PageMask], attribute);
        }

        if (resized)
        {
            Volatile.Write(ref this._pages, pages);
        }
    }

    private void PublishOverflow(Guid id, IAttribute attribute)
    {
        var current = this._overflow;
        var next = current is null
            ? new Dictionary<Guid, IAttribute>(1)
            : new Dictionary<Guid, IAttribute>(current.Count + 1);
        if (current is not null)
        {
            foreach (var entry in current)
            {
                next.Add(entry.Key, entry.Value);
            }
        }

        next.Add(id, attribute);
        Volatile.Write(ref this._overflow, next);
    }
}

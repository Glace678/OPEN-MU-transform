// <copyright file="AttributeIdentity.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 定义按 GUID 同一；仅挂载的前 65536 个标识占用全局槽。陌生查询不会挤占槽或留下全局引用。
namespace MUnique.OpenMU.AttributeSystem;

using System.Collections.Concurrent;
using System.Threading;

internal sealed class AttributeIdentity(Guid id)
{
    internal const int NoSlot = -1;
    internal const int SlotLimit = 65_536;

    private static readonly ConcurrentDictionary<Guid, int> Registered = new();
    private static readonly object Registration = new();

    private int _slot = NoSlot;

    internal Guid Id { get; } = id;

    internal int Slot => Volatile.Read(ref this._slot);

    internal int FindSlot()
    {
        if (!Registered.TryGetValue(this.Id, out var known))
        {
            return NoSlot;
        }

        Volatile.Write(ref this._slot, known);
        return known;
    }

    internal int Register()
    {
        var bound = this.Slot;
        if (bound >= 0)
        {
            return bound;
        }

        lock (Registration)
        {
            if (Registered.TryGetValue(this.Id, out var known))
            {
                Volatile.Write(ref this._slot, known);
                return known;
            }

            var slot = Registered.Count;
            if (slot >= SlotLimit)
            {
                return NoSlot;
            }

            Registered.TryAdd(this.Id, slot);
            Volatile.Write(ref this._slot, slot);
            return slot;
        }
    }
}

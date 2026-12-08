// <copyright file="AttributeIdentity.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 定义按 GUID 同一；只有实际挂载的标识才注册槽位，陌生只读查询不占用索引。
namespace MUnique.OpenMU.AttributeSystem;

using System.Collections.Concurrent;
using System.Threading;

/// <summary>Assigns process-local slots to canonical attribute identifiers.</summary>
/// <param name="id">The persistent definition identifier.</param>
internal sealed class AttributeIdentity(Guid id)
{
    /// <summary>Indicates that no stat has registered this identifier.</summary>
    internal const int NoSlot = -1;

    private static readonly ConcurrentDictionary<Guid, int> Registered = new();
    private static readonly object Registration = new();
    private static int _nextSlot;

    private int _slot = NoSlot;

    /// <summary>Gets the definition identifier shared by independently loaded copies.</summary>
    internal Guid Id { get; } = id;

    /// <summary>Gets the last published slot without consulting the registry.</summary>
    internal int Slot => Volatile.Read(ref this._slot);

    /// <summary>Looks up a registered slot without retaining unknown identifiers.</summary>
    /// <returns>The slot or <see cref="NoSlot"/>.</returns>
    internal int FindSlot()
    {
        if (!Registered.TryGetValue(this.Id, out var known))
        {
            return NoSlot;
        }

        Volatile.Write(ref this._slot, known);
        return known;
    }

    /// <summary>Assigns the same monotonic slot to all copies of the identifier.</summary>
    /// <returns>The assigned slot.</returns>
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

            var slot = checked(_nextSlot++);
            Registered.TryAdd(this.Id, slot);
            Volatile.Write(ref this._slot, slot);
            return slot;
        }
    }
}

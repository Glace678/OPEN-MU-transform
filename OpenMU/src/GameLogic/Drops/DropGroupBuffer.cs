// <copyright file="DropGroupBuffer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Rent scratch space for one ordered list of eligible drop groups.
// Entry: Add, Items, SortByChance and Dispose.
// Collaborators: DefaultDropGenerator and the shared ArrayPool.
// Invariant: Never share a mutable buffer across kills or return a pooled array to a caller.
namespace MUnique.OpenMU.GameLogic;

using System.Buffers;

/// <summary>Rent scratch space for one ordered list of eligible drop groups.</summary>
internal struct DropGroupBuffer : IDisposable
{
    private DropItemGroup[]? _storage;
    private int _count;

    /// <summary>Gets the used portion of the rented array.</summary>
    internal readonly ReadOnlySpan<DropItemGroup> Items => this._storage.AsSpan(0, this._count);

    /// <inheritdoc />
    public void Dispose()
    {
        if (this._storage is { } storage)
        {
            this._storage = null;
            this._count = 0;
            ArrayPool<DropItemGroup>.Shared.Return(storage, clearArray: true);
        }
    }

    /// <summary>Appends a group in encounter order.</summary>
    /// <param name="group">The selected drop group.</param>
    internal void Add(DropItemGroup group)
    {
        var storage = this._storage;
        if (storage is null || storage.Length == this._count)
        {
            storage = this.Grow();
        }

        storage[this._count++] = group;
    }

    /// <summary>Appends the first equal group and ignores any later equivalents.</summary>
    /// <param name="group">The selected drop group.</param>
    internal void AddUnique(DropItemGroup group)
    {
        foreach (var candidate in this.Items)
        {
            if (EqualityComparer<DropItemGroup>.Default.Equals(candidate, group))
            {
                return;
            }
        }

        this.Add(group);
    }

    /// <summary>Sorts by chance without changing the relative order of ties.</summary>
    internal void SortByChance()
    {
        var choices = this._storage.AsSpan(0, this._count);
        for (var index = 1; index < choices.Length; index++)
        {
            var selected = choices[index];
            var target = index;
            while (target > 0 && choices[target - 1].Chance.CompareTo(selected.Chance) > 0)
            {
                choices[target] = choices[target - 1];
                target--;
            }

            choices[target] = selected;
        }
    }

    private DropItemGroup[] Grow()
    {
        var previous = this._storage;
        var next = ArrayPool<DropItemGroup>.Shared.Rent(previous is null ? 16 : checked(previous.Length * 2));
        this.Items.CopyTo(next);
        this._storage = next;
        if (previous is not null)
        {
            ArrayPool<DropItemGroup>.Shared.Return(previous, clearArray: true);
        }

        return next;
    }
}

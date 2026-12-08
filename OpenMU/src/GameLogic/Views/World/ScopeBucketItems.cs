// <copyright file="ScopeBucketItems.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Keep a bucket's immutable array on a one-strip crossing. Copy only when combining occupied buckets or excluding self.
namespace MUnique.OpenMU.GameLogic.Views.World;

internal struct ScopeBucketItems
{
    private ILocateable[]? _single;
    private List<ILocateable>? _combined;

    internal void Add(ILocateable[] items)
    {
        if (items.Length == 0)
        {
            return;
        }

        if (this._single is null)
        {
            this._single = items;
            return;
        }

        if (this._combined is null)
        {
            this._combined = new(this._single.Length + items.Length);
            this._combined.AddRange(this._single);
        }

        this._combined.AddRange(items);
    }

    internal IReadOnlyList<ILocateable> Finish(ILocateable? exclude)
    {
        if (this._combined is { } combined)
        {
            if (exclude is not null)
            {
                combined.Remove(exclude);
            }

            return combined;
        }

        var snapshot = this._single ?? [];
        if (exclude is null || Array.IndexOf(snapshot, exclude) < 0)
        {
            return snapshot;
        }

        var filtered = new List<ILocateable>(snapshot);
        filtered.Remove(exclude);
        return filtered;
    }
}

// <copyright file="ObservedBucketList.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections;
using System.Runtime.InteropServices;

/// <summary>A snapshot enumerator lets UI/GM queries run concurrently with topology updates.</summary>
internal sealed class ObservedBucketList : IList<Bucket<ILocateable>>
{
    private readonly List<Bucket<ILocateable>> _items = [];

    public int Count { get { lock (this) { return this._items.Count; } } }

    public bool IsReadOnly => false;

    public Bucket<ILocateable> this[int index]
    {
        get { lock (this) { return this._items[index]; } }
        set { lock (this) { this._items[index] = value; } }
    }

    public void Add(Bucket<ILocateable> item) { lock (this) { this._items.Add(item); } }

    public void Clear() { lock (this) { this._items.Clear(); } }

    public bool Contains(Bucket<ILocateable> item) { lock (this) { return this._items.Contains(item); } }

    public void CopyTo(Bucket<ILocateable>[] array, int arrayIndex) { lock (this) { this._items.CopyTo(array, arrayIndex); } }

    public int IndexOf(Bucket<ILocateable> item) { lock (this) { return this._items.IndexOf(item); } }

    public void Insert(int index, Bucket<ILocateable> item) { lock (this) { this._items.Insert(index, item); } }

    public bool Remove(Bucket<ILocateable> item) { lock (this) { return this._items.Remove(item); } }

    public void RemoveAt(int index) { lock (this) { this._items.RemoveAt(index); } }

    public IEnumerator<Bucket<ILocateable>> GetEnumerator()
    {
        lock (this) { return ((IEnumerable<Bucket<ILocateable>>)this._items.ToArray()).GetEnumerator(); }
    }

    IEnumerator IEnumerable.GetEnumerator() => this.GetEnumerator();

    /// <summary>Adds a bucket when the caller already holds the monitor lock on this list.</summary>
    /// <param name="item">The bucket to add.</param>
    internal void AddUnlocked(Bucket<ILocateable> item) => this._items.Add(item);

    /// <summary>Clears all buckets when the caller already holds the monitor lock on this list.</summary>
    internal void ClearUnlocked() => this._items.Clear();

    /// <summary>Swap-removes a bucket when the caller already holds the monitor lock on this list.</summary>
    /// <param name="item">The bucket to remove.</param>
    /// <returns><c>true</c> if the bucket was removed; otherwise, <c>false</c>.</returns>
    internal bool RemoveUnlocked(Bucket<ILocateable> item)
    {
        var span = CollectionsMarshal.AsSpan(this._items);
        for (int i = 0; i < span.Length; i++)
        {
            if (ReferenceEquals(span[i], item))
            {
                int lastIndex = span.Length - 1;
                if (i != lastIndex)
                {
                    span[i] = span[lastIndex];
                }

                this._items.RemoveAt(lastIndex);
                return true;
            }
        }

        return false;
    }
}

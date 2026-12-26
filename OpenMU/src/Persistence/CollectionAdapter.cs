// <copyright file="CollectionAdapter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence;

using System.Collections;
using System.Collections.Specialized;

/// <summary>
/// A collection adapter which adapts a <see cref="ICollection{TEfCore}"/> to an <see cref="ICollection{TClass}"/>,
/// if <typeparamref name="TEfCore" /> inherits from <typeparamref name="TClass"/>.
/// </summary>
/// <typeparam name="TClass">The type of the class.</typeparam>
/// <typeparam name="TEfCore">The type of the ef core.</typeparam>
/// <seealso cref="System.Collections.Generic.ICollection{TClass}" />
public class CollectionAdapter<TClass, TEfCore> : ICollection<TClass>, INotifyCollectionChanged
    where TEfCore : TClass
{
    /// <summary>
    /// The raw collection which is the actually mapped collection by entity framework.
    /// </summary>
    private readonly ICollection<TEfCore> _rawCollection;

    /// <summary>
    /// Initializes a new instance of the <see cref="CollectionAdapter{TClass, TEfCore}"/> class.
    /// </summary>
    /// <param name="rawCollection">The raw collection which is the actually mapped collection by entity framework.</param>
    public CollectionAdapter(ICollection<TEfCore> rawCollection)
    {
        this._rawCollection = rawCollection;
    }

    /// <inheritdoc/>
    public event NotifyCollectionChangedEventHandler? CollectionChanged;

    /// <inheritdoc />
    public int Count => this._rawCollection.Count;

    /// <inheritdoc />
    public bool IsReadOnly => this._rawCollection.IsReadOnly;

    /// <summary>
    /// Gets a value indicating whether <see cref="CollectionChanged"/> has any subscribers.
    /// </summary>
    protected bool HasCollectionChangedSubscribers => this.CollectionChanged is not null;

    /// <inheritdoc />
    public IEnumerator<TClass> GetEnumerator()
    {
        if (this._rawCollection is IEnumerable<TClass> typedCollection)
        {
            return typedCollection.GetEnumerator();
        }

        return EnumerateFallback(this._rawCollection);
    }

    /// <summary>
    /// Returns an enumerator that iterates through a collection.
    /// </summary>
    /// <returns>
    /// An <see cref="T:System.Collections.IEnumerator" /> object that can be used to iterate through the collection.
    /// </returns>
    IEnumerator IEnumerable.GetEnumerator()
    {
        return this._rawCollection.GetEnumerator();
    }

    /// <inheritdoc />
    public void Add(TClass item)
    {
        if (item is not TEfCore efCoreItem)
        {
            throw new ArgumentException($"The item needs to be of type {typeof(TEfCore)}.", nameof(item));
        }

        this._rawCollection.Add(efCoreItem);
        if (this.HasCollectionChangedSubscribers)
        {
            this.OnCollectionChanged(new NotifyCollectionChangedEventArgs(
                NotifyCollectionChangedAction.Add,
                new List<TEfCore> { efCoreItem }));
        }
    }

    /// <inheritdoc />
    public void Clear()
    {
        if (this._rawCollection.Count == 0)
        {
            return;
        }

        this._rawCollection.Clear();
        if (this.HasCollectionChangedSubscribers)
        {
            this.OnCollectionChanged(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Reset));
        }
    }

    /// <inheritdoc />
    public bool Contains(TClass item)
    {
        if (item is not TEfCore efCoreItem)
        {
            return false;
        }

        return this._rawCollection.Contains(efCoreItem);
    }

    /// <inheritdoc />
    public void CopyTo(TClass[] array, int arrayIndex)
    {
        if (array is null)
        {
            throw new ArgumentNullException(nameof(array));
        }

        if (array.Rank != 1)
        {
            throw new ArgumentException("The destination array must be single-dimensional.", nameof(array));
        }

        if (arrayIndex < 0)
        {
            throw new ArgumentOutOfRangeException(nameof(arrayIndex), "The array index must not be negative.");
        }

        if (array.Length - arrayIndex < this._rawCollection.Count)
        {
            throw new ArgumentException(
                "The number of elements in the source collection is greater than the available space from arrayIndex to the end of the destination array.", nameof(array));
        }

        int i = 0;
        foreach (var item in this._rawCollection)
        {
            array[arrayIndex + i] = item;
            i++;
        }
    }

    /// <inheritdoc />
    public bool Remove(TClass item)
    {
        if (item is not TEfCore efCoreItem)
        {
            return false;
        }

        if (this._rawCollection.Remove(efCoreItem))
        {
            if (this.HasCollectionChangedSubscribers)
            {
                this.OnCollectionChanged(new NotifyCollectionChangedEventArgs(
                    NotifyCollectionChangedAction.Remove,
                    new List<TEfCore> { efCoreItem }));
            }

            return true;
        }

        return false;
    }

    /// <summary>
    /// Raises the <see cref="CollectionChanged"/> event.
    /// </summary>
    /// <param name="args">The event arguments.</param>
    protected virtual void OnCollectionChanged(NotifyCollectionChangedEventArgs args)
    {
        this.CollectionChanged?.Invoke(this, args);
    }

    private static IEnumerator<TClass> EnumerateFallback(ICollection<TEfCore> rawCollection)
    {
        foreach (var item in rawCollection)
        {
            yield return item;
        }
    }
}
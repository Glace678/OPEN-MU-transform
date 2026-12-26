// <copyright file="DictionaryAdapter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence;

using System.Collections;
using System.Diagnostics.CodeAnalysis;

/// <summary>
/// An adapter which adapts a <see cref="IDictionary{TKey, TPersistent}"/> to a <see cref="IDictionary{TKey, TClass}"/>.
/// </summary>
/// <typeparam name="TKey">The type of the key.</typeparam>
/// <typeparam name="TClass">The type of the base class.</typeparam>
/// <typeparam name="TPersistent">The type of the persistent class.</typeparam>
public class DictionaryAdapter<TKey, TClass, TPersistent> : IDictionary<TKey, TClass>
    where TPersistent : class, TClass, IIdentifiable
    where TClass : class
{
    private readonly IDictionary<TKey, TPersistent> _innerDictionary;

    /// <summary>
    /// Initializes a new instance of the <see cref="DictionaryAdapter{TKey, TClass, TPersistent}"/> class.
    /// </summary>
    /// <param name="innerDictionary">The inner dictionary which will get adapted.</param>
    public DictionaryAdapter(IDictionary<TKey, TPersistent> innerDictionary)
    {
        this._innerDictionary = innerDictionary;
    }

    /// <inheritdoc/>
    public ICollection<TKey> Keys => this._innerDictionary.Select(join => join.Key).ToList();

    /// <inheritdoc/>
    public ICollection<TClass> Values => this._innerDictionary.Select(join => join.Value).OfType<TClass>().ToList();

    /// <inheritdoc/>
    public int Count => this._innerDictionary.Count;

    /// <inheritdoc/>
    public bool IsReadOnly => this._innerDictionary.IsReadOnly;

    /// <inheritdoc/>
    public TClass this[TKey key]
    {
        get
        {
            if (this.TryGetValue(key, out var value))
            {
                return value;
            }

            throw new KeyNotFoundException($"No value found for key {key}.");
        }

        set
        {
            if (value is TPersistent persistentValue)
            {
                this._innerDictionary[key] = persistentValue;
            }
            else
            {
                throw new ArgumentException($"{nameof(value)} is not of type {typeof(TPersistent)}");
            }
        }
    }

    /// <inheritdoc/>
    public IEnumerator<KeyValuePair<TKey, TClass>> GetEnumerator()
    {
        foreach (var item in this._innerDictionary)
        {
            yield return new KeyValuePair<TKey, TClass>(item.Key, item.Value);
        }
    }

    /// <inheritdoc/>
    IEnumerator IEnumerable.GetEnumerator()
    {
        return this.GetEnumerator();
    }

    /// <inheritdoc/>
    public void Add(KeyValuePair<TKey, TClass> item)
    {
        this.Add(item.Key, item.Value);
    }

    /// <inheritdoc/>
    public void Add(TKey key, TClass value)
    {
        if (value is TPersistent persistentValue)
        {
            this._innerDictionary.Add(key, persistentValue);
        }
        else
        {
            throw new ArgumentException($"{nameof(value)} is not of type {typeof(TPersistent)}");
        }
    }

    /// <inheritdoc/>
    public void Clear()
    {
        this._innerDictionary.Clear();
    }

    /// <inheritdoc/>
    public bool Contains(KeyValuePair<TKey, TClass> item)
    {
        return item.Value is TPersistent persistentValue
            && this._innerDictionary.TryGetValue(item.Key, out var actualValue)
            && EqualityComparer<TPersistent>.Default.Equals(actualValue, persistentValue);
    }

    /// <inheritdoc/>
    public void CopyTo(KeyValuePair<TKey, TClass>[] array, int arrayIndex)
    {
        ArgumentNullException.ThrowIfNull(array);
        if (arrayIndex < 0)
        {
            throw new ArgumentOutOfRangeException(nameof(arrayIndex), "The array index must not be negative.");
        }

        if (array.Length - arrayIndex < this._innerDictionary.Count)
        {
            throw new ArgumentException(
                "The destination array does not have enough space starting at arrayIndex.",
                nameof(array));
        }

        var index = arrayIndex;
        foreach (var entry in this._innerDictionary)
        {
            array[index++] = new KeyValuePair<TKey, TClass>(entry.Key, entry.Value);
        }
    }

    /// <inheritdoc/>
    public bool Remove(KeyValuePair<TKey, TClass> item)
    {
        if (item.Value is TPersistent persistentValue
            && this._innerDictionary.TryGetValue(item.Key, out var actualValue)
            && EqualityComparer<TPersistent>.Default.Equals(actualValue, persistentValue))
        {
            return this._innerDictionary.Remove(item.Key);
        }

        return false;
    }

    /// <inheritdoc/>
    public bool Remove(TKey key)
    {
        return this._innerDictionary.Remove(key);
    }

    /// <inheritdoc/>
    public bool ContainsKey(TKey key)
    {
        return this._innerDictionary.ContainsKey(key);
    }

    /// <inheritdoc/>
    public bool TryGetValue(TKey key, [MaybeNullWhen(false)] out TClass value)
    {
        if (this._innerDictionary.TryGetValue(key, out var persistentValue))
        {
            value = persistentValue;
            return true;
        }

        value = null;
        return false;
    }
}
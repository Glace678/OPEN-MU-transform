// <copyright file="Counter.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network;

using System.Threading;

/// <summary>
/// Used as C3/C4 Packet Counter, and Skill Count.
/// When the maximum count is getting exceeded,
/// the counter will jump back to the minimum counter value.
/// </summary>
public class Counter
{
    private readonly byte _maxCount;
    private readonly byte _minCount;
    private int _counter;

    /// <summary>
    /// Initializes a new instance of the <see cref="Counter"/> class.
    /// </summary>
    public Counter()
    {
        this._maxCount = 255;
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="Counter"/> class.
    /// </summary>
    /// <param name="min">The minimum counter value.</param>
    /// <param name="max">The maximum counter value.</param>
    public Counter(byte min, byte max)
    {
        if (min > max)
        {
            throw new ArgumentException($"Minimum count ({min}) must be less than or equal to maximum count ({max}).", nameof(min));
        }

        this._minCount = min;
        this._maxCount = max;
        this._counter = min;
    }

    /// <summary>
    /// Gets or sets the count.
    /// </summary>
    /// <value>
    /// The count.
    /// </value>
    public int Count
    {
        get => Volatile.Read(ref this._counter);
        set => Volatile.Write(ref this._counter, value);
    }

    /// <summary>
    /// Increases the counter value.
    /// When the maximum count is getting exceeded,
    /// the counter will jump back to the minimum counter value.
    /// </summary>
    public void Increase()
    {
        var current = Volatile.Read(ref this._counter);
        while (true)
        {
            var next = current >= this._maxCount || current < this._minCount
                ? this._minCount
                : current + 1;

            var original = Interlocked.CompareExchange(ref this._counter, next, current);
            if (original == current)
            {
                return;
            }

            current = original;
        }
    }

    /// <summary>
    /// Resets the count to the minimum value.
    /// </summary>
    public void Reset()
    {
        this.Count = this._minCount;
    }
}
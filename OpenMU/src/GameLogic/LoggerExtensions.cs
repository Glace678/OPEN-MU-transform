// <copyright file="LoggerExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections;

/// <summary>
/// Extensions for <see cref="ILogger"/>s.
/// </summary>
public static class LoggerExtensions
{
    /// <summary>
    /// Begins a logical operation scope with a single key-value entry without allocating a tuple array or LINQ iterator.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="first">The key-value pair which describes the scope.</param>
    /// <returns>An <see cref="T:System.IDisposable" /> that ends the logical operation scope on dispose.</returns>
    public static IDisposable? BeginScope(this ILogger logger, (string Key, object Value) first)
    {
        return logger.BeginScope(new FixedScopeState(
            new KeyValuePair<string, object>(first.Key, first.Value)));
    }

    /// <summary>
    /// Begins a logical operation scope with two key-value entries without allocating a tuple array or LINQ iterator.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="first">The first key-value pair.</param>
    /// <param name="second">The second key-value pair.</param>
    /// <returns>An <see cref="T:System.IDisposable" /> that ends the logical operation scope on dispose.</returns>
    public static IDisposable? BeginScope(
        this ILogger logger,
        (string Key, object Value) first,
        (string Key, object Value) second)
    {
        return logger.BeginScope(new FixedScopeState(
            new KeyValuePair<string, object>(first.Key, first.Value),
            new KeyValuePair<string, object>(second.Key, second.Value)));
    }

    /// <summary>
    /// Begins a logical operation scope with three key-value entries without allocating a tuple array or LINQ iterator.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="first">The first key-value pair.</param>
    /// <param name="second">The second key-value pair.</param>
    /// <param name="third">The third key-value pair.</param>
    /// <returns>An <see cref="T:System.IDisposable" /> that ends the logical operation scope on dispose.</returns>
    public static IDisposable? BeginScope(
        this ILogger logger,
        (string Key, object Value) first,
        (string Key, object Value) second,
        (string Key, object Value) third)
    {
        return logger.BeginScope(new FixedScopeState(
            new KeyValuePair<string, object>(first.Key, first.Value),
            new KeyValuePair<string, object>(second.Key, second.Value),
            new KeyValuePair<string, object>(third.Key, third.Value)));
    }

    /// <summary>
    /// Begins a logical operation scope with four key-value entries without allocating a tuple array or LINQ iterator.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="first">The first key-value pair.</param>
    /// <param name="second">The second key-value pair.</param>
    /// <param name="third">The third key-value pair.</param>
    /// <param name="fourth">The fourth key-value pair.</param>
    /// <returns>An <see cref="T:System.IDisposable" /> that ends the logical operation scope on dispose.</returns>
    public static IDisposable? BeginScope(
        this ILogger logger,
        (string Key, object Value) first,
        (string Key, object Value) second,
        (string Key, object Value) third,
        (string Key, object Value) fourth)
    {
        return logger.BeginScope(new FixedScopeState(
            new KeyValuePair<string, object>(first.Key, first.Value),
            new KeyValuePair<string, object>(second.Key, second.Value),
            new KeyValuePair<string, object>(third.Key, third.Value),
            new KeyValuePair<string, object>(fourth.Key, fourth.Value)));
    }

    /// <summary>
    /// Begins a logical operation scope.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="values">The key value pairs which describe the scope.</param>
    /// <returns>An <see cref="T:System.IDisposable" /> that ends the logical operation scope on dispose.</returns>
    public static IDisposable? BeginScope(this ILogger logger, params (string Key, object Value)[] values)
    {
        return logger.BeginScope(new TupleArrayScopeState(values));
    }

    /// <summary>
    /// Begins a logical operation scope.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="gameContext">The game context.</param>
    /// <returns>An <see cref="T:System.IDisposable" /> that ends the logical operation scope on dispose.</returns>
    public static IDisposable? BeginScope(this ILogger logger, IGameContext gameContext)
    {
        if (gameContext is IGameServerContext gameServerContext)
        {
            return logger.BeginScope("GameServer {id}", gameServerContext.Id);
        }

        return null;
    }

    private readonly struct FixedScopeState : IReadOnlyList<KeyValuePair<string, object>>
    {
        private readonly KeyValuePair<string, object> _first;
        private readonly KeyValuePair<string, object> _second;
        private readonly KeyValuePair<string, object> _third;
        private readonly KeyValuePair<string, object> _fourth;

        public FixedScopeState(KeyValuePair<string, object> first)
        {
            this._first = first;
            this.Count = 1;
        }

        public FixedScopeState(KeyValuePair<string, object> first, KeyValuePair<string, object> second)
        {
            this._first = first;
            this._second = second;
            this.Count = 2;
        }

        public FixedScopeState(
            KeyValuePair<string, object> first,
            KeyValuePair<string, object> second,
            KeyValuePair<string, object> third)
        {
            this._first = first;
            this._second = second;
            this._third = third;
            this.Count = 3;
        }

        public FixedScopeState(
            KeyValuePair<string, object> first,
            KeyValuePair<string, object> second,
            KeyValuePair<string, object> third,
            KeyValuePair<string, object> fourth)
        {
            this._first = first;
            this._second = second;
            this._third = third;
            this._fourth = fourth;
            this.Count = 4;
        }

        public int Count { get; }

        public KeyValuePair<string, object> this[int index]
        {
            get
            {
                if ((uint)index >= (uint)this.Count)
                {
                    throw new ArgumentOutOfRangeException(nameof(index));
                }

                return index switch
                {
                    0 => this._first,
                    1 => this._second,
                    2 => this._third,
                    _ => this._fourth,
                };
            }
        }

        public Enumerator GetEnumerator() => new(this);

        IEnumerator<KeyValuePair<string, object>> IEnumerable<KeyValuePair<string, object>>.GetEnumerator()
            => this.GetEnumerator();

        IEnumerator IEnumerable.GetEnumerator() => this.GetEnumerator();

        public struct Enumerator : IEnumerator<KeyValuePair<string, object>>
        {
            private readonly FixedScopeState _state;
            private int _index;

            public Enumerator(FixedScopeState state)
            {
                this._state = state;
                this._index = -1;
            }

            public KeyValuePair<string, object> Current => this._state[this._index];

            object IEnumerator.Current => this.Current;

            public bool MoveNext()
            {
                var next = this._index + 1;
                if (next >= this._state.Count)
                {
                    return false;
                }

                this._index = next;
                return true;
            }

            public void Reset() => this._index = -1;

            public void Dispose()
            {
            }
        }
    }

    private readonly struct TupleArrayScopeState : IReadOnlyList<KeyValuePair<string, object>>
    {
        private readonly (string Key, object Value)[] _values;

        public TupleArrayScopeState((string Key, object Value)[] values)
        {
            this._values = values;
        }

        public int Count => this._values.Length;

        public KeyValuePair<string, object> this[int index]
        {
            get
            {
                var entry = this._values[index];
                return new KeyValuePair<string, object>(entry.Key, entry.Value);
            }
        }

        public Enumerator GetEnumerator() => new(this._values);

        IEnumerator<KeyValuePair<string, object>> IEnumerable<KeyValuePair<string, object>>.GetEnumerator()
            => this.GetEnumerator();

        IEnumerator IEnumerable.GetEnumerator() => this.GetEnumerator();

        public struct Enumerator : IEnumerator<KeyValuePair<string, object>>
        {
            private readonly (string Key, object Value)[] _values;
            private int _index;

            public Enumerator((string Key, object Value)[] values)
            {
                this._values = values;
                this._index = -1;
            }

            public KeyValuePair<string, object> Current
            {
                get
                {
                    var entry = this._values[this._index];
                    return new KeyValuePair<string, object>(entry.Key, entry.Value);
                }
            }

            object IEnumerator.Current => this.Current;

            public bool MoveNext()
            {
                var next = this._index + 1;
                if (next >= this._values.Length)
                {
                    return false;
                }

                this._index = next;
                return true;
            }

            public void Reset() => this._index = -1;

            public void Dispose()
            {
            }
        }
    }
}
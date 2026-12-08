// <copyright file="VersionedAppearanceCache.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer.RemoteView;

using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;

/// <summary>One weak entry per appearance and wire format; a racing copy retries after publication.</summary>
internal sealed class VersionedAppearanceCache
{
    private readonly ConditionalWeakTable<IAppearanceData, Entry> _entries = new();

    /// <summary>Encodes an appearance into an exact-sized destination.</summary>
    /// <typeparam name="T">The wire format serializer.</typeparam>
    /// <param name="serializer">The format-specific serializer.</param>
    /// <param name="target">The bytes to overwrite.</param>
    /// <param name="appearance">The appearance snapshot source.</param>
    internal delegate void Encode<T>(T serializer, Span<byte> target, IAppearanceData appearance);

    /// <summary>Expires an already cached appearance.</summary>
    /// <param name="appearance">The changed appearance.</param>
    internal void Invalidate(IAppearanceData appearance)
    {
        if (this._entries.TryGetValue(appearance, out var entry))
        {
            entry.Changed(appearance, EventArgs.Empty);
        }
    }

    /// <summary>Implements the cached and direct serialization paths for one format.</summary>
    /// <typeparam name="T">The serializer type.</typeparam>
    /// <param name="serializer">The format-specific serializer.</param>
    /// <param name="target">The destination buffer.</param>
    /// <param name="appearance">The appearance to serialize.</param>
    /// <param name="cached">Whether this format may reuse a stable appearance.</param>
    /// <param name="size">The encoded format size.</param>
    /// <param name="encode">The format encoder.</param>
    internal void Write<T>(
        T serializer,
        Span<byte> target,
        IAppearanceData appearance,
        bool cached,
        int size,
        Encode<T> encode)
    {
        if (target.Length < size)
        {
            throw new ArgumentException($"Appearance requires {size} bytes, got {target.Length}.", nameof(target));
        }

        target = target[..size];
        if (!cached)
        {
            target.Clear();
            encode(serializer, target, appearance);
            return;
        }

        var entry = this._entries.GetValue(appearance, static _ => new());
        if (!entry.TryCopy(target))
        {
            entry.Fill(serializer, target, appearance, encode);
        }
    }

    private sealed class Entry
    {
        private byte[]? _storage;
        private long _sequence;
        private bool _subscribed;
        private long _generation;

        internal bool TryCopy(Span<byte> target)
        {
            var sequence = Volatile.Read(ref this._sequence);
            if (sequence == 0 || (sequence & 1) != 0 || this._storage is not { } bytes)
            {
                return false;
            }

            bytes.AsSpan().CopyTo(target);

            // A later publication must not validate a copy taken during an earlier generation.
            Thread.MemoryBarrier();
            return sequence == Volatile.Read(ref this._sequence);
        }

        internal void Fill<T>(T serializer, Span<byte> target, IAppearanceData appearance, Encode<T> encode)
        {
            lock (this)
            {
                if (this.TryCopy(target))
                {
                    return;
                }

                if (!this._subscribed)
                {
                    appearance.AppearanceChanged += this.Changed;
                    this._subscribed = true;
                }

                if ((this._sequence & 1) == 0)
                {
                    Interlocked.Increment(ref this._sequence);
                }

                var bytes = this._storage ??= new byte[target.Length];
                long generation;
                do
                {
                    generation = this._generation;
                    bytes.AsSpan().Clear();
                    encode(serializer, bytes, appearance);
                }
                while (generation != this._generation);

                Interlocked.Increment(ref this._sequence);
                bytes.AsSpan().CopyTo(target);
            }
        }

        internal void Changed(object? sender, EventArgs args)
        {
            lock (this)
            {
                this._generation++;
                if ((this._sequence & 1) == 0)
                {
                    Interlocked.Increment(ref this._sequence);
                }
            }
        }
    }
}

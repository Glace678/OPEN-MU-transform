// <copyright file="VersionedAppearanceCache.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// One weak entry per appearance and wire format. An entry subscribes before its first encode.
// Cache hits copy immutable bytes; a completed change event is a barrier against stale publication.
namespace MUnique.OpenMU.GameServer.RemoteView;

using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;

internal sealed class VersionedAppearanceCache
{
    private readonly ConditionalWeakTable<IAppearanceData, Entry> _entries = new();

    internal delegate void Encode<T>(T serializer, Span<byte> target, IAppearanceData appearance);

    internal void Invalidate(IAppearanceData appearance)
    {
        if (this._entries.TryGetValue(appearance, out var entry))
        {
            entry.Changed(appearance, EventArgs.Empty);
        }
    }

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
        private byte[]? _published;
        private bool _subscribed;
        private long _generation;

        internal bool TryCopy(Span<byte> target)
        {
            var bytes = Volatile.Read(ref this._published);
            if (bytes is null)
            {
                return false;
            }

            bytes.AsSpan().CopyTo(target);
            return ReferenceEquals(bytes, Volatile.Read(ref this._published));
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

                var bytes = new byte[target.Length];
                long generation;
                do
                {
                    generation = this._generation;
                    bytes.AsSpan().Clear();
                    encode(serializer, bytes, appearance);
                }
                while (generation != this._generation);

                Volatile.Write(ref this._published, bytes);
                bytes.AsSpan().CopyTo(target);
            }
        }

        internal void Changed(object? sender, EventArgs args)
        {
            lock (this)
            {
                this._generation++;
                Volatile.Write(ref this._published, null);
            }
        }
    }
}

// The twelve playable equipment slots are scanned once per cache miss, in managed stack slots (no temporary array).
[InlineArray(Count)]
internal struct AppearanceEquipment
{
    private const int Count = 12;
    private ItemAppearance? _first;

    internal static AppearanceEquipment Collect(IAppearanceData appearance)
    {
        AppearanceEquipment result = default;
        foreach (var item in appearance.EquippedItems)
        {
            if (item.ItemSlot < Count)
            {
                result[item.ItemSlot] ??= item;
            }
        }

        return result;
    }
}

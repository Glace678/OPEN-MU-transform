// One weak entry per appearance and wire format. An entry subscribes before its first encode.
// Cache hits copy immutable bytes; a completed change event is a barrier against stale publication.
namespace MUnique.OpenMU.GameServer.RemoteView;

using System.Runtime.CompilerServices;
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

    internal void Write<T>(T serializer, Span<byte> target, IAppearanceData appearance, bool cached,
        int size, Encode<T> encode)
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
        lock (entry)
        {
            entry.Copy(serializer, target, appearance, encode);
        }
    }

    private sealed class Entry
    {
        private byte[]? _bytes;
        private long _generation;
        private long _encoded = -1;

        internal void Copy<T>(T serializer, Span<byte> target, IAppearanceData appearance, Encode<T> encode)
        {
            if (this._bytes is null)
            {
                appearance.AppearanceChanged += this.Changed;
                this._bytes = new byte[target.Length];
            }

            while (this._encoded != this._generation)
            {
                long generation = this._generation;
                this._bytes.AsSpan().Clear();
                encode(serializer, this._bytes, appearance);
                this._encoded = generation;
            }

            this._bytes.AsSpan().CopyTo(target);
        }

        internal void Changed(object? sender, EventArgs args)
        {
            lock (this)
            {
                this._generation++;
            }
        }
    }
}

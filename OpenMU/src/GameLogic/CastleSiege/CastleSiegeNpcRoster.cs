// <copyright file="CastleSiegeNpcRoster.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Tracks roster membership. Readers enumerate stable snapshots; only the siege assembly can mutate membership.

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using System.Collections;
using System.Collections.Immutable;
using System.Threading;

/// <summary>A read-only, snapshot-enumerated view of the active siege NPCs.</summary>
public sealed class CastleSiegeNpcRoster : IReadOnlyCollection<CastleSiegeNpcRuntime>
{
    private readonly object _sync = new();
    private ImmutableList<CastleSiegeNpcRuntime> _members = [];

    /// <inheritdoc />
    public int Count => Volatile.Read(ref this._members).Count;

    /// <inheritdoc />
    public IEnumerator<CastleSiegeNpcRuntime> GetEnumerator() => Volatile.Read(ref this._members).GetEnumerator();

    IEnumerator IEnumerable.GetEnumerator() => this.GetEnumerator();

    internal void Add(CastleSiegeNpcRuntime value)
    {
        lock (this._sync)
        {
            Volatile.Write(ref this._members, this._members.Add(value));
        }
    }

    internal void Remove(CastleSiegeNpcRuntime value)
    {
        lock (this._sync)
        {
            Volatile.Write(ref this._members, this._members.Remove(value));
        }
    }

    internal void RemoveAll(Predicate<CastleSiegeNpcRuntime> filter)
    {
        lock (this._sync)
        {
            Volatile.Write(ref this._members, this._members.RemoveAll(filter));
        }
    }
}

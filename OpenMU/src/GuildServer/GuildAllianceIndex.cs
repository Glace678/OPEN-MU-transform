// <copyright file="GuildAllianceIndex.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Index cached runtime guild identities by their persisted alliance master.
// Entry points: Update and the two point lookups.
// Collaborators: Guild creation, eviction, and alliance transactions.
// Invariant: Both directions describe the same committed membership snapshot.

namespace MUnique.OpenMU.GuildServer;

using System.Collections.Frozen;
using System.Collections.Immutable;
using System.Threading;

/// <summary>Publishes both directions of the runtime alliance index.</summary>
internal sealed class GuildAllianceIndex
{
    private readonly object _sync = new();
    private readonly Dictionary<uint, Guid> _masters = new();
    private readonly Dictionary<Guid, ImmutableSortedSet<uint>> _members = new();
    private IndexSnapshot _published = new(
        FrozenDictionary<uint, Guid>.Empty,
        FrozenDictionary<Guid, ImmutableSortedSet<uint>>.Empty);

    /// <summary>Gets the persistent master identifier for a runtime guild.</summary>
    /// <param name="runtimeId">The runtime guild identifier.</param>
    /// <returns>The master identifier, or empty if unallied.</returns>
    public Guid GetMaster(uint runtimeId) => Volatile.Read(ref this._published).Masters.GetValueOrDefault(runtimeId);

    /// <summary>Gets a group by its persistent master identifier.</summary>
    /// <param name="master">The persistent master identifier.</param>
    /// <returns>The stable list of runtime guilds.</returns>
    public ImmutableSortedSet<uint> GetMembers(Guid master)
        => Volatile.Read(ref this._published).Members.GetValueOrDefault(master, ImmutableSortedSet<uint>.Empty);

    /// <summary>Reads both directions from one published index.</summary>
    /// <param name="runtimeId">The runtime guild identifier.</param>
    /// <returns>The master identifier and its runtime members.</returns>
    public (Guid Master, ImmutableSortedSet<uint> Members) GetMembership(uint runtimeId)
    {
        var index = Volatile.Read(ref this._published);
        var master = index.Masters.GetValueOrDefault(runtimeId);
        return (master, index.Members.GetValueOrDefault(master, ImmutableSortedSet<uint>.Empty));
    }

    /// <summary>Publishes a set of membership changes together.</summary>
    /// <param name="updates">The runtime guilds and their new masters.</param>
    public void Update(ReadOnlySpan<(uint RuntimeId, Guid Master)> updates)
    {
        lock (this._sync)
        {
            var changed = false;
            foreach (var update in updates)
            {
                changed |= this.UpdateOne(update.RuntimeId, update.Master);
            }

            if (changed)
            {
                Volatile.Write(
                    ref this._published, new(this._masters.ToFrozenDictionary(), this._members.ToFrozenDictionary()));
            }
        }
    }

    private bool UpdateOne(uint runtimeId, Guid master)
    {
        var previous = this._masters.GetValueOrDefault(runtimeId);
        if (previous == master)
        {
            return false;
        }

        if (previous != Guid.Empty)
        {
            var previousMembers = this._members[previous].Remove(runtimeId);
            if (previousMembers.IsEmpty)
            {
                this._members.Remove(previous);
            }
            else
            {
                this._members[previous] = previousMembers;
            }

            this._masters.Remove(runtimeId);
        }

        if (master != Guid.Empty)
        {
            this._masters[runtimeId] = master;
            this._members[master] = this._members.GetValueOrDefault(master, ImmutableSortedSet<uint>.Empty)
                .Add(runtimeId);
        }

        return true;
    }

    private sealed record IndexSnapshot(
        FrozenDictionary<uint, Guid> Masters,
        FrozenDictionary<Guid, ImmutableSortedSet<uint>> Members);
}

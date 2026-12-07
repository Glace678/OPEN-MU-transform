// <copyright file="Party.Membership.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Handle party membership and authoritative slot indices.
// Entry points: Add, replace, leave and kick.
// Collaborators: Party manager and party view plugins.
// Invariant: Every slot change and index capture happens under the party writer lock.

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views.Party;

/// <content>
/// Contains this class's focused domain operations.
/// </content>
public sealed partial class Party
{
    /// <summary>
    /// Adds a new member to the party.
    /// </summary>
    /// <param name="newMember">The member to add.</param>
    /// <returns>True if the member was added successfully; false if the party is full.</returns>
    public async ValueTask<bool> AddAsync(IPartyMember newMember)
    {
        if (newMember.Party is { } existingParty && !ReferenceEquals(existingParty, this))
        {
            await existingParty.KickMySelfAsync(newMember).ConfigureAwait(false);
        }

        lock (this._writeLock)
        {
            if (this._disbanding || this.IsDisposed || this.IsDisposing)
            {
                return false;
            }

            if (this._partyMembers.Contains(newMember))
            {
                return true;
            }

            if (this._partyMembers.Length >= this._maxPartySize)
            {
                return false;
            }

            if (this._partyMembers.Length == 0)
            {
                this.PartyMaster = newMember;
            }

            newMember.Party = this;
            this._partyManager.TrackMembership(newMember.Name, this);
            this._partyMembers = [.. this._partyMembers, newMember];
        }

        await this.SendPartyListAsync().ConfigureAwait(false);
        await this.UpdateNearbyCountAsync().ConfigureAwait(false);
        return true;
    }

    /// <summary>
    /// Replaces <paramref name="oldMember"/> with <paramref name="newMember"/> in-place,
    /// preserving the member's slot index and master status.
    /// </summary>
    /// <param name="oldMember">The member to replace.</param>
    /// <param name="newMember">The new member to insert.</param>
    public async ValueTask ReplaceMemberAsync(IPartyMember oldMember, IPartyMember newMember)
    {
        lock (this._writeLock)
        {
            var index = Array.IndexOf(this._partyMembers, oldMember);
            if (index < 0 || this._disbanding || this.IsDisposing)
            {
                return;
            }

            var updated = (IPartyMember[])this._partyMembers.Clone();
            updated[index] = newMember;

            newMember.Party = this;
            if (ReferenceEquals(oldMember.Party, this))
            {
                oldMember.Party = null;
            }

            this._partyManager.UntrackMembership(oldMember.Name, this);
            this._partyManager.TrackMembership(newMember.Name, this);

            if (this.PartyMaster == oldMember)
            {
                this.PartyMaster = newMember;
            }

            if (oldMember is Player oldPlayer && oldPlayer.Attributes is { } oldAttr)
            {
                oldAttr[Stats.NearbyPartyMemberCount] = 0;
            }

            this._partyMembers = updated;
        }

        await this.SendPartyListAsync().ConfigureAwait(false);
        await this.UpdateNearbyCountAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Replaces the live member with an <see cref="OfflinePartyMember"/> snapshot,
    /// keeping the party slot reserved for reconnection.
    /// </summary>
    /// <param name="member">The member who is leaving temporarily.</param>
    public ValueTask LeaveTemporarilyAsync(IPartyMember member)
    {
        var snapshot = new OfflinePartyMember(member);
        return this.ReplaceMemberAsync(member, snapshot);
    }

    /// <summary>
    /// Kicks the member at the given index.
    /// </summary>
    /// <param name="index">The party list index of the member to kick.</param>
    public ValueTask KickPlayerAsync(byte index)
        => this.ExitPartyAsync(null, index);

    /// <summary>
    /// Allows a member to kick themselves.
    /// </summary>
    /// <param name="sender">The member who initiated the kick.</param>
    public ValueTask KickMySelfAsync(IPartyMember sender)
        => this.ExitPartyAsync(sender, null);

    private static int ResolveRemovalIndex(IPartyMember[] members, IPartyMember? member, byte? requestedIndex)
    {
        if (requestedIndex is { } slot)
        {
            return slot < members.Length ? slot : -1;
        }

        return member is null ? -1 : Array.IndexOf(members, member);
    }

    private async ValueTask ExitPartyAsync(IPartyMember? member, byte? requestedIndex)
    {
        bool shouldDispose;
        byte removedIndex;
        lock (this._writeLock)
        {
            var index = ResolveRemovalIndex(this._partyMembers, member, requestedIndex);
            if (index < 0 || this._disbanding || this.IsDisposing)
            {
                return;
            }

            removedIndex = (byte)index;
            member = this._partyMembers[index];
            shouldDispose = this._partyMembers.Length < 3;
            if (shouldDispose)
            {
                this._disbanding = true;
            }
            else
            {
                this.RemoveMemberAt(index, member);
            }
        }

        if (shouldDispose)
        {
            await this.DisposeAsync().ConfigureAwait(false);
            return;
        }

        await this.NotifyMemberRemovedAsync(member, removedIndex).ConfigureAwait(false);
        await this.SendPartyListAsync().ConfigureAwait(false);
        await this.UpdateNearbyCountAsync().ConfigureAwait(false);
    }

    private void RemoveMemberAt(int index, IPartyMember member)
    {
        var previous = this._partyMembers;
        var next = new IPartyMember[previous.Length - 1];
        Array.Copy(previous, next, index);
        Array.Copy(previous, index + 1, next, index, next.Length - index);
        Volatile.Write(ref this._partyMembers, next);
        if (ReferenceEquals(this.PartyMaster, member))
        {
            this.PartyMaster = next[0];
        }

        this.CleanupMember(member);
    }

    private async ValueTask NotifyMemberRemovedAsync(IPartyMember member, byte index)
    {
        try
        {
            await member.InvokeViewPlugInAsync<IPartyMemberRemovedPlugIn>(
                p => p.PartyMemberRemovedAsync(index)).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogDebug(ex, "Error notifying kicked member {Name}", member.Name);
        }
    }

    private void CleanupMember(IPartyMember member)
    {
        if (ReferenceEquals(member.Party, this))
        {
            member.Party = null;
        }

        this._partyManager.UntrackMembership(member.Name, this);

        if (member is Player player && player.Attributes is { } attributes)
        {
            attributes[Stats.NearbyPartyMemberCount] = 0;
        }
    }

    private async ValueTask UpdateNearbyCountAsync()
    {
        foreach (var member in this._partyMembers)
        {
            if (member is not Player player || player.Attributes is not { } attributes)
            {
                continue;
            }

            try
            {
                using var l = await player.ObserverLock.ReaderLockAsync().ConfigureAwait(false);
                attributes[Stats.NearbyPartyMemberCount] = this._partyMembers.Count(player.Observers.Contains);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(
                    ex,
                    "Error updating {Stat} for {Name}",
                    nameof(Stats.NearbyPartyMemberCount),
                    player.Name);
            }
        }
    }

    private async ValueTask SendPartyListAsync()
    {
        foreach (var member in this._partyMembers)
        {
            try
            {
                await member.InvokeViewPlugInAsync<IUpdatePartyListPlugIn>(
                    p => p.UpdatePartyListAsync()).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this._logger.LogDebug(ex, "Error sending party list to {Name}", member.Name);
            }
        }
    }
}

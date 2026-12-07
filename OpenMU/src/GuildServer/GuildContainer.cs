// -----------------------------------------------------------------------
// <copyright file="GuildContainer.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// -----------------------------------------------------------------------

namespace MUnique.OpenMU.GuildServer;

using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <summary>
/// This is a container Class which holds a Guild object, and a list of all guild members
/// including their online-state.
/// </summary>
internal class GuildContainer
{
    private bool _isRemoved;

    /// <summary>
    /// Initializes a new instance of the <see cref="GuildContainer" /> class.
    /// </summary>
    /// <param name="guild">The guild.</param>
    /// <param name="id">The short identifier.</param>
    /// <param name="databaseContext">The database context.</param>
    internal GuildContainer(DataModel.Entities.Guild guild, uint id, IGuildServerContext databaseContext)
    {
        this.DatabaseContext = databaseContext;
        this.Guild = guild;
        this.Id = id;
        // Members is read (enumerated) and mutated concurrently by the guild server
        // (online-state updates while listings are built). A SortedList throws on
        // concurrent enumeration; Guid key order carries no business meaning.
        this.Members = new ConcurrentDictionary<Guid, GuildListEntry>();
        foreach (var member in this.Guild.Members)
        {
            // The player names are loaded separately, if required.
            this.Members.Add(member.Id, new GuildListEntry { PlayerName = null, ServerId = GuildServer.OfflineServerId,
                PlayerPosition = member.Status });
        }
    }

    /// <summary>
    /// Gets the synchronization lock guarding <see cref="DatabaseContext"/> and <see cref="Guild"/> mutations.
    /// </summary>
    public AsyncLock Lock { get; } = new();

    /// <summary>
    /// Gets or sets a value indicating whether this container has been removed and disposed.
    /// </summary>
    public bool IsRemoved
    {
        get => Volatile.Read(ref this._isRemoved);
        set => Volatile.Write(ref this._isRemoved, value);
    }

    /// <summary>
    /// Gets the database context of the guild.
    /// </summary>
    /// <remarks>Each guild holds its own database context.</remarks>
    public IGuildServerContext DatabaseContext { get; }

    /// <summary>
    /// Gets the guild.
    /// </summary>
    public DataModel.Entities.Guild Guild { get; }

    /// <summary>
    /// Gets the identifier.
    /// </summary>
    public uint Id { get; }

    /// <summary>
    /// Gets the members.
    /// </summary>
    public IDictionary<Guid, GuildListEntry> Members { get; }

    /// <summary>
    /// Sets the server identifier of the member.
    /// </summary>
    /// <param name="memberId">Id of the member.</param>
    /// <param name="serverId">The server identifier.</param>
    public void SetServerId(Guid memberId, byte serverId)
    {
        if (this.Members.TryGetValue(memberId, out var listEntry))
        {
            listEntry.ServerId = serverId;
        }
    }

    /// <summary>
    /// Loads the member names from the database.
    /// </summary>
    public async ValueTask LoadMemberNamesAsync()
    {
        var memberNames = await this.DatabaseContext.GetMemberNamesAsync(this.Guild.Id).ConfigureAwait(false);
        foreach (var member in this.Members.Where(m => m.Value.PlayerName is null))
        {
            if (memberNames.TryGetValue(member.Key, out var name))
            {
                member.Value.PlayerName = name;
            }
        }
    }
}

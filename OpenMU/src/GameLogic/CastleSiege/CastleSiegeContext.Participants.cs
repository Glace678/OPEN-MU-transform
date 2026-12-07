// <copyright file="CastleSiegeContext.Participants.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege;

using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Views.CastleSiege;

// Participants operations for one runtime; lifecycle and persistence ownership stay with the context.
public partial class CastleSiegeContext
{
    /// <summary>
    /// Gets the side of a player in the current Castle Siege.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <returns>The assigned side, or <see cref="CastleSiegeJoinSide.None"/>.</returns>
    public CastleSiegeJoinSide GetPlayerJoinSide(Player player)
    {
        if (this.Configuration.CastleSiegeMapDefinition?.Number != player.CurrentMap?.Definition.Number)
        {
            return CastleSiegeJoinSide.None;
        }

        return this.GetTrackedPlayerJoinSide(player);
    }

    /// <summary>
    /// Assigns the current Castle Siege side to all online players on the Castle Siege map.
    /// </summary>
    /// <returns>A task that represents the asynchronous synchronization operation.</returns>
    public async ValueTask SetPlayerJoinSideAsync()
    {
        if (this.Configuration.CastleSiegeMapDefinition is null)
        {
            return;
        }

        var activeCharacterIds = new HashSet<Guid>();
        var activePlayers = new HashSet<Player>();
        foreach (var player in this.GetSiegePlayers())
        {
            if (player.SelectedCharacter is not { } character)
            {
                continue;
            }

            activeCharacterIds.Add(character.Id);
            activePlayers.Add(player);
            await this.SynchronizePlayerJoinSideAsync(player).ConfigureAwait(false);
        }

        foreach (var player in this._notifiedPlayerJoinSides.Keys.Where(player => !activePlayers.Contains(player)))
        {
            await this.ClearPlayerJoinSideAsync(player).ConfigureAwait(false);
        }

        foreach (var characterId in this.PlayerJoinSides.Keys.Where(id => !activeCharacterIds.Contains(id)))
        {
            this.PlayerJoinSides.TryRemove(characterId, out _);
        }
    }

    /// <summary>
    /// Tracks a player after a map entry operation.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="map">The entered map.</param>
    internal void TrackPlayer(Player player, GameMap map)
    {
        if (this.Configuration.CastleSiegeMapDefinition?.Number == map.Definition.Number)
        {
            this._siegeMapPlayers[player] = 0;
        }
        else
        {
            this._siegeMapPlayers.TryRemove(player, out _);
        }
    }

    /// <summary>
    /// Stops tracking a player after a map exit operation.
    /// </summary>
    /// <param name="player">The player.</param>
    internal void UntrackPlayer(Player player)
    {
        this._siegeMapPlayers.TryRemove(player, out _);
    }

    /// <summary>
    /// Initializes the current battle owner from the selected defending alliance.
    /// A later Crown capture replaces this value with the attacking guild identifier.
    /// </summary>
    internal void InitializeBattleOwner()
    {
        var defenders = this.FinalGuildList.Values.Where(guild => guild.Side == CastleSiegeJoinSide.Defense);
        var owner = defenders.FirstOrDefault(guild => guild.PersistentGuildId == this.SiegeData.OwnerGuildId)
            ?? defenders.FirstOrDefault(guild => guild.IsAllianceMaster);
        this.MiddleOwnerGuildId = owner?.GuildId;
    }

    /// <summary>
    /// Gets the previously assigned side without requiring the player to still be on the siege map.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <returns>The assigned side, or <see cref="CastleSiegeJoinSide.None"/>.</returns>
    internal CastleSiegeJoinSide GetTrackedPlayerJoinSide(Player player)
    {
        if (player.SelectedCharacter is { } character
            && this.PlayerJoinSides.TryGetValue(character.Id, out var assignedSide))
        {
            return assignedSide;
        }

        return player.GuildStatus is { } guildStatus
               && this.FinalGuildList.TryGetValue(guildStatus.GuildId, out var participatingGuild)
            ? participatingGuild.Side
            : CastleSiegeJoinSide.None;
    }

    /// <summary>
    /// Gets a snapshot of players currently tracked on the Castle Siege map.
    /// </summary>
    /// <returns>The tracked players which are still on the Castle Siege map.</returns>
    internal IReadOnlyList<Player> GetSiegePlayers()
    {
        var mapNumber = this.Configuration.CastleSiegeMapDefinition?.Number;
        return this._siegeMapPlayers.Keys
            .Where(player => player.CurrentMap?.Definition.Number == mapNumber)
            .ToList();
    }

    /// <summary>
    /// Executes an action concurrently for players currently on the Castle Siege map.
    /// </summary>
    /// <param name="action">The action to execute.</param>
    /// <returns>A task that represents the asynchronous fan-out operation.</returns>
    internal async ValueTask ForEachSiegePlayerAsync(Func<Player, Task> action)
    {
        var actions = this.GetSiegePlayers().Select(action);
        await Task.WhenAll(actions).ConfigureAwait(false);
    }

    /// <summary>
    /// Assigns and sends the current Castle Siege side to a player entering the battle map.
    /// </summary>
    /// <param name="player">The player to synchronize.</param>
    /// <returns>A task that represents the asynchronous synchronization operation.</returns>
    internal async ValueTask SynchronizePlayerJoinSideAsync(Player player)
    {
        if (player.SelectedCharacter is not { } character
            || this.Configuration.CastleSiegeMapDefinition?.Number != player.CurrentMap?.Definition.Number)
        {
            return;
        }

        var side = await this.ResolvePlayerJoinSideAsync(player).ConfigureAwait(false);
        var notificationRequired = !this._notifiedPlayerJoinSides.TryGetValue(player, out var notifiedSide)
                                   || notifiedSide != side;
        this.PlayerJoinSides[character.Id] = side;
        await SetJoinSideMagicEffectAsync(player, side).ConfigureAwait(false);
        if (!notificationRequired)
        {
            return;
        }

        await player.InvokeViewPlugInAsync<ICastleSiegeJoinSidePlugIn>(
                plugIn => plugIn.ShowJoinSideAsync(side))
            .ConfigureAwait(false);
        this._notifiedPlayerJoinSides[player] = side;
    }

    /// <summary>
    /// Clears a player's Castle Siege side and its client-visible effect.
    /// </summary>
    /// <param name="player">The player to clear.</param>
    /// <returns>A task that represents the asynchronous clear operation.</returns>
    internal async ValueTask ClearPlayerJoinSideAsync(Player player)
    {
        if (player.SelectedCharacter is { } character)
        {
            this.PlayerJoinSides.TryRemove(character.Id, out _);
        }

        this._notifiedPlayerJoinSides.TryRemove(player, out _);
        await SetJoinSideMagicEffectAsync(player, CastleSiegeJoinSide.None).ConfigureAwait(false);
    }

    /// <summary>
    /// Clears all cached player-side assignments and connection notifications.
    /// </summary>
    internal void ClearPlayerJoinSides()
    {
        this.PlayerJoinSides.Clear();
        this._notifiedPlayerJoinSides.Clear();
    }

    private static CastleSiegeMagicEffectNumber? GetMagicEffectNumber(CastleSiegeJoinSide side)
    {
        return side switch
        {
            CastleSiegeJoinSide.Defense => CastleSiegeMagicEffectNumber.Defense,
            CastleSiegeJoinSide.Attack1 => CastleSiegeMagicEffectNumber.Attack1,
            CastleSiegeJoinSide.Attack2 => CastleSiegeMagicEffectNumber.Attack2,
            CastleSiegeJoinSide.Attack3 => CastleSiegeMagicEffectNumber.Attack3,
            _ => null,
        };
    }

    private static bool IsJoinSideEffect(short effectNumber)
    {
        return Enum.IsDefined<CastleSiegeMagicEffectNumber>((CastleSiegeMagicEffectNumber)effectNumber);
    }

    private static async ValueTask SetJoinSideMagicEffectAsync(Player player, CastleSiegeJoinSide side)
    {
        var expectedEffectNumber = GetMagicEffectNumber(side);
        var activeSideEffects = (await player.MagicEffectList
                .GetActiveEffectsSnapshotAsync()
                .ConfigureAwait(false))
            .Where(effect => IsJoinSideEffect(effect.Id))
            .ToList();
        foreach (var effect in activeSideEffects)
        {
            if (effect.Id != (short?)expectedEffectNumber)
            {
                await effect.DisposeAsync().ConfigureAwait(false);
            }
        }

        if (expectedEffectNumber is not { } expected
            || activeSideEffects.Any(effect => effect.Id == (short)expected))
        {
            return;
        }

        if (player.GameContext.Configuration.MagicEffects.FirstOrDefault(
                effect => effect.Number == (short)expected) is not { } effectDefinition)
        {
            return;
        }

        await player.MagicEffectList
            .AddEffectAsync(new MagicEffect(JoinSideEffectDuration, effectDefinition))
            .ConfigureAwait(false);
    }

    private async ValueTask InitializeSiegeMapPlayersAsync()
    {
        this._siegeMapPlayers.Clear();
        if (this.Configuration.CastleSiegeMapDefinition is not { } siegeMapDefinition)
        {
            return;
        }

        foreach (var player in await this._gameContext.GetPlayersAsync().ConfigureAwait(false))
        {
            if (player.CurrentMap?.Definition.Number == siegeMapDefinition.Number)
            {
                this._siegeMapPlayers[player] = 0;
            }
        }
    }

    private async ValueTask<CastleSiegeJoinSide> ResolvePlayerJoinSideAsync(Player player)
    {
        if (player.GuildStatus is not { } guildStatus)
        {
            return CastleSiegeJoinSide.None;
        }

        if (this.FinalGuildList.TryGetValue(guildStatus.GuildId, out var runtimeGuild))
        {
            return runtimeGuild.Side;
        }

        if (this._gameContext is not IGameServerContext gameServerContext
            || await gameServerContext.GuildServer
                .GetPersistentGuildIdAsync(guildStatus.GuildId)
                .ConfigureAwait(false) is not { } persistentGuildId)
        {
            return CastleSiegeJoinSide.None;
        }

        lock (this._guildRebindLock)
        {
            if (this.FinalGuildList.TryGetValue(guildStatus.GuildId, out runtimeGuild))
            {
                return runtimeGuild.Side;
            }

            var persistedEntry = this.FinalGuildList.FirstOrDefault(
                entry => entry.Value.PersistentGuildId == persistentGuildId);
            if (persistedEntry.Value is null)
            {
                return CastleSiegeJoinSide.None;
            }

            this.FinalGuildList.TryRemove(persistedEntry.Key, out _);
            persistedEntry.Value.GuildId = guildStatus.GuildId;
            this.FinalGuildList[guildStatus.GuildId] = persistedEntry.Value;
            if (this.MiddleOwnerGuildId == persistedEntry.Key)
            {
                this.MiddleOwnerGuildId = guildStatus.GuildId;
            }

            return persistedEntry.Value.Side;
        }
    }
}

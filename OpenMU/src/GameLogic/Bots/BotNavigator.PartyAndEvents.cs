// <copyright file="BotNavigator.PartyAndEvents.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 活动地图、队长跟随和复仇路线。
// 入口：EvaluateInsideMiniGameAsync、TryFollowLeaderAsync。
// 协作：共享 BotNavigator.cs 持有的状态和依赖。
// 不可重排安全区与对手选择检查。
namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;

/// <summary>Keeps navigation consistent across parties, revenge, and events.</summary>
internal sealed partial class BotNavigator
{
    /// <summary>
    /// Whether the leader has been on his current map long enough (<see cref="LeaderSettleTime"/>) for the
    /// bot to follow him there. Tracks the leader's map per bot, so each follower makes the call on its own.
    /// </summary>
    /// <param name="leader">The party leader to check.</param>
    /// <returns><c>true</c> if the leader has stayed on the current map for at least <see cref="LeaderSettleTime"/>.</returns>
    internal bool HasLeaderSettled(Player leader)
    {
        if (leader.CurrentMap?.Definition is not { } leaderMap)
        {
            return false;
        }

        var nowUtc = this._timeProvider.GetUtcNow().UtcDateTime;
        if (this._leaderMapNumber != leaderMap.Number)
        {
            this._leaderMapNumber = leaderMap.Number;
            this._leaderOnMapSinceUtc = nowUtc;
        }

        return nowUtc - this._leaderOnMapSinceUtc >= LeaderSettleTime;
    }

    /// <summary>
    /// Marches the bot back to the place of its death while revenge is armed (see
    /// <see cref="OfflinePlayer.TryGetRevengeDestination"/>). The single attempt is spent as soon as
    /// the bot arrives or runs into its killer on the way - no extra combat logic is needed here,
    /// because the re-armed aggressor memory already keeps the combat handler prioritizing the
    /// killer, struck only when legal (see <see cref="BotPvpRules"/>).
    /// Monsters along the route do not stop the march (self-defense still engages ones right
    /// next to the bot); a bot that stopped to farm would never arrive within the revenge time.
    /// </summary>
    /// <param name="map">The current map.</param>
    /// <param name="cancellationToken">The token which aborts the travel wait on shutdown.</param>
    /// <returns>True, if the revenge march consumed this tick.</returns>
    private async ValueTask<bool> TryRevengeMarchAsync(GameMap map, CancellationToken cancellationToken)
    {
        if (!this._player.TryGetRevengeDestination(map.Definition, out var deathSite))
        {
            return false;
        }

        if (this._player.RecentAggressor is { } aggressor
            && ReferenceEquals(aggressor.CurrentMap, map)
            && this._player.GetDistanceTo(aggressor.Position) <= TravelStopRange)
        {
            // Ran into the killer before reaching the site - that is who we came for. Stop travelling
            // and let the combat handler (which already prioritizes the aggressor) take over.
            this._player.ExpireRevenge("the bot caught up with its killer");
            return true;
        }

        if (this._player.GetDistanceTo(deathSite) <= HuntingRange)
        {
            // Arrived. If the killer still stands here, the armed aggressor memory makes the combat
            // handler engage; otherwise the bot simply hunts on normally from this spot.
            this._player.ExpireRevenge("the bot arrived at the death site");
            return false;
        }

        this._destination = deathSite;
        this._hasDestination = true;
        if (!await this.TravelTowardAsync(map, deathSite, cancellationToken).ConfigureAwait(false))
        {
            // No walkable route back (e.g. the respawn gate is across a river) - drop the attempt
            // instead of re-issuing an impossible walk every tick.
            this._player.ExpireRevenge("no route back to the death site");
            return false;
        }

        return true;
    }

    /// <summary>
    /// The bot's routine while it takes part in a mini-game event (Blood Castle, Devil Square,
    /// Chaos Castle): fight whatever the event throws at it, keep up with the party leader on the
    /// way through the course, and close in on the action when it moved away - nothing else. Death
    /// and the event's end need no handling here: the engine respawns a dead bot at the map's
    /// safezone like a player (which removes it from the event), and the event warps the remaining
    /// participants out when it ends.
    /// </summary>
    private async ValueTask EvaluateInsideMiniGameAsync(GameMap map, CancellationToken cancellationToken)
    {
        this._homingTarget = null;

        // Keep the drinking supplies topped up - an event without potions ends quickly.
        this._player.PendingBotActions.Enqueue(() => this.EnsurePotionsAsync());

        // Fight from wherever the bot stands; the combat handler engages the targets around it.
        this._player.HuntingOrigin = this._player.Position;

        if (this._player.IsWalking)
        {
            return;
        }

        // Stay with the leader on the way through the event's course (the Blood Castle bridge) ...
        if (this.GetPartyLeaderToFollow() is { } leader
            && ReferenceEquals(leader.CurrentMap, map)
            && this._player.GetDistanceTo(leader.Position) > FollowDistance)
        {
            await this.TravelTowardAsync(map, leader.Position, cancellationToken).ConfigureAwait(false);
            return;
        }

        // ... and otherwise close in on the nearest opposition instead of idling at the entrance
        // when the wave spawned (or the Chaos Castle crowd moved) beyond the combat range.
        if (!map.GetAttackablesInRange(this._player.Position, TravelStopRange).Any(this.IsEventTarget)
            && this.TryFindNearestEventTargetGround(map, out var ground))
        {
            await this.TravelTowardAsync(map, ground, cancellationToken).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Whether the object is something this bot would fight inside a mini-game event. Unlike in the
    /// open world, there is no safe-level filtering - the event's level bracket already matched the
    /// bot, and the event dictates the opposition. Players count as targets only where the event
    /// allows player killing (Chaos Castle, see <see cref="BotPvpRules"/>).
    /// </summary>
    private bool IsEventTarget(IAttackable attackable)
    {
        if (ReferenceEquals(attackable, this._player)
            || !attackable.IsAlive
            || attackable.IsAtSafezone())
        {
            return false;
        }

        return attackable switch
        {
            Monster monster => monster.Definition.ObjectKind == NpcObjectKind.Monster,
            Player player => BotPvpRules.IsLegalPvpTarget(this._player, player),
            _ => false,
        };
    }

    /// <summary>
    /// Finds the spot of a nearby opponent inside a mini-game event, mirroring
    /// <see cref="TryFindNearestMonsterGround"/> (random among the two nearest, so many bots
    /// don't dogpile the same target).
    /// </summary>
    private bool TryFindNearestEventTargetGround(GameMap map, out Point ground)
    {
        ground = default;
        var position = this._player.Position;
        NearestTargets closest = default;
        foreach (var candidate in map.GetAttackablesInRange(position, MonsterSeekRadius))
        {
            if (this.IsEventTarget(candidate))
            {
                closest.Consider(candidate, candidate.GetDistanceTo(position));
            }
        }

        if (closest.Pick(2) is not { } target)
        {
            return false;
        }

        ground = target.Position;
        return true;
    }

    /// <summary>
    /// Gets the party leader this bot should follow, or null if the bot is solo, is the leader itself,
    /// or the leader is currently not followable (dead, no map, or inside another mini-game instance -
    /// following into an event goes through the regular entry of <see cref="BotMiniGameHandler"/>,
    /// never through a warp).
    /// </summary>
    private Player? GetPartyLeaderToFollow()
    {
        if (this._player.Party is not { } party
            || party.PartyMaster is not Player leader
            || ReferenceEquals(leader, this._player)
            || !leader.IsAlive
            || leader.CurrentMap is null
            || !ReferenceEquals(leader.CurrentMiniGame, this._player.CurrentMiniGame))
        {
            return null;
        }

        return leader;
    }

    /// <summary>
    /// Keeps a party member with its leader: warps to the leader's map when the leader warped away,
    /// and walks towards the leader when it moved out of the follow range.
    /// </summary>
    /// <returns>True, if following consumed this tick; false, if the bot is close enough and should hunt normally.</returns>
    private async ValueTask<bool> TryFollowLeaderAsync(GameMap map, Player leader, CancellationToken cancellationToken)
    {
        if (!ReferenceEquals(leader.CurrentMap, map))
        {
            ExitGate? warpListGate = null;
            if (leader.CurrentMap is { } targetMap
                && (this.TryGetLegalWarp(targetMap.Definition, out var leaderWarp)
                    ? (warpListGate = leaderWarp.Gate) is null
                    : targetMap.Definition.Number != this._player.SelectedCharacter?.CharacterClass?.HomeMap?.Number))
            {
                // The leader moved to a map the bot's plain character level cannot legally enter
                // (level gates map access, the same rule as everywhere else). Rather than trail
                // behind unreachable or sneak in through a back door, the bot leaves the group.
                if (this._player.Party is { } party)
                {
                    this._player.Logger.LogDebug(
                        "Bot {Character} leaves its party: it cannot legally follow '{Leader}' to map {Map}.",
                        this._player.Name,
                        leader.Name,
                        targetMap.Definition.Name);
                    await party.KickMySelfAsync(this._player).ConfigureAwait(false);
                }

                return true;
            }

            // Only follow a leader who SETTLED on the new map: a leader in transit (pulling a town
            // scroll for shopping, passing through a gate, hopping back and forth) used to drag its
            // whole party along on every hop - and since the followers land on the map's spawn gate
            // rather than next to him, they were still walking over when he warped away again.
            if (!this.HasLeaderSettled(leader))
            {
                return true;
            }

            // Prefer a spawn gate of the leader's map; maps without one (the Dungeon has no town)
            // fall back to the warp list gate - the same spot the leader warped to. Without the
            // fallback a follower could neither warp after its leader nor hunt (following consumed
            // its ticks), and only the stuck watchdog kept it twitching between hunting grounds.
            if (DateTime.UtcNow - this._lastWarpUtc >= FollowWarpCooldown
                && leader.CurrentMap is { } leaderMap
                && (leaderMap.Definition.ExitGates.Where(g => g.IsSpawnGate).SelectRandom()
                    ?? warpListGate) is { } leaderGate)
            {
                this._lastWarpUtc = DateTime.UtcNow;
                this._hasDestination = false;
                this._travelPath = null;
                this._homingTarget = null;
                this._player.Logger.LogDebug(
                    "Bot {Character} following party leader {Leader} to map {Map}.",
                    this._player.Name,
                    leader.Name,
                    leaderMap.Definition.Name);
                await this._player.WarpToAsync(leaderGate).ConfigureAwait(false);
                await this.TryPersistCurrentMapAsync(leaderMap.Definition, cancellationToken).ConfigureAwait(false);
            }

            return true;
        }

        if (this._player.GetDistanceTo(leader.Position) > FollowDistance)
        {
            this._destination = leader.Position;
            this._hasDestination = true;
            await this.TravelTowardAsync(map, leader.Position, cancellationToken).ConfigureAwait(false);
            return true;
        }

        return false;
    }
}

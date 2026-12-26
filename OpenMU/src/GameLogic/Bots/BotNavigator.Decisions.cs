// <copyright file="BotNavigator.Decisions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 每轮导航执行和任务优先级。
// 入口：SafeEvaluateAsync → EvaluateAsync。
// 协作：共享 BotNavigator.cs 持有的状态和依赖。
// 取消检查、互斥标记及早退顺序不可调整。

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

internal sealed partial class BotNavigator
{
    private async Task SafeEvaluateAsync(CancellationToken cancellationToken)
    {
        // The timer fires on a fixed interval regardless of whether the previous evaluation finished;
        // skip overlapping runs so a single bot never has two travel walks / searches in flight.
        if (Interlocked.CompareExchange(ref this._isEvaluating, 1, 0) != 0)
        {
            return;
        }

        try
        {
            var evaluation = this._evaluateAsyncOverride is not null
                ? this._evaluateAsyncOverride(cancellationToken)
                : this.EvaluateAsync(cancellationToken);
            await evaluation.ConfigureAwait(false);
            this._player.OnAiTickSucceeded();
        }
        catch (OperationCanceledException)
        {
            // expected during shutdown
        }
        catch (Exception ex)
        {
            this._player.Logger.LogError(ex, "Bot navigator error for {Account}.", this._player.AccountLoginName);
            this._player.OnAiTickFailed();
        }
        finally
        {
            this._isEvaluating = 0;
        }
    }

    internal async ValueTask EvaluateAsync(CancellationToken cancellationToken)
    {
        if (cancellationToken.IsCancellationRequested
            || this._player.PlayerState.CurrentState != PlayerState.EnteredWorld
            || !this._player.IsAlive
            || this._player.CurrentMap is not { } map)
        {
            return;
        }

        this.EnsureCurrentMapState(map);

        // Inside a mini-game event the whole normal routine below is suspended - the event
        // dictates the pace, and every branch that could move the bot off the event map
        // (shopping, revenge, warping, ground picking) must not run.
        if (this._player.CurrentMiniGame is not null)
        {
            await this.EvaluateInsideMiniGameAsync(map, cancellationToken).ConfigureAwait(false);
            return;
        }

        // Party bookkeeping: answer a pending invitation from a player once its human-like delay
        // passed (see BotPartyHandler).
        await BotPartyHandler.ProcessAsync(this._player).ConfigureAwait(false);

        this.QueueInventoryMaintenance();

        if (!this.TrySyncActiveMap(ref map))
        {
            return;
        }

        var inSafezone = map.Terrain.SafezoneMap[this._player.Position.X, this._player.Position.Y];

        var (monstersNearby, recovered) = await this
            .UpdateHuntingOriginAndRecoverIfStuckAsync(map, inSafezone, cancellationToken).ConfigureAwait(false);
        if (recovered)
        {
            return;
        }

        // A walk (travel hop or local combat move) is already in progress.
        if (this._player.IsWalking)
        {
            return;
        }

        // On servers with the reset feature, a due character reset outranks the whole routine below:
        // the bot has reached the required level, so hunting on only gains it nothing until it resets.
        // It keeps fighting normally through the random grace delay, then resets and starts its next
        // cycle (see BotResetHandler).
        if (await this.TryResetCharacterAsync().ConfigureAwait(false))
        {
            return;
        }

        this.QueueMasterPointsIfDue();

        if (await this.TryRunPriorityErrandsAsync(map, inSafezone, cancellationToken).ConfigureAwait(false))
        {
            return;
        }

        var leaderToFollow = this.GetPartyLeaderToFollow();
        if (await this.TryFollowOrWarpAsync(map, leaderToFollow, cancellationToken).ConfigureAwait(false))
        {
            return;
        }

        await this.HuntOrRelocateAsync(map, inSafezone, monstersNearby, leaderToFollow, cancellationToken)
            .ConfigureAwait(false);
    }

    private void QueueInventoryMaintenance()
    {
        // Make sure the bot always carries healing and mana potions. Without them, the offline handlers
        // have nothing to drink: the bot dies to sustained damage, and casters degrade to weak melee
        // once their mana runs dry. This also tops up already-generated bots at runtime.
        // Queued into the MuHelper tick: an ammunition refill lands in an equipped hand slot, which
        // mounts item power-ups into the attribute system - and any attribute mutation from this
        // (separate) timer racing the combat handler's recalculations can corrupt the attribute
        // graph permanently (see PendingBotActions).
        this._player.PendingBotActions.Enqueue(() => this.EnsurePotionsAsync());

        // Periodically evaluate looted gear and equip upgrades (drops the replaced piece), so the bot's
        // equipment progresses over its lifetime like a real player's. Queued for the same reason:
        // equipping mounts/unmounts item power-ups.
        if (this.UtcNow() >= this._nextEquipCheckUtc)
        {
            this._nextEquipCheckUtc = this.UtcNow() + EquipCheckInterval;
            this._player.PendingBotActions.Enqueue(() => BotEquipmentHandler.TryEquipUpgradesAsync(this._player));

            // Wings don't drop, so the loot-driven equipment progression above never provides them;
            // they are earned at the classic level milestones instead (see BotWingHandler). Queued
            // for the same reason: equipping mount item power-ups.
            this._player.PendingBotActions.Enqueue(() => BotWingHandler.TryAdvanceWingsAsync(this._player));
        }
    }

    private void QueueMasterPointsIfDue()
    {
        // A master bot invests freshly earned master points (one per master level). Queued into the
        // MuHelper tick like the level-up progression - learning a skill mutates the skill list, which
        // must never happen while the combat handler enumerates it (see PendingBotActions). The master
        // evolution itself is handled by the feature plugin's maintenance pass because it restarts the bot.
        if (BotMasterHandler.HasMasterPointsToSpend(this._player))
        {
            this._player.PendingBotActions.Enqueue(() => BotMasterHandler.TrySpendMasterPointsAsync(this._player));
        }
    }

    private async ValueTask<(int MonstersNearby, bool Recovered)> UpdateHuntingOriginAndRecoverIfStuckAsync(
        GameMap map, bool inSafezone, CancellationToken cancellationToken)
    {
        if (this._homingTarget is { } tracked && !ReferenceEquals(tracked.CurrentMap, map))
        {
            this._homingTarget = null;
        }

        // Combat centre: normally the bot's own position (self-defence while travelling and at the hunting
        // ground). But while inside the safezone we aim it at the destination, so the combat handler does NOT
        // make the bot stand in town swinging at monsters just outside (which it can't damage from a safezone) -
        // it should simply walk out of town instead.
        this._player.HuntingOrigin = inSafezone && this._hasDestination ? this._destination : this._player.Position;

        // Watchdog bookkeeping: remember when the bot last actually changed position.
        var nowUtc = this.UtcNow();
        if (this._player.Position != this._lastPosition)
        {
            this._lastPosition = this._player.Position;
            this._lastMoveUtc = nowUtc;
        }

        // Only monsters the bot would actually fight count (the combat AI ignores non-monster NPCs and
        // monsters failing its damage-based safety check), so a guard or too-strong monster next to the
        // bot neither stops its travel nor suppresses the stuck watchdog.
        var monstersNearby = map.GetAttackablesInRange(this._player.Position, TravelStopRange)
            .OfType<Monster>()
            .Count(m => IsHuntableMonster(this._player, m));

        // The bot counts as stuck when it has been frozen on the spot: quickly when there is nothing to
        // fight (a wedged walk or blocked path), and after a much longer grace when huntable monsters are
        // around - standing still next to monsters usually just means fighting, but if the position stays
        // frozen well beyond that, something is wedged (e.g. a monster in range that cannot be reached).
        var stuckTimeout = monstersNearby > 0 ? StuckWithMonstersTimeout : StuckTimeout;
        var stuck = nowUtc - this._lastMoveUtc > stuckTimeout;
        if (stuck)
        {
            // Break free: pick a fresh hunting ground and walk to it now. Issuing the walk resets the wedged
            // walker, and a new destination avoids re-stalling on the same blocked path.
            this._lastMoveUtc = nowUtc;
            this._emptyGroundSince = null;
            this._homingTarget = null;
            await this.PickGroundAndTravelAsync(map, cancellationToken).ConfigureAwait(false);
            return (monstersNearby, true);
        }
        return (monstersNearby, false);
    }

    private async ValueTask<bool> TryRunPriorityErrandsAsync(
        GameMap map, bool inSafezone, CancellationToken cancellationToken)
    {
        // A shopping trip (selling junk loot, restocking potions with Zen) runs before everything else,
        // so it completes even for party members - the follow logic below would otherwise pull them
        // back to the leader mid-trade.
        if (await this.TryShoppingAsync(map, inSafezone, cancellationToken).ConfigureAwait(false))
        {
            return true;
        }

        // A buff trip (claiming the free defense/damage buff a dialog NPC like the Elf Soldier offers)
        // is an errand like shopping - it also completes even for party members, and does not mix with
        // the follow logic below pulling the bot back to the leader mid-visit.
        if (await this.TryBuffTripAsync(map, inSafezone, cancellationToken).ConfigureAwait(false))
        {
            return true;
        }

        // Armed revenge (a player killed this bot; it respawned on the same map) overrides the
        // whole normal routine below, including following the party leader: the bot marches back to
        // the place of its death. A leader on a revenge march still drags its followers along - the
        // posse a wronged player would bring. Once the revenge is spent or times out, the bot falls
        // back into the routine (and a follower rejoins its group).
        if (await this.TryRevengeMarchAsync(map, cancellationToken).ConfigureAwait(false))
        {
            return true;
        }
        return false;
    }

    private async ValueTask HuntOrRelocateAsync(
        GameMap map, bool inSafezone, int monstersNearby, Player? leaderToFollow, CancellationToken cancellationToken)
    {
        // Inside the safezone the bot can't fight anyway, so it must keep walking out of town instead of
        // freezing at the gate when a monster is just outside. Only stop to fight once it has left the safezone.
        if (!inSafezone && monstersNearby > 0)
        {
            this._homingTarget = null;
            this._emptyGroundSince = null;
            return;
        }

        // Home in on a nearby live monster instead of walking to a random tile in a map-sized spawn area
        // (where the bot would almost never arrive within combat range of an actual monster). This is what
        // makes the bot converge on real monsters and actually fight. The bot walks toward the monster;
        // once within the combat range, the branch above takes over and the combat handler engages. This
        // also runs inside the safezone, so a bot in town heads straight for the monsters just outside the
        // gate instead of a random far-away spawn point. Only when nothing is loaded within the seek radius
        // (deep in town, or all nearby monsters too strong) does it fall back to the coarse spawn-area /
        // warp logic below to relocate.
        if (this.TryFindNearestMonsterGround(map, out var monsterGround, out var monster))
        {
            if (await this.TravelTowardAsync(map, monsterGround, cancellationToken).ConfigureAwait(false))
            {
                this.SetDestination(map, monsterGround);
                this._emptyGroundSince = null;
                return;
            }

            // Unreachable monster (e.g. across a river): drop sticky homing target, record cooldown,
            // and fall through while preserving any active spawn-area destination and cached travel path.
            this._homingTarget = null;
            this.RecordUnreachableTarget(monster);
        }

        // Nothing to fight here. If we still have a destination to reach, keep walking towards it. If the
        // route turns out to be impossible (e.g. across a river), drop it and wait out the empty-ground grace.
        if (this._hasDestination && this._player.GetDistanceTo(this._destination) > HuntingRange)
        {
            if (!await this.TravelTowardAsync(map, this._destination, cancellationToken).ConfigureAwait(false))
            {
                // Impossible route: drop the destination and cached path, then wait out the empty-ground
                // grace before picking another one. Re-picking immediately turned a pocket of unreachable
                // picks into a full-tick churn - hammering the pathfinder without the bot ever moving.
                this._hasDestination = false;
                this.ClearTravelPath();
                this._emptyGroundSince ??= this.UtcNow();
            }

            return;
        }

        // Arrived (or no destination) and the area is empty: wait out a short grace, then pick a new ground.
        // In the safezone we skip the grace so a freshly spawned bot heads out of town straight away.
        this._hasDestination = false;
        if (!inSafezone)
        {
            var nowUtc = this.UtcNow();
            this._emptyGroundSince ??= nowUtc;
            if (nowUtc - this._emptyGroundSince < EmptyGroundGrace)
            {
                return;
            }
        }

        this._emptyGroundSince = null;

        if (leaderToFollow is null && await this.TryWarpToBetterMapAsync(cancellationToken).ConfigureAwait(false))
        {
            return;
        }

        await this.PickGroundAndTravelAsync(map, cancellationToken).ConfigureAwait(false);
    }

    private async ValueTask<bool> TryFollowOrWarpAsync(
        GameMap map, Player? leaderToFollow, CancellationToken cancellationToken)
    {
        // Party members follow their leader instead of roaming on their own: to the leader's map when
        // it warped away, and towards the leader when it moved off. Near the leader they hunt normally
        // (the party heal/buff handlers and the party experience bonus need the group to stay together).
        // Followers never warp on their own - the leader (the lowest-level member, so it only ever picks
        // maps the whole group can hunt on) decides where the party goes.
        if (leaderToFollow is not null)
        {
            return await this.TryFollowLeaderAsync(map, leaderToFollow, cancellationToken).ConfigureAwait(false);
        }

        // A bot whose map is no longer the best it could safely hunt warps away with priority - even
        // though trivial monsters are still around. Without this, the nearest-monster homing always
        // finds SOMETHING huntable on the starter map, the warp logic below is never reached, and
        // high-level bots farm level-5 mobs on Lorencia forever (with the experience penalty) instead
        // of moving on to their level's maps. TryWarpToBetterMapAsync itself only fires when another
        // map is meaningfully better (margin + cooldown), so a bot on an adequate map stays put.
        return await this.TryWarpToBetterMapAsync(cancellationToken).ConfigureAwait(false);
    }
}

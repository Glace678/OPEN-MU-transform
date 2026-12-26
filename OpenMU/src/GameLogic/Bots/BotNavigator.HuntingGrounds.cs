// <copyright file="BotNavigator.HuntingGrounds.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 按刷怪区、距离和安全性选择狩猎目的地。
// 入口：GroundWeight、TryPickHuntingGround。
// 协作：共享 BotNavigator.cs 持有的状态和依赖。
// 随机采样顺序和格点范围影响机器人分布。
namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;

/// <summary>Chooses suitable hunting grounds at the bot’s combat rank.</summary>
internal sealed partial class BotNavigator
{
    private static readonly ConditionalWeakTable<MonsterDefinition, StrongBox<int>> MonsterLevelCache = new();

    /// <summary>
    /// Rates a spawn area as a hunting ground for a bot standing at the given point.
    /// </summary>
    /// <param name="area">The spawn area.</param>
    /// <param name="from">The point the bot measures from.</param>
    /// <returns>The relative weight of the area.</returns>
    internal static int GroundWeight(MonsterSpawnArea area, Point from)
    {
        // Manhattan distances on a 256x256 map reach ~460, so a linear "300 - distance" term rated a
        // ground next to the entrance up to 299 while everything past the halfway point clamped to 1.
        // Bots enter a map through the same gate and therefore all measure from the same spot, so that
        // ratio made them queue up on the handful of spawns nearest to it. A hyperbolic falloff keeps
        // the preference for close grounds - travel is still time not spent hunting - without writing
        // off the rest of the map.
        var proximity = (ProximityFalloff * ProximityFalloff) / (ProximityFalloff + GroundDistance(area, from));
        return Math.Max(1, (int)area.Quantity) * Math.Max(1, proximity);
    }

    /// <summary>
    /// Determines whether the monster is a live, outside-safezone, attackable monster that the bot can safely fight.
    /// Shared by both the stuck watchdog and nearest-monster homing so non-monster NPCs (such as Guards, Traps,
    /// and Destructibles) are never counted as nearby monsters or selected as homing targets.
    /// </summary>
    /// <param name="player">The bot player.</param>
    /// <param name="monster">The candidate monster instance.</param>
    /// <returns><c>true</c> if the monster is valid for open-world bot hunting; otherwise, <c>false</c>.</returns>
    internal static bool IsHuntableMonster(Player player, Monster monster)
    {
        return monster.IsAlive
               && !monster.IsAtSafezone()
               && monster.Definition.ObjectKind == NpcObjectKind.Monster
               && CombatHandler.IsSafeTarget(player, monster.Definition);
    }

    /// <summary>
    /// Gets the cached <see cref="Stats.Level"/> value of a monster definition.
    /// </summary>
    /// <param name="definition">The monster definition.</param>
    /// <returns>The monster's level, or 0 if not defined.</returns>
    internal static int GetMonsterLevel(MonsterDefinition definition)
    {
        return MonsterLevelCache.GetValue(
            definition,
            static d =>
            {
                foreach (var attribute in d.Attributes)
                {
                    if (attribute.AttributeDefinition == Stats.Level)
                    {
                        return new StrongBox<int>((int)attribute.Value);
                    }
                }

                return new StrongBox<int>(0);
            }).Value;
    }

    /// <summary>
    /// Finds the position of a live, attackable monster within <see cref="MonsterSeekRadius"/> that the bot can
    /// safely fight, keeping a sticky reference to the chosen monster across hops while it stays valid and in range.
    /// Returns false when none are loaded nearby (or all are above the safe level cap), in which case the caller
    /// falls back to coarse spawn-area travel / warping to relocate.
    /// </summary>
    /// <param name="map">The current map.</param>
    /// <param name="ground">The target monster's position when found.</param>
    /// <returns><c>true</c> if a valid homing target was retained or selected; otherwise, <c>false</c>.</returns>
    internal bool TryFindNearestMonsterGround(GameMap map, out Point ground)
        => this.TryFindNearestMonsterGround(map, out ground, out _);

    /// <summary>
    /// Finds the position of a live, attackable monster within <see cref="MonsterSeekRadius"/> that the bot can
    /// safely fight, keeping a sticky reference to the chosen monster across hops while it stays valid, in range,
    /// and not on unreachable cooldown.
    /// </summary>
    /// <param name="map">The current map.</param>
    /// <param name="ground">The target monster's position when found.</param>
    /// <param name="target">The selected monster target when found.</param>
    /// <returns><c>true</c> if a valid homing target was retained or selected; otherwise, <c>false</c>.</returns>
    internal bool TryFindNearestMonsterGround(
        GameMap map,
        out Point ground,
        [MaybeNullWhen(false)] out IAttackable target)
    {
        ground = default;
        target = null;
        this.EnsureCurrentMapState(map);
        var position = this._player.Position;
        var nowUtc = this.UtcNow();

        if (this._homingTarget is { } tracked)
        {
            if (ReferenceEquals(tracked.CurrentMap, map)
                && tracked.IsInRange(position, MonsterSeekRadius)
                && IsHuntableMonster(this._player, tracked)
                && !this.IsTargetOnUnreachableCooldown(tracked, nowUtc))
            {
                target = tracked;
                ground = tracked.Position;
                return true;
            }

            this._homingTarget = null;
        }

        NearestTargets closest = default;
        foreach (var attackable in map.GetAttackablesInRange(position, MonsterSeekRadius))
        {
            if (attackable is not Monster monster
                || !IsHuntableMonster(this._player, monster)
                || this.IsTargetOnUnreachableCooldown(monster, nowUtc))
            {
                continue;
            }

            closest.Consider(monster, monster.GetDistanceTo(position));
        }

        if (closest.Pick(3) is not Monster chosen)
        {
            return false;
        }

        this._homingTarget = chosen;

        // The monster stands on a walkable tile, so head straight for it; TravelTowardAsync walks a few steps
        // per tick and re-homes as the monster roams, closing the gap until combat range is reached.
        target = chosen;
        ground = chosen.Position;
        return true;
    }

    private static int GroundDistance(MonsterSpawnArea area, Point from)
    {
        var centerX = (area.X1 + area.X2) / 2;
        var centerY = (area.Y1 + area.Y2) / 2;
        return Math.Abs(from.X - centerX) + Math.Abs(from.Y - centerY);
    }

    /// <summary>
    /// Picks an index into a list ranked best-first, each rank taking
    /// <see cref="BestCandidateShare"/> of what the ranks before it left over. Deliberately not a
    /// uniform draw - a bot should prefer the best ground it can hunt, just not to the exclusion of
    /// everything else.
    /// </summary>
    /// <param name="count">The number of ranked candidates.</param>
    private static int PickByRank(int count)
    {
        for (var rank = 0; rank < count - 1; rank++)
        {
            if (Rand.NextDouble() < BestCandidateShare)
            {
                return rank;
            }
        }

        return count - 1;
    }

    /// <summary>
    /// Picks a hunting ground and starts walking to it. If the chosen ground turns out to be unreachable, the
    /// destination is dropped, so the next call (next tick) simply picks another one.
    /// </summary>
    private async ValueTask PickGroundAndTravelAsync(GameMap map, CancellationToken cancellationToken)
    {
        this._homingTarget = null;
        if (!this.TryPickHuntingGround(map, out var ground, out var groundLevel))
        {
            this._hasDestination = false;
            this._player.Logger.LogDebug(
                "Bot {Character}: no hunting ground found on map {Map}.",
                this._player.Name,
                map.Definition.Name);
            return;
        }

        this._player.Logger.LogDebug(
            "Bot {Character} (level {Level}) heading to hunting ground {Ground} (monster level ~{MonsterLevel}).",
            this._player.Name,
            this.GetBotLevel(),
            ground,
            groundLevel);

        if (!await this.TravelTowardAsync(map, ground, cancellationToken).ConfigureAwait(false))
        {
            this._hasDestination = false;
            this.ClearTravelPath();
            return;
        }

        this.SetDestination(map, ground);
    }

    /// <summary>
    /// Picks a hunting ground point from the map's monster spawn areas, preferring the strongest monsters
    /// the bot can safely fight (see <see cref="CombatHandler.IsSafeTarget"/>) - best experience without
    /// being slaughtered. If nothing on the map is safe, it falls back to the weakest monsters available
    /// (the bot should warp away anyway).
    /// </summary>
    private bool TryPickHuntingGround(GameMap map, out Point ground, out int groundLevel)
    {
        ground = default;
        groundLevel = 0;

        var candidates = map.Definition.MonsterSpawns
            .Where(IsPermanentMonsterSpawn)
            .Select(a => (Area: a, Level: GetMonsterLevel(a.MonsterDefinition!)))
            .Where(x => x.Level > 0)
            .ToList();
        if (candidates.Count == 0)
        {
            return false;
        }

        // Prefer the strongest monsters the bot can safely handle (best experience); if none on this map
        // pass the safety check, fall back to the weakest available (the bot should warp away anyway).
        var safe = candidates.Where(x => CombatHandler.IsSafeTarget(this._player, x.Area.MonsterDefinition!)).ToList();

        // A mastered bot only earns master experience above the floor (see MasterExperienceFloor), so as
        // long as this map holds such monsters, it hunts them - the weaker grounds would pay it nothing.
        // Above the floor it then takes the WEAKEST monsters rather than the strongest: master experience
        // hardly grows with the monster's level, so the cheapest kill above the floor is the best one.
        var floor = this.MasterExperienceFloor();
        var masterGrounds = floor > 0 ? safe.Where(x => x.Level >= floor).ToList() : [];

        List<(MonsterSpawnArea Area, int Level)> band;
        if (masterGrounds.Count > 0)
        {
            var cheapest = masterGrounds.Min(x => x.Level);
            band = masterGrounds.Where(x => x.Level <= cheapest + BandWidth).ToList();
        }
        else if (safe.Count > 0)
        {
            var top = safe.Max(x => x.Level);
            band = safe.Where(x => x.Level >= top - BandWidth).ToList();
        }
        else
        {
            var bottom = candidates.Min(x => x.Level);
            band = candidates.Where(x => x.Level <= bottom + BandWidth).ToList();
        }

        // After repeated deaths against the same player, the area around the death site is off the
        // menu for a while (see OfflinePlayer.TryGetDeathSiteToAvoid): drop grounds close to it, so
        // the bot farms somewhere else instead of walking back into the same lost fight. Only if
        // EVERY candidate lies near the death site, are they all kept - relocating within the band is
        // still better than not picking any ground at all (the point pick below still steers away).
        Point? siteToAvoid = this._player.TryGetDeathSiteToAvoid(map.Definition, out var avoidPoint) ? avoidPoint
            : null;
        if (siteToAvoid is { } avoid)
        {
            var farGrounds = band.Where(x => GroundDistance(x.Area, avoid) > DeathSiteAvoidanceRange).ToList();
            if (farGrounds.Count > 0)
            {
                band = farGrounds;
            }
        }

        // Weight the choice by spawn quantity and proximity, so the bot prefers nearby, dense grounds
        // (shorter, safer travel) while keeping some variety.
        var position = this._player.Position;
        var chosen = band.SelectWeightedRandom(band.Select(x => GroundWeight(x.Area, position)));
        if (chosen.Area is null)
        {
            return false;
        }

        groundLevel = chosen.Level;
        return this.TryPickWalkablePoint(map, chosen.Area, siteToAvoid, out ground);
    }

    private bool TryPickWalkablePoint(GameMap map, MonsterSpawnArea area, Point? avoidCenter, out Point point)
    {
        int minX = Math.Min(area.X1, area.X2);
        int maxX = Math.Max(area.X1, area.X2);
        int minY = Math.Min(area.Y1, area.Y2);
        int maxY = Math.Max(area.Y1, area.Y2);

        // Not every map states its spawns as rectangles: LaCleon, for one, lists every spawn as a single
        // tile, and so do 44 of the 55 maps which hold more than ten of them. Sampling "inside" such an
        // area can only ever return that one tile, so every bot that picks it walks onto the very same
        // spot. Scatter around it instead - the bot still arrives within combat range of the monster.
        var isSingleSpot = (maxX - minX) < GroundScatterSpan && (maxY - minY) < GroundScatterSpan;
        var center = new Point((byte)((minX + maxX) / 2), (byte)((minY + maxY) / 2));

        for (var attempt = 0; attempt < MaxPointPickAttempts; attempt++)
        {
            // GetRandomCoordinate already keeps to the map, retries unwalkable picks and falls back to the
            // point itself when the surroundings offer nothing - so a spawn on a ledge stays usable.
            var candidate = isSingleSpot
                ? map.Terrain.GetRandomCoordinate(center, HuntingRange)
                : new Point((byte)Rand.NextInt(minX, maxX + 1), (byte)Rand.NextInt(minY, maxY + 1));
            int x = candidate.X;
            int y = candidate.Y;
            if (!map.Terrain.WalkMap[x, y] || map.Terrain.SafezoneMap[x, y])
            {
                continue;
            }

            // MU spawn areas can span most of the map, so a random point of an otherwise "far" area
            // may still land right at the death site to avoid - re-roll such points. If the area
            // offers nothing else, the attempts run out, and the pick fails like for any other
            // unusable area (the caller then simply retries the next tick).
            if (avoidCenter is { } avoid
                && Math.Abs(x - avoid.X) + Math.Abs(y - avoid.Y) <= DeathSiteAvoidanceRange)
            {
                continue;
            }

            point = new Point((byte)x, (byte)y);
            return true;
        }

        point = default;
        return false;
    }
}

// <copyright file="BotNavigator.WarpAndReset.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 换图选择、重置门槛和锚点持久化。
// 入口：TryResetCharacterAsync、TryWarpToBetterMapAsync。
// 协作：共享 BotNavigator.cs 持有的状态和依赖。
// 当前地图和候选地图必须通过原有传送及等级门槛。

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
    /// <summary>
    /// Whether a bot may safely be sent to the map: the safezone spawn gate it would be recovered to
    /// has at least one walkable tile. A warp which lands a bot on a blocked tile is recovered by
    /// <see cref="Player.WarpToSafezoneAsync"/>, and for a connection-less bot that recovery runs
    /// inline (see <see cref="OfflineMapChangePlugIn"/>) - so a spawn gate with no walkable tile at
    /// all used to recurse until the stack overflowed. The player's map transitions now bound that
    /// recovery, so this filter is no longer what keeps the server alive; it keeps the bot from
    /// picking a map it cannot stand in and being bounced straight back out of it.
    /// </summary>
    /// <param name="map">The map the bot considers warping to.</param>
    /// <returns>True, if the map's resolved safezone spawn gate has a walkable tile.</returns>
    /// <remarks>
    /// The verdict is cached for the lifetime of the process, keyed by the resolved safezone map -
    /// terrain is static configuration, so it is parsed once and shared by every bot. Terrain edited
    /// through the admin panel therefore needs a server restart to be taken into account.
    /// Only maps whose spawn gate has *zero* walkable tiles are excluded. A gate with a few walkable
    /// tiles can still, under PlaceAtGateAsync's single random roll, miss and recover to town - a
    /// quality glitch, not a crash, accepted by design.
    /// </remarks>
    internal static bool HasWalkableSpawnGate(GameMapDefinition map)
    {
        // The bot is not recovered to the destination map's own gate but to its safezone map's -
        // mirroring Player.GetSpawnGateOfCurrentMapAsync. Many maps (dungeons, event maps, Icarus,
        // Karutan 2, ...) point somewhere else entirely, so checking the destination itself would
        // both reject safe maps and miss the ones which actually strand a bot.
        var safezoneMap = map.SafezoneMap ?? map;
        var mapId = safezoneMap.GetId();
        if (mapId == Guid.Empty)
        {
            // GetId falls back to Guid.Empty for anything it cannot identify, so caching under it
            // would file every such map under one entry and hand the first map's verdict to all the
            // others - a single blocked one would then reject every map there is.
            return HasWalkableSpawnGateCore(safezoneMap);
        }

        return WalkableSpawnGateCache.GetOrAdd(mapId, _ => HasWalkableSpawnGateCore(safezoneMap));
    }

    /// <summary>
    /// The uncached terrain check behind <see cref="HasWalkableSpawnGate"/>, on an already resolved
    /// safezone map.
    /// </summary>
    /// <param name="safezoneMap">The resolved safezone map.</param>
    /// <returns>True, if the map's spawn gate has a walkable tile.</returns>
    internal static bool HasWalkableSpawnGateCore(GameMapDefinition safezoneMap)
    {
        // The map is usually not loaded when a bot weighs it up, so its GameMap (which would expose
        // Terrain and SafeZoneSpawnGate ready-made) may not exist - and forcing it to load just for
        // this check would be far more expensive than parsing the terrain once.
        var terrain = new GameMapTerrain(safezoneMap);
        return terrain.GetWalkableCoordinate(safezoneMap.GetSafezoneGate(terrain)) is not null;
    }

    /// <summary>
    /// Re-resolves the warp destination map through the bot's own persistence context and assigns that
    /// instance to the character. The warp itself assigns the GLOBAL configuration instance, which the
    /// bot's context does not track - the CurrentMapId foreign key silently never got saved, so a
    /// restarted bot always woke up on its home map and warped all over again (warp burst on restart).
    /// </summary>
    /// <param name="mapDefinition">The destination map definition to persist.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>A task representing the asynchronous persistence operation.</returns>
    internal async ValueTask TryPersistCurrentMapAsync(
        GameMapDefinition mapDefinition,
        CancellationToken cancellationToken = default)
    {
        try
        {
            await this._player.RunPersistenceExclusiveAsync(
                async () =>
                {
                    if (this._player.SelectedCharacter is not { } character)
                    {
                        return;
                    }

                    var ownInstance = await this._player.PersistenceContext
                        .GetByIdAsync<GameMapDefinition>(mapDefinition.GetId(), cancellationToken)
                        .ConfigureAwait(false);
                    if (ownInstance is not null)
                    {
                        character.CurrentMap = ownInstance;
                    }
                },
                cancellationToken).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Expected during bot shutdown; exit quietly without logging a persistence failure.
        }
        catch (Exception ex)
        {
            // Not worth failing the warp over - worst case the map is (as before) not persisted.
            this._player.Logger.LogDebug(ex, "Could not persist current map for bot {Character}.", this._player.Name);
        }
    }

    /// <summary>
    /// Performs the bot's character reset once it is due (reset feature enabled, required level
    /// reached, reset limit not exhausted). The reset is not executed the moment the bot becomes
    /// eligible: a random grace delay (<see cref="MinResetDelay"/>..<see cref="MaxResetDelay"/>) is
    /// rolled first, during which the bot hunts on normally. After the reset, the navigation state is
    /// cleared, so the bot starts its next cycle fresh - re-investing its points (queued by the reset
    /// handler) and heading for a hunting ground that suits it again.
    /// </summary>
    /// <returns>True, if a reset was performed.</returns>
    private async ValueTask<bool> TryResetCharacterAsync()
    {
        if (BotPartyHandler.HasHumanCompanion(this._player))
        {
            // Not in the middle of a hunting session with a player: the reset would wipe the bot's
            // strength and teleport it home, deserting the group. It resets once the party with the
            // human companion ends.
            return false;
        }

        if (BotResetHandler.GetResetConfiguration(this._player.GameContext) is not { } resetConfiguration
            || !BotResetHandler.IsResetDue(this._player, resetConfiguration))
        {
            this._resetDueAtUtc = null;
            return false;
        }

        if (this._resetDueAtUtc is not { } dueAt)
        {
            var delay = MinResetDelay + TimeSpan.FromSeconds(Rand.NextInt(0,
                (int)(MaxResetDelay - MinResetDelay).TotalSeconds + 1));
            this._resetDueAtUtc = DateTime.UtcNow + delay;
            this._player.Logger.LogDebug(
                "Bot {Character} reached the reset level; resetting in {Delay}.",
                this._player.Name,
                delay);
            return false;
        }

        if (DateTime.UtcNow < dueAt)
        {
            return false;
        }

        this._resetDueAtUtc = null;
        var payCosts = this._player.GameContext.FeaturePlugIns.GetPlugIn<BotFeaturePlugIn>(
            )?.Configuration?.BotsPayResetCosts == true;

        // Queued into the MuHelper tick: the reset writes the level/reset/stat attributes, and such
        // mutations must not race the combat handler's recalculations (see PendingBotActions). The
        // queued call re-validates the eligibility itself; if it refuses (e.g. unaffordable costs
        // when BotsPayResetCosts is enabled), the check above re-schedules a fresh grace delay.
        var player = this._player;
        player.PendingBotActions.Enqueue(async () =>
        {
            await BotResetHandler.TryResetAsync(player, resetConfiguration, payCosts).ConfigureAwait(false);
        });

        // Start the next cycle fresh: no stale destination or route, and no warp cooldown - a freshly
        // reset player heads straight back out, and the point pool (queued by the reset handler into
        // the bot's AI tick) is invested before the next evaluation gets this far. Cleared
        // optimistically - if the queued reset refuses, the bot merely re-picks its hunting ground.
        this._hasDestination = false;
        this._travelPath = null;
        this._homingTarget = null;
        this._emptyGroundSince = null;
        this._lastWarpUtc = DateTime.MinValue;
        return true;
    }

    /// <summary>
    /// Warps to the map that offers the strongest monsters this bot can still safely handle, so it
    /// earns the best experience without being slaughtered. It arrives at the destination safezone
    /// and walks out to a hunting ground like a real player.
    /// </summary>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>True, if a warp was performed.</returns>
    private async ValueTask<bool> TryWarpToBetterMapAsync(CancellationToken cancellationToken)
    {
        var botLevel = this.GetBotLevel();
        var plainLevel = (int)(this._player.Attributes?[Stats.Level] ?? 1);

        // Two situations force the bot OFF its current map, bypassing the usual minimum warp level:
        // a map without a single safe monster is hostile territory (aggressive monsters kill the bot
        // while it cannot fight back), and a map the bot could not legally warp to with its plain
        // level is off-limits regardless of its strength - a real character of that level cannot be
        // there, so neither may the bot (e.g. a veteran stranded on a high map after its reset).
        var currentMap = this._player.CurrentMap?.Definition;
        var mapIsHostile = currentMap is not null && this.BestSafeLevel(currentMap) == 0;
        var mapIsIllegal = currentMap is not null
                           && !this.TryGetLegalWarp(currentMap, out _)
                           && currentMap.Number != this._player.SelectedCharacter?.CharacterClass?.HomeMap?.Number;
        var mustEscape = mapIsHostile || mapIsIllegal;

        // A map can pass every check above and still pay the bot nothing: the safe monsters are a rare
        // kind among ones it must refuse, or stronger bots empty the grounds before it arrives. The bot
        // notices the way a player would - it has not landed a hit in minutes - and steps DOWN to easier
        // ground to earn its way back up, instead of walking between hunting grounds forever.
        var mapIsBarren = DateTime.UtcNow - this._player.LastAttackUtc > BarrenMapDuration;

        if ((plainLevel < MinWarpLevel && !mustEscape && !mapIsBarren)
            || DateTime.UtcNow - this._lastWarpUtc < WarpCooldown)
        {
            return false;
        }

        // When escaping, any legal map with something safe to hunt beats staying. The home retreat is
        // the last resort AND the safety valve: a bot which cannot afford a single warp - or is below
        // every warp requirement, as a freshly reset veteran is - would otherwise be stranded on ground
        // that pays it nothing, unable to earn the fare out of it. Walking home is free, like a player
        // taking the long way back, and its home map is a starter ground it can always hunt.
        WarpInfo? fare = null;
        ExitGate targetGate;
        GameMapDefinition? targetMap;
        int targetLevel;
        if ((mapIsBarren && this.TryPickEasierMap(out var easierWarp, out targetMap, out targetLevel))
            || this.TryPickBetterMap(mustEscape, out easierWarp, out targetMap, out targetLevel))
        {
            fare = easierWarp;
            targetGate = easierWarp.Gate!;
        }
        else if ((mustEscape || mapIsBarren)
                 && this.TryGetHomeEscapeGate(out var homeGate, out targetMap, out targetLevel))
        {
            targetGate = homeGate;
        }
        else
        {
            return false;
        }

        await this.TravelToChosenMapAsync(fare, targetGate, targetMap!, targetLevel, botLevel, cancellationToken)
            .ConfigureAwait(false);
        return true;
    }

    /// <summary>
    /// The bot's reset-aware effective level (see <see cref="BotResetHandler.GetEffectiveLevel"/>),
    /// used for hunting decisions (which monsters pay off). Map ACCESS is deliberately not decided
    /// by this - the game gates warps by the plain character level (see <see cref="TryGetLegalWarp"/>),
    /// and the bots must obey the same rule.
    /// </summary>
    private int GetBotLevel() => BotResetHandler.GetEffectiveLevel(this._player);

    /// <summary>
    /// Gets the gate through which the bot may legally warp to the given map, exactly like a player
    /// using the in-game warp window: the map must have an entry in the server's warp list whose level
    /// requirement (class-reduced, see <see cref="CharacterExtensions.GetEffectiveMoveLevelRequirement"/>)
    /// is met by the bot's PLAIN character level. The reset-aware effective level intentionally plays
    /// no role here - a freshly reset veteran cannot warp to high maps either, no matter its strength.
    /// </summary>
    /// <param name="mapDefinition">The target map.</param>
    /// <param name="warp">The warp info, if a legal entry exists.</param>
    /// <returns>True, if the bot may warp to the map.</returns>
    private bool TryGetLegalWarp(GameMapDefinition mapDefinition, [MaybeNullWhen(false)] out WarpInfo warp)
    {
        warp = null;
        if (this._player.SelectedCharacter is not { } character)
        {
            return false;
        }

        var plainLevel = (int)(this._player.Attributes?[Stats.Level] ?? 1);
        warp = this._player.GameContext.Configuration.WarpList
            .Where(w => w.Gate?.Map?.Number == mapDefinition.Number
                        && character.GetEffectiveMoveLevelRequirement(w.LevelRequirement) <= plainLevel)
            .FirstOrDefault();
        return warp is not null;
    }

    /// <summary>
    /// Whether the bot can pay the warp's fare. A bot travels on the same terms as a player - it pays
    /// what the warp costs - so a map it cannot afford is not offered to it in the first place, rather
    /// than chosen and then refused by <see cref="WarpAction"/>.
    /// </summary>
    /// <param name="warp">The warp to pay for.</param>
    private bool CanAffordWarp(WarpInfo warp) => this._player.Money >= warp.Costs;

    /// <summary>
    /// Gets the escape gate to the bot's class hometown, for when it must leave its current map but is
    /// below every warp requirement (e.g. a freshly reset veteran) - the equivalent of a town scroll.
    /// </summary>
    /// <param name="gate">The home map safezone gate.</param>
    /// <param name="mapDefinition">The home map.</param>
    /// <param name="monsterLevel">The level of the strongest safe monster there (informational).</param>
    /// <returns>True, if the bot has a home map it is not already on.</returns>
    private bool TryGetHomeEscapeGate([MaybeNullWhen(false)] out ExitGate gate,
        [MaybeNullWhen(false)] out GameMapDefinition mapDefinition, out int monsterLevel)
    {
        gate = null;
        mapDefinition = null;
        monsterLevel = 0;

        var homeMap = this._player.SelectedCharacter?.CharacterClass?.HomeMap;
        if (homeMap is null
            || homeMap.Number == this._player.CurrentMap?.Definition.Number
            || homeMap.GetSafezoneGate() is not { } safezoneGate)
        {
            return false;
        }

        gate = safezoneGate;
        mapDefinition = homeMap;
        monsterLevel = this.BestSafeLevel(homeMap);
        return true;
    }

    /// <summary>
    /// The lowest monster level that still earns this bot anything: a master-class character at the
    /// game's maximum level gains master experience only from monsters of at least
    /// <c>GameConfiguration.MinimumMonsterLevelForMasterExperience</c> (the experience path grants it
    /// nothing at all below that) and no regular experience either, because it is at the maximum level
    /// already. Hunting below that floor is therefore
    /// not the safe choice for a mastered bot, it is a dead end - so the map and hunting ground choice
    /// look above the floor first. 0 for every other bot, which hunts by safety alone.
    /// </summary>
    private int MasterExperienceFloor()
    {
        var configuration = this._player.GameContext.Configuration;
        if (this._player.SelectedCharacter?.CharacterClass?.IsMasterClass != true
            || (this._player.Attributes?[Stats.Level] ?? 0) < configuration.MaximumLevel)
        {
            return 0;
        }

        return configuration.MinimumMonsterLevelForMasterExperience;
    }

    /// <summary>
    /// The level of the strongest monster on the map which this bot can safely fight (judged by the
    /// monster's real damage against the bot's defense and health, see <see cref="CombatHandler.IsSafeTarget"/>);
    /// 0 if the map has none. The level of the safe monsters remains the measure of a map's experience
    /// value when comparing maps - it just no longer decides what is SAFE. Monsters below
    /// <paramref name="minimumLevel"/> are not counted at all, which lets a mastered bot judge a map by
    /// what it actually earns there (see <see cref="MasterExperienceFloor"/>).
    /// </summary>
    /// <param name="mapDefinition">The map to judge.</param>
    /// <param name="minimumLevel">The lowest monster level worth counting.</param>
    private int BestSafeLevel(GameMapDefinition mapDefinition, int minimumLevel = 0)
    {
        var best = 0;
        foreach (var area in mapDefinition.MonsterSpawns)
        {
            if (!this.IsPermanentMonsterSpawn(area))
            {
                continue;
            }

            var level = GetMonsterLevel(area.MonsterDefinition!);
            if (level >= minimumLevel && level > best && CombatHandler.IsSafeTarget(this._player,
                area.MonsterDefinition!))
            {
                best = level;
            }
        }

        return best;
    }

    /// <summary>
    /// Whether the spawn area holds monsters which actually stand on the map at all times. The event
    /// spawns (golden monsters, the invasion and wave areas) are configured on the regular maps too, but
    /// only exist while their event runs - a bot judging a map by them would travel to hunting grounds
    /// which are empty most of the day, and would think its current map holds far stronger monsters than
    /// it can find there. Same class of mistake as walking to a merchant that is only spawned now and
    /// then, see <see cref="BotShoppingHandler.FindMerchantPosition"/>.
    /// </summary>
    private bool IsPermanentMonsterSpawn(MonsterSpawnArea area)
    {
        return area is { Quantity: > 0, SpawnTrigger: SpawnTrigger.Automatic,
            MonsterDefinition.ObjectKind: NpcObjectKind.Monster };
    }

    /// <summary>
    /// Picks the legally warpable map with the strongest monsters the bot can safely fight among those
    /// EASIER than where it stands now - one step down, not a retreat to the starter map. Used when the
    /// current map pays nothing (see <see cref="BarrenMapDuration"/>): the bot keeps stepping down every
    /// barren stretch until it finds ground it can actually farm, and the regular map choice carries it
    /// back up as its gear and level recover.
    /// </summary>
    /// <param name="warp">The warp info of the chosen map.</param>
    /// <param name="mapDefinition">The chosen map.</param>
    /// <param name="monsterLevel">The level of the strongest safe monster there.</param>
    private bool TryPickEasierMap(out WarpInfo warp, out GameMapDefinition mapDefinition, out int monsterLevel)
    {
        warp = default!;
        mapDefinition = default!;
        monsterLevel = 0;

        var current = this._player.CurrentMap?.Definition;

        // With nothing safe here at all, every huntable map is a step down - the comparison must not
        // rule them all out.
        var currentLevel = current is null ? int.MaxValue : this.BestSafeLevel(current);
        if (currentLevel <= 0)
        {
            currentLevel = int.MaxValue;
        }

        foreach (var candidate in this._player.GameContext.Configuration.Maps)
        {
            if (ReferenceEquals(candidate, current))
            {
                continue;
            }

            var best = this.BestSafeLevel(candidate);
            if (best <= 0 || best >= currentLevel || best <= monsterLevel)
            {
                continue;
            }

            if (!candidate.TryGetRequirementError(this._player, out _)
                && this.TryGetLegalWarp(candidate, out var candidateWarp)
                && this.CanAffordWarp(candidateWarp)
                && HasWalkableSpawnGate(candidate))
            {
                warp = candidateWarp;
                mapDefinition = candidate;
                monsterLevel = best;
            }
        }

        return mapDefinition is not null;
    }

    /// <summary>
    /// Picks the legally warpable map (other than the current one) that offers the strongest monsters the
    /// bot can still safely handle if it is meaningfully better than the current map, with its warp gate.
    /// In escape mode (fleeing a hostile or illegal map) any legal map with something safe to hunt counts,
    /// no matter how it compares to the current one.
    /// </summary>
    private bool TryPickBetterMap(bool escape, out WarpInfo warp, out GameMapDefinition mapDefinition,
        out int monsterLevel)
    {
        // A mastered bot earns nothing below the master-experience floor, so it first looks for a map
        // which pays at all. Only when no map within its reach offers monsters above the floor that it
        // can safely fight does it fall back to hunting by safety alone: standing on a map it cannot
        // survive would not earn it master experience either, and its gear still improves meanwhile.
        var floor = this.MasterExperienceFloor();
        return (floor > 0 && this.TryPickBetterMapCore(escape, floor, out warp, out mapDefinition, out monsterLevel))
               || this.TryPickBetterMapCore(escape, 0, out warp, out mapDefinition, out monsterLevel);
    }

    /// <summary>
    /// Picks the best map (see <see cref="TryPickBetterMap"/>), counting only monsters of at least
    /// <paramref name="minimumMonsterLevel"/>.
    /// </summary>
    private bool TryPickBetterMapCore(bool escape, int minimumMonsterLevel, out WarpInfo warp,
        out GameMapDefinition mapDefinition, out int monsterLevel)
    {
        warp = default!;
        mapDefinition = default!;
        monsterLevel = 0;

        var current = this._player.CurrentMap?.Definition;
        var threshold = 1;
        if (!escape)
        {
            var currentSafeLevel = current is null ? 0 : this.BestSafeLevel(current, minimumMonsterLevel);
            threshold = currentSafeLevel + WarpImprovementMargin;
        }

        var candidates = new List<(WarpInfo Warp, GameMapDefinition Map, int Level)>();
        foreach (var candidate in this._player.GameContext.Configuration.Maps)
        {
            if (ReferenceEquals(candidate, current))
            {
                continue;
            }

            var best = this.BestSafeLevel(candidate, minimumMonsterLevel);
            if (best < threshold || candidate.TryGetRequirementError(this._player, out _))
            {
                continue;
            }

            if (this.TryGetLegalWarp(candidate, out var candidateWarp)
                && this.CanAffordWarp(candidateWarp)
                && HasWalkableSpawnGate(candidate))
            {
                candidates.Add((candidateWarp, candidate, best));
            }
        }

        if (candidates.Count == 0)
        {
            return false;
        }

        // Always taking the single strongest map emptied the world: the maps of a level band differ by a
        // few monster levels, so one of them is every bot's answer, and the rest stand deserted - hundreds
        // of bots on Vulcanus while Tarkan, Karutan and Kanturu, which their level opens, see nobody. The
        // strongest map still wins most of the picks (see BestCandidateShare); the runners-up share the
        // rest, so the population spreads over the maps a player of that band would choose between.
        var ranked = candidates.OrderByDescending(c => c.Level).ToList();
        var picked = ranked[PickByRank(ranked.Count)];
        warp = picked.Warp;
        mapDefinition = picked.Map;
        monsterLevel = picked.Level;
        return true;
    }

    private async ValueTask TravelToChosenMapAsync(
        WarpInfo? fare,
        ExitGate targetGate,
        GameMapDefinition targetMap,
        int targetLevel,
        int botLevel,
        CancellationToken cancellationToken)
    {
        // The barren timer restarts with the move: the new map deserves the same chance to prove itself
        // before it is judged, and without this every following tick would warp again.
        this._player.LastAttackUtc = DateTime.UtcNow;
        this._lastWarpUtc = DateTime.UtcNow;
        this._hasDestination = false;
        this._travelPath = null;
        this._homingTarget = null;
        this._player.Logger.LogDebug(
            "Bot {Character} (level {Level}) warping to map {Map} (monsters ~{MonsterLevel}, fare {Fare} zen).",
            this._player.Name,
            botLevel,
            targetMap!.Name,
            targetLevel,
            fare?.Costs ?? 0);

        if (fare is not null)
        {
            // Through the player action, so the bot pays the fare and passes every check the game makes
            // of a player warping there - including any this navigator does not know about.
            await WarpAction.WarpToAsync(this._player, fare).ConfigureAwait(false);
        }
        else
        {
            await this._player.WarpToAsync(targetGate).ConfigureAwait(false);
        }

        // Where the character ACTUALLY ended up, not where it was sent: the warp action re-checks what
        // the candidate filter checked and may refuse, and remembering a refused trip as a move would
        // reload the bot onto a map it never reached.
        await this.TryPersistCurrentMapAsync(
            this._player.CurrentMap?.Definition ?? targetMap,
            cancellationToken).ConfigureAwait(false);
    }
}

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
using System.Runtime.CompilerServices;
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
    private static readonly ConditionalWeakTable<GameConfiguration, WarpCandidateTable> WarpCandidateCache = new();

    /// <summary>Gets or sets the UTC timestamp of the last cross-map warp (exposed for unit tests).</summary>
    internal DateTime LastWarpUtc
    {
        get => this._lastWarpUtc;
        set => this._lastWarpUtc = value;
    }

    /// <summary>Gets or sets the next UTC timestamp eligible for a warp scan (exposed for unit tests).</summary>
    internal DateTime NextWarpScanUtc
    {
        get => this._nextWarpScanUtc;
        set => this._nextWarpScanUtc = value;
    }

    /// <summary>Gets or builds the cached warp candidate table for the given game configuration.</summary>
    /// <param name="configuration">The game configuration.</param>
    /// <returns>The cached warp candidate table.</returns>
    internal static WarpCandidateTable GetWarpCandidateTable(GameConfiguration configuration)
    {
        return WarpCandidateCache.GetValue(configuration, WarpCandidateTable.Create);
    }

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
    internal async ValueTask<bool> TryResetCharacterAsync()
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

        var nowUtc = this.UtcNow();
        if (this._resetDueAtUtc is not { } dueAt)
        {
            var delay = MinResetDelay + TimeSpan.FromSeconds(Rand.NextInt(0,
                (int)(MaxResetDelay - MinResetDelay).TotalSeconds + 1));
            this._resetDueAtUtc = nowUtc + delay;
            this._player.Logger.LogDebug(
                "Bot {Character} reached the reset level; resetting in {Delay}.",
                this._player.Name,
                delay);
            return false;
        }

        if (nowUtc < dueAt)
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
        this.ResetNavigationState(null);
        this._lastWarpUtc = DateTime.MinValue;
        this.ResetWarpScanBackoff();
        return true;
    }

    /// <summary>
    /// Warps to the map that offers the strongest monsters this bot can still safely handle, so it
    /// earns the best experience without being slaughtered. It arrives at the destination safezone
    /// and walks out to a hunting ground like a real player.
    /// </summary>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>True, if a warp was performed.</returns>
    internal ValueTask<bool> TryWarpToBetterMapAsync(CancellationToken cancellationToken = default)
        => this.TryWarpToBetterMapAsync(this.UtcNow(), cancellationToken);

    /// <summary>
    /// Evaluates whether the bot should warp to a better, easier, or home map at <paramref name="utcNow"/>.
    /// </summary>
    /// <param name="utcNow">The current UTC timestamp.</param>
    /// <returns>True, if a warp was performed.</returns>
    internal ValueTask<bool> TryWarpToBetterMapAsync(DateTime utcNow)
        => this.TryWarpToBetterMapAsync(utcNow, CancellationToken.None);

    /// <summary>
    /// Evaluates whether the bot should warp to a better, easier, or home map at <paramref name="utcNow"/>.
    /// </summary>
    /// <param name="utcNow">The current UTC timestamp.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>True, if a warp was performed.</returns>
    internal async ValueTask<bool> TryWarpToBetterMapAsync(
        DateTime utcNow,
        CancellationToken cancellationToken)
    {
        if (utcNow - this._lastWarpUtc < WarpCooldown)
        {
            return false;
        }

        var currentMap = this._player.CurrentMap?.Definition;
        var plainLevel = (int)(this._player.Attributes?[Stats.Level] ?? 1);
        var mapIsBarren = utcNow - this._player.LastAttackUtc > BarrenMapDuration;
        var defensePvm = this._player.Attributes?[Stats.DefensePvm] ?? 0f;
        var maxHealth = this._player.Attributes?[Stats.MaximumHealth] ?? 0f;

        if (this.ShouldSkipWarpScan(utcNow, currentMap, plainLevel, mapIsBarren, defensePvm, maxHealth))
        {
            return false;
        }

        var table = GetWarpCandidateTable(this._player.GameContext.Configuration);

        // Two situations force the bot OFF its current map, bypassing the usual minimum warp level:
        // a map without a single safe monster is hostile territory (aggressive monsters kill the bot
        // while it cannot fight back), and a map the bot could not legally warp to with its plain
        // level is off-limits regardless of its strength - a real character of that level cannot be
        // there, so neither may the bot (e.g. a veteran stranded on a high map after its reset).
        var mapIsHostile = currentMap is not null && this.BestSafeLevel(table, currentMap) == 0;
        var mapIsIllegal = currentMap is not null
                           && !this.TryGetLegalWarp(table, currentMap, out _)
                           && currentMap.Number != this._player.SelectedCharacter?.CharacterClass?.HomeMap?.Number;
        var mustEscape = mapIsHostile || mapIsIllegal;

        if (plainLevel < MinWarpLevel && !mustEscape && !mapIsBarren)
        {
            this.RecordNoWarpCandidate(utcNow, currentMap, plainLevel, mapIsBarren, defensePvm, maxHealth);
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
        if ((mapIsBarren && this.TryPickEasierMap(table, out var easierWarp, out targetMap, out targetLevel))
            || this.TryPickBetterMap(table, mustEscape, out easierWarp, out targetMap, out targetLevel))
        {
            fare = easierWarp;
            targetGate = easierWarp.Gate!;
        }
        else if ((mustEscape || mapIsBarren)
                 && this.TryGetHomeEscapeGate(table, out var homeGate, out targetMap, out targetLevel))
        {
            targetGate = homeGate;
        }
        else
        {
            this.RecordNoWarpCandidate(utcNow, currentMap, plainLevel, mapIsBarren, defensePvm, maxHealth);
            return false;
        }

        var botLevel = this.GetBotLevel();
        await this.TravelToChosenMapAsync(
            fare, targetGate, targetMap!, targetLevel, botLevel, utcNow, cancellationToken).ConfigureAwait(false);
        return true;
    }

    private bool ShouldSkipWarpScan(
        DateTime utcNow,
        GameMapDefinition? currentMap,
        int plainLevel,
        bool mapIsBarren,
        float defensePvm,
        float maxHealth)
    {
        return utcNow < this._nextWarpScanUtc
               && ReferenceEquals(currentMap, this._lastWarpScanMap)
               && plainLevel == this._lastWarpScanPlainLevel
               && (!mapIsBarren || this._lastWarpScanWasBarren)
               && defensePvm >= this._lastWarpScanDefensePvm
               && maxHealth >= this._lastWarpScanMaxHealth;
    }

    private void RecordNoWarpCandidate(
        DateTime utcNow,
        GameMapDefinition? currentMap,
        int plainLevel,
        bool mapIsBarren,
        float defensePvm,
        float maxHealth)
    {
        this._nextWarpScanUtc = utcNow + WarpNoCandidateBackoff;
        this._lastWarpScanMap = currentMap;
        this._lastWarpScanPlainLevel = plainLevel;
        this._lastWarpScanWasBarren = mapIsBarren;
        this._lastWarpScanDefensePvm = defensePvm;
        this._lastWarpScanMaxHealth = maxHealth;
    }

    private void ResetWarpScanBackoff()
    {
        this._nextWarpScanUtc = DateTime.MinValue;
        this._lastWarpScanMap = null;
        this._lastWarpScanPlainLevel = -1;
        this._lastWarpScanWasBarren = false;
        this._lastWarpScanDefensePvm = 0f;
        this._lastWarpScanMaxHealth = 0f;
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
    internal bool TryGetLegalWarp(GameMapDefinition mapDefinition, [MaybeNullWhen(false)] out WarpInfo warp)
    {
        var table = GetWarpCandidateTable(this._player.GameContext.Configuration);
        return this.TryGetLegalWarp(table, mapDefinition, out warp);
    }

    private bool TryGetLegalWarp(
        WarpCandidateTable table,
        GameMapDefinition mapDefinition,
        [MaybeNullWhen(false)] out WarpInfo warp)
    {
        warp = null;
        if (this._player.SelectedCharacter is not { } character
            || !table.TryGetWarps(mapDefinition.Number, out var warps))
        {
            return false;
        }

        var plainLevel = (int)(this._player.Attributes?[Stats.Level] ?? 1);
        return TryFindLegalWarp(warps, character, plainLevel, out warp);
    }

    private static bool TryFindLegalWarp(
        WarpInfo[] warps,
        Character character,
        int plainLevel,
        [MaybeNullWhen(false)] out WarpInfo warp)
    {
        for (var i = 0; i < warps.Length; i++)
        {
            var candidate = warps[i];
            if (character.GetEffectiveMoveLevelRequirement(candidate.LevelRequirement) <= plainLevel)
            {
                warp = candidate;
                return true;
            }
        }

        warp = null;
        return false;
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
        var table = GetWarpCandidateTable(this._player.GameContext.Configuration);
        return this.TryGetHomeEscapeGate(table, out gate, out mapDefinition, out monsterLevel);
    }

    private bool TryGetHomeEscapeGate(WarpCandidateTable table, [MaybeNullWhen(false)] out ExitGate gate,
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
        monsterLevel = this.BestSafeLevel(table, homeMap);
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
    internal int BestSafeLevel(GameMapDefinition mapDefinition, int minimumLevel = 0)
    {
        var table = GetWarpCandidateTable(this._player.GameContext.Configuration);
        return this.BestSafeLevel(table, mapDefinition, minimumLevel);
    }

    private int BestSafeLevel(WarpCandidateTable table, GameMapDefinition mapDefinition, int minimumLevel = 0)
    {
        if (table.TryGetMapMonsters(mapDefinition, out var monsters))
        {
            return this.BestSafeLevel(monsters, minimumLevel);
        }

        return this.BestSafeLevelUncached(mapDefinition, minimumLevel);
    }

    private int BestSafeLevel(MonsterLevelEntry[] monsters, int minimumLevel)
    {
        for (var i = 0; i < monsters.Length; i++)
        {
            var entry = monsters[i];
            if (entry.Level < minimumLevel)
            {
                break;
            }

            if (CombatHandler.IsSafeTarget(this._player, entry.Monster))
            {
                return entry.Level;
            }
        }

        return 0;
    }

    private int BestSafeLevelUncached(GameMapDefinition mapDefinition, int minimumLevel)
    {
        var best = 0;
        foreach (var area in mapDefinition.MonsterSpawns)
        {
            if (!IsPermanentMonsterSpawn(area))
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
    private static bool IsPermanentMonsterSpawn(MonsterSpawnArea area)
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
    internal bool TryPickEasierMap(out WarpInfo warp, out GameMapDefinition mapDefinition, out int monsterLevel)
    {
        var table = GetWarpCandidateTable(this._player.GameContext.Configuration);
        return this.TryPickEasierMap(table, out warp, out mapDefinition, out monsterLevel);
    }

    private bool TryPickEasierMap(
        WarpCandidateTable table,
        out WarpInfo warp,
        out GameMapDefinition mapDefinition,
        out int monsterLevel)
    {
        warp = default!;
        mapDefinition = default!;
        monsterLevel = 0;

        if (this._player.SelectedCharacter is not { } character)
        {
            return false;
        }

        var plainLevel = (int)(this._player.Attributes?[Stats.Level] ?? 1);
        var current = this._player.CurrentMap?.Definition;

        // With nothing safe here at all, every huntable map is a step down - the comparison must not
        // rule them all out.
        var currentLevel = current is null ? int.MaxValue : this.BestSafeLevel(table, current);
        if (currentLevel <= 0)
        {
            currentLevel = int.MaxValue;
        }

        var warpableMaps = table.WarpableMaps;
        for (var i = 0; i < warpableMaps.Length; i++)
        {
            var entry = warpableMaps[i];
            var candidate = entry.Map;
            if (ReferenceEquals(candidate, current) || entry.MaxMonsterLevel <= monsterLevel)
            {
                continue;
            }

            if (!TryFindLegalWarp(entry.Warps, character, plainLevel, out var candidateWarp)
                || !this.CanAffordWarp(candidateWarp))
            {
                continue;
            }

            var best = this.BestSafeLevel(entry.Monsters, 0);
            if (best <= 0 || best >= currentLevel || best <= monsterLevel)
            {
                continue;
            }

            if (!candidate.TryGetRequirementError(this._player, out _)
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
    internal bool TryPickBetterMap(bool escape, out WarpInfo warp, out GameMapDefinition mapDefinition,
        out int monsterLevel)
    {
        var table = GetWarpCandidateTable(this._player.GameContext.Configuration);
        return this.TryPickBetterMap(table, escape, out warp, out mapDefinition, out monsterLevel);
    }

    private bool TryPickBetterMap(
        WarpCandidateTable table,
        bool escape,
        out WarpInfo warp,
        out GameMapDefinition mapDefinition,
        out int monsterLevel)
    {
        // A mastered bot earns nothing below the master-experience floor, so it first looks for a map
        // which pays at all. Only when no map within its reach offers monsters above the floor that it
        // can safely fight does it fall back to hunting by safety alone: standing on a map it cannot
        // survive would not earn it master experience either, and its gear still improves meanwhile.
        var floor = this.MasterExperienceFloor();
        return (floor > 0 && this.TryPickBetterMapCore(table, escape, floor, out warp, out mapDefinition,
                   out monsterLevel))
               || this.TryPickBetterMapCore(table, escape, 0, out warp, out mapDefinition, out monsterLevel);
    }

    /// <summary>
    /// Picks the best map (see <see cref="TryPickBetterMap"/>), counting only monsters of at least
    /// <paramref name="minimumMonsterLevel"/>.
    /// </summary>
    private bool TryPickBetterMapCore(
        WarpCandidateTable table,
        bool escape,
        int minimumMonsterLevel,
        out WarpInfo warp,
        out GameMapDefinition mapDefinition,
        out int monsterLevel)
    {
        warp = default!;
        mapDefinition = default!;
        monsterLevel = 0;

        if (this._player.SelectedCharacter is not { } character)
        {
            return false;
        }

        var plainLevel = (int)(this._player.Attributes?[Stats.Level] ?? 1);
        var current = this._player.CurrentMap?.Definition;
        var threshold = 1;
        if (!escape)
        {
            var currentSafeLevel = current is null ? 0 : this.BestSafeLevel(table, current, minimumMonsterLevel);
            threshold = currentSafeLevel + WarpImprovementMargin;
        }

        var minRequiredLevel = Math.Max(threshold, minimumMonsterLevel);
        var candidates = this._warpCandidates;
        candidates.Clear();

        var warpableMaps = table.WarpableMaps;
        for (var i = 0; i < warpableMaps.Length; i++)
        {
            var entry = warpableMaps[i];
            var candidate = entry.Map;
            if (ReferenceEquals(candidate, current) || entry.MaxMonsterLevel < minRequiredLevel)
            {
                continue;
            }

            if (!TryFindLegalWarp(entry.Warps, character, plainLevel, out var candidateWarp)
                || !this.CanAffordWarp(candidateWarp))
            {
                continue;
            }

            var best = this.BestSafeLevel(entry.Monsters, minimumMonsterLevel);
            if (best < threshold
                || candidate.TryGetRequirementError(this._player, out _)
                || !HasWalkableSpawnGate(candidate))
            {
                continue;
            }

            candidates.Add((candidateWarp, candidate, best));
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
        SortCandidatesDescendingStable(candidates);
        var picked = candidates[PickByRank(candidates.Count)];
        candidates.Clear();
        warp = picked.Warp;
        mapDefinition = picked.Map;
        monsterLevel = picked.Level;
        return true;
    }

    private static void SortCandidatesDescendingStable(
        List<(WarpInfo Warp, GameMapDefinition Map, int Level)> candidates)
    {
        for (var i = 1; i < candidates.Count; i++)
        {
            var item = candidates[i];
            var j = i - 1;
            while (j >= 0 && candidates[j].Level < item.Level)
            {
                candidates[j + 1] = candidates[j];
                j--;
            }

            candidates[j + 1] = item;
        }
    }

    private async ValueTask TravelToChosenMapAsync(
        WarpInfo? fare,
        ExitGate targetGate,
        GameMapDefinition targetMap,
        int targetLevel,
        int botLevel,
        DateTime utcNow,
        CancellationToken cancellationToken)
    {
        // The barren timer restarts with the move: the new map deserves the same chance to prove itself
        // before it is judged, and without this every following tick would warp again.
        this._player.LastAttackUtc = utcNow;
        this._lastWarpUtc = utcNow;
        this.ResetWarpScanBackoff();
        this.ResetNavigationState(null);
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

    /// <summary>A deduplicated permanent monster paired with its precomputed level.</summary>
    /// <param name="Monster">The monster definition.</param>
    /// <param name="Level">The precomputed monster level.</param>
    internal readonly record struct MonsterLevelEntry(MonsterDefinition Monster, int Level);

    /// <summary>A warpable hunting map with its precomputed monster and warp tables.</summary>
    /// <param name="Map">The map definition.</param>
    /// <param name="Monsters">Deduplicated permanent monsters sorted by level descending.</param>
    /// <param name="Warps">Warp list entries targeting this map in configuration order.</param>
    /// <param name="MaxMonsterLevel">The highest permanent monster level on this map.</param>
    internal readonly record struct WarpableMapEntry(
        GameMapDefinition Map,
        MonsterLevelEntry[] Monsters,
        WarpInfo[] Warps,
        int MaxMonsterLevel);

    /// <summary>
    /// Per-<see cref="GameConfiguration"/> index of deduplicated permanent monsters per map (sorted by
    /// level descending), warp entries by target map number, and pre-filtered warpable hunting maps.
    /// </summary>
    internal sealed class WarpCandidateTable
    {
        private readonly Dictionary<GameMapDefinition, MonsterLevelEntry[]> _monstersByMap;
        private readonly Dictionary<short, WarpInfo[]> _warpsByMapNumber;

        private WarpCandidateTable(
            Dictionary<GameMapDefinition, MonsterLevelEntry[]> monstersByMap,
            Dictionary<short, WarpInfo[]> warpsByMapNumber,
            WarpableMapEntry[] warpableMaps)
        {
            this._monstersByMap = monstersByMap;
            this._warpsByMapNumber = warpsByMapNumber;
            this.WarpableMaps = warpableMaps;
        }

        /// <summary>Gets the pre-filtered warpable maps with at least one permanent monster spawn.</summary>
        public WarpableMapEntry[] WarpableMaps { get; }

        /// <summary>Builds a <see cref="WarpCandidateTable"/> from the given configuration.</summary>
        /// <param name="configuration">The game configuration.</param>
        /// <returns>The constructed table.</returns>
        public static WarpCandidateTable Create(GameConfiguration configuration)
        {
            var warpsByMapNumber = BuildWarpsByMapNumber(configuration.WarpList);
            var monstersByMap = new Dictionary<GameMapDefinition, MonsterLevelEntry[]>(
                configuration.Maps.Count,
                ReferenceEqualityComparer.Instance);
            var warpableMaps = new List<WarpableMapEntry>();

            foreach (var map in configuration.Maps)
            {
                var monsters = BuildMapMonsters(map);
                monstersByMap[map] = monsters;

                if (monsters.Length > 0 && warpsByMapNumber.TryGetValue(map.Number, out var warps))
                {
                    warpableMaps.Add(new WarpableMapEntry(map, monsters, warps, monsters[0].Level));
                }
            }

            return new WarpCandidateTable(monstersByMap, warpsByMapNumber, warpableMaps.ToArray());
        }

        /// <summary>Tries to get the cached permanent monsters for a map.</summary>
        /// <param name="mapDefinition">The map definition.</param>
        /// <param name="monsters">The sorted monster entries, if found.</param>
        /// <returns>True if the map is indexed in this table.</returns>
        public bool TryGetMapMonsters(
            GameMapDefinition mapDefinition,
            [MaybeNullWhen(false)] out MonsterLevelEntry[] monsters)
            => this._monstersByMap.TryGetValue(mapDefinition, out monsters);

        /// <summary>Tries to get the cached warp entries for a target map number.</summary>
        /// <param name="mapNumber">The target map number.</param>
        /// <param name="warps">The warp entries, if found.</param>
        /// <returns>True if the map number has warp entries.</returns>
        public bool TryGetWarps(short mapNumber, [MaybeNullWhen(false)] out WarpInfo[] warps)
            => this._warpsByMapNumber.TryGetValue(mapNumber, out warps);

        private static Dictionary<short, WarpInfo[]> BuildWarpsByMapNumber(ICollection<WarpInfo> warpList)
        {
            var grouped = new Dictionary<short, List<WarpInfo>>();
            foreach (var warp in warpList)
            {
                if (warp.Gate?.Map is not { } targetMap)
                {
                    continue;
                }

                if (!grouped.TryGetValue(targetMap.Number, out var list))
                {
                    list = new List<WarpInfo>();
                    grouped[targetMap.Number] = list;
                }

                list.Add(warp);
            }

            var result = new Dictionary<short, WarpInfo[]>(grouped.Count);
            foreach (var (mapNumber, list) in grouped)
            {
                result[mapNumber] = list.ToArray();
            }

            return result;
        }

        private static MonsterLevelEntry[] BuildMapMonsters(GameMapDefinition map)
        {
            var seen = new HashSet<MonsterDefinition>(ReferenceEqualityComparer.Instance);
            var entries = new List<MonsterLevelEntry>();

            foreach (var area in map.MonsterSpawns)
            {
                if (!IsPermanentMonsterSpawn(area))
                {
                    continue;
                }

                var monster = area.MonsterDefinition!;
                if (!seen.Add(monster))
                {
                    continue;
                }

                var level = GetMonsterLevel(monster);
                if (level > 0)
                {
                    entries.Add(new MonsterLevelEntry(monster, level));
                }
            }

            if (entries.Count == 0)
            {
                return Array.Empty<MonsterLevelEntry>();
            }

            entries.Sort(static (left, right) => right.Level.CompareTo(left.Level));
            return entries.ToArray();
        }
    }
}

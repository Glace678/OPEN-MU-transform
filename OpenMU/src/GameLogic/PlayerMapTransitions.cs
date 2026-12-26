// <copyright file="PlayerMapTransitions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// The map transitions of a <see cref="Player"/>: teleporting, warping, respawning, and the
/// epoch-guarded handshake with the game client which loads the new map.
/// </summary>
internal sealed class PlayerMapTransitions
{
    /// <summary>
    /// Maximum number of cross-frame safezone recovery warps permitted within one warp chain before
    /// falling back to a deterministic walkable coordinate on the current map.
    /// </summary>
    internal const int MaxBlockedSpawnRecoveryHops = 1;

    private static readonly TimeSpan TeleportVanishDelay = TimeSpan.FromMilliseconds(300);
    private static readonly TimeSpan TeleportReappearDelay = TimeSpan.FromMilliseconds(1500);

    private readonly Player _player;
    private readonly PlayerMovement _movement;
    private readonly PlayerSummon _summon;
    private readonly object _teleportStateLock = new();
    private readonly SemaphoreSlim _transitionGate = new(1, 1);

    private long _teleportGeneration;
    private CancellationTokenSource? _teleportCts;
    private long _transitionEpoch;
    private long _pendingAckEpoch;
    private bool _pendingMapChangeAck;
    private bool _hasCompletedInitialEntry;
    private GameMapDefinition? _pendingTargetMap;
    private GameMap? _reservedSameMapRespawn;
    private int _blockedSpawnRecoveryHops;
    private bool _initiatingRecoveryWarp;
    private Origin? _origin;

    /// <summary>
    /// Initializes a new instance of the <see cref="PlayerMapTransitions"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="movement">The movement of the player.</param>
    /// <param name="summon">The summon of the player.</param>
    public PlayerMapTransitions(Player player, PlayerMovement movement, PlayerSummon summon)
    {
        this._player = player;
        this._movement = movement;
        this._summon = summon;
    }

    /// <summary>
    /// Gets the current monotonic map-transition handshake epoch.
    /// </summary>
    internal long CurrentTransitionEpoch => Volatile.Read(ref this._transitionEpoch);

    /// <summary>
    /// Teleports the player to the specified target with the specified skill animation while keeping
    /// <see cref="Player.Position"/> synchronized with the map spatial buckets throughout the delay window.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="teleportSkill">The teleport skill.</param>
    public async Task TeleportAsync(Point target, Skill teleportSkill)
    {
        if (!this.TryBeginInMapTeleport(out var originMap, out var generation, out var teleportToken))
        {
            return;
        }

        var player = this._player;
        try
        {
            await (player.SkillCancelTokenSource?.CancelAsync() ?? Task.CompletedTask).ConfigureAwait(false);
            await this._movement.StopWalkingAsync().ConfigureAwait(false);
            await this._movement.ResetMovementStateAsync().ConfigureAwait(false);

            await player.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(
                p => p.ShowSkillAnimationAsync(player, player, teleportSkill, true),
                true).ConfigureAwait(false);

            await Task.Delay(TeleportVanishDelay, player.TimeProvider, teleportToken).ConfigureAwait(false);
            if (!this.IsTeleportStillValid(generation, originMap))
            {
                return;
            }

            await player.ForEachWorldObserverAsync<IObjectsOutOfScopePlugIn>(
                p => p.ObjectsOutOfScopeAsync(player.GetAsEnumerable()),
                false).ConfigureAwait(false);

            await Task.Delay(TeleportReappearDelay, player.TimeProvider, teleportToken).ConfigureAwait(false);
            await this.TryCommitInMapTeleportAsync(generation, originMap, target).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Teleport superseded or cancelled by death, disconnect, or map transition.
        }
        catch (Exception e)
        {
            player.Logger.LogWarning(e, "Error during teleport");
        }
        finally
        {
            this.EndTeleportGeneration(generation);
        }
    }

    /// <summary>
    /// Teleports the player to the specified target map and point.
    /// </summary>
    /// <param name="targetMap">The target map for teleportation.</param>
    /// <param name="targetPoint">The target coordinate in the target map.</param>
    public async Task TeleportToMapAsync(GameMap targetMap, Point targetPoint)
    {
        var player = this._player;
        long generation;
        lock (this._teleportStateLock)
        {
            if (!player.IsAlive || player.IsTeleporting)
            {
                return;
            }

            player.IsTeleporting = true;
            generation = ++this._teleportGeneration;
            this.ReplaceTeleportCancellationLocked(createNew: false);
        }

        try
        {
            await (player.SkillCancelTokenSource?.CancelAsync() ?? Task.CompletedTask).ConfigureAwait(false);
            await this._movement.StopWalkingAsync().ConfigureAwait(false);
            await player.ForEachWorldObserverAsync<IObjectsOutOfScopePlugIn>(
                p => p.ObjectsOutOfScopeAsync(player.GetAsEnumerable()),
                false).ConfigureAwait(false);

            if (Volatile.Read(ref this._teleportGeneration) == generation && player.IsAlive)
            {
                ExitGate tempGate = new()
                {
                    Map = targetMap.Definition,
                    X1 = targetPoint.X,
                    X2 = targetPoint.X,
                    Y1 = targetPoint.Y,
                    Y2 = targetPoint.Y,
                };
                await this.WarpToAsync(tempGate).ConfigureAwait(false);
            }
        }
        catch (Exception e)
        {
            player.Logger.LogWarning(e, "Error during teleport");
        }
        finally
        {
            this.EndTeleportGeneration(generation);
        }
    }

    /// <summary>
    /// Moves the player to the specified gate.
    /// </summary>
    /// <param name="gate">The gate to which the player should be moved.</param>
    public async ValueTask WarpToAsync(ExitGate gate)
    {
        _ = await this.TryWarpToAsync(gate).ConfigureAwait(false);
    }

    /// <summary>
    /// Tries to move the player to the specified gate, advancing to <see cref="PlayerState.ChangingMap"/>
    /// before detaching from the current map so rejected or cancelled warps never leave a torn state.
    /// </summary>
    /// <param name="gate">The gate to which the player should be moved.</param>
    /// <returns><c>True</c>, if the warp succeeded; otherwise, <c>false</c>.</returns>
    public async ValueTask<bool> TryWarpToAsync(ExitGate gate)
    {
        var pending = await this.RunSerializedTransitionAsync(() => this.PrepareWarpCoreAsync(gate))
            .ConfigureAwait(false);
        if (!pending.Started)
        {
            return false;
        }

        return await this.DeliverMapChangeAsync(pending).ConfigureAwait(false);
    }

    /// <summary>
    /// Moves the player to its spawn gate, usually the safe zone of the current map.
    /// </summary>
    public async ValueTask WarpToSafezoneAsync()
    {
        await this.WarpToAsync(await this.GetSpawnGateOfCurrentMapAsync().ConfigureAwait(false)).ConfigureAwait(false);
    }

    /// <summary>
    /// Respawns the player at the specified gate.
    /// </summary>
    /// <param name="gate">The gate at which the player should be respawned.</param>
    public async ValueTask RespawnAtAsync(ExitGate gate)
    {
        var pending = await this.RunSerializedTransitionAsync(() => this.RespawnAtCoreAsync(gate))
            .ConfigureAwait(false);
        if (pending.View is not null)
        {
            await pending.View.MapChangeAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Signals that the game client of the player is ready after a map change (`F3 12` packet).
    /// </summary>
    public async ValueTask ClientReadyAfterMapChangeAsync()
    {
        var recovery = await this.RunSerializedTransitionAsync(() => this.ClientReadyAfterMapChangeCoreAsync())
            .ConfigureAwait(false);
        if (recovery.Started)
        {
            _ = await this.DeliverMapChangeAsync(recovery).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Removes the player from its current map, e.g. when it leaves the game.
    /// </summary>
    public ValueTask RemoveFromCurrentMapAsync()
        => this.RunSerializedTransitionAsync(() => this.RemoveFromCurrentMapCoreAsync());

    /// <summary>
    /// Gets the gate at which the player is spawned.
    /// </summary>
    /// <returns>The spawn gate.</returns>
    public async ValueTask<ExitGate> GetSpawnGateOfCurrentMapAsync()
    {
        var map = this._player.CurrentMap
                  ?? throw new InvalidOperationException("CurrentMap is not set. Can't determine spawn gate.");
        var gate = await this.TrySelectSpawnGateAsync(map).ConfigureAwait(false);
        var definition = map.Definition.SafezoneMap ?? map.Definition;
        return gate ?? throw new InvalidOperationException($"Game map {definition} has no spawn gate.");
    }

    /// <summary>Accepts the in-process offline acknowledgement through the serialized transition path.</summary>
    /// <returns>The completed landing operation.</returns>
    internal ValueTask AcknowledgeOfflineWarpAsync() => this.ClientReadyAfterMapChangeAsync();

    /// <summary>
    /// Places the player (and its summon) at the specified gate.
    /// </summary>
    /// <param name="gate">The gate.</param>
    internal async ValueTask PlaceAtGateAsync(ExitGate gate)
    {
        var player = this._player;
        var spawnPoint = gate.GetRandomPoint();
        var campaignTownGate = SoloTides.IsEnabled(player.GameContext.Configuration)
            && (gate.IsSpawnGate || player.GameContext.Configuration.WarpList.Any(w => ReferenceEquals(w.Gate, gate)));
        if ((this._initiatingRecoveryWarp || campaignTownGate)
            && gate.Map is { } definition
            && await player.GameContext.GetMapAsync(definition.Number.ToUnsigned())
                .ConfigureAwait(false) is { } targetMap
            && !targetMap.Terrain.WalkMap[spawnPoint.X, spawnPoint.Y])
        {
            spawnPoint = targetMap.Terrain.GetWalkableCoordinate(gate)
                         ?? targetMap.Terrain.GetWalkableCoordinate(targetMap.SafeZoneSpawnGate)
                         ?? targetMap.Terrain.AnyWalkableCoordinate
                         ?? FindNearestWalkableTile(targetMap.Terrain, spawnPoint)
                         ?? spawnPoint;
        }

        player.SelectedCharacter!.PositionX = spawnPoint.X;
        player.SelectedCharacter.PositionY = spawnPoint.Y;
        player.SelectedCharacter.CurrentMap = gate.Map;
        player.Rotation = gate.Direction;

        await this._movement.ResetMovementStateAsync().ConfigureAwait(false);
        this._summon.PlaceAtGate(gate);
    }

    /// <summary>
    /// Runs an asynchronous map-transition or summon-lifecycle operation serialized by the transition gate.
    /// </summary>
    /// <param name="work">The operation to run under the transition gate.</param>
    internal async ValueTask RunSerializedTransitionAsync(Func<ValueTask> work)
    {
        await this._transitionGate.WaitAsync().ConfigureAwait(false);
        try
        {
            await work().ConfigureAwait(false);
        }
        finally
        {
            this._transitionGate.Release();
        }
    }

    private static Point? FindNearestWalkableTile(GameMapTerrain terrain, Point origin)
    {
        var width = terrain.WalkMap.GetLength(0);
        var height = terrain.WalkMap.GetLength(1);
        Point? best = null;
        var bestDistSq = int.MaxValue;

        for (var x = 0; x < width; x++)
        {
            for (var y = 0; y < height; y++)
            {
                if (!terrain.WalkMap[x, y])
                {
                    continue;
                }

                var dx = x - origin.X;
                var dy = y - origin.Y;
                var distSq = (dx * dx) + (dy * dy);
                if (distSq < bestDistSq)
                {
                    bestDistSq = distSq;
                    best = new Point((byte)x, (byte)y);
                }
            }
        }

        return best;
    }

    private async ValueTask<ExitGate?> TrySelectSpawnGateAsync(GameMap currentMap)
    {
        var player = this._player;
        if (player.GameContext.PlugInManager.GetPlugInPoint<IPlayerSpawnGateSelectionPlugIn>() is { } plugInPoint)
        {
            var args = new SpawnGateSelectionArgs();
            await plugInPoint.SelectSpawnGateAsync(player, args).ConfigureAwait(false);
            if (args.Gate is { } selectedGate)
            {
                return selectedGate;
            }
        }

        var definition = currentMap.Definition.SafezoneMap ?? currentMap.Definition;
        var target = await player.GameContext.GetMapAsync(definition.Number.ToUnsigned(), false).ConfigureAwait(false);
        return target?.SafeZoneSpawnGate ?? definition.GetSafezoneGate();
    }

    private bool TryBeginInMapTeleport(
        out GameMap originMap,
        out long generation,
        out CancellationToken cancellationToken)
    {
        var player = this._player;
        lock (this._teleportStateLock)
        {
            if (!player.IsAlive || player.IsTeleporting || player.CurrentMap is null)
            {
                originMap = null!;
                generation = 0;
                cancellationToken = CancellationToken.None;
                return false;
            }

            originMap = player.CurrentMap;
            player.IsTeleporting = true;
            generation = ++this._teleportGeneration;
            var cts = this.ReplaceTeleportCancellationLocked(createNew: true)!;
            cancellationToken = cts.Token;
            return true;
        }
    }

    private bool IsTeleportStillValid(long generation, GameMap originMap)
    {
        var player = this._player;
        return Volatile.Read(ref this._teleportGeneration) == generation
               && player.IsAlive
               && player.CurrentMap == originMap;
    }

    private async ValueTask TryCommitInMapTeleportAsync(long generation, GameMap originMap, Point target)
    {
        var player = this._player;
        lock (this._teleportStateLock)
        {
            if (this._teleportGeneration != generation || !player.IsAlive || player.CurrentMap != originMap)
            {
                return;
            }

            // Target-bucket observers must see an active actor when the move commits.
            player.IsTeleporting = false;
        }

        await this._movement.MoveOnMapAsync(originMap, target, MoveType.Teleport).ConfigureAwait(false);
        if (Volatile.Read(ref this._teleportGeneration) == generation
            && player.IsAlive
            && player.CurrentMap == originMap)
        {
            await player.InvokeViewPlugInAsync<ITeleportPlugIn>(p => p.ShowTeleportedAsync()).ConfigureAwait(false);
        }
    }

    private void EndTeleportGeneration(long generation)
    {
        lock (this._teleportStateLock)
        {
            if (this._teleportGeneration == generation)
            {
                this._player.IsTeleporting = false;
                this.ReplaceTeleportCancellationLocked(createNew: false);
            }
        }
    }

    private CancellationTokenSource? ReplaceTeleportCancellationLocked(bool createNew)
    {
        if (this._teleportCts is { } previous)
        {
            this._teleportCts = null;
            try
            {
                previous.Cancel();
            }
            catch (ObjectDisposedException)
            {
                // Ignore if already disposed.
            }

            previous.Dispose();
        }

        if (!createNew)
        {
            return null;
        }

        this._teleportCts = new CancellationTokenSource();
        return this._teleportCts;
    }

    private async ValueTask<T> RunSerializedTransitionAsync<T>(Func<ValueTask<T>> action)
    {
        await this._transitionGate.WaitAsync().ConfigureAwait(false);
        try
        {
            return await action().ConfigureAwait(false);
        }
        finally
        {
            this._transitionGate.Release();
        }
    }

    private async ValueTask<PendingMapChange> PrepareWarpCoreAsync(ExitGate gate)
    {
        var player = this._player;
        if (player.SelectedCharacter is null || gate.Map is null)
        {
            return default;
        }

        var destination = await this.ResolveTargetMapAsync(gate.Map).ConfigureAwait(false);
        if (destination?.Terrain.AnyWalkableCoordinate is null)
        {
            // Reject an unusable target before releasing the origin ID, AOI subscriptions or landing coordinates.
            return default;
        }

        var isDisconnected = player.PlayerState.CurrentState.IsDisconnectedOrFinished();
        if (!isDisconnected
            && player.PlayerState.CurrentState != GameLogic.PlayerState.ChangingMap
            && !await player.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.ChangingMap).ConfigureAwait(false))
        {
            return default;
        }

        if (!this._initiatingRecoveryWarp)
        {
            this._blockedSpawnRecoveryHops = 0;
        }

        await this.ReleaseIncompatibleRespawnReservationAsync(gate.Map).ConfigureAwait(false);
        var isRespawnOnSameMap = object.Equals(player.CurrentMap?.Definition, gate.Map);
        this._origin = player.CurrentMap is { } current
            ? new Origin(current, player.Position, player.Rotation)
            : null;

        try
        {
            await this.TryRemoveFromCurrentMapAsync(isRespawnOnSameMap).ConfigureAwait(false);
            await this.PlaceAtGateAsync(gate).ConfigureAwait(false);
            player.CurrentMap = null;
            var epoch = this.ArmPendingMapChangeHandshake(gate.Map);
            var view = !isDisconnected && !player.PlayerState.CurrentState.IsDisconnectedOrFinished()
                ? player.ViewPlugIns.GetPlugIn<IMapChangePlugIn>()
                : null;
            return new PendingMapChange(true, view, epoch);
        }
        catch (Exception ex)
        {
            await this.RestoreOriginAsync().ConfigureAwait(false);
            player.Logger.LogWarning(ex, "Map change failed; restored the origin for {Player}.", player);
            return default;
        }
    }

    private async ValueTask<bool> DeliverMapChangeAsync(PendingMapChange pending)
    {
        if (pending.View is null)
        {
            return true;
        }

        try
        {
            await pending.View.MapChangeAsync().ConfigureAwait(false);
            return true;
        }
        catch (Exception ex)
        {
            await this.RunSerializedTransitionAsync(() => this.RestoreOriginIfEpochAsync(pending.Epoch))
                .ConfigureAwait(false);
            this._player.Logger.LogWarning(ex, "Map change failed; restored the origin for {Player}.", this._player);
            return false;
        }
    }

    private ValueTask RestoreOriginIfEpochAsync(long expectedEpoch)
        => this._pendingMapChangeAck && this._pendingAckEpoch == expectedEpoch
            ? this.RestoreOriginAsync()
            : ValueTask.CompletedTask;

    private async ValueTask RestoreOriginAsync()
    {
        var player = this._player;
        var origin = this._origin;
        this._origin = null;
        this._pendingMapChangeAck = false;
        this._pendingTargetMap = null;
        this._blockedSpawnRecoveryHops = 0;
        if (origin is null)
        {
            return;
        }

        if (this.IsInTeardownOrLoggedOut())
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return;
        }

        if (player.CurrentMap is { } partial && partial != origin.Map)
        {
            await partial.RemoveAsync(player).ConfigureAwait(false);
            player.CurrentMap = null;
        }

        await this.ReleaseIncompatibleRespawnReservationAsync(origin.Map.Definition).ConfigureAwait(false);
        await this._movement.ResetMovementStateAsync().ConfigureAwait(false);
        if (player.SelectedCharacter is not { } character
            || !await this.TryEnsureEnteredWorldOnMapAsync(
                origin.Map,
                () =>
                {
                    this.ConsumeRespawnReservation(origin.Map);
                    character.CurrentMap = origin.Map.Definition;
                    character.PositionX = origin.Position.X;
                    character.PositionY = origin.Position.Y;
                    player.Rotation = origin.Rotation;
                }).ConfigureAwait(false))
        {
            player.CurrentMap = null;
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return;
        }

        player.IsAlive = true;
        await origin.Map.AddAsync(player).ConfigureAwait(false);
        await this._summon.AddToMapAsync(origin.Map).ConfigureAwait(false);
    }

    private async ValueTask<PendingMapChange> RespawnAtCoreAsync(ExitGate gate)
    {
        var player = this._player;
        if (this.IsInTeardownOrLoggedOut())
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        if (gate.Map is not null)
        {
            this._blockedSpawnRecoveryHops = 0;
            await this.ReleaseIncompatibleRespawnReservationAsync(gate.Map).ConfigureAwait(false);
        }

        var isRespawnOnSameMap = object.Equals(player.CurrentMap?.Definition, gate.Map);
        if (!await this.TryRemoveFromCurrentMapAsync(isRespawnOnSameMap).ConfigureAwait(false))
        {
            return default;
        }

        if (this.IsInTeardownOrLoggedOut() || player.SelectedCharacter is not { } selectedCharacter)
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        selectedCharacter.ThrowNotInitializedProperty(
            selectedCharacter.CurrentMap is null,
            nameof(selectedCharacter.CurrentMap));
        await this.PlaceAtGateAsync(gate).ConfigureAwait(false);
        player.ClearRespawnAfterDeathToken();

        if (this.IsInTeardownOrLoggedOut())
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        if (player.ViewPlugIns.GetPlugIn<IRespawnAfterDeathPlugIn>() is { } respawnPlugIn)
        {
            await this.CompleteDirectRespawnAsync(respawnPlugIn).ConfigureAwait(false);
            return default;
        }

        player.CurrentMap = null;
        if (player.PlayerState.CurrentState != GameLogic.PlayerState.ChangingMap
            && !await player.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.ChangingMap).ConfigureAwait(false))
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        var epoch = this.ArmPendingMapChangeHandshake(player.SelectedCharacter!.CurrentMap!);
        var view = !this.IsInTeardownOrLoggedOut()
            ? player.ViewPlugIns.GetPlugIn<IMapChangePlugIn>()
            : null;
        return new PendingMapChange(true, view, epoch);
    }

    private async ValueTask CompleteDirectRespawnAsync(IRespawnAfterDeathPlugIn respawnPlugIn)
    {
        var player = this._player;
        Interlocked.Increment(ref this._transitionEpoch);
        this._pendingMapChangeAck = false;
        this._pendingTargetMap = null;
        this._hasCompletedInitialEntry = true;

        if (this.IsInTeardownOrLoggedOut() || player.SelectedCharacter?.CurrentMap is not { } targetMapDefinition)
        {
            player.CurrentMap = null;
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return;
        }

        var targetMap = await player.GameContext
            .GetMapAsync(targetMapDefinition.Number.ToUnsigned())
            .ConfigureAwait(false)
            ?? throw new InvalidOperationException("Current map not found.");
        if (this.IsInTeardownOrLoggedOut())
        {
            player.CurrentMap = null;
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return;
        }

        await respawnPlugIn.RespawnAsync().ConfigureAwait(false);
        if (!await this.TryEnsureEnteredWorldOnMapAsync(
            targetMap,
            () => this.ConsumeRespawnReservation(targetMap)).ConfigureAwait(false))
        {
            player.CurrentMap = null;
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return;
        }

        player.IsAlive = true;
        await targetMap.AddAsync(player).ConfigureAwait(false);
    }

    private async ValueTask<PendingMapChange> ClientReadyAfterMapChangeCoreAsync()
    {
        var player = this._player;
        var allowCharacterSelection = !this._hasCompletedInitialEntry;
        if (this.IsInTeardownOrLoggedOut(allowCharacterSelection)
            || player.SelectedCharacter is not { } selectedCharacter)
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        selectedCharacter.ThrowNotInitializedProperty(
            selectedCharacter.CurrentMap is null,
            nameof(selectedCharacter.CurrentMap));

        if (player.CurrentMap is not null)
        {
            player.Logger.LogWarning(
                "Ignoring client-ready packet: player {0} is already on map {1}.",
                player,
                player.CurrentMap);
            return default;
        }

        if (this._hasCompletedInitialEntry && !this._pendingMapChangeAck)
        {
            player.Logger.LogWarning(
                "Ignoring stale or uninvited client-ready packet for player {0} (epoch {1}).",
                player,
                this.CurrentTransitionEpoch);
            return default;
        }

        var expectedEpoch = this._pendingAckEpoch;
        var mapDefinition = this._pendingTargetMap ?? player.SelectedCharacter.CurrentMap;
        var resolvedMap = await this.ResolveTargetMapAsync(mapDefinition!).ConfigureAwait(false);
        if (this.IsInTeardownOrLoggedOut(allowCharacterSelection))
        {
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        if (resolvedMap is null)
        {
            await this.RestoreOriginAsync().ConfigureAwait(false);
            return default;
        }

        if (player.CurrentMap is not null
            || (this._hasCompletedInitialEntry
                && (!this._pendingMapChangeAck || this._pendingAckEpoch != expectedEpoch)))
        {
            return default;
        }

        try
        {
            var recovery = await this.LandAsync(resolvedMap).ConfigureAwait(false);
            if (!this._pendingMapChangeAck)
            {
                this._origin = null;
            }

            return recovery;
        }
        catch
        {
            await this.RestoreOriginAsync().ConfigureAwait(false);
            throw;
        }
    }

    private async ValueTask<PendingMapChange> LandAsync(GameMap resolvedMap)
    {
        var player = this._player;
        var allowCharacterSelection = !this._hasCompletedInitialEntry;
        if (player.SelectedCharacter is null
            || !await this.TryEnsureEnteredWorldOnMapAsync(
                resolvedMap,
                () =>
                {
                    this._hasCompletedInitialEntry = true;
                    this._pendingMapChangeAck = false;
                    this._pendingTargetMap = null;
                    this.ConsumeRespawnReservation(resolvedMap);
                },
                allowCharacterSelection).ConfigureAwait(false)
            || player.SelectedCharacter is not { } selected)
        {
            player.CurrentMap = null;
            this._pendingMapChangeAck = false;
            this._pendingTargetMap = null;
            await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
            return default;
        }

        player.IsAlive = true;
        await resolvedMap.AddAsync(player).ConfigureAwait(false);

        var posX = selected.PositionX;
        var posY = selected.PositionY;
        if (!resolvedMap.Terrain.WalkMap[posX, posY])
        {
            var recovery = await this.RecoverFromBlockedSpawnAsync().ConfigureAwait(false);
            if (recovery.Started)
            {
                return recovery;
            }
        }
        else
        {
            this._blockedSpawnRecoveryHops = 0;
        }

        await this._summon.AddToMapAsync(resolvedMap).ConfigureAwait(false);
        return default;
    }

    private bool IsInTeardownOrLoggedOut(bool allowCharacterSelection = false)
    {
        var player = this._player;
        var state = player.PlayerState.CurrentState;
        return player.SelectedCharacter is null
               || state.IsDisconnectedOrFinished()
               || state == GameLogic.PlayerState.Authenticated
               || (!allowCharacterSelection && state == GameLogic.PlayerState.CharacterSelection);
    }

    private async ValueTask<bool> TryEnsureEnteredWorldOnMapAsync(
        GameMap targetMap,
        Action? beforeStateChanged = null,
        bool allowCharacterSelection = false)
    {
        var player = this._player;
        if (this.IsInTeardownOrLoggedOut(allowCharacterSelection))
        {
            return false;
        }

        if (player.PlayerState.CurrentState == GameLogic.PlayerState.EnteredWorld)
        {
            beforeStateChanged?.Invoke();
            player.CurrentMap = targetMap;
            return true;
        }

        // Bind CurrentMap after StateChanges approves EnteredWorld and before StateChanged fires,
        // so listeners such as HappyHourPlugIn and CastleSiegePlugIn see the landed map while
        // rejected or disconnected transitions never leave a ghost map assignment.
        var entered = false;
        await using (var stateChange = await player.PlayerState
            .TryBeginAdvanceToAsync(GameLogic.PlayerState.EnteredWorld).ConfigureAwait(false))
        {
            if (!stateChange.Allowed || this.IsInTeardownOrLoggedOut(allowCharacterSelection))
            {
                stateChange.Allowed = false;
                return false;
            }

            beforeStateChanged?.Invoke();
            player.CurrentMap = targetMap;
            entered = true;
        }

        if (!entered || this.IsInTeardownOrLoggedOut())
        {
            player.CurrentMap = null;
            return false;
        }

        return true;
    }

    private async ValueTask<GameMap?> ResolveTargetMapAsync(GameMapDefinition mapDefinition)
    {
        if (this._player.CurrentMiniGame is { } currentMiniGame
            && object.Equals(currentMiniGame.Map.Definition, mapDefinition))
        {
            return currentMiniGame.Map;
        }

        return await this._player.GameContext
            .GetMapAsync(mapDefinition.Number.ToUnsigned())
            .ConfigureAwait(false);
    }

    private long ArmPendingMapChangeHandshake(GameMapDefinition targetMap)
    {
        var epoch = Interlocked.Increment(ref this._transitionEpoch);
        this._pendingAckEpoch = epoch;
        this._pendingMapChangeAck = true;
        this._pendingTargetMap = targetMap;
        return epoch;
    }

    private async ValueTask RemoveFromCurrentMapCoreAsync()
    {
        var player = this._player;
        Interlocked.Increment(ref this._transitionEpoch);
        this._origin = null;
        this._hasCompletedInitialEntry = false;
        this._pendingMapChangeAck = false;
        this._pendingTargetMap = null;
        this._blockedSpawnRecoveryHops = 0;

        lock (this._teleportStateLock)
        {
            this._teleportGeneration++;
            player.IsTeleporting = false;
            this.ReplaceTeleportCancellationLocked(createNew: false);
        }

        if (player.CurrentMap is { } map)
        {
            if (ReferenceEquals(this._reservedSameMapRespawn, map))
            {
                this._reservedSameMapRespawn = null;
            }

            await map.RemoveAsync(player).ConfigureAwait(false);
            player.SetCurrentMapSilently(null);
        }
        else
        {
            player.DisposeCurrentMapPowerUps();
        }

        await this.ReleaseRespawnReservationAsync().ConfigureAwait(false);
    }

    private async ValueTask ReleaseRespawnReservationAsync()
    {
        if (this._reservedSameMapRespawn is { } reservedMap)
        {
            this._reservedSameMapRespawn = null;
            await reservedMap.RemoveAsync(this._player).ConfigureAwait(false);
        }
    }

    private async ValueTask ReleaseIncompatibleRespawnReservationAsync(GameMapDefinition nextTarget)
    {
        if (this._reservedSameMapRespawn is { } reservedMap
            && !object.Equals(reservedMap.Definition, nextTarget))
        {
            this._reservedSameMapRespawn = null;
            await reservedMap.RemoveAsync(this._player).ConfigureAwait(false);
        }
    }

    private void ConsumeRespawnReservation(GameMap landedMap)
    {
        if (ReferenceEquals(this._reservedSameMapRespawn, landedMap))
        {
            this._reservedSameMapRespawn = null;
        }
    }

    private async ValueTask<bool> TryRemoveFromCurrentMapAsync(bool willRespawnOnSameMap)
    {
        var player = this._player;
        var currentMap = player.CurrentMap;
        if (currentMap is null)
        {
            return !this.IsInTeardownOrLoggedOut();
        }

        if (willRespawnOnSameMap)
        {
            await currentMap.InitRespawnAsync(player).ConfigureAwait(false);
            this._reservedSameMapRespawn = currentMap;
        }
        else
        {
            if (ReferenceEquals(this._reservedSameMapRespawn, currentMap))
            {
                this._reservedSameMapRespawn = null;
            }

            await currentMap.RemoveAsync(player).ConfigureAwait(false);
        }

        player.IsAlive = false;
        lock (this._teleportStateLock)
        {
            this._teleportGeneration++;
            player.IsTeleporting = false;
            this.ReplaceTeleportCancellationLocked(createNew: false);
        }

        await this._movement.StopWalkingAsync().ConfigureAwait(false);
        await player.ClearObservingObjectsListAsync().ConfigureAwait(false);
        await this._summon.RemoveFromMapAsync(currentMap).ConfigureAwait(false);
        return true;
    }

    private async ValueTask<PendingMapChange> RecoverFromBlockedSpawnAsync()
    {
        var player = this._player;
        var map = player.CurrentMap;
        if (map is null)
        {
            return default;
        }

        if (this._blockedSpawnRecoveryHops < MaxBlockedSpawnRecoveryHops)
        {
            this._blockedSpawnRecoveryHops++;
            this._initiatingRecoveryWarp = true;
            try
            {
                var safeGate = await this.TrySelectSpawnGateAsync(map).ConfigureAwait(false);
                if (safeGate is not null)
                {
                    var recovery = await this.PrepareWarpCoreAsync(safeGate).ConfigureAwait(false);
                    if (recovery.Started)
                    {
                        return recovery;
                    }
                }
            }
            finally
            {
                this._initiatingRecoveryWarp = false;
            }
        }

        this._blockedSpawnRecoveryHops = 0;
        var fallbackTile = map.Terrain.GetWalkableCoordinate(map.SafeZoneSpawnGate)
                           ?? map.Terrain.AnyWalkableCoordinate
                           ?? FindNearestWalkableTile(map.Terrain, player.Position);
        if (fallbackTile is not { } point)
        {
            player.Logger.LogError(
                "Map {0} has no walkable tile at all - player {1} stays on a blocked one.",
                map,
                player);
            return default;
        }

        player.Logger.LogWarning(
            "Spawn gate of map {0} is blocked - placing player {1} at {2} instead of warping again.",
            map,
            player,
            point);
        await player.MoveAsync(point).ConfigureAwait(false);
        return default;
    }

    private readonly record struct PendingMapChange(bool Started, IMapChangePlugIn? View, long Epoch);

    private sealed record Origin(GameMap Map, Point Position, Direction Rotation);
}

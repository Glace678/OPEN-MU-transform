// <copyright file="Player.Movement.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 坐标、地图切换、传送与寻路接入。
// 入口：MoveAsync、WarpToAsync、SetMapPosition。
// 协作：共享 Player.cs 持有的状态和依赖。
// 地图变更与地图进入/离开事件不可重复。

namespace MUnique.OpenMU.GameLogic;

using System;
using System.Globalization;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Pet;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

public partial class Player
{
    private readonly List<PowerUpWrapper> _currentMapPowerUps = new();

    /// <inheritdoc />
    public bool CanWalkOnSafezone => true;

    /// <inheritdoc />
    public bool IsWalking => this._movement.IsWalking;

    /// <inheritdoc />
    public TimeSpan StepDelay => this._movement.StepDelay;

    /// <inheritdoc />
    public Point WalkTarget => this._movement.WalkTarget;

    /// <inheritdoc/>
    public GameMap? CurrentMap
    {
        get => this._currentMap;

        internal set
        {
            if (this._currentMap != value)
            {
                if (this._currentMap is { } oldMap)
                {
                    this.RaisePlayerLeftMap(oldMap);
                }

                this._currentMap = value;
                if (this.SelectedCharacter is { } selectedCharacter && value is not null)
                {
                    selectedCharacter.CurrentMap = value?.Definition;
                }

                this.GameContext.PlugInManager?.GetPlugInPoint<IAttackableMovedPlugIn>()?.AttackableMoved(this);

                if (this._currentMap is { } newMap)
                {
                    if (this.Attributes is { } attributes)
                    {
                        attributes[Stats.NearbyPartyMemberCount] = 0;
                    }

                    this.RaisePlayerEnteredMap(newMap);
                }
            }
        }
    }

    /// <inheritdoc/>
    public Direction Rotation { get; set; }

    /// <inheritdoc/>
    public bool IsTeleporting { get; internal set; }

    /// <inheritdoc/>
    public Point Position
    {
        get => new(this.SelectedCharacter?.PositionX ?? 0, this.SelectedCharacter?.PositionY ?? 0);

        set
        {
            if (this.SetMapPosition(value))
            {
                this.NotifyMapPosition();
            }
        }
    }

    internal bool SetMapPosition(Point value)
    {
        if (this.SelectedCharacter is not { } character || this.Position == value)
        {
            return false;
        }

        character.PositionX = value.X;
        character.PositionY = value.Y;
        return true;
    }

    internal void NotifyMapPosition() => this.GameContext.PlugInManager?.GetPlugInPoint<IAttackableMovedPlugIn>(
        )?.AttackableMoved(this);

    /// <summary>
    /// Gets or sets Position with a randomized shim.
    /// </summary>
    public Point RandomPosition
    {
        get => this._currentMap!.Terrain.GetRandomCoordinate(this.Position, 1);

        set => this.Position = this._currentMap!.Terrain.GetRandomCoordinate(value, 1);
    }

    /// <summary>
    /// Teleports this player to the specified target with the specified skill animation.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="teleportSkill">The teleport skill.</param>
    public Task TeleportAsync(Point target, Skill teleportSkill) => this._mapTransitions.TeleportAsync(target,
        teleportSkill);

    /// <summary>
    /// Teleports this player to the specified target map and point.
    /// </summary>
    /// <param name="targetMap">The target map for teleportation.</param>
    /// <param name="targetPoint">The target coordinate in the target map.</param>
    public Task TeleportToMapAsync(GameMap targetMap, Point targetPoint) => this._mapTransitions.TeleportToMapAsync(
        targetMap, targetPoint);

    /// <summary>
    /// Moves the player to the specified gate.
    /// </summary>
    /// <param name="gate">The gate to which the player should be moved.</param>
    public ValueTask WarpToAsync(ExitGate gate) => this._mapTransitions.WarpToAsync(gate);

    /// <summary>
    /// Tries to move the player to the specified gate, returning whether the map transition started.
    /// </summary>
    /// <param name="gate">The gate to which the player should be moved.</param>
    /// <returns><c>True</c>, if the warp succeeded; otherwise, <c>false</c>.</returns>
    public ValueTask<bool> TryWarpToAsync(ExitGate gate) => this._mapTransitions.TryWarpToAsync(gate);

    /// <summary>
    /// Moves the player to the safe zone.
    /// </summary>
    public ValueTask WarpToSafezoneAsync() => this._mapTransitions.WarpToSafezoneAsync();

    /// <summary>
    /// Respawns the player to the specified gate.
    /// </summary>
    /// <param name="gate">The gate at which the player should be respawned.</param>
    public virtual ValueTask RespawnAtAsync(ExitGate gate) => this._mapTransitions.RespawnAtAsync(gate);

    /// <summary>
    /// Signals that the game client of the player is ready after a map change (data has been loaded etc.).
    /// In this event, the player enters the game map on the server side and interacts with the other objects.
    /// </summary>
    /// <remarks>
    /// This method is called after the client sent us the F3 12 packet, or after
    /// the player entered the game.
    /// </remarks>
    public ValueTask ClientReadyAfterMapChangeAsync() => this._mapTransitions.ClientReadyAfterMapChangeAsync();

    /// <summary>
    /// Moves the player to the specified coordinate.
    /// </summary>
    /// <param name="target">The target.</param>
    public ValueTask MoveAsync(Point target) => this._movement.MoveAsync(target);

    /// <summary>
    /// Walks to the specified target coordinates using the specified steps.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="steps">The steps.</param>
    public ValueTask WalkToAsync(Point target, Memory<WalkingStep> steps) => this._movement.WalkToAsync(target, steps);

    /// <summary>
    /// Walks to the specified target coordinates using the specified steps and returns the accepted step count.
    /// </summary>
    /// <param name="target">The target.</param>
    /// <param name="steps">The steps.</param>
    /// <returns>The accepted walkable step count, or 0 if the walk was rejected.</returns>
    internal ValueTask<int> WalkToWithStepCountAsync(Point target, Memory<WalkingStep> steps)
        => this._movement.WalkToWithStepCountAsync(target, steps);

    /// <inheritdoc />
    public ValueTask<int> GetDirectionsAsync(Memory<Direction> directions) => this._movement.GetDirectionsAsync(
        directions);

    /// <inheritdoc />
    public ValueTask<int> GetStepsAsync(Memory<WalkingStep> steps) => this._movement.GetStepsAsync(steps);

    /// <inheritdoc />
    public ValueTask StopWalkingAsync() => this._movement.StopWalkingAsync();

    /// <summary>Completes an offline client map acknowledgement inside the sender’s transition.</summary>
    /// <returns>The server-side landing operation.</returns>
    internal ValueTask AcknowledgeOfflineWarpAsync() => this._mapTransitions.AcknowledgeOfflineWarpAsync();

    /// <summary>
    /// Sets the current map without raising the enter/leave map events, when the player is
    /// removed from the game.
    /// </summary>
    /// <param name="map">The map.</param>
    internal void SetCurrentMapSilently(GameMap? map)
    {
        if (map is null)
        {
            this.DisposeCurrentMapPowerUps();
        }

        this._currentMap = map;
    }

    /// <summary>
    /// Disposes all map-scoped power-up wrappers currently applied to this player.
    /// </summary>
    internal void DisposeCurrentMapPowerUps()
    {
        PowerUpWrapper[] toDispose;
        lock (this._currentMapPowerUps)
        {
            if (this._currentMapPowerUps.Count == 0)
            {
                return;
            }

            toDispose = this._currentMapPowerUps.ToArray();
            this._currentMapPowerUps.Clear();
        }

        foreach (var powerUp in toDispose)
        {
            powerUp.Dispose();
        }
    }

    /// <summary>
    /// Handles the move to next safezone logic after death or disconnect.
    /// </summary>
    private async ValueTask HandleMoveToNextSafezoneAsync()
    {
        bool moveToNextSafezone = false;

        var respawnSource = Volatile.Read(ref this._respawnAfterDeathCts);
        if (respawnSource is { IsCancellationRequested: false })
        {
            try
            {
                await respawnSource.CancelAsync().ConfigureAwait(false);
                moveToNextSafezone = true;
            }
            catch (ObjectDisposedException)
            {
                // Respawn or teardown atomically cleared and disposed this same source.
            }
        }

        if (this.CurrentMiniGame is { })
        {
            moveToNextSafezone = true;
        }

        if (this.DuelRoom is { })
        {
            moveToNextSafezone = true;
        }

        if (moveToNextSafezone)
        {
            await this.WarpToSafezoneAsync().ConfigureAwait(false);
        }
    }

    private void RaisePlayerEnteredMap(GameMap map)
    {
        this.DisposeCurrentMapPowerUps();
        this.PlayerEnteredMap?.Invoke(this, (this, map));
        if (map.Definition.CharacterPowerUpDefinitions is not { Count: > 0 } powerUpDefinitions
            || this.Attributes is not { } attributes)
        {
            return;
        }

        var added = new List<PowerUpWrapper>();
        foreach (var powerUpDefinition in powerUpDefinitions)
        {
            if (powerUpDefinition.TargetAttribute is null)
            {
                continue;
            }

            added.AddRange(PowerUpWrapper.CreateByPowerUpDefinition(powerUpDefinition, attributes));
        }

        if (added.Count > 0)
        {
            lock (this._currentMapPowerUps)
            {
                this._currentMapPowerUps.AddRange(added);
            }
        }
    }

    private void RaisePlayerLeftMap(GameMap map)
    {
        this.PlayerLeftMap?.Invoke(this, (this, map));
        this.DisposeCurrentMapPowerUps();
    }
}

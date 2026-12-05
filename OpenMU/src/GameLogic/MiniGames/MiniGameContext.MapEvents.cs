// <copyright file="MiniGameContext.MapEvents.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 波次生成、场景对象和活动地形事件。
// 入口：RunSpawnWavesAsync、ApplyChangeEventAsync。
// 协作：共享 MiniGameContext.cs 持有的状态和依赖。
// 动画时序与实际地图格更新顺序保持不变。

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System.Collections.Concurrent;
using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.DataModel.Statistics;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

public partial class MiniGameContext
{
    /// <inheritdoc />
    public bool IsSpawnWaveActive(byte waveNumber)
    {
        return this._currentSpawnWaves.ContainsKey(waveNumber);
    }

    /// <summary>
    /// Will be called when a monster of the game has been killed.
    /// </summary>
    /// <param name="sender">The sender (monster) of the event.</param>
    /// <param name="e">The event parameters.</param>
    protected virtual void OnMonsterDied(object? sender, DeathInformation e)
    {
        if (sender is AttackableNpcBase npc)
        {
            this._rewardRelatedKills.TryUpdate(npc.Definition, true, false);
            this.CheckKillForEventChanges(npc);
        }
    }

    /// <summary>
    /// Will be called when a player of the game has been killed.
    /// </summary>
    /// <param name="sender">The sender (player) of the event.</param>
    /// <param name="e">The event parameters.</param>
    protected virtual void OnPlayerDied(object? sender, DeathInformation e)
    {
        if (sender is Player player)
        {
            this.CheckKillForEventChanges(player);
        }
    }

    /// <summary>
    /// Will be called when a destructible of the game has been destroyed.
    /// </summary>
    /// <param name="sender">The sender (destructible) of the event.</param>
    /// <param name="e">The event parameters.</param>
    protected virtual void OnDestructibleDied(object? sender, DeathInformation e)
    {
        if (sender is AttackableNpcBase npc)
        {
            this._rewardRelatedKills.TryUpdate(npc.Definition, true, false);
            this.CheckKillForEventChanges(npc);
        }
    }

    /// <summary>
    /// Will be called when an item has been picked up by player.
    /// </summary>
    /// <param name="args">The event parameters.</param>
    protected virtual ValueTask OnPlayerPickedUpItemAsync((Player Picker, ILocateable DroppedItem) args)
    {
        // can be overwritten
        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Called when an item was dropped on the map.
    /// </summary>
    /// <param name="item">The item.</param>
    protected virtual void OnItemDroppedOnMap(DroppedItem item)
    {
        // can be overwritten
    }

    /// <summary>
    /// Will be called when an object has been ended to map.
    /// </summary>
    /// <param name="args">The event parameters.</param>
    protected virtual async ValueTask OnObjectAddedToMapAsync((GameMap Map, ILocateable Object) args)
    {
        if (this._gameContext.PlugInManager.GetPlugInPoint<IObjectAddedToMapPlugIn>() is { } plugInPoint)
        {
            await plugInPoint.ObjectAddedToMapAsync(args.Map, args.Object).ConfigureAwait(false);
        }

        if (args.Object is Monster monster)
        {
            monster.Died += this.OnMonsterDied;
        }

        if (args.Object is Destructible destructible)
        {
            destructible.Died += this.OnDestructibleDied;
        }

        if (args.Object is Player player)
        {
            player.Died += this.OnPlayerDied;
        }

        if (args.Object is DroppedItem item)
        {
            this.OnItemDroppedOnMap(item);
        }
    }

    /// <summary>
    /// Will be called when an object has been removed from map.
    /// </summary>
    /// <param name="args">The event parameters.</param>
    protected virtual async ValueTask OnObjectRemovedFromMapAsync((GameMap Map, ILocateable Object) args)
    {
        try
        {
            if (this._gameContext.PlugInManager.GetPlugInPoint<IObjectRemovedFromMapPlugIn>() is { } plugInPoint)
            {
                await plugInPoint.ObjectRemovedFromMapAsync(args.Map, args.Object).ConfigureAwait(false);
            }

            // Defense in depth: also unsubscribe the Died handlers which were subscribed in OnObjectAddedToMapAsync.
            // Previously only the Player path unsubscribed, leaving dangling references when a monster/destructible was despawned.
            if (args.Object is Monster monster)
            {
                monster.Died -= this.OnMonsterDied;
            }

            if (args.Object is Destructible destructible)
            {
                destructible.Died -= this.OnDestructibleDied;
            }

            if (args.Object is not Player player)
            {
                return;
            }

            player.CurrentMiniGame = null;
            player.PlayerPickedUpItem -= this.OnPlayerPickedUpItemAsync;
            bool cantGameProceed;
            using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
            {
                player.Died -= this.OnPlayerDied;
                this._enteredPlayers.Remove(player);
                cantGameProceed = this._enteredPlayers.Count == 0 && this.State != MiniGameState.Open;
            }

            if (cantGameProceed)
            {
                await this._gameEndedCts.CancelAsync().ConfigureAwait(false);
            }
            else if (player.IsAlive)
            {
                this.CheckKillForEventChanges(player);
            }
            else
            {
                // no action required.
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "{context}: Error when handling the removed map object {obj}.", this, args.Object);
        }
    }

    /// <summary>
    /// Called when the map terrain changed due to an <see cref="MiniGameChangeEvent"/>.
    /// </summary>
    /// <param name="changeEvent">The change event.</param>
    protected virtual ValueTask OnTerrainChangedAsync(MiniGameChangeEvent changeEvent)
    {
        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Called before the map terrain is changing due to an <see cref="MiniGameChangeEvent"/>.
    /// </summary>
    /// <param name="changeEvent">The change event.</param>
    protected virtual ValueTask OnTerrainChangingAsync(MiniGameChangeEvent changeEvent)
    {
        return ValueTask.CompletedTask;
    }

    private async Task RunSpawnWavesAsync(CancellationToken cancellationToken)
    {
        try
        {
            // We already need to start all tasks, because they may overlap.
            // So it's not okay to run them one after another.
            var waveTasks = this.Definition.SpawnWaves
                .OrderBy(wave => wave.WaveNumber)
                .Select(wave => this.RunSpawnWaveAsync(wave, cancellationToken))
                .ToList();
            await Task.WhenAll(waveTasks).ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // game ended.
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Unexpected error during spawn waves: {0}", ex.Message);
        }
    }

    private async Task RunSpawnWaveAsync(MiniGameSpawnWave spawnWave, CancellationToken cancellationToken)
    {
        try
        {
            while (spawnWave.StartTime > this._elapsedTimeSinceStart?.Elapsed)
            {
                cancellationToken.ThrowIfCancellationRequested();

                // Wait at least a second (or half of the remaining time) to the next check
                var timeUntilNextCheck = (spawnWave.StartTime - this._elapsedTimeSinceStart!.Elapsed) / 2;
                var requiredDelay = timeUntilNextCheck > TimeSpan.FromSeconds(1)
                    ? timeUntilNextCheck
                    : TimeSpan.FromSeconds(1);
                await Task.Delay(requiredDelay, cancellationToken).ConfigureAwait(false);
            }

            this.Logger.LogDebug("{context}: Starting next wave: {wave}", this, spawnWave.Description);
            if (spawnWave.Message is { } message)
            {
                await this.ShowGoldenMessageAsync(message).ConfigureAwait(false);
            }

            if (!this._currentSpawnWaves.TryAdd(spawnWave.WaveNumber, spawnWave))
            {
                this.Logger.LogWarning(
                    "{context}: Duplicate spawn wave number in event: {wave}."
                + " Check your configuration, every spawn wave needs a distinct number.",
                this, spawnWave.Description);
            }

            await this._mapInitializer.InitializeNpcsOnWaveStartAsync(this.Map, this, spawnWave.WaveNumber)
                .ConfigureAwait(false);
            await Task.Delay(spawnWave.EndTime - spawnWave.StartTime, cancellationToken).ConfigureAwait(false);
            this.Logger.LogDebug("{context}: Wave ended: {wave}", this, spawnWave.Description);
        }
        catch (OperationCanceledException)
        {
            // do nothing, as it's expected when game ends ...
            throw;
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Unexpected error during spawn wave {0}: {1}", spawnWave.WaveNumber, ex.Message);
        }
        finally
        {
            this._currentSpawnWaves.Remove(spawnWave.WaveNumber, out _);
        }
    }

    private GameMap CreateMap()
    {
        if (this.Map is not null)
        {
            throw new InvalidOperationException("The map is already created.");
        }

        var mapDefinition = this.Definition.Entrance?.Map
            ?? throw new InvalidOperationException($"{nameof(this.Definition)} contains no entrance map.");
        var map = this._mapInitializer.CreateGameMap(mapDefinition);

        map.ObjectRemoved += this.OnObjectRemovedFromMapAsync;
        map.ObjectAdded += this.OnObjectAddedToMapAsync;
        return map;
    }

    private async Task ApplyChangeEventAsync(MiniGameChangeEvent changeEvent, string? triggeredBy = null)
    {
        try
        {
            if (changeEvent.TerrainChanges.Any())
            {
                await this.OnTerrainChangingAsync(changeEvent).ConfigureAwait(false);
                await this.UpdateClientTerrainAsync(changeEvent.TerrainChanges).ConfigureAwait(false);
                this.UpdateServerTerrain(changeEvent.TerrainChanges);
                await this.Map.ClearDropsOnInvalidTerrainAsync().ConfigureAwait(false);
                await this.OnTerrainChangedAsync(changeEvent).ConfigureAwait(false);
            }

            if (changeEvent.SpawnArea is { } spawnArea)
            {
                for (int i = 0; i < spawnArea.Quantity; i++)
                {
                    await this._mapInitializer.InitializeSpawnAsync(i, this.Map, spawnArea, this).ConfigureAwait(false);
                }
            }

            if (changeEvent.Message is { } message)
            {
                await this.ShowGoldenMessageAsync(message, triggeredBy).ConfigureAwait(false);
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Unexpected exception at change event {changeEvent}: {ex}",
                changeEvent.Description, ex);
        }
    }

    private void UpdateServerTerrain(ICollection<MiniGameTerrainChange> changes)
    {
        foreach (var change in changes)
        {
            var isSafezone = change.TerrainAttribute is TerrainAttributeType.Safezone;
            var map = isSafezone ? this.Map.Terrain.SafezoneMap : this.Map.Terrain.WalkMap;
            var targetValue = isSafezone ? change.SetTerrainAttribute : !change.SetTerrainAttribute;
            for (var x = change.StartX; x <= change.EndX; x++)
            {
                for (var y = change.StartY; y <= change.EndY; y++)
                {
                    map[x, y] = targetValue;
                    this.Map.Terrain.UpdateAiGridValue(x, y);
                }
            }
        }
    }

    private async ValueTask UpdateClientTerrainAsync(ICollection<MiniGameTerrainChange> changes)
    {
        var groupedChanges = changes
            .Where(c => c.IsClientUpdateRequired)
            .GroupBy(
                c => (c.SetTerrainAttribute, c.TerrainAttribute),
                c => (c.StartX, c.StartY, c.EndX, c.EndY))
            .Select(g => (g.Key, Areas: g.ToList()))
            .ToList();

        await this.ForEachPlayerAsync(async player =>
        {
            foreach (var group in groupedChanges)
            {
                await player.InvokeViewPlugInAsync<IChangeTerrainAttributesViewPlugin>(p => p.ChangeAttributesAsync(
                    group.Key.TerrainAttribute, group.Key.SetTerrainAttribute, group.Areas)).ConfigureAwait(false);
            }
        }).ConfigureAwait(false);
    }

    private void CheckKillForEventChanges(IAttackable killedObject)
    {
        if (this.NextEvent is not { } nextEvent)
        {
            return;
        }

        if (this.IsKillValid(killedObject, nextEvent.Definition) && nextEvent.RegisterKill())
        {
            this._remainingEvents.Remove(nextEvent);
            this.UpdateNextEvent();
            _ = Task.Run(() => this.ApplyChangeEventAsync(nextEvent.Definition, killedObject.LastDeath?.KillerName));
        }
    }

    private void UpdateNextEvent()
    {
        this.NextEvent = this._remainingEvents.Count == 0
            ? null
            : this._remainingEvents.MinBy(e => e.Definition.Index);
    }

    private bool IsKillValid(IAttackable killedObject, MiniGameChangeEvent definition)
    {
        if (definition.MinimumTargetLevel.HasValue
            && killedObject.Attributes[Stats.Level] < definition.MinimumTargetLevel)
        {
            return false;
        }

        if (definition.Target == KillTarget.AnyMonster && killedObject is not Monster)
        {
            return false;
        }

        if (definition.Target == KillTarget.Specific
            && (killedObject is not NonPlayerCharacter npc
                || npc.Definition.Number != definition.TargetDefinition?.Number))
        {
            return false;
        }

        return true;
    }

    /// <summary>
    /// The context of the <see cref="MiniGameChangeEvent"/>.
    /// </summary>
    protected class ChangeEventContext
    {
        private int _actualKills;

        /// <summary>
        /// Initializes a new instance of the <see cref="ChangeEventContext"/> class.
        /// </summary>
        /// <param name="definition">The definition.</param>
        /// <param name="playerCount">The player count.</param>
        public ChangeEventContext(MiniGameChangeEvent definition, int playerCount)
        {
            this.Definition = definition;
            this.RequiredKills = definition.NumberOfKills;
            if (this.Definition.MultiplyKillsByPlayers)
            {
                this.RequiredKills *= playerCount;
            }
        }

        /// <summary>
        /// Gets the definition of the change event.
        /// </summary>
        public MiniGameChangeEvent Definition { get; }

        /// <summary>
        /// Gets the required kills.
        /// </summary>
        public int RequiredKills { get; }

        /// <summary>
        /// Gets the actual kills.
        /// </summary>
        public int ActualKills => this._actualKills;

        /// <summary>
        /// Registers a kill and returns if the target has been achieved.
        /// </summary>
        /// <returns>True, if the target has been achieved just right now.</returns>
        public bool RegisterKill()
        {
            if (this._actualKills == this.RequiredKills)
            {
                // Already achieved.
                return false;
            }

            return Interlocked.Increment(ref this._actualKills) == this.RequiredKills;
        }
    }
}

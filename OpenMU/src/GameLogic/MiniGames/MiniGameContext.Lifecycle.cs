// <copyright file="MiniGameContext.Lifecycle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 活动报名、开始、推进及停止。
// 入口：TryEnterAsync、RunGameAsync。
// 协作：共享 MiniGameContext.cs 持有的状态和依赖。
// 报名锁、结束令牌与状态跳转顺序不可交换。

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
    /// <summary>
    /// Tries to enter the mini game. It will fail, if it's full, of if it's not in an open state.
    /// </summary>
    /// <param name="player">The player which tries to enter.</param>
    /// <returns>A value indicating whether entering had success.</returns>
    public async ValueTask<EnterResult> TryEnterAsync(Player player)
    {
        if (this.State != MiniGameState.Open)
        {
            return EnterResult.NotOpen;
        }

        if (!await this.AreEquippedItemsAllowedAsync(player).ConfigureAwait(false))
        {
            return EnterResult.Failed;
        }

        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            if (this.State != MiniGameState.Open)
            {
                return EnterResult.NotOpen;
            }

            if (this._enteredPlayers.Count >= this.Definition.MaximumPlayerCount)
            {
                return EnterResult.Full;
            }

            if (!this._enteredPlayers.Add(player))
            {
                return EnterResult.Failed;
            }

            player.CurrentMiniGame = this;
            player.PlayerPickedUpItem += this.OnPlayerPickedUpItemAsync;
            return EnterResult.Success;
        }
    }

    /// <summary>
    /// Cancels a previously reserved entry when post-reservation fee/ticket/warp steps fail.
    /// </summary>
    /// <param name="player">The player whose entry reservation should be rolled back.</param>
    internal async ValueTask CancelEntryAsync(Player player)
    {
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            this._enteredPlayers.Remove(player);
        }

        player.PlayerPickedUpItem -= this.OnPlayerPickedUpItemAsync;
        if (ReferenceEquals(player.CurrentMiniGame, this))
        {
            player.CurrentMiniGame = null;
        }
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        await this.CleanUpAsync().ConfigureAwait(false);
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        if (disposing && Volatile.Read(ref this._cleanupStarted) == 0)
        {
            if (this._events.IsRunningOnQueue)
            {
                _ = Task.Run(() => this.CleanUpAsync().AsTask());
            }
            else
            {
#pragma warning disable VSTHRD002
                Task.Run(() => this.CleanUpAsync().AsTask()).GetAwaiter().GetResult();
#pragma warning restore VSTHRD002
            }
        }

        base.Dispose(disposing);
    }

    private async ValueTask CleanUpAsync()
    {
        if (Interlocked.Exchange(ref this._cleanupStarted, 1) != 0)
        {
            return;
        }

        try
        {
            await this.ReleaseMatchAsync().ConfigureAwait(false);
        }
        finally
        {
            this._cleanupFinished.TrySetResult();
        }
    }

    private async ValueTask ReleaseMatchAsync()
    {
        await this._timer.DisposeAsync().ConfigureAwait(false);
        this._events.Complete();
        if (!this._events.IsRunningOnQueue)
        {
            await this._events.Drained.ConfigureAwait(false);
        }
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            this.State = MiniGameState.Disposed;
        }

        await this._gameEndedCts.CancelAsync().ConfigureAwait(false);
        await this.MovePlayersToSafezoneAsync().ConfigureAwait(false);
        await this.Map.ClearEventSpawnedNpcsAsync().ConfigureAwait(false);
        this.Map.ObjectAdded -= this.OnObjectAddedToMapAsync;
        this.Map.ObjectRemoved -= this.OnObjectRemovedFromMapAsync;
        await this._gameContext.RemoveMiniGameAsync(this).ConfigureAwait(false);
        this._gameEndedCts.Dispose();
    }

    /// <summary>
    /// Executes the action for each player of this game.
    /// </summary>
    /// <param name="playerAction">The action which should be executed for each player of the game.</param>
    protected async ValueTask ForEachPlayerAsync(Func<Player, Task> playerAction)
    {
        Player[] players;
        using (await this._enterLock.ReaderLockAsync().ConfigureAwait(false))
        {
            players = this._enteredPlayers.ToArray();
        }

        await players.Select(playerAction).WhenAll().ConfigureAwait(false);
    }

    /// <summary>
    /// Will be called when the game has been started.
    /// </summary>
    /// <param name="players">The player which started with the game.</param>
    protected virtual async ValueTask OnGameStartAsync(ICollection<Player> players)
    {
        var startEvents = this.Definition.ChangeEvents
            .OrderBy(e => e.Index)
            .TakeWhile(e => e is { Index: <= 0, NumberOfKills: 0 })
            .ToList();

        foreach (var changeEvent in startEvents)
        {
            await this.ApplyChangeEventAsync(changeEvent).ConfigureAwait(false);
        }

        this._remainingEvents.AddRange(
            this.Definition.ChangeEvents
                .Except(startEvents)
                .Select(e => new ChangeEventContext(e, this._enteredPlayers.Count)));
        this.UpdateNextEvent();
    }

    /// <summary>
    /// Will be called when the game has been ended.
    /// </summary>
    /// <param name="finishers">The players which finished the game to the end.</param>
    protected virtual async ValueTask GameEndedAsync(ICollection<Player> finishers)
    {
        foreach (var player in finishers)
        {
            await this.ShowScoreAsync(player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Finishes the event.
    /// </summary>
    protected virtual void FinishEvent()
    {
        this._finishRequested = true;
        this.QueueTick();
    }

    private async ValueTask CloseEntranceAsync()
    {
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            this.State = MiniGameState.Closed;
        }
    }

    private async ValueTask StartAsync()
    {
        ICollection<Player> players;
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            this.State = MiniGameState.Playing;
            players = this._enteredPlayers.ToList();
        }

        await this.OnGameStartAsync(players).ConfigureAwait(false);
        await this._mapInitializer.InitializeNpcsOnEventStartAsync(this.Map, this).ConfigureAwait(false);
    }

    private async ValueTask ShowCountdownMessageAsync()
    {
        await this.ForEachPlayerAsync(player => player.InvokeViewPlugInAsync<IUpdateMiniGameStateViewPlugIn>(p
            => p.UpdateStateAsync(this.Definition.Type, this.State)).AsTask()).ConfigureAwait(false);
    }

    private async ValueTask StopAsync()
    {
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            this.State = MiniGameState.Ended;
        }

        await this._gameEndedCts.CancelAsync().ConfigureAwait(false);

        this._currentSpawnWaves.Clear();
        await this.Map.ClearEventSpawnedNpcsAsync().ConfigureAwait(false);

        List<Player> players;
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            players = this._enteredPlayers.ToList();
        }

        await this.GameEndedAsync(players).ConfigureAwait(false);
    }

    private async ValueTask MovePlayersToSafezoneAsync()
    {
        List<Player> players;
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            players = this._enteredPlayers.ToList();
            this._enteredPlayers.Clear();
        }

        foreach (var player in players)
        {
            player.PlayerPickedUpItem -= this.OnPlayerPickedUpItemAsync;
            player.Died -= this.OnWorldDeath;
            if (ReferenceEquals(player.CurrentMiniGame, this))
            {
                player.CurrentMiniGame = null;
            }

            if (ReferenceEquals(player.CurrentMap, this.Map))
            {
                await player.WarpToSafezoneAsync().ConfigureAwait(false);
            }
        }
    }

    private async ValueTask<bool> AreEquippedItemsAllowedAsync(Player player)
    {
        if (player.Inventory is not { } inventory)
        {
            return false;
        }

        var result = true;
        foreach (var item in inventory.EquippedItems)
        {
            if (!this.IsItemAllowedToEquip(item))
            {
                await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.CantEnterEventWithItem),
                    item.Definition?.Name.GetTranslation(player.Culture) ?? item.ToString()).ConfigureAwait(false);
                result = false;
            }
        }

        return result;
    }
}

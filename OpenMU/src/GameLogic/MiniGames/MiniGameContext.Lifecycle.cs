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

            if (!await this.AreEquippedItemsAllowedAsync(player).ConfigureAwait(false))
            {
                return EnterResult.Failed;
            }

            this._enteredPlayers.Add(player);
        }

        player.CurrentMiniGame = this;
        player.PlayerPickedUpItem += this.OnPlayerPickedUpItemAsync;

        return EnterResult.Success;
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
        try
        {
            this.Logger.LogDebug("{context}: Disposing mini game...", this);
            await base.DisposeAsyncCore().ConfigureAwait(false);

            using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
            {
                this.State = MiniGameState.Disposed;
            }

            await this.MovePlayersToSafezoneAsync().ConfigureAwait(false);

            this.Map.ObjectAdded -= this.OnObjectAddedToMapAsync;
            this.Map.ObjectRemoved -= this.OnObjectRemovedFromMapAsync;

            await this._gameContext.RemoveMiniGameAsync(this).ConfigureAwait(false);
            await this._gameEndedCts.CancelAsync().ConfigureAwait(false);
            this._gameEndedCts.Dispose();
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "{context}: Unexpected error during dispose: {ex}", this, ex);
        }
    }

    /// <summary>
    /// Executes the action for each player of this game.
    /// </summary>
    /// <param name="playerAction">The action which should be executed for each player of the game.</param>
    protected async ValueTask ForEachPlayerAsync(Func<Player, Task> playerAction)
    {
        using var @lock = await this._enterLock.ReaderLockAsync().ConfigureAwait(false);
        await this._enteredPlayers.Select(playerAction).WhenAll().ConfigureAwait(false);
    }

    /// <summary>
    /// Will be called when the game has been started.
    /// </summary>
    /// <param name="players">The player which started with the game.</param>
    protected virtual async ValueTask OnGameStartAsync(ICollection<Player> players)
    {
        this._elapsedTimeSinceStart = new Stopwatch();
        this._elapsedTimeSinceStart.Start();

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
        this._gameEndedCts.Cancel();
    }

    private async ValueTask RunGameAsync(CancellationToken cancellationToken)
    {
        this.Logger.LogDebug("{context}: Running the game ...", this);
        var countdownMessageDuration = TimeSpan.FromSeconds(30);
        try
        {
            var enterDuration = this.Definition.EnterDuration.AtLeast(countdownMessageDuration);
            var gameDuration = this.Definition.GameDuration.AtLeast(countdownMessageDuration);
            var exitDuration = this.Definition.ExitDuration.Subtract(countdownMessageDuration).AtLeast(
                countdownMessageDuration);

            this.Logger.LogDebug("{context}: Waiting for entering players for {enterDuration}", this, enterDuration);

            await this.AwaitEntranceWindowAsync(enterDuration, cancellationToken).ConfigureAwait(false);

            await this.CloseEntranceAsync().ConfigureAwait(false);
            if (this.PlayerCount < this.MinimumPlayerCount)
            {
                await this.ShowGoldenMessageAsync(nameof(PlayerMessage.MiniGameCantStartWithLessThanPlayers),
                    this.MinimumPlayerCount).ConfigureAwait(false);
                if (this.Definition.EntranceFee > 0)
                {
                    await this.ForEachPlayerAsync(async player => player.TryAddMoney(this.Definition.EntranceFee))
                        .ConfigureAwait(false);
                }

                return;
            }

            await this.ShowCountdownMessageAsync().ConfigureAwait(false);
            this.Logger.LogDebug("{context}: Waiting for the countdown duration of {countdownMessageDuration}", this,
                countdownMessageDuration);
            await Task.Delay(countdownMessageDuration, cancellationToken).ConfigureAwait(false);

            this.Logger.LogDebug("{context}: Starting the game...", this);
            await this.StartAsync().ConfigureAwait(false);

            this.Logger.LogDebug("{context}: Waiting for the game duration of {gameDuration}", this, gameDuration);
            try
            {
                await Task.Delay(gameDuration, cancellationToken).ConfigureAwait(false);
            }
            catch (OperationCanceledException)
            {
                this.Logger.LogDebug("{context}: Finished event earlier", this);
            }

            this.Logger.LogDebug("{context}: Stopping the game...", this);
            await this.StopAsync().ConfigureAwait(false);

            this.Logger.LogDebug("{context}: Waiting for the exit duration of {exitDuration}", this, exitDuration);
            await Task.Delay(exitDuration, default(CancellationToken)).ConfigureAwait(false);
            await this.ShowCountdownMessageAsync().ConfigureAwait(false);

            this.Logger.LogDebug("{context}: Waiting for the exit countdown duration of {countdownMessageDuration}",
                this, countdownMessageDuration);
            await Task.Delay(countdownMessageDuration, default(CancellationToken)).ConfigureAwait(false);

            this.Logger.LogDebug("{context}: Shutting down event", this);
            await this.ShutdownGameAsync().ConfigureAwait(false);
        }
        catch (OperationCanceledException ex)
        {
            this.Logger.LogDebug(ex, "{context}: Received OperationCanceledException: {0}", this, ex);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "{context}: Unexpected error during mini game event: {ex}", this, ex);
        }
        finally
        {
            await this.DisposeAsync().ConfigureAwait(false);
        }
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
        _ = Task.Run(() => this.RunSpawnWavesAsync(this.GameEndedToken), this.GameEndedToken);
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
            await this._gameEndedCts.CancelAsync().ConfigureAwait(false);
        }

        this._currentSpawnWaves.Clear();
        await this.Map.ClearEventSpawnedNpcsAsync().ConfigureAwait(false);

        List<Player> players;
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            players = this._enteredPlayers.ToList();
        }

        await this.GameEndedAsync(players).ConfigureAwait(false);
    }

    private async ValueTask ShutdownGameAsync()
    {
        await this.MovePlayersToSafezoneAsync().ConfigureAwait(false);

        await this.DisposeAsync().ConfigureAwait(false);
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
            await player.WarpToSafezoneAsync().ConfigureAwait(false);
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

    private async ValueTask AwaitEntranceWindowAsync(TimeSpan enterDuration, CancellationToken cancellationToken)
    {
        var messagePeriod = TimeSpan.FromMinutes(1);
        for (; enterDuration >= messagePeriod; enterDuration = enterDuration.Subtract(messagePeriod))
        {
            if (this.Definition.MapCreationPolicy != MiniGameMapCreationPolicy.Shared)
            {
                await this.ShowGoldenMessageAsync(nameof(PlayerMessage.MiniGameStartsInMinutesFormat),
                    this.Definition.Name, (int)enterDuration.TotalMinutes).ConfigureAwait(false);
            }

            await Task.Delay(messagePeriod, cancellationToken).ConfigureAwait(false);
        }

        if (enterDuration >= TimeSpan.Zero)
        {
            await Task.Delay(enterDuration, cancellationToken).ConfigureAwait(false);
        }
    }
}

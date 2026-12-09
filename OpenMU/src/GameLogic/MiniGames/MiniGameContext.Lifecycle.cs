// <copyright file="MiniGameContext.Lifecycle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System.Collections.Concurrent;
using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.DataModel.Statistics;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <content>Room admission, ownership, settlement and shutdown.</content>
public partial class MiniGameContext : IAsyncDisposable, IDisposable
{
    private static readonly object EntryOwnership = new();
    private readonly HashSet<Player> _pendingEntrants = new();
    private readonly Dictionary<Player, AsyncEventHandler<StateMachine.StateChangedEventArgs>> _transitHooks = new();

    private bool IsAcceptingEntries => !this.IsDisposed && !this.IsDisposing
        && Volatile.Read(ref this._cleanupStarted) == 0 && this.State == MiniGameState.Open;

    /// <summary>
    /// Tries to enter the mini game. It will fail, if it's full, of if it's not in an open state.
    /// </summary>
    /// <param name="player">The player which tries to enter.</param>
    /// <returns>A value indicating whether entering had success.</returns>
    public ValueTask<EnterResult> TryEnterAsync(Player player) => this.AddEntryAsync(player, pending: false);

    /// <inheritdoc />
    public new async ValueTask DisposeAsync()
    {
        await base.DisposeAsync().ConfigureAwait(false);
        if (!this._events.IsRunningOnQueue)
        {
            await this.StartCleanupAsync().ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public new void Dispose()
    {
        base.Dispose();
        if (!this._events.IsRunningOnQueue)
        {
            WaitForExternalCleanup(this.StartCleanupAsync());
        }
    }

    /// <summary>Checks whether the player is committed to a live duel.</summary>
    /// <param name="player">The candidate.</param>
    /// <returns>True for any nonterminal duel.</returns>
    internal static bool IsDueling(Player player)
        => player.DuelRoom?.State is DuelState.DuelRequested or DuelState.DuelAccepted or DuelState.DuelStarted;

    /// <summary>Checks whether the player is committed to an active or requested guild war.</summary>
    /// <param name="player">The candidate.</param>
    /// <returns>True when a guild war prohibits mini-game entry.</returns>
    internal static bool IsInGuildWar(Player player)
        => player.GuildWarContext is { State: GuildWarState.Started or GuildWarState.Requested };

    /// <summary>Checks that the ticket still satisfies this event.</summary>
    /// <param name="definition">The event terms.</param>
    /// <param name="ticket">The selected inventory item.</param>
    /// <returns>True when its type, level and quantity qualify.</returns>
    internal static bool IsUsableTicket(MiniGameDefinition definition, Item? ticket)
        => definition.TicketItem is { } required && ticket is { Durability: > 0 }
            && required.Equals(ticket.Definition) && definition.TicketItemLevel == ticket.Level;

    /// <summary>Reserves a place without granting rewards or charging the player.</summary>
    /// <param name="player">The applicant.</param>
    /// <returns>The admission decision.</returns>
    internal ValueTask<EnterResult> ReserveEntryAsync(Player player) => this.AddEntryAsync(player, pending: true);

    /// <summary>Commits a live reservation and charges its owner atomically with respect to room closure.</summary>
    /// <param name="player">The applicant.</param>
    /// <param name="ticket">The original ticket, when required.</param>
    /// <returns>The final admission decision.</returns>
    internal async ValueTask<EnterResult> CommitEntryAsync(Player player, Item? ticket)
    {
        using var held = await this._enterLock.WriterLockAsync().ConfigureAwait(false);
        if (!this.IsAcceptingEntries || !this._pendingEntrants.Contains(player)
            || !ReferenceEquals(player.CurrentMiniGame, this) || !player.IsConnected
            || IsDueling(player) || IsInGuildWar(player))
        {
            return EnterResult.Failed;
        }

        if (this.Definition.TicketItem is not null
            && (!IsUsableTicket(this.Definition, ticket) || player.Inventory?.Items.Contains(ticket!) != true))
        {
            return EnterResult.Failed;
        }

        var fee = this.Definition.EntranceFee;
        if (fee > 0 && !player.TryRemoveMoney(fee))
        {
            return EnterResult.NotEnoughMoney;
        }

        if (ticket is not null)
        {
            ticket.Durability--;
        }

        this._pendingEntrants.Remove(player);
        return EnterResult.Success;
    }

    /// <summary>Releases a reservation or membership owned by this room.</summary>
    /// <param name="player">The applicant or member.</param>
    internal async ValueTask CancelEntryAsync(Player player)
    {
        using var held = await this._enterLock.WriterLockAsync().ConfigureAwait(false);
        this.RemoveEntry(player);
    }

    /// <summary>Returns a connected, unclaimed player from this instance to its safe zone.</summary>
    /// <param name="player">The former entrant.</param>
    internal async ValueTask ReturnFromUncommittedWarpAsync(Player player)
    {
        if (!player.IsConnected || player.CurrentMiniGame is not null)
        {
            return;
        }

        if (ReferenceEquals(player.CurrentMap, this.Map))
        {
            await player.WarpToSafezoneAsync().ConfigureAwait(false);
        }
        else
        {
            await this.ReturnFromDetachedWarpAsync(player).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    protected override ValueTask DisposeAsyncCore()
    {
        var cleanup = this.StartCleanupAsync();
        return this._events.IsRunningOnQueue ? ValueTask.CompletedTask : cleanup;
    }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            var cleanup = this.StartCleanupAsync();
            if (!this._events.IsRunningOnQueue)
            {
                WaitForExternalCleanup(cleanup);
            }
        }

        base.Dispose(disposing);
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
            players = this._enteredPlayers.Where(p => !this._pendingEntrants.Contains(p)).ToArray();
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

    [System.Diagnostics.CodeAnalysis.SuppressMessage(
        "Usage",
        "VSTHRD002",
        Justification = "IDisposable is synchronous; the owning cleanup runs off the caller and match contexts.")]
    private static void WaitForExternalCleanup(ValueTask cleanup) => cleanup.AsTask().GetAwaiter().GetResult();

    private async ValueTask<EnterResult> AddEntryAsync(Player player, bool pending)
    {
        if (!this.IsAcceptingEntries)
        {
            return EnterResult.NotOpen;
        }

        if (!await this.AreEquippedItemsAllowedAsync(player).ConfigureAwait(false))
        {
            return EnterResult.Failed;
        }

        using var held = await this._enterLock.WriterLockAsync().ConfigureAwait(false);
        if (!this.IsAcceptingEntries)
        {
            return EnterResult.NotOpen;
        }

        if (this._enteredPlayers.Count >= this.Definition.MaximumPlayerCount)
        {
            return EnterResult.Full;
        }

        lock (EntryOwnership)
        {
            if (player.CurrentMiniGame is not null || IsDueling(player) || IsInGuildWar(player) || !player.IsConnected)
            {
                return EnterResult.Failed;
            }

            player.CurrentMiniGame = this;
            this._enteredPlayers.Add(player);
            this.SubscribeToEntrant(player);
            if (pending)
            {
                this._pendingEntrants.Add(player);
            }

            if (!player.IsConnected)
            {
                this.RemoveEntry(player);
                return EnterResult.Failed;
            }

            return EnterResult.Success;
        }
    }

    private void SubscribeToEntrant(Player player)
    {
        AsyncEventHandler<StateMachine.StateChangedEventArgs> onState = change =>
            change.CurrentState == PlayerState.Disconnected && player.CurrentMap is null
                ? this.CancelDetachedEntryAsync(player)
                : ValueTask.CompletedTask;
        this._transitHooks.Add(player, onState);
        player.PlayerState.StateChanged += onState;
        player.PlayerPickedUpItem += this.OnPlayerPickedUpItemAsync;
        player.PlayerDisconnected += this.CancelEntryAsync;
    }

    private async ValueTask CancelDetachedEntryAsync(Player player)
    {
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            if (!ReferenceEquals(player.CurrentMiniGame, this))
            {
                return;
            }

            this.RemoveEntry(player);
        }

        // Disconnect saves the character next. An unacknowledged warp has no runtime map to supply a safe gate.
        await this.ReturnFromDetachedWarpAsync(player).ConfigureAwait(false);
    }

    private async ValueTask ReturnFromDetachedWarpAsync(Player player)
    {
        if (player.CurrentMap is null && ReferenceEquals(player.SelectedCharacter?.CurrentMap, this.Map.Definition)
            && (this.Map.Definition.SafezoneMap ?? this.Map.Definition).GetSafezoneGate() is { } gate)
        {
            await player.TryWarpToAsync(gate).ConfigureAwait(false);
        }
    }

    private void RemoveEntry(Player player)
    {
        if (!this._enteredPlayers.Remove(player))
        {
            return;
        }

        lock (EntryOwnership)
        {
            this._pendingEntrants.Remove(player);
            if (this._transitHooks.Remove(player, out var onState))
            {
                player.PlayerState.StateChanged -= onState;
            }

            player.Died -= this.OnWorldDeath;
            player.PlayerDisconnected -= this.CancelEntryAsync;
            player.PlayerPickedUpItem -= this.OnPlayerPickedUpItemAsync;
            if (ReferenceEquals(player.CurrentMiniGame, this))
            {
                player.CurrentMiniGame = null;
            }
        }
    }

    private ValueTask StartCleanupAsync()
    {
        if (Interlocked.CompareExchange(ref this._cleanupStarted, 1, 0) == 0)
        {
            this._events.Complete();

            // Do not inherit the queue's AsyncLocal marker. The worker must join every admitted callback.
            ThreadPool.UnsafeQueueUserWorkItem(static match => _ = match.RunCleanupAsync(), this, false);
        }

        return new ValueTask(this._cleanupFinished.Task);
    }

    private async Task RunCleanupAsync()
    {
        try
        {
            await this._timer.DisposeAsync().ConfigureAwait(false);
            await new ValueTask(this._events.Drained).ConfigureAwait(false);
            using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
            {
                this.State = MiniGameState.Disposed;
            }

            try
            {
                await this._gameEndedCts.CancelAsync().ConfigureAwait(false);
            }
            finally
            {
                await this.RetireRoomAsync().ConfigureAwait(false);
            }

            this._cleanupFinished.TrySetResult();
        }
        catch (Exception ex)
        {
            this._cleanupFinished.TrySetException(ex);
        }
    }

    private async ValueTask RetireRoomAsync()
    {
        try
        {
            await this.MovePlayersToSafezoneAsync().ConfigureAwait(false);
            await this.Map.ClearEventSpawnedNpcsAsync().ConfigureAwait(false);
        }
        finally
        {
            this.Map.ObjectAdded -= this.OnObjectAddedToMapAsync;
            this.Map.ObjectRemoved -= this.OnObjectRemovedFromMapAsync;
            try
            {
                await this._gameContext.RemoveMiniGameAsync(this).ConfigureAwait(false);
            }
            finally
            {
                this._gameEndedCts.Dispose();
            }
        }
    }

    private async ValueTask CloseEntranceAsync()
    {
        using (await this._enterLock.WriterLockAsync().ConfigureAwait(false))
        {
            this.State = MiniGameState.Closed;
            foreach (var pending in this._pendingEntrants.ToArray())
            {
                this.RemoveEntry(pending);
            }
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
            foreach (var player in players)
            {
                this.RemoveEntry(player);
            }
        }

        foreach (var player in players)
        {
            try
            {
                await this.ReturnFromUncommittedWarpAsync(player).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this.Logger.LogError(ex, "Could not return {Player} to the safe zone.", player);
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
                await player.ShowLocalizedBlueMessageAsync(
                    nameof(PlayerMessage.CantEnterEventWithItem),
                    item.Definition?.Name.GetTranslation(player.Culture) ?? item.ToString()).ConfigureAwait(false);
                result = false;
            }
        }

        return result;
    }
}

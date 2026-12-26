// <copyright file="Player.Inventory.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 银行、背包金钱与玩家交易接入。
// 入口：TryAddInventoryMoney、TryTransferVaultMoney。
// 协作：共享 Player.cs 持有的状态和依赖。
// 金额用整数表示，跨仓库转移仍由原有锁确保原子性。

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
    private int _detachedTradeDeathPending;

    /// <inheritdoc/>
    public int Money
    {
        get
        {
            lock (this._moneyLock)
            {
                return this.SelectedCharacter?.Inventory?.Money ?? 0;
            }
        }

        set
        {
            var changed = false;
            lock (this._moneyLock)
            {
                if (this.SelectedCharacter is null)
                {
                    return;
                }

                this.SelectedCharacter.ThrowNotInitializedProperty(this.SelectedCharacter.Inventory is null, nameof(
                    this.SelectedCharacter.Inventory));

                if (this.SelectedCharacter.Inventory.Money != value)
                {
                    this.SelectedCharacter.Inventory.Money = value;
                    changed = true;
                }
            }

            if (changed)
            {
                _ = this.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync());
            }
        }
    }

    /// <summary>
    /// Gets or sets a value indicating whether an in-memory economy compensation or committed purchase
    /// failed to persist immediately and must be retried on subsequent save opportunities.
    /// </summary>
    public bool IsEconomyPersistencePending
    {
        get => this._persistence.IsEconomyPersistencePending;
        internal set => this._persistence.IsEconomyPersistencePending = value;
    }

    /// <summary>
    /// Gets or sets the Monster of the current opened Monster dialog.
    /// </summary>
    public NonPlayerCharacter? OpenedNpc { get; set; }

    /// <inheritdoc/>
    public ITrader? TradingPartner { get; set; }

    /// <inheritdoc/>
    public int TradingMoney { get; set; }

    /// <inheritdoc/>
    public IInventoryStorage? Inventory => this._storages.Inventory;

    /// <inheritdoc/>
    public IStorage? TemporaryStorage => this._storages.TemporaryStorage;

    /// <summary>
    /// Gets or sets the vault.
    /// </summary>
    public IStorage? Vault
    {
        get => this._storages.Vault;

        set => this._storages.Vault = value;
    }

    /// <summary>
    /// Gets or sets a value indicating whether the vault of the player is currently locked by a pin.
    /// </summary>
    public bool IsVaultLocked { get; set; }

    /// <summary>
    /// Gets or sets the number of consecutive failed vault unlock attempts since the last success/lockout.
    /// Used to throttle brute-force attacks against the vault pin.
    /// </summary>
    public int VaultUnlockFailCount { get; set; }

    /// <summary>
    /// Gets or sets the time until which further vault unlock attempts are rejected after too many failures.
    /// </summary>
    public DateTime? VaultLockoutUntil { get; set; }

    /// <summary>
    /// Gets the shop storage.
    /// </summary>
    public IShopStorage? ShopStorage => this._storages.ShopStorage;

    /// <inheritdoc/>
    public BackupItemStorage? BackupInventory
    {
        get => this._storages.BackupInventory;

        set => this._storages.BackupInventory = value;
    }

    /// <summary>
    /// Gets the size of the inventory of the current player.
    /// </summary>
    public byte InventorySize
    {
        get
        {
            if (this.SelectedCharacter is not { } selectedCharacter)
            {
                return 0;
            }

            return (byte)InventoryConstants.GetInventorySize(selectedCharacter.InventoryExtensions);
        }
    }

    /// <summary>
    /// Gets or sets the last requested player store.
    /// </summary>
    public WeakReference<Player>? LastRequestedPlayerStore { get; set; }

    /// <summary>
    /// Gets a value indicating whether opening the player store after entering the game is supported by this instance.
    /// </summary>
    protected virtual bool IsPlayerStoreOpeningAfterEnterSupported => true;

    /// <summary>
    /// Will be called when an item has been picked up by a player.
    /// </summary>
    /// <param name="item">The item that the player has picked up.</param>
    public async ValueTask OnPickedUpItemAsync(ILocateable item)
    {
        if (this.PlayerPickedUpItem is { } eventHandler)
        {
            await eventHandler((this, item)).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Atomically tries to add money to the character inventory.
    /// </summary>
    /// <param name="value">The amount of money to add.</param>
    /// <returns><c>True</c>, if the money was added; otherwise, <c>false</c>.</returns>
    internal bool TryAddInventoryMoney(int value)
    {
        if (value < 0)
        {
            return false;
        }

        var changed = false;
        lock (this._moneyLock)
        {
            if (this.SelectedCharacter is null)
            {
                return false;
            }

            var currentMoney = this.SelectedCharacter.Inventory?.Money ?? 0;
            var maxMoney = this.GameContext?.Configuration?.MaximumInventoryMoney ?? int.MaxValue;
            var newTotal = (long)currentMoney + value;
            if (newTotal < 0 || newTotal > maxMoney)
            {
                return false;
            }

            if (value == 0)
            {
                return true;
            }

            this.SelectedCharacter.ThrowNotInitializedProperty(this.SelectedCharacter.Inventory is null, nameof(
                this.SelectedCharacter.Inventory));
            if (this.SelectedCharacter.Inventory.Money != (int)newTotal)
            {
                this.SelectedCharacter.Inventory.Money = (int)newTotal;
                changed = true;
            }
        }

        if (changed)
        {
            _ = this.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync());
        }

        return true;
    }

    /// <summary>
    /// Atomically tries to remove money from the character inventory.
    /// </summary>
    /// <param name="value">The amount of money to remove.</param>
    /// <returns><c>True</c>, if the money was removed; otherwise, <c>false</c>.</returns>
    internal bool TryRemoveInventoryMoney(int value)
    {
        if (value < 0)
        {
            return false;
        }

        var changed = false;
        lock (this._moneyLock)
        {
            if (this.SelectedCharacter is null)
            {
                return false;
            }

            var currentMoney = this.SelectedCharacter.Inventory?.Money ?? 0;
            var newTotal = (long)currentMoney - value;
            if (newTotal < 0)
            {
                return false;
            }

            if (value == 0)
            {
                return true;
            }

            this.SelectedCharacter.ThrowNotInitializedProperty(this.SelectedCharacter.Inventory is null, nameof(
                this.SelectedCharacter.Inventory));
            if (this.SelectedCharacter.Inventory.Money != (int)newTotal)
            {
                this.SelectedCharacter.Inventory.Money = (int)newTotal;
                changed = true;
            }
        }

        if (changed)
        {
            _ = this.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync());
        }

        return true;
    }

    /// <summary>
    /// Atomically transfers money between the inventory and an opened vault.
    /// </summary>
    /// <param name="value">The amount of money to transfer.</param>
    /// <param name="depositToVault"><c>True</c> to deposit into vault; <c>false</c> to withdraw from vault.</param>
    /// <returns><c>True</c>, if the transfer succeeded; otherwise, <c>false</c>.</returns>
    internal bool TryTransferVaultMoney(int value, bool depositToVault)
    {
        if (value < 0 || (this.IsVaultLocked && !depositToVault))
        {
            return false;
        }

        var changed = false;
        lock (this._moneyLock)
        {
            if (this.Vault is not { } vault || this.SelectedCharacter?.Inventory is not { } inventory)
            {
                return false;
            }

            if (depositToVault)
            {
                var maxVaultMoney = this.GameContext?.Configuration?.MaximumVaultMoney ?? int.MaxValue;
                if ((long)inventory.Money - value < 0
                    || (long)vault.ItemStorage.Money + value > maxVaultMoney
                    || !vault.TryAddMoney(value))
                {
                    return false;
                }

                if (value > 0)
                {
                    inventory.Money -= value;
                    changed = true;
                }
            }
            else
            {
                var maxInventoryMoney = this.GameContext?.Configuration?.MaximumInventoryMoney ?? int.MaxValue;
                if ((long)inventory.Money + value > maxInventoryMoney
                    || !vault.TryRemoveMoney(value))
                {
                    return false;
                }

                if (value > 0)
                {
                    inventory.Money += value;
                    changed = true;
                }
            }
        }

        if (changed)
        {
            _ = this.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync());
        }

        return true;
    }

    private static Player? ResolveKillerPlayer(IAttacker? killer) => killer switch
    {
        Player player => player,
        IPlayerSurrogate surrogate => surrogate.Owner,
        Monster { SummonedBy: { } owner } => owner,
        _ => null,
    };

    private bool HasActiveTradeState()
    {
        var currentState = this.PlayerState.CurrentState;
        return currentState == GameLogic.PlayerState.TradeRequested
            || currentState == GameLogic.PlayerState.TradeButtonPressed
            || currentState == GameLogic.PlayerState.TradeOpened
            || this.BackupInventory is not null
            || this.TradingPartner is not null;
    }

    private bool TryScheduleDetachedTradeDeath(IAttacker? killer)
    {
        if (!this.HasActiveTradeState())
        {
            return false;
        }

        var killerPlayer = ResolveKillerPlayer(killer);
        if (killerPlayer is null || ReferenceEquals(killerPlayer, this))
        {
            return false;
        }

        if (Interlocked.Exchange(ref this._detachedTradeDeathPending, 1) != 0)
        {
            return true;
        }

        // Decouple trade cancellation + death completion from a foreign player's persistence scope
        // so we never block a held persistence lock awaiting another player's lock.
        using (ExecutionContext.SuppressFlow())
        {
            _ = Task.Run(() => this.RunDetachedTradeDeathAsync(killer));
        }

        return true;
    }

    private async Task RunDetachedTradeDeathAsync(IAttacker? killer)
    {
        try
        {
            if (!this.IsAlive
                || this.IsDisposing
                || this.IsDisposed
                || this.PlayerState.CurrentState == GameLogic.PlayerState.Dead
                || this.PlayerState.CurrentState.IsDisconnectedOrFinished())
            {
                return;
            }

            await this.CloseTradeIfNeededAsync().ConfigureAwait(false);
            await this.CompleteDeathAsync(killer).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Error cancelling trade and completing death for player {Player}.", this);
        }
        finally
        {
            Volatile.Write(ref this._detachedTradeDeathPending, 0);
        }
    }

    private async ValueTask CloseTradeIfNeededAsync()
    {
        var currentState = this.PlayerState.CurrentState;
        if (currentState == GameLogic.PlayerState.Dead)
        {
            return;
        }

        if (currentState == GameLogic.PlayerState.TradeRequested)
        {
            var acceptAction = new TradeAcceptAction();
            await acceptAction.HandleTradeAcceptAsync(this, false).ConfigureAwait(false);
            return;
        }

        if (currentState == GameLogic.PlayerState.TradeButtonPressed
            || currentState == GameLogic.PlayerState.TradeOpened
            || this.BackupInventory is not null
            || this.TradingPartner is not null)
        {
            var cancelAction = new TradeCancelAction();
            await cancelAction.CancelTradeAsync(this).ConfigureAwait(false);
        }
    }
}

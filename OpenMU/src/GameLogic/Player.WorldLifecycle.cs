// <copyright file="Player.WorldLifecycle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 选角、进出世界、单飞幂等断开连接与释放。
// 入口：SetSelectedCharacterAsync、DisconnectAsync。
// 协作：共享 Player.cs 持有的状态和依赖。
// 客户端通知、游戏状态变化及最终保存保持原有顺序。
namespace MUnique.OpenMU.GameLogic;

using System;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.PlugIns;

/// <content>
/// Character selection, world entry/exit, idempotent single-flight disconnect, and disposal members of <see cref="Player"/>.
/// </content>
public partial class Player
{
    private static readonly AsyncLocal<Player?> ActiveDisconnectPlayer = new();
    private readonly object _disconnectSync = new();
    private Task? _disconnectTask;
    private int _isDisconnecting;

    /// <summary>
    /// Gets a value indicating whether a disconnect operation has started for this player.
    /// </summary>
    internal bool IsDisconnecting => Volatile.Read(ref this._isDisconnecting) != 0;

    /// <summary>
    /// Sets the selected character.
    /// </summary>
    /// <param name="character">The character.</param>
    public async ValueTask SetSelectedCharacterAsync(Character? character)
    {
        if (this._selectedCharacter == character)
        {
            return;
        }

        if (character is null)
        {
            await this.LeaveSelectedCharacterAsync().ConfigureAwait(false);
            return;
        }

        this._selectedCharacter = character;
        await this.OnPlayerEnteredWorldAsync().ConfigureAwait(false);
        await this.PlayerEnteredWorld.SafeInvokeAsync(this).ConfigureAwait(false);

        this._appearanceData.RaiseAppearanceChanged();
    }

    /// <summary>
    /// Disconnects the player from the game. Concurrent callers join the same single-flight teardown task,
    /// while re-entrant callbacks from within the active teardown return immediately without deadlocking.
    /// </summary>
    public ValueTask DisconnectAsync()
    {
        if (ReferenceEquals(ActiveDisconnectPlayer.Value, this)
            || this.PlayerState.CurrentState == GameLogic.PlayerState.Finished)
        {
            return ValueTask.CompletedTask;
        }

        Task disconnectTask;
        lock (this._disconnectSync)
        {
            Volatile.Write(ref this._isDisconnecting, 1);
            disconnectTask = this._disconnectTask ??= this.DisconnectCoreAsync();
        }

        return disconnectTask.IsCompletedSuccessfully ? ValueTask.CompletedTask : new ValueTask(disconnectTask);
    }

    /// <summary>
    /// Removes the player from the game and saves its state.
    /// </summary>
    public async ValueTask RemoveFromGameAsync()
    {
        await this.CloseTradeIfNeededAsync().ConfigureAwait(false);

        if (this.Party is { } party)
        {
            await party.LeaveTemporarilyAsync(this).ConfigureAwait(false);
        }

        await this.HandleMoveToNextSafezoneAsync().ConfigureAwait(false);

        await this._mapTransitions.RemoveFromCurrentMapAsync().ConfigureAwait(false);

        await this._storages.RestoreTemporaryStorageItemsAsync().ConfigureAwait(false);

        this.OpenedNpc = null;

        await this.SetSelectedCharacterAsync(null).ConfigureAwait(false);
        await this.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);

        try
        {
            await this.SaveProgressAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Couldn't save when leaving the game. Player: {player}", this);
        }
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        try
        {
            await this.GameContext.RemovePlayerAsync(this).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(
                ex,
                "Error while removing player {Player} from the game context during disposal.",
                this);
        }

        await this._muHelperLazy.DisposeIfCreatedAsync().ConfigureAwait(false);

        this._petCommandManager?.Dispose();
        this._petCommandManager = null;
        this.LastAttackedTarget.SetTarget(null);

        this.PersistenceContext.Dispose();
        await this._mapTransitions.RemoveFromCurrentMapAsync().ConfigureAwait(false);
        await this._observerToWorldViewAdapter.ClearObservingObjectsListAsync().ConfigureAwait(false);
        this._observerToWorldViewAdapter.Dispose();
        this._movement.Dispose();
        await this.MagicEffectList.DisposeAsync().ConfigureAwait(false);
        this._respawnAfterDeathCts?.Dispose();
        (this._viewPlugIns as IDisposable)?.Dispose();

        this.PlayerDisconnected = null;
        this.PlayerEnteredWorld = null;
        this.PlayerLeftWorld = null;
        this.PlayerPickedUpItem = null;

        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <summary>
    /// Is called, when <see cref="DisconnectAsync"/> is called.
    /// </summary>
    protected virtual async ValueTask InternalDisconnectAsync()
    {
        await this.RemoveFromGameAsync().ConfigureAwait(false);
    }

    private async Task DisconnectCoreAsync()
    {
        var previous = ActiveDisconnectPlayer.Value;
        ActiveDisconnectPlayer.Value = this;
        try
        {
            await this.CloseTradeIfNeededAsync().ConfigureAwait(false);
            if (!await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Disconnected).ConfigureAwait(false))
            {
                return;
            }

            try
            {
                await this.RunTeardownWithFallbackSaveAsync().ConfigureAwait(false);
                await this.NotifyDisconnectedSubscribersAsync().ConfigureAwait(false);
            }
            finally
            {
                await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Finished).ConfigureAwait(false);
            }
        }
        finally
        {
            ActiveDisconnectPlayer.Value = previous;
        }
    }

    private async ValueTask RunTeardownWithFallbackSaveAsync()
    {
        try
        {
            await this.InternalDisconnectAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Error while disconnecting player {Player}; continuing the teardown.", this);
            try
            {
                await this.SaveProgressAsync().ConfigureAwait(false);
            }
            catch (Exception saveException)
            {
                this.Logger.LogError(
                    saveException,
                    "Couldn't save the progress of player {Player} after its teardown failed.",
                    this);
            }
        }
    }

    private async ValueTask NotifyDisconnectedSubscribersAsync()
    {
        if (this.PlayerDisconnected is not { } disconnectedEventHandler)
        {
            return;
        }

        this.PlayerDisconnected = null;
        foreach (var subscriber in disconnectedEventHandler.GetInvocationList())
        {
            try
            {
                await ((AsyncEventHandler<Player>)subscriber)(this).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                this.Logger.LogError(ex, "A PlayerDisconnected subscriber of player {Player} failed.", this);
            }
        }
    }

    private async ValueTask LeaveSelectedCharacterAsync()
    {
        if (this._muHelperLazy.IsValueCreated)
        {
            await this._muHelperLazy.Value.StopAsync().ConfigureAwait(false);
        }

        this.RemovePetCommandManager();
        this.LastAttackedTarget.SetTarget(null);
        this._comboStateLazy = null;
        lock (this._skillCooldowns)
        {
            this._skillCooldowns.Clear();
        }

        this._appearanceData.RaiseAppearanceChanged();

        await this.PlayerLeftWorld.SafeInvokeAsync(this).ConfigureAwait(false);

        (this.SkillList as IDisposable)?.Dispose();
        this.SkillList = null;

        if (this.DuelRoom is { } duelRoom)
        {
            if (!duelRoom.IsDuelist(this))
            {
                await duelRoom.RemoveSpectatorAsync(this).ConfigureAwait(false);
            }
            else if (duelRoom.State is DuelState.DuelRequested or DuelState.DuelAccepted)
            {
                await duelRoom.ResetAndDisposeAsync(DuelStartResult.FailedByError).ConfigureAwait(false);
            }
            else if (duelRoom.State is DuelState.DuelStarted)
            {
                await duelRoom.CancelDuelAsync().ConfigureAwait(false);
                if (this.GameContext.Configuration.DuelConfiguration?.Exit is { } exit)
                {
                    await this._mapTransitions.PlaceAtGateAsync(exit).ConfigureAwait(false);
                }
            }
        }

        this.DuelRoom = null;
        this._selectedCharacter = null;
    }

    private async ValueTask OnPlayerEnteredWorldAsync()
    {
        if (this.SelectedCharacter is not { } selectedCharacter)
        {
            throw new InvalidOperationException("The player has no selected character.");
        }

        if (selectedCharacter.CharacterClass is null)
        {
            throw new InvalidOperationException(
                $"The character '{selectedCharacter}' has no assigned character class.");
        }

        if (selectedCharacter.Inventory is null)
        {
            selectedCharacter.Inventory = this.PersistenceContext.CreateNew<ItemStorage>();
            this.GameContext.PlugInManager.GetPlugInPoint<ICharacterCreatedPlugIn>()?.CharacterCreated(
                this,
                selectedCharacter);
        }

        selectedCharacter.CurrentMap ??= selectedCharacter.CharacterClass?.HomeMap;
        this.AddMissingStatAttributes();

        this.Attributes = new ItemAwareAttributeSystem(
            this.Account!,
            selectedCharacter,
            this.GameContext.Configuration);
        this.Attributes[Stats.NearbyPartyMemberCount] = 0;
        this.Attributes[Stats.IsResting] = 0;
        this.LogInvalidInventoryItems();

        this._storages.CreateForCharacter(selectedCharacter);
        this.SkillList = new SkillList(this);
        this.SetReclaimableAttributesBeforeEnterGame();
        if (this.DetermineComboDefinition() is { } comboDefinition)
        {
            this._comboStateLazy = new Lazy<ComboStateMachine>(() => ComboStateMachine.Create(comboDefinition));
        }

        await this.SendInitialCharacterViewAsync().ConfigureAwait(false);

        this.Attributes.AttributeValueChanged += this.OnAttributeValueChanged;
        this.Attributes.GetOrCreateAttribute(Stats.TransformationSkin).ValueChanged +=
            this.OnTransformationSkinChanged;

        var ammoAttribute = this.Attributes.GetOrCreateAttribute(Stats.AmmunitionAmount);
        this.Attributes[Stats.AmmunitionAmount] = (float)(this.Inventory?.EquippedAmmunitionItem?.Durability ?? 0);
        ammoAttribute.ValueChanged += this.OnAmmunitionAmountChanged;

        if (this.Attributes[Stats.MaximumShield] > 0)
        {
            this.Attributes.GetComposableAttribute(Stats.ShieldRecoveryHiatus)?.AddElement(
                new SimpleElement(0, AggregateType.AddRaw));
            this.LastShieldRecoveryHiatusAccrual = DateTime.UtcNow;
        }

        await this.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        this._lastRegenerate = DateTime.UtcNow;

        await this.InvokeViewPlugInAsync<IUpdateRotationPlugIn>(p => p.UpdateRotationAsync()).ConfigureAwait(false);
        await this.ResetPetBehaviorAsync().ConfigureAwait(false);

        if (selectedCharacter.MuHelperConfiguration is { } muHelperConfiguration)
        {
            await this.InvokeViewPlugInAsync<IMuHelperConfigurationUpdatePlugIn>(
                p => p.UpdateMuHelperConfigurationAsync(muHelperConfiguration)).ConfigureAwait(false);
        }

        await this.RestoreWorldRoleAndOpenStoreAsync(selectedCharacter).ConfigureAwait(false);
    }

    private async ValueTask RestoreWorldRoleAndOpenStoreAsync(Character selectedCharacter)
    {
        if (selectedCharacter.CharacterStatus == CharacterStatus.GameMaster)
        {
            await this.MagicEffectList.AddEffectAsync(
                new MagicEffect(TimeSpan.FromMilliseconds((double)int.MaxValue), GMEffect)).ConfigureAwait(false);
        }

        var openStoreAction = new PlayerActions.PlayerStore.OpenStoreAction();
        await openStoreAction.RestoreAfterEnterWorldAsync(this, this.IsPlayerStoreOpeningAfterEnterSupported)
            .ConfigureAwait(false);
    }

    private async ValueTask SendInitialCharacterViewAsync()
    {
        await this.InvokeViewPlugInAsync<IUpdateCharacterStatsPlugIn>(p => p.UpdateCharacterStatsAsync())
            .ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<IUpdateInventoryListPlugIn>(p => p.UpdateInventoryListAsync())
            .ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<ISkillListViewPlugIn>(p => p.UpdateSkillListAsync()).ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<IApplyKeyConfigurationPlugIn>(p => p.ApplyKeyConfigurationAsync())
            .ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<IQuestStateResponsePlugIn>(p => p.ShowQuestStateAsync(null))
            .ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<ICurrentlyActiveQuestsPlugIn>(p => p.ShowActiveQuestsAsync())
            .ConfigureAwait(false);
    }
}

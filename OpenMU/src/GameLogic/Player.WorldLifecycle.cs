// <copyright file="Player.WorldLifecycle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 选角、进出世界、断开连接与释放。
// 入口：SetSelectedCharacterAsync、DisconnectAsync。
// 协作：共享 Player.cs 持有的状态和依赖。
// 客户端通知、游戏状态变化及最终保存保持原有顺序。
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

/// <summary>Manages character selection, world entry and ordered session teardown.</summary>
public partial class Player
{
    private readonly AsyncLock _worldLifecycleLock = new();

    private TaskCompletionSource? _disconnectCompletion;

    /// <summary>
    /// Sets the selected character.
    /// </summary>
    /// <param name="character">The character.</param>
    public ValueTask SetSelectedCharacterAsync(Character? character)
        => this.RunPersistenceExclusiveAsync(() => this.SetSelectedCharacterLockedAsync(character));

    /// <summary>
    /// Disconnects the player from the game. Recursive connection callbacks do not join themselves.
    /// </summary>
    public ValueTask DisconnectAsync() => this.BeginDisconnectAsync(join: false);

    /// <summary>Joins the active teardown through its last asynchronous state notification.</summary>
    /// <returns>The actual attempt, including a rejected transition with no teardown.</returns>
    public ValueTask DisconnectAndWaitAsync() => this.BeginDisconnectAsync(join: true);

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

        await this.RunPersistenceExclusiveAsync(this.RemoveSinglePlayerStateFromGameAsync).ConfigureAwait(false);
    }

    /// <summary>
    /// Runs an asynchronous operation serialized by this player's map-transition gate.
    /// </summary>
    /// <param name="work">The operation to execute.</param>
    internal ValueTask RunSerializedMapTransitionAsync(Func<ValueTask> work)
        => this._mapTransitions.RunSerializedTransitionAsync(work);

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        // A disposed player must never stay reachable from the game context: it would keep counting
        // towards the server's maximum player count (which turns real clients away) and keep its whole
        // object graph alive. The regular teardown removes it through the PlayerDisconnected event, but
        // a player which is disposed WITHOUT having been disconnected - a login or spawn which failed
        // after the player was already added to the game - never raises that event, and the fields
        // below drop the handler which could still do it. Removing here is the last line of defense,
        // and it is idempotent, so it does nothing on the regular path.
        try
        {
            await this.GameContext.RemovePlayerAsync(this).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            // Must not abort the rest of the disposal - the remaining resources have to be released.
            this.Logger.LogError(
                ex,
                "Error while removing player {Player} from the game context during disposal.",
                this);
        }

        await this._muHelperLazy.DisposeIfCreatedAsync().ConfigureAwait(false);

        this._petCommandManager?.Dispose();
        this._petCommandManager = null;
        this.LastAttackedTarget.SetTarget(null);

        await this._persistence.DisposeContextAsync().ConfigureAwait(false);
        await this._summon.RemoveAsync().ConfigureAwait(false);
        await this._mapTransitions.RemoveFromCurrentMapAsync().ConfigureAwait(false);
        this.UnsubscribeAttributeHandlers();
        this.DisposeCurrentMapPowerUps();
        await this._observerToWorldViewAdapter.ClearObservingObjectsListAsync().ConfigureAwait(false);
        this._observerToWorldViewAdapter.Dispose();
        this._movement.Dispose();
        await this.MagicEffectList.DisposeAsync().ConfigureAwait(false);
        this.ClearRespawnAfterDeathToken();
        (this._viewPlugIns as IDisposable)?.Dispose();

        this.PlayerDisconnected = null;
        this.PlayerEnteredWorld = null;
        this.PlayerLeftWorld = null;
        this.PlayerEnteredMap = null;
        this.PlayerLeftMap = null;
        this.PlayerPickedUpItem = null;
        this.Died = null;

        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <summary>
    /// Is called, when <see cref="DisconnectAsync"/> is called.
    /// </summary>
    protected virtual async ValueTask InternalDisconnectAsync()
    {
        await this.RemoveFromGameAsync().ConfigureAwait(false);
    }

    private async ValueTask SetSelectedCharacterLockedAsync(Character? character)
    {
        using (await this._worldLifecycleLock.LockAsync().ConfigureAwait(false))
        {
            await this.SetSelectedCharacterCoreAsync(character).ConfigureAwait(false);
        }
    }

    private async ValueTask RemoveSinglePlayerStateFromGameAsync()
    {
        using (await this._worldLifecycleLock.LockAsync().ConfigureAwait(false))
        {
            await this.HandleMoveToNextSafezoneAsync().ConfigureAwait(false);

            await this._mapTransitions.RemoveFromCurrentMapAsync().ConfigureAwait(false);

            if (this.ShopStorage is { } shopStorage)
            {
                using (await shopStorage.StoreLock.LockAsync().ConfigureAwait(false))
                {
                    shopStorage.StoreOpen = false;
                }
            }

            await this._storages.RestoreTemporaryStorageItemsAsync().ConfigureAwait(false);

            this.OpenedNpc = null;

            await this.SetSelectedCharacterCoreAsync(null).ConfigureAwait(false);
            await this.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
        }

        try
        {
            await this.SaveProgressAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Couldn't save when leaving the game. Player: {player}", this);
        }
    }

    private ValueTask BeginDisconnectAsync(bool join)
    {
        var active = Volatile.Read(ref this._disconnectCompletion);
        if (active is not null)
        {
            return join ? new ValueTask(active.Task) : ValueTask.CompletedTask;
        }

        var own = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        active = Interlocked.CompareExchange(ref this._disconnectCompletion, own, null);
        if (active is null)
        {
            return this.OwnDisconnectAsync(own);
        }

        return join ? new ValueTask(active.Task) : ValueTask.CompletedTask;
    }

    private async ValueTask OwnDisconnectAsync(TaskCompletionSource own)
    {
        try
        {
            await this.PerformDisconnectAsync().ConfigureAwait(false);
            own.TrySetResult();
        }
        catch (Exception ex)
        {
            own.TrySetException(ex);
            _ = own.Task.Exception;
            throw;
        }
        finally
        {
            Interlocked.CompareExchange(ref this._disconnectCompletion, null, own);
        }
    }

    private async ValueTask PerformDisconnectAsync()
    {
        await this.CloseTradeIfNeededAsync().ConfigureAwait(false);
        if (await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Disconnected).ConfigureAwait(false))
        {
            try
            {
                try
                {
                    await this.InternalDisconnectAsync().ConfigureAwait(false);
                }
                catch (Exception ex)
                {
                    // The subscribers below are what take the player out of the game context's player
                    // list - and, for a remote player, dispose it. A teardown which throws half way
                    // must not skip them: the state machine has already left the state this method
                    // needs to advance from, so no later call can raise the event again. The player
                    // would stay in the list, counting towards the server's maximum player count and
                    // keeping its whole object graph alive, until the process restarts.
                    this.Logger.LogError(
                        ex,
                        "Error while disconnecting player {Player}; continuing the teardown.",
                        this);

                    // Saving is the LAST step of the regular teardown (see RemoveFromGameAsync), so
                    // the throw above may well have skipped it. Without a save, continuing would turn
                    // the failure into silent data loss: the caller sees a successful logout, disposes
                    // this instance, and the next session loads the character from the database -
                    // rolled back to its last periodic save.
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

                if (this.PlayerDisconnected is { } disconnectedEventHandler)
                {
                    this.PlayerDisconnected = null;

                    // One by one instead of awaiting the multicast delegate: invoking a multicast
                    // ValueTask delegate awaits only the LAST subscriber's task, so the earlier ones
                    // (the removal from the game context's player list) would run unobserved and
                    // possibly still be in flight while the last one (which disposes a remote player)
                    // executes. Isolating each subscriber also keeps one failing handler from skipping
                    // the others - the handler list is already dropped, so nothing could re-run them.
                    foreach (var subscriber in disconnectedEventHandler.GetInvocationList())
                    {
                        try
                        {
                            await ((AsyncEventHandler<Player>)subscriber)(this).ConfigureAwait(false);
                        }
                        catch (Exception ex)
                        {
                            this.Logger.LogError(
                                ex,
                                "A PlayerDisconnected subscriber of player {Player} failed.",
                                this);
                        }
                    }
                }
            }
            finally
            {
                await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Finished).ConfigureAwait(false);
            }
        }
    }

    private async ValueTask SetSelectedCharacterCoreAsync(Character? character)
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

    private async ValueTask LeaveSelectedCharacterAsync()
    {
        try
        {
            if (this._muHelperLazy.IsValueCreated)
            {
                await this._muHelperLazy.Value.StopAsync().ConfigureAwait(false);
            }

            this.RemovePetCommandManager();
            await this._summon.RemoveAsync().ConfigureAwait(false);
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
                    // The other player did not respond (or the duel did not start yet); without this,
                    // the room and the other player's duel state would leak until a server restart.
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
        }
        finally
        {
            this.DuelRoom = null;
            this.UnsubscribeAttributeHandlers();
            this.DisposeCurrentMapPowerUps();
            this._selectedCharacter = null;
        }
    }

    private void UnsubscribeAttributeHandlers()
    {
        if (this.Attributes is not { } attributes)
        {
            return;
        }

        attributes.AttributeValueChanged -= this.OnAttributeValueChanged;
        attributes.GetOrCreateAttribute(Stats.TransformationSkin).ValueChanged -= this.OnTransformationSkinChanged;
        attributes.GetOrCreateAttribute(Stats.AmmunitionAmount).ValueChanged -= this.OnAmmunitionAmountChanged;
    }

    private async ValueTask OnPlayerEnteredWorldAsync()
    {
        if (this.SelectedCharacter is not { } selectedCharacter)
        {
            throw new InvalidOperationException($"The player has no selected character.");
        }

        if (selectedCharacter.CharacterClass is null)
        {
            throw new InvalidOperationException(
                $"The character '{selectedCharacter}' has no assigned character class.");
        }

        // For characters which got created on the database or with the admin panel,
        // it's possible that they're missing the inventory. In this case, we create it here
        // and initialize with default items.
        if (selectedCharacter!.Inventory is null)
        {
            selectedCharacter.Inventory = this.PersistenceContext.CreateNew<ItemStorage>();
            this.GameContext.PlugInManager.GetPlugInPoint<ICharacterCreatedPlugIn>()
                ?.CharacterCreated(this, selectedCharacter);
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
        this.Attributes.GetOrCreateAttribute(Stats.TransformationSkin).ValueChanged += this.OnTransformationSkinChanged;

        var ammoAttribute = this.Attributes.GetOrCreateAttribute(Stats.AmmunitionAmount);
        this.Attributes[Stats.AmmunitionAmount] = (float)(this.Inventory?.EquippedAmmunitionItem?.Durability ?? 0);
        ammoAttribute.ValueChanged += this.OnAmmunitionAmountChanged;

        if (this.Attributes[Stats.MaximumShield] > 0)
        {
            this.Attributes.GetComposableAttribute(Stats.ShieldRecoveryHiatus)
                ?.AddElement(new SimpleElement(0, AggregateType.AddRaw));
            this.LastShieldRecoveryHiatusAccrual = DateTime.UtcNow;
        }

        await this.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        this._lastRegenerate = DateTime.UtcNow;

        await this.InvokeViewPlugInAsync<IUpdateRotationPlugIn>(p => p.UpdateRotationAsync()).ConfigureAwait(false);
        await this.ResetPetBehaviorAsync().ConfigureAwait(false);

        if (selectedCharacter.MuHelperConfiguration is { } muHelperConfiguration)
        {
            await this.InvokeViewPlugInAsync<IMuHelperConfigurationUpdatePlugIn>(p
                => p.UpdateMuHelperConfigurationAsync(muHelperConfiguration)).ConfigureAwait(false);
        }

        await this.RestoreWorldRoleAndOpenStoreAsync(selectedCharacter).ConfigureAwait(false);
    }

    private async ValueTask RestoreWorldRoleAndOpenStoreAsync(Character selectedCharacter)
    {
        // Add GM mark (mu logo above character's head).
        if (selectedCharacter.CharacterStatus == CharacterStatus.GameMaster)
        {
            await this.MagicEffectList.AddEffectAsync(new MagicEffect(
            TimeSpan.FromMilliseconds((double)int.MaxValue),
            GMEffect)).ConfigureAwait(false);
        }

        // Restore previously opened Store.
        var openStoreAction = new PlayerActions.PlayerStore.OpenStoreAction();
        await openStoreAction.RestoreAfterEnterWorldAsync(this, this.IsPlayerStoreOpeningAfterEnterSupported)
            .ConfigureAwait(false);
    }

    private async ValueTask SendInitialCharacterViewAsync()
    {
        await this.InvokeViewPlugInAsync<IUpdateCharacterStatsPlugIn>(p => p.UpdateCharacterStatsAsync())
            .ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<IUpdateInventoryListPlugIn>(p => p.UpdateInventoryListAsync()).ConfigureAwait(
            false);
        await this.InvokeViewPlugInAsync<ISkillListViewPlugIn>(p => p.UpdateSkillListAsync()).ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<IApplyKeyConfigurationPlugIn>(p => p.ApplyKeyConfigurationAsync())
            .ConfigureAwait(false);
        await this.InvokeViewPlugInAsync<IQuestStateResponsePlugIn>(p => p.ShowQuestStateAsync(null)).ConfigureAwait(
            false); // Legacy quest system
        await this.InvokeViewPlugInAsync<ICurrentlyActiveQuestsPlugIn>(p => p.ShowActiveQuestsAsync()).ConfigureAwait(
            false); // New quest system
    }
}

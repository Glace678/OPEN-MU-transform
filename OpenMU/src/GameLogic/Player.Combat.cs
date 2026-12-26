// <copyright file="Player.Combat.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 玩家受击、持续伤害、死亡、再生与技能取消。
// 入口：AttackByAsync → HitAsync → OnDeathAsync。
// 协作：共享 Player.cs 持有的状态和依赖。
// 保持挥发性取消令牌的所有者检查和战斗通知先后。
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

/// <summary>Handles player combat, succession of hits, and defeat.</summary>
public partial class Player
{
    private SkillCancellationTokenSource? _skillCancelTokenSource;

    /// <summary>
    /// Gets the skill hit validator.
    /// </summary>
    public SkillHitValidator SkillHitValidator =>
        this._skillHitValidator ??= new SkillHitValidator(this.Logger, this.TimeProvider);

    /// <summary>
    /// Gets the magic effect list.
    /// </summary>
    public MagicEffectsList MagicEffectList { get; }

    /// <summary>
    /// Gets or sets the duel room in which the player is currently fighting or spectating.
    /// </summary>
    public DuelRoom? DuelRoom { get; set; }

    /// <summary>
    /// Gets the skill list.
    /// </summary>
    public ISkillList? SkillList { get; private set; }

    /// <inheritdoc />
    public ComboStateMachine? ComboState => this.Attributes?[Stats.IsSkillComboAvailable] > 0
        ? this._comboStateLazy?.Value : null;

    /// <inheritdoc/>
    public bool IsAlive { get; set; }

    /// <inheritdoc/>
    public DeathInformation? LastDeath { get; private set; }

    /// <inheritdoc/>
    public uint MaximumHealth => (uint)(this.Attributes?[Stats.MaximumHealth] ?? 0);

    /// <inheritdoc/>
    public uint CurrentHealth => (uint)(this.Attributes?[Stats.CurrentHealth] ?? 0);

    /// <inheritdoc/>
    IAttributeSystem IAttackable.Attributes => this.Attributes!;

    /// <inheritdoc/>
    IAttributeSystem IAttacker.Attributes => this.Attributes!;

    /// <summary>
    /// Gets the attribute system.
    /// </summary>
    public ItemAwareAttributeSystem? Attributes { get; private set; }

    /// <summary>
    /// Gets or sets the cancellation token source for the targeted skills with channeling.
    /// </summary>
    public SkillCancellationTokenSource? SkillCancelTokenSource
    {
        get => Volatile.Read(ref this._skillCancelTokenSource);
        set => Volatile.Write(ref this._skillCancelTokenSource, value);
    }

    /// <summary>Gets the tracker for independently cooled-down balance-v1 potions.</summary>
    internal PotionCooldownTracker BalanceV1PotionCooldowns => this._balanceV1PotionCooldownTracker;

    /// <inheritdoc />
    public async ValueTask KillInstantlyAsync()
    {
        if (this.Attributes is null)
        {
            throw new InvalidOperationException("AttributeSystem not set.");
        }

        var hitInfo = new HitInfo(
            (uint)this.Attributes[Stats.CurrentHealth],
            (uint)this.Attributes[Stats.CurrentShield],
            DamageAttributes.Undefined);
        this.Attributes[Stats.CurrentHealth] = 0;

        this.LastDeath = new DeathInformation(0, string.Empty, hitInfo, 0);
        await this.OnDeathAsync(null).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<HitInfo?> AttackByAsync(
        IAttacker attacker,
        SkillEntry? skill,
        bool isCombo,
        double damageFactor = 1.0,
        bool? isFinalStreakHit = null)
    {
        if (this.Attributes is null)
        {
            throw new InvalidOperationException("AttributeSystem not set.");
        }

        if (this.IsAttackBlockedBySafezone(attacker))
        {
            return null;
        }

        if (attacker is Player or AttackerSurrogate or Monster { SummonedBy: not null }
            && !(this.CurrentMiniGame?.AllowPlayerKilling ?? (this.GameContext.PvpEnabled
                || this.CurrentMap?.Definition.BattleZone is not null)))
        {
            return null;
        }

        var hitInfo = await attacker.CalculateDamageAsync(this, skill, isCombo, damageFactor).ConfigureAwait(false);

        if (skill?.Skill is not { } attackSkill || attackSkill.DamageType != DamageType.Fenrir)
        {
            attacker.ApplyAmmunitionConsumption(hitInfo);
        }

        if (hitInfo is { HealthDamage: 0, ShieldDamage: 0 })
        {
            await this.ShowMissAsync(attacker, hitInfo).ConfigureAwait(false);
            return hitInfo;
        }

        if (this.Attributes[Stats.IsAsleep] > 0)
        {
            await this.MagicEffectList.ClearAllEffectsProducingSpecificStatAsync(Stats.IsAsleep).ConfigureAwait(false);
        }

        if (Rand.NextRandomBool(this.Attributes[Stats.FullyRecoverHealthAfterHitChance]))
        {
            this.Attributes[Stats.CurrentHealth] = this.Attributes[Stats.MaximumHealth];
        }

        var manaFullyRecovered = Rand.NextRandomBool(this.Attributes[Stats.FullyRecoverManaAfterHitChance]);
        if (hitInfo.ManaToll > 0 || manaFullyRecovered)
        {
            this.Attributes[Stats.CurrentMana] = (manaFullyRecovered ? this.Attributes[Stats.MaximumMana]
                : this.Attributes[Stats.CurrentMana]) - hitInfo.ManaToll;
        }

        await this.HitAsync(hitInfo, attacker, skill?.Skill, isFinalStreakHit).ConfigureAwait(false);
        await this.DecreaseItemDurabilityAfterHitAsync(hitInfo, skill).ConfigureAwait(false);

        if (attacker as IPlayerSurrogate is { } playerSurrogate)
        {
            await playerSurrogate.Owner.AfterHitTargetAsync().ConfigureAwait(false);
        }

        if (attacker is Player attackerPlayer)
        {
            await attackerPlayer.AfterHitTargetAsync().ConfigureAwait(false);

            if (this.IsAlive && Rand.NextRandomBool(attackerPlayer.Attributes![Stats.MaceMasteryStunChance]))
            {
                await attackerPlayer.ApplyMaceMasteryStunEffectAsync(this).ConfigureAwait(false);
            }
        }

        return hitInfo;
    }

    /// <summary>
    /// Is called after the player successfully hit a target.
    /// </summary>
    public async ValueTask AfterHitTargetAsync()
    {
        this.Attributes![Stats.CurrentHealth] = Math.Max(
            this.Attributes[Stats.CurrentHealth] - this.Attributes[Stats.HealthLossAfterHit], 1);

        await this.DecreaseWeaponDurabilityAfterHitAsync().ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public ValueTask ReflectDamageAsync(IAttacker reflector, uint damage)
    {
        return this.HitAsync(this.GetHitInfo(damage, DamageAttributes.Reflected, reflector), reflector, null);
    }

    /// <inheritdoc/>
    public ValueTask ApplyPoisonDamageAsync(IAttacker initialAttacker, uint damage)
    {
        return this.HitAsync(new HitInfo(damage, 0, DamageAttributes.Poison), initialAttacker, null);
    }

    /// <inheritdoc/>
    public ValueTask ApplyBleedingDamageAsync(IAttacker initialAttacker, uint damage)
    {
        return this.HitAsync(
            this.GetHitInfo(damage, DamageAttributes.Undefined, initialAttacker),
            initialAttacker,
            null);
    }

    /// <summary>
    /// Is called after the player killed a <see cref="Monster"/>.
    /// Adds recovered mana and health to the player attributes.
    /// </summary>
    public async ValueTask AfterKilledMonsterAsync()
    {
        foreach (var recoverAfterMonsterKill in Stats.AfterMonsterKillRegenerationAttributes)
        {
            var multiplier = this.Attributes![recoverAfterMonsterKill.RegenerationMultiplier];
            var maximum = this.Attributes[recoverAfterMonsterKill.MaximumAttribute];
            var absoluteRecovery = this.Attributes[recoverAfterMonsterKill.AbsoluteAttribute];
            var additionalValue = (uint)((multiplier * maximum) + absoluteRecovery);
            this.Attributes[recoverAfterMonsterKill.CurrentAttribute] = (uint)Math.Min(
                this.Attributes[recoverAfterMonsterKill.MaximumAttribute],
                this.Attributes[recoverAfterMonsterKill.CurrentAttribute] + additionalValue);
        }
    }

    /// <summary>
    /// Tries to consume the <see cref="Skill.ConsumeRequirements"/> of a skill.
    /// </summary>
    /// <param name="skillEntry">The skill entry of the skill which should get performed.</param>
    /// <returns>
    ///     <c>True</c>, if the <see cref="Skill.ConsumeRequirements"/> and <see cref="Skill.Requirements"/>
    ///     are being met, and the <see cref="Skill.ConsumeRequirements"/> have been consumed; Otherwise, <c>false</c>.
    /// </returns>
    public ValueTask<bool> TryConsumeForSkillAsync(SkillEntry skillEntry)
    {
        lock (this._skillCooldowns)
        {
            return ValueTask.FromResult(this.TryConsumeForSkill(skillEntry));
        }
    }

    /// <summary>
    /// Atomically claims the channeled skill slot if no channeled skill is currently active.
    /// </summary>
    /// <param name="cancellationTokenSource">The token source for the new skill.</param>
    /// <returns><see langword="true"/> if the slot was claimed; otherwise, <see langword="false"/>.</returns>
    internal bool TryClaimSkillCancelTokenSource(SkillCancellationTokenSource cancellationTokenSource)
    {
        return Interlocked.CompareExchange(ref this._skillCancelTokenSource, cancellationTokenSource, null) is null;
    }

    /// <summary>
    /// Atomically releases and disposes the channeled skill token source if it still matches <paramref name="expected"/>.
    /// </summary>
    /// <param name="expected">The expected token source owned by the caller.</param>
    internal void ReleaseSkillCancelTokenSource(SkillCancellationTokenSource expected)
    {
        if (ReferenceEquals(Interlocked.CompareExchange(ref this._skillCancelTokenSource, null, expected), expected))
        {
            expected.Dispose();
        }
    }

    /// <summary>
    /// Is called after the player killed a <see cref="Player"/>.
    /// Increment PK Level.
    /// </summary>
    /// <param name="killedPlayer">The player killed.</param>
    internal async ValueTask AfterKilledPlayerAsync(Player killedPlayer)
    {
        if (this.DuelRoom?.State == DuelState.DuelStarted)
        {
            return;
        }

        var killedPlayerState = killedPlayer.SelectedCharacter?.State;
        if (killedPlayerState is null)
        {
            return;
        }

        if (killedPlayerState >= HeroState.PlayerKiller1stStage)
        {
            // Killing PKs is allowed.
            return;
        }

        if (killedPlayerState <= HeroState.PlayerKillWarning
            && this.IsSelfDefenseActive(killedPlayer))
        {
            // Self-defense is allowed.
            return;
        }

        // Killing a rival guild member (hostility) is allowed without PK penalty.
        if (this.GuildStatus is { } killerStatus
            && killedPlayer.GuildStatus is { } killedStatus
            && this.GameContext is IGameServerContext serverContext
            && serverContext.AreGuildsRival(killerStatus.GuildId, killedStatus.GuildId))
        {
            return;
        }

        if (this._selectedCharacter!.State != HeroState.PlayerKiller2ndStage)
        {
            if (this._selectedCharacter.State < HeroState.Normal)
            {
                this._selectedCharacter.State = HeroState.PlayerKillWarning;
            }
            else
            {
                this._selectedCharacter.State++;
            }
        }

        this._selectedCharacter.StateRemainingSeconds += (int)TimeSpan.FromHours(1).TotalSeconds;
        this._selectedCharacter.PlayerKillCount += 1;
        await this.ForEachWorldObserverAsync<IUpdateCharacterHeroStatePlugIn>(
            o => o.UpdateCharacterHeroStateAsync(this),
            true).ConfigureAwait(false);
    }

    /// <summary>
    /// Disposes the cancellation token source of a pending respawn after a death, because the
    /// player is respawning now.
    /// </summary>
    internal void ClearRespawnAfterDeathToken()
    {
        var source = Interlocked.Exchange(ref this._respawnAfterDeathCts, null);
        if (source is null)
        {
            return;
        }

        try
        {
            source.Cancel();
        }
        finally
        {
            source.Dispose();
        }
    }

    private async ValueTask ShowMissAsync(IAttacker attacker, HitInfo hitInfo)
    {
        await this.InvokeViewPlugInAsync<IShowHitPlugIn>(p => p.ShowHitAsync(this, hitInfo)).ConfigureAwait(false);
        if (attacker is IWorldObserver observer)
        {
            await observer.InvokeViewPlugInAsync<IShowHitPlugIn>(p => p.ShowHitAsync(this, hitInfo))
                .ConfigureAwait(false);
        }
    }

    private bool TryConsumeForSkill(SkillEntry skillEntry)
    {
        if (skillEntry.Skill is not { } skill || this.Attributes is not { } attributes)
        {
            return false;
        }

        var now = Environment.TickCount64;
        if ((skill.CooldownSeconds > 0 && this._skillCooldowns.GetValueOrDefault(skill.Number) > now)
            || skill.Requirements.Any(r => r.MinimumValue > attributes[r.Attribute])
            || skill.ConsumeRequirements.Any(r => this.GetRequiredValue(r, skillEntry) > attributes[r.Attribute]))
        {
            return false;
        }

        foreach (var requirement in skill.ConsumeRequirements)
        {
            attributes[requirement.Attribute] -= this.GetRequiredValue(requirement, skillEntry);
        }

        if (skill.CooldownSeconds > 0)
        {
            this._skillCooldowns[skill.Number] = now + (skill.CooldownSeconds * 1000L);
        }

        return true;
    }

    private async ValueTask HitAsync(HitInfo hitInfo, IAttacker attacker, Skill? skill, bool? isFinalStreakHit = null)
    {
        this._summon.RegisterHit(attacker);
        var healthDamage = hitInfo.HealthDamage;
        int shieldAfterHit = (int)(this.Attributes![Stats.CurrentShield] - hitInfo.ShieldDamage);
        if (shieldAfterHit < 0)
        {
            this.Attributes[Stats.CurrentShield] = 0;
            healthDamage += (uint)(shieldAfterHit * (-1));
        }
        else
        {
            this.Attributes[Stats.CurrentShield] = shieldAfterHit;
        }

        this.Attributes[Stats.CurrentHealth] -= healthDamage;

        if (isFinalStreakHit.HasValue)
        {
            hitInfo.Attributes |= DamageAttributes.RageFighterStreakHit;

            if (isFinalStreakHit.Value || this.Attributes[Stats.CurrentHealth] < 1)
            {
                hitInfo.Attributes |= DamageAttributes.RageFighterStreakFinalHit;
            }
        }

        await this.InvokeViewPlugInAsync<IShowHitPlugIn>(p => p.ShowHitAsync(this, hitInfo)).ConfigureAwait(false);
        if (attacker is IWorldObserver observer)
        {
            await observer.InvokeViewPlugInAsync<IShowHitPlugIn>(p => p.ShowHitAsync(this, hitInfo)).ConfigureAwait(
                false);
        }

        this.GameContext.PlugInManager.GetPlugInPoint<IAttackableGotHitPlugIn>()?.AttackableGotHit(
            this,
            attacker,
            hitInfo);

        if (this.Attributes[Stats.CurrentHealth] < 1)
        {
            this.LastDeath = new DeathInformation(attacker.Id, attacker.GetName(), hitInfo, skill?.Number ?? 0);
            await this.OnDeathAsync(attacker).ConfigureAwait(false);
        }

        this.ScheduleHitReflection(hitInfo, attacker);
    }

    private async ValueTask OnDeathAsync(IAttacker? killer)
    {
        if (this.PlayerState.CurrentState == GameLogic.PlayerState.Dead
            || this.PlayerState.CurrentState.IsDisconnectedOrFinished()
            || Volatile.Read(ref this._detachedTradeDeathPending) != 0)
        {
            return;
        }

        if (this.TryScheduleDetachedTradeDeath(killer))
        {
            return;
        }

        await this.CloseTradeIfNeededAsync().ConfigureAwait(false);
        await this.CompleteDeathAsync(killer).ConfigureAwait(false);
    }

    private async ValueTask CompleteDeathAsync(IAttacker? killer)
    {
        if (!await this.PlayerState.TryAdvanceToAsync(GameLogic.PlayerState.Dead).ConfigureAwait(false))
        {
            return;
        }

        await this._movement.StopWalkingAsync().ConfigureAwait(false);
        this.IsAlive = false;
        if (this.IsDisposed || this.IsDisposing || this.PlayerState.CurrentState != GameLogic.PlayerState.Dead)
        {
            return;
        }

        var respawnSource = new CancellationTokenSource();
        var respawnToken = respawnSource.Token;
        Interlocked.Exchange(ref this._respawnAfterDeathCts, respawnSource)?.Dispose();
        await this.ForEachWorldObserverAsync<IObjectGotKilledPlugIn>(p => p.ObjectGotKilledAsync(this, killer), true)
            .ConfigureAwait(false);

        if (killer is Player killerAfterKilled
            && !(killerAfterKilled.GuildWarContext?.Score is { } score && score == this.GuildWarContext?.Score)
            && this.CurrentMiniGame?.AllowPlayerKilling is not true)
        {
            await killerAfterKilled.AfterKilledPlayerAsync(this).ConfigureAwait(false);
        }

        // TODO: Drop items
        _ = this.RespawnAfterDeathAsync(respawnToken);

        if (this.GameContext.PlugInManager.GetPlugInPoint<IAttackableGotKilledPlugIn>() is { } plugInPoint)
        {
            await plugInPoint.AttackableGotKilledAsync(this, killer).ConfigureAwait(false);
        }

        if (this.LastDeath is { } deathInformation)
        {
            this.Died?.Invoke(this, deathInformation);
        }
    }

    private async Task RespawnAfterDeathAsync(CancellationToken cancellationToken)
    {
        try
        {
            await Task.Delay(3000, cancellationToken).ConfigureAwait(false);

            if (cancellationToken.IsCancellationRequested || this.CurrentMap is null)
            {
                return;
            }

            await this._summon.RemoveAsync().ConfigureAwait(false);

            await this.MagicEffectList.ClearEffectsAfterDeathAsync().ConfigureAwait(false);
            this.SetReclaimableAttributesToMaximum();
            await this.RespawnAtAsync(await this._mapTransitions.GetSpawnGateOfCurrentMapAsync().ConfigureAwait(
                false)).ConfigureAwait(false);
            await this.RespawnOfDuelPartnerIfInDuelAsync().ConfigureAwait(false);
        }
        catch (OperationCanceledException)
        {
            // Intended exception, so no need to handle that.
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "Unexpected error during respawning the character {this}: {ex}", this, ex);
        }
    }

    /// <summary>
    /// Called when this player is in a duel and was killed.
    /// Sets the player back to its starting position and reclaims the attributes
    /// so that they're ready for the next round.
    /// </summary>
    private async ValueTask RespawnOfDuelPartnerIfInDuelAsync()
    {
        if (this.DuelRoom is not { State: DuelState.DuelStarted } duelRoom || !duelRoom.IsDuelist(this))
        {
            return;
        }

        var duelPartner = duelRoom.Requester == this ? duelRoom.Opponent : duelRoom.Requester;
        if (duelPartner is not { IsAlive: true, CurrentMap: not null }
            || duelRoom.GetSpawnGate(duelPartner) is not { } partnerSpawnGate)
        {
            return;
        }

        duelPartner.IsAlive = false; // Avoid ending the duel...
        duelPartner.SetReclaimableAttributesToMaximum();
        await duelPartner.RespawnAtAsync(partnerSpawnGate).ConfigureAwait(false);
    }

    private SkillComboDefinition? DetermineComboDefinition()
    {
        var characterClass = this.SelectedCharacter!.CharacterClass;

        var remainingClasses = this.GameContext.Configuration.CharacterClasses.Count + 1;
        while (characterClass is { } && remainingClasses-- > 0)
        {
            if (characterClass.ComboDefinition is { } comboDefinition)
            {
                return comboDefinition;
            }

            // Check previous class.
            characterClass = this.GameContext.Configuration.CharacterClasses.FirstOrDefault(c
                => c.NextGenerationClass == characterClass);
        }

        return null;
    }

    /// <summary>Stops delayed damage from recursively starting another reflection.</summary>
    /// <param name="attributes">The incoming hit flags.</param>
    /// <returns>Whether ordinary reflection may be scheduled.</returns>
    internal static bool CanReflectDamage(DamageAttributes attributes)
        => (attributes & (DamageAttributes.Poison | DamageAttributes.Reflected)) == 0;

    private void ScheduleHitReflection(HitInfo hitInfo, IAttacker attacker)
    {
        if (!CanReflectDamage(hitInfo.Attributes))
        {
            // Neither poison nor already-reflected damage starts another reflection.
            return;
        }

        if (attacker is not (IAttackable or AttackerSurrogate))
        {
            return;
        }

        var attackableAttacker = attacker is AttackerSurrogate surrogate ? surrogate.Owner : (IAttackable)attacker;

        var reflectPercentage = this.Attributes![Stats.DamageReflection];
        if (reflectPercentage > 0)
        {
            var reflectedDamage = (hitInfo.HealthDamage + hitInfo.ShieldDamage) * reflectPercentage;
            ReflectDamage((int)reflectedDamage, attackableAttacker);
        }

        // Raven does not cause full reflect.
        if (attacker is not AttackerSurrogate)
        {
            var fullReflectChance = this.Attributes[Stats.FullyReflectDamageAfterHitChance];
            if (fullReflectChance > 0 && Rand.NextRandomBool(fullReflectChance))
            {
                var reflectedDamage = attackableAttacker is Player
                    ? hitInfo.HealthDamage + hitInfo.ShieldDamage
                    : attackableAttacker.Attributes[Stats.MaximumPhysBaseDmg];
                ReflectDamage((int)reflectedDamage, attackableAttacker);
            }
        }

        void ReflectDamage(int reflectedDamage, IAttackable attackable)
        {
            if (reflectedDamage <= 0)
            {
                return;
            }

            _ = Task.Run(async () =>
            {
                await Task.Delay(500).ConfigureAwait(false);
                if (attackable.IsAlive)
                {
                    await attackable.ReflectDamageAsync(this, (uint)reflectedDamage).ConfigureAwait(false);
                }
            });
        }
    }
}

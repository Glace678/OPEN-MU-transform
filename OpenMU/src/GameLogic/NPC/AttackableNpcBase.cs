// <copyright file="AttackableNpcBase.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// An abstract base class for an <see cref="IAttackable"/> <see cref="NonPlayerCharacter"/>.
/// </summary>
public abstract class AttackableNpcBase : NonPlayerCharacter, IAttackable
{
    private const byte MaximumDropDistance = 2;

    private readonly IEventStateProvider? _eventStateProvider;
    private readonly IDropGenerator _dropGenerator;
    private readonly PlugInManager _plugInManager;
    private readonly List<IDisposable> _registrations = new();

    private CancellationTokenSource? _respawnCancellation;

    internal void CancelRespawn()
    {
        if (Interlocked.Exchange(ref this._respawnCancellation, null) is { } previous)
        {
            _ = previous.CancelAsync();
        }
    }

    private int _health;
    private int _isAlive;

    /// <summary>
    /// Initializes a new instance of the <see cref="AttackableNpcBase" /> class.
    /// </summary>
    /// <param name="spawnInfo">The spawn information.</param>
    /// <param name="stats">The stats.</param>
    /// <param name="map">The map.</param>
    /// <param name="eventStateProvider">The event state provider.</param>
    /// <param name="dropGenerator">The drop generator.</param>
    /// <param name="plugInManager">The plug in manager.</param>
    protected AttackableNpcBase(MonsterSpawnArea spawnInfo, MonsterDefinition stats, GameMap map,
        IEventStateProvider? eventStateProvider, IDropGenerator dropGenerator, PlugInManager plugInManager)
        : base(spawnInfo, stats, map)
    {
        this._eventStateProvider = eventStateProvider;
        this._dropGenerator = dropGenerator;
        this._plugInManager = plugInManager;
        this.MagicEffectList = new MagicEffectsList(this);
        this.Attributes = new MonsterAttributeHolder(this);
    }

    /// <summary>
    /// Occurs when this instance died.
    /// </summary>
    public event EventHandler<DeathInformation>? Died;

    /// <inheritdoc />
    public IAttributeSystem Attributes { get; }

    /// <inheritdoc />
    public MagicEffectsList MagicEffectList { get; }

    /// <inheritdoc />
    public bool IsAlive
    {
        get => Volatile.Read(ref this._isAlive) != 0;
        private set => Interlocked.Exchange(ref this._isAlive, value ? 1 : 0);
    }

    /// <summary>
    /// Gets a value indicating whether this <see cref="IAttackable" /> is currently teleporting and can't be directly targeted.
    /// It can still receive damage, if the teleport target coordinates are within an target skill area for area attacks.
    /// </summary>
    /// <value>
    ///   <c>true</c> if teleporting; otherwise, <c>false</c>.
    /// </value>
    /// <remarks>Teleporting for monsters or npcs is not implemented yet.</remarks>
    public bool IsTeleporting => false;

    /// <inheritdoc />
    public DeathInformation? LastDeath { get; protected set; }

    /// <inheritdoc/>
    public override Point Position
    {
        get => base.Position;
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
        if (base.Position == value)
        {
            return false;
        }

        base.Position = value;
        return true;
    }

    internal void NotifyMapPosition() => this._plugInManager?.GetPlugInPoint<IAttackableMovedPlugIn>()?.AttackableMoved(this);

    /// <summary>
    /// Gets or sets the current health.
    /// </summary>
    public int Health
    {
        get => Math.Max(Volatile.Read(ref this._health), 0);
        set => Interlocked.Exchange(ref this._health, value);
    }

    private uint CampaignZen => this._dropGenerator is DefaultDropGenerator && this is Monster monster
        ? monster.CampaignZen : 0;

    private bool ShouldRespawn => this.SpawnArea.SpawnTrigger == SpawnTrigger.Automatic
                                  || (this.SpawnArea.SpawnTrigger == SpawnTrigger.AutomaticDuringEvent
                                      && (this._eventStateProvider?.IsEventRunning ?? false))
                                  || (this.SpawnArea.SpawnTrigger == SpawnTrigger.AutomaticDuringWave
                                      && (this._eventStateProvider?.IsSpawnWaveActive(this.SpawnArea.WaveNumber)
                                      ?? false));

    /// <inheritdoc />
    public async ValueTask<HitInfo?> AttackByAsync(IAttacker attacker, SkillEntry? skill, bool isCombo,
        double damageFactor = 1.0, bool? isFinalStreakHit = null)
    {
        if (this.Definition.ObjectKind == NpcObjectKind.Guard
            || this.IsAttackBlockedBySafezone(attacker)
            || !this.CanBeAttackedBy(attacker))
        {
            return null;
        }

        var hitInfo = await attacker.CalculateDamageAsync(this, skill, isCombo, damageFactor).ConfigureAwait(false);

        if (skill?.Skill is not { } attackSkill || attackSkill.DamageType != DamageType.Fenrir)
        {
            attacker.ApplyAmmunitionConsumption(hitInfo);
        }

        await this.HitAsync(hitInfo, attacker, skill?.Skill, isFinalStreakHit).ConfigureAwait(false);

        if (hitInfo.HealthDamage > 0)
        {
            if (this.Attributes[Stats.IsAsleep] > 0)
            {
                await this.MagicEffectList.ClearAllEffectsProducingSpecificStatAsync(Stats.IsAsleep).ConfigureAwait(false);
            }

            if (attacker is Player player)
            {
                await player.AfterHitTargetAsync().ConfigureAwait(false);

                if (this.IsAlive && Rand.NextRandomBool(player.Attributes![Stats.MaceMasteryStunChance]))
                {
                    await player.ApplyMaceMasteryStunEffectAsync(this).ConfigureAwait(false);
                }
            }

            if (attacker as IPlayerSurrogate is { } playerSurrogate)
            {
                await playerSurrogate.Owner.AfterHitTargetAsync().ConfigureAwait(false);
            }
        }

        return hitInfo;
    }

    /// <inheritdoc />
    public abstract ValueTask ReflectDamageAsync(IAttacker reflector, uint damage);

    /// <inheritdoc />
    public abstract ValueTask ApplyPoisonDamageAsync(IAttacker initialAttacker, uint damage);

    /// <inheritdoc />
    public abstract ValueTask ApplyBleedingDamageAsync(IAttacker initialAttacker, uint damage);

    /// <inheritdoc/>
    public ValueTask KillInstantlyAsync()
    {
        throw new NotImplementedException();
    }

    /// <inheritdoc/>
    public override void Initialize()
    {
        base.Initialize();
        this.Health = this.SpawnArea.MaximumHealthOverride ?? (int)this.Attributes[Stats.MaximumHealth];
        this.IsAlive = true;
    }

    /// <summary>
    /// Reloads the attributes from the <see cref="NonPlayerCharacter.Definition"/>, so that changes
    /// to the monster definition take effect on this already spawned instance.
    /// </summary>
    public void ReloadAttributes()
    {
        (this.Attributes as MonsterAttributeHolder)?.ApplyChanges();
    }

    /// <summary>
    /// Registers a disposable (e.g. a configuration change registration) to be disposed
    /// together with this instance.
    /// </summary>
    /// <param name="disposable">The disposable.</param>
    public void RegisterDisposable(IDisposable disposable)
    {
        this._registrations.Add(disposable);
    }

    /// <inheritdoc/>
    protected override void Dispose(bool managed)
    {
        if (managed)
        {
            this.CancelRespawn();
            this.Died = null;
            this.IsAlive = false;
            foreach (var registration in this._registrations)
            {
                registration.Dispose();
            }

            this._registrations.Clear();
        }

        base.Dispose(managed);
    }

    /// <summary>
    /// Called when the object is removed from the map.
    /// </summary>
    protected virtual void OnRemoveFromMap()
    {
        // can be overwritten to do additional stuff.
    }

    /// <summary>
    /// Hits this instance with the specified hit information.
    /// </summary>
    /// <param name="hitInfo">The hit information.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="skill">The skill.</param>
    /// <param name="isFinalStreakHit">
    ///     Not <c>null</c> when it's a rage fighter multiple hit skill:
    ///     <c>true</c>, if it's the final hit;
    ///     <c>false</c>, for other hits.
    /// </param>
    protected async ValueTask HitAsync(HitInfo hitInfo, IAttacker attacker, Skill? skill, bool? isFinalStreakHit = null)
    {
        if (!this.IsAlive)
        {
            return;
        }

        var killed = this.TryHit(hitInfo.HealthDamage + hitInfo.ShieldDamage, attacker);

        var player = this.GetHitNotificationTarget(attacker);
        var finaleCharacter = killed && this is Monster { FinaleBudget: { IsFinalBoss: true } }
            ? player?.SelectedCharacter : null;
        if (player is not null)
        {
            if (isFinalStreakHit.HasValue)
            {
                hitInfo.Attributes |= DamageAttributes.RageFighterStreakHit;

                if (isFinalStreakHit.Value || killed)
                {
                    hitInfo.Attributes |= DamageAttributes.RageFighterStreakFinalHit;
                }
            }

            await player.InvokeViewPlugInAsync<IShowHitPlugIn>(p => p.ShowHitAsync(this, hitInfo)).ConfigureAwait(false);
            player.GameContext.PlugInManager.GetPlugInPoint<IAttackableGotHitPlugIn>()?.AttackableGotHit(this, attacker, hitInfo);
        }

        if (killed)
        {
            this.LastDeath = new DeathInformation(attacker.Id, attacker.GetName(), hitInfo, skill?.Number ?? 0);
            await this.OnDeathAsync(attacker).ConfigureAwait(false);
            if (finaleCharacter is not null && player is not null)
            {
                await SoloTidesFinale.RecordAfterKillAsync(player, finaleCharacter, this).ConfigureAwait(false);
            }

            this.Died?.Invoke(this, this.LastDeath);
            if (!this.ShouldRespawn)
            {
                await this.RemoveFromMapAndDisposeAsync().ConfigureAwait(false);
            }
            else if (!this.IsDisposing && !this.IsDisposed && ReferenceEquals(this.CurrentMap.GetObject(this.Id), this))
            {
                this.ScheduleRespawn(attacker);
            }
        }
    }

    /// <summary>
    /// Gets the target of a hit notification.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <returns>The target player of a hit notification.</returns>
    protected virtual Player? GetHitNotificationTarget(IAttacker attacker)
    {
        return attacker as Player ?? (attacker as IPlayerSurrogate)?.Owner;
    }

    /// <summary>
    /// Determines whether the specified attacker may attack this NPC.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    /// <returns><see langword="true"/> when the attack is allowed; otherwise, <see langword="false"/>.</returns>
    protected virtual bool CanBeAttackedBy(IAttacker attacker) => true;

    /// <summary>
    /// Registers the hit.
    /// </summary>
    /// <param name="attacker">The attacker.</param>
    protected virtual void RegisterHit(IAttacker attacker)
    {
        // can be overwritten
    }

    /// <summary>
    /// Atomically restores health without exceeding the specified maximum.
    /// </summary>
    /// <param name="amount">The maximum amount of health to restore.</param>
    /// <param name="maximumHealth">The maximum health after the restoration.</param>
    /// <returns>The restored health.</returns>
    protected int RestoreHealth(int amount, int maximumHealth)
    {
        if (amount <= 0 || maximumHealth <= 0)
        {
            return 0;
        }

        while (true)
        {
            var currentHealth = Volatile.Read(ref this._health);
            if (currentHealth <= 0 || currentHealth >= maximumHealth)
            {
                return 0;
            }

            var restoredHealth = Math.Min(amount, maximumHealth - currentHealth);
            if (Interlocked.CompareExchange(
                    ref this._health,
                    currentHealth + restoredHealth,
                    currentHealth) == currentHealth)
            {
                return restoredHealth;
            }
        }
    }

    /// <summary>
    /// Called when this instance died.
    /// </summary>
    /// <param name="attacker">The attacker which killed this instance.</param>
    protected virtual async ValueTask OnDeathAsync(IAttacker attacker)
    {
        await this.ForEachWorldObserverAsync<IObjectGotKilledPlugIn>(p => p.ObjectGotKilledAsync(this, attacker), true)
            .ConfigureAwait(false);

        var player = this.GetHitNotificationTarget(attacker);
        if (player is { })
        {
            var characterAtKill = player.SelectedCharacter;
            var experienceShares = player.Party is { } party
                ? await party.DistributeExperienceAfterKillAsync(this, player).ConfigureAwait(false)
                : [new ExperienceShare(player, await player.AddExpAfterKillAsync(this).ConfigureAwait(false))];
            if (attacker == player)
            {
                await player.AfterKilledMonsterAsync().ConfigureAwait(false);
            }

            if (player.GameContext.PlugInManager.GetPlugInPoint<IAttackableGotKilledPlugIn>() is { } plugInPoint)
            {
                await plugInPoint.AttackableGotKilledAsync(this, attacker).ConfigureAwait(false);
            }

            if (!this.IsSummonedMonster && player.SelectedCharacter is { } selectedCharacter)
            {
                if (selectedCharacter.State > HeroState.Normal)
                {
                    selectedCharacter.StateRemainingSeconds -= (int)this.Attributes[Stats.Level];
                }

                var campaignZen = this.CampaignZen;
                if (campaignZen > 0 && ReferenceEquals(characterAtKill, selectedCharacter) && player.CurrentMap == this.CurrentMap)
                {
                    if (player.Party is { } lootParty)
                    {
                        var eligible = experienceShares.Where(s => lootParty.IsEligibleForMoney(s.Player, player)).ToArray();
                        var tide = (player.GameContext as GameContext)?.GetSoloTidesLocalTide(this.CurrentMap.Id) ?? 0;
                        var pool = SoloTidesPopulation.GetSharedZenPool(campaignZen, eligible.Length, tide);
                        var shares = MoneyDistribution.CreateShares(pool, eligible);
                        _ = MoneyDistribution.TryPayExactShares(shares, recipient => lootParty.IsEligibleForMoney(recipient, player));
                    }
                    else
                    {
                        _ = MoneyDistribution.TryPayExact(player, campaignZen);
                    }
                }

                _ = this.DropItemDelayedAsync(player, experienceShares); // don't wait for completion.
            }
        }
    }

    private void ScheduleRespawn(IAttacker attacker)
    {
        var respawnDelay = this.Definition.RespawnDelay;
        if (this is Monster { UsesTideRespawn: true }
            && this.GetHitNotificationTarget(attacker)?.GameContext is GameContext context)
        {
            respawnDelay = context.GetSoloTidesRespawnDelay(respawnDelay, this.CurrentMap.Id);
        }

        var cancellation = new CancellationTokenSource();
        this.CancelRespawn();
        Volatile.Write(ref this._respawnCancellation, cancellation);
        _ = this.RespawnAfterAsync(respawnDelay, cancellation);
    }

    private async ValueTask RemoveFromMapAndDisposeAsync()
    {
        await this.CurrentMap.RemoveAsync(this).ConfigureAwait(false);
        this.Dispose();
        this.OnRemoveFromMap();
    }

    /// <summary>
    /// Respawns this instance on the map.
    /// </summary>
    private async Task RespawnAfterAsync(TimeSpan delay, CancellationTokenSource source)
    {
        var token = source.Token;
        try
        {
            await Task.Delay(delay, token).ConfigureAwait(false);
            if (token.IsCancellationRequested || this.IsDisposing || this.IsDisposed
                || !ReferenceEquals(this.CurrentMap.GetObject(this.Id), this))
            {
                return;
            }

            if (!this.ShouldRespawn)
            {
                await this.RemoveFromMapAndDisposeAsync().ConfigureAwait(false);
                return;
            }

            await this.CurrentMap.RespawnIfPresentAsync(this, this.Initialize, token).ConfigureAwait(false);
            if (!token.IsCancellationRequested && this.IsAlive && !this.IsDisposing && !this.IsDisposed
                && ReferenceEquals(this.CurrentMap.GetObject(this.Id), this))
            {
                this.OnSpawn();
            }
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (Exception ex)
        {
            Trace.TraceError("NPC respawn failed: {0}", ex);
        }
        finally
        {
            Interlocked.CompareExchange(ref this._respawnCancellation, null, source);
        }
    }

    private bool TryHit(uint damage, IAttacker attacker)
    {
        if (Volatile.Read(ref this._isAlive) == 0)
        {
            return false;
        }

        if (damage > 0)
        {
            this.RegisterHit(attacker);
        }

        var clampedDamage = (int)Math.Min(damage, int.MaxValue);
        while (true)
        {
            var currentHealth = Volatile.Read(ref this._health);
            if (currentHealth <= 0)
            {
                return Interlocked.Exchange(ref this._isAlive, 0) == 1;
            }

            var newHealth = clampedDamage >= currentHealth ? 0 : currentHealth - clampedDamage;
            if (Interlocked.CompareExchange(ref this._health, newHealth, currentHealth) == currentHealth)
            {
                if (newHealth == 0)
                {
                    return Interlocked.Exchange(ref this._isAlive, 0) == 1;
                }

                return false;
            }
        }
    }

    private async ValueTask HandleMoneyDropAsync(uint amount, Player killer, IReadOnlyList<ExperienceShare> experienceShares)
    {
        // Each player gets the part of the money which matches the experience they gained from the kill,
        // so that money follows the same distribution as the experience it is derived from.
        var shares = MoneyDistribution.CreateShares(amount, experienceShares);

        // We don't drop money in Devil Square, etc.
        var shouldDropMoney = killer.GameContext.Configuration.ShouldDropMoney && killer.CurrentMiniGame is null;
        if (!shouldDropMoney)
        {
            if (killer.Party is { } party)
            {
                await party.DistributeMoneyAfterKillAsync(this, killer, shares).ConfigureAwait(false);
            }
            else
            {
                _ = MoneyDistribution.TryPay(killer, amount);
            }

            return;
        }

        var droppedMoney = new DroppedMoney(amount, this.Position, this.CurrentMap, shares);
        await this.CurrentMap.AddAsync(droppedMoney).ConfigureAwait(false);
    }

    private async ValueTask DropItemAsync(IReadOnlyList<ExperienceShare> experienceShares, Player killer)
    {
        var exp = 0;
        foreach (var share in experienceShares)
        {
            exp += share.Experience;
        }

        var (generatedItems, droppedMoney) = await this._dropGenerator.GenerateItemDropsAsync(this.Definition, exp,
            killer).ConfigureAwait(false);
        if (this.CampaignZen > 0)
        {
            // The kill already paid the stable Zen pool. Preserve all item and quest rolls.
            droppedMoney = null;
        }
        else if (droppedMoney > 0)
        {
            await this.HandleMoneyDropAsync(droppedMoney.Value, killer, experienceShares).ConfigureAwait(false);
        }

        var firstItem = !droppedMoney.HasValue;
        foreach (var item in generatedItems)
        {
            Point dropCoordinates;
            if (firstItem)
            {
                dropCoordinates = this.Position;
                firstItem = false;
            }
            else
            {
                dropCoordinates = this.CurrentMap.Terrain.GetRandomCoordinate(this.Position, MaximumDropDistance);
            }

            var owners = killer.Party?.PartyList.AsEnumerable() ?? killer.GetAsEnumerable();
            var droppedItem = new DroppedItem(item, dropCoordinates, this.CurrentMap, null, owners);
            await this.CurrentMap.AddAsync(droppedItem).ConfigureAwait(false);
        }
    }

    private async ValueTask DropItemDelayedAsync(Player player, IReadOnlyList<ExperienceShare> experienceShares)
    {
        try
        {
            await Task.Delay(1000).ConfigureAwait(false);
            await this.DropItemAsync(experienceShares, player).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogDebug(ex, "Dropping an item failed after killing '{this}': {ex}", this, ex);
        }
    }
}

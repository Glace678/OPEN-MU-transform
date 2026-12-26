// <copyright file="BasicMonsterIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// A basic monster AI which is pretty basic.
/// </summary>
public class BasicMonsterIntelligence : INpcIntelligence, IDisposable
{
    private readonly AiScheduleBinding _schedule;
    private Monster? _monster;
    private IAttackable? _target;
    private IAttackable? _blockedTarget;
    private Point _blockedAt;
    private long _retryAt;

    /// <summary>Initializes the AI without allocating any timer.</summary>
    public BasicMonsterIntelligence()
    {
        this._schedule = new(this.TickAsync);
    }

    /// <summary>Gets the currently executing observation epoch.</summary>
    protected CancellationToken TickCancellation { get; private set; }

    /// <summary>
    /// Gets or sets a value indicating whether this instance can walk on safezone.
    /// </summary>
    public bool CanWalkOnSafezone { get; protected set; }

    /// <inheritdoc/>
    public NonPlayerCharacter Npc
    {
        get => this.Monster;
        set => this.Monster = (Monster)value;
    }

    /// <summary>
    /// Gets or sets the monster.
    /// </summary>
    public Monster Monster
    {
        get => this._monster ?? throw new InvalidOperationException("Instance is not initialized with a Monster yet");
        set => this._monster = value;
    }

    /// <summary>
    /// Gets the current target.
    /// </summary>
    protected IAttackable? CurrentTarget => Volatile.Read(ref this._target);

    /// <inheritdoc/>
    public void Start()
    {
        this.OnStart();
        this._schedule.Start(this.Npc);
    }

    /// <inheritdoc/>
    public void Pause()
    {
        this._schedule.Stop();
        Volatile.Write(ref this._target, null);
    }

    /// <summary>
    /// Stops scheduled AI ticks and waits for any in-flight tick to finish.
    /// </summary>
    internal async Task PauseAsync()
    {
        await this._schedule.StopAsync().ConfigureAwait(false);
        Volatile.Write(ref this._target, null);
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        this.Dispose(true);
        GC.SuppressFinalize(this);
    }

    /// <inheritdoc/>
    public virtual void RegisterHit(IAttacker attacker)
    {
        if (this.CurrentTarget is null && attacker is IAttackable attackable)
        {
            Interlocked.CompareExchange(ref this._target, attackable, null);
        }
    }

    /// <inheritdoc/>
    public virtual bool CanWalkOn(Point target)
    {
        var cell = this.Monster.CurrentMap.Terrain.AIgrid[target.X, target.Y];
        return (cell & 127) != 0 && (this.CanWalkOnSafezone || (cell & 128) == 0);
    }

    /// <summary>
    /// Determines whether the specified player is being targeted by this monster.
    /// </summary>
    /// <param name="player">The player to check.</param>
    /// <returns>True if the player is the current target; otherwise, false.</returns>
    public bool IsTargetingPlayer(Player player) => this.CurrentTarget == player;

    /// <summary>
    /// Called when the intelligence starts.
    /// </summary>
    protected virtual void OnStart()
    {
        // can be overwritten for additional logic.
    }

    /// <summary>
    /// Releases unmanaged and - optionally - managed resources.
    /// </summary>
    /// <param name="managed"><c>true</c> to release both managed and unmanaged resources; <c>false</c> to release only unmanaged resources.</param>
    protected virtual void Dispose(bool managed)
    {
        this._schedule.Stop(permanently: true);
        Volatile.Write(ref this._target, null);
    }

    /// <summary>
    /// Searches the next target in view range.
    /// </summary>
    /// <returns>The next target.</returns>
    protected virtual async ValueTask<IAttackable?> SearchNextTargetAsync()
    {
        var observers = await this.Npc.GetObserversAsync().ConfigureAwait(false);
        IAttackable? best = null;
        int bestDistance = int.MaxValue;
        foreach (var observer in observers)
        {
            if (observer is IAttackable target && this.IsEligible(target))
            {
                Consider(target);
                if (observer is Player { Summon: { } summon } && this.IsEligible(summon.Item1))
                {
                    Consider(summon.Item1);
                }
            }
        }

        return best;

        void Consider(IAttackable target)
        {
            var p = target.Position;
            var from = this.Monster.Position;
            int x = p.X - from.X, y = p.Y - from.Y;
            int d = (x * x) + (y * y);
            if (d < bestDistance)
            {
                best = target;
                bestDistance = d;
            }
        }
    }

    /// <summary>
    /// Determines whether this instance can attack this tick.
    /// </summary>
    protected virtual ValueTask<bool> CanAttackAsync() => ValueTask.FromResult(true);

    /// <summary>
    /// Handles the tick when no target is available, moves the monster randomly.
    /// </summary>
    protected virtual async ValueTask TickWithoutTargetAsync()
    {
        if (this.Monster.Attributes[Stats.IsFrozen] > 0)
        {
            return;
        }

        if (await this.IsObservedByAttackerAsync().ConfigureAwait(false) && !this.TickCancellation.IsCancellationRequested)
        {
            await this.Monster.RandomMoveAsync(this.TickCancellation).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Determines whether the handled monster is observed by any attacker.
    /// </summary>
    protected async ValueTask<bool> IsObservedByAttackerAsync()
    {
        foreach (var observer in await this.Monster.GetObserversAsync().ConfigureAwait(false))
        {
            if (observer is IAttacker)
            {
                return true;
            }
        }

        return false;
    }

    /// <summary>Checks liveness, range and map, including a short per-position unreachable backoff.</summary>
    protected bool IsEligible(IAttackable target)
    {
        return target.IsAlive && !target.IsTeleporting && target is not Player { IsInvisible: true }
            && ReferenceEquals(target.CurrentMap, this.Monster.CurrentMap) && !target.IsAtSafezone()
            && target.IsInRange(this.Monster.Position, this.Monster.Definition.ViewRange)
            && !(ReferenceEquals(target, this._blockedTarget) && target.Position == this._blockedAt
                && Environment.TickCount64 < this._retryAt);
    }

    private async ValueTask TickAsync(CancellationToken token)
    {
        this.TickCancellation = token;
        if (this.Monster.NewBucket is null || !this.Monster.IsAlive || this.Monster.IsDisposed
            || this.Monster.IsDisposing || this.Monster.IsWalking
            || this.Monster.Attributes[Stats.IsStunned] > 0 || this.Monster.Attributes[Stats.IsAsleep] > 0
            || !await this.CanAttackAsync().ConfigureAwait(false) || token.IsCancellationRequested)
        {
            return;
        }

        var previous = this.CurrentTarget;
        var target = previous;
        if (target is null || !this.IsEligible(target) || !await this.StillObservedAsync(target).ConfigureAwait(false))
        {
            target = await this.SearchNextTargetAsync().ConfigureAwait(false);
        }

        if (token.IsCancellationRequested || !this.Monster.IsAlive || this.Monster.NewBucket is null)
        {
            return;
        }

        // A concurrent hit may have established aggro while the observer snapshot was acquired.
        if (!ReferenceEquals(Interlocked.CompareExchange(ref this._target, target, previous), previous))
        {
            return;
        }

        if (target is null || !this.IsEligible(target))
        {
            await this.TickWithoutTargetAsync().ConfigureAwait(false);
            return;
        }

        if (target.IsInRange(this.Monster.Position, this.Monster.Definition.AttackRange) && !this.Monster.IsAtSafezone())
        {
            if (!token.IsCancellationRequested)
            {
                await this.Monster.AttackAsync(target, token).ConfigureAwait(false);
            }

            return;
        }

        if (this.Monster.Attributes[Stats.IsFrozen] > 0)
        {
            return;
        }

        var at = target.Position;
        var pathGoal = this.Monster.CurrentMap.Terrain.GetRandomCoordinate(at, this.Monster.Definition.AttackRange);
        if (await this.Monster.WalkToAsync(pathGoal, token).ConfigureAwait(false) || token.IsCancellationRequested)
        {
            return;
        }

        // A blocked random approach is not permanent evidence that the target is unreachable.
        // Release aggro briefly; a moved target is immediately eligible again.
        this._blockedTarget = target;
        this._blockedAt = at;
        this._retryAt = Environment.TickCount64 + 1500;
        Interlocked.CompareExchange(ref this._target, null, target);
        await this.Monster.RandomMoveAsync(token).ConfigureAwait(false);
    }

    private async ValueTask<bool> StillObservedAsync(IAttackable target)
    {
        IWorldObserver? observer = target as IWorldObserver ?? (target as Monster)?.SummonedBy;
        if (observer is null)
        {
            return true; // A guard or summon may target a non-observing monster on this map.
        }

        return Array.IndexOf(await this.Npc.GetObserversAsync().ConfigureAwait(false), observer) >= 0;
    }
}

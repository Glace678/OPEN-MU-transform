// <copyright file="TrapIntelligenceBase.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Threading;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// An abstract trap AI.
/// </summary>
public abstract class TrapIntelligenceBase : INpcIntelligence, IDisposable
{
    private readonly AiScheduleBinding _schedule;
    private Trap? _trap;
    private TargetCache? _targetCache;

    /// <summary>
    /// Initializes a new instance of the <see cref="TrapIntelligenceBase"/> class.
    /// </summary>
    /// <param name="map">The map.</param>
    protected TrapIntelligenceBase(GameMap map)
    {
        this.Map = map;
        this._schedule = new(this.RunTickAsync);
    }

    /// <summary>
    /// Gets or sets the trap.
    /// </summary>
    public Trap Trap
    {
        get => this._trap ?? throw new InvalidOperationException("Instance is not initialized with a Trap yet");
        set
        {
            this._trap = value;
            Volatile.Write(ref this._targetCache, null);
        }
    }

    /// <inheritdoc/>
    public NonPlayerCharacter Npc
    {
        get => this.Trap;
        set => this.Trap = (Trap)value;
    }

    /// <inheritdoc />
    public bool CanWalkOnSafezone => false;

    /// <summary>
    /// Gets the map.
    /// </summary>
    protected GameMap Map { get; }

    /// <summary>
    /// Gets all possible targets.
    /// </summary>
    protected IEnumerable<IAttackable> PossibleTargets => this.FilterAttackables(this.Trap.GetObserversSnapshot());

    internal bool CanHit(IAttackable target) =>
        !this.TickCancellation.IsCancellationRequested && this.Trap.NewBucket is not null && target.IsActive()
            && target is not Player { IsInvisible: true }
        && ReferenceEquals(target.CurrentMap, this.Map) && !target.IsAtSafezone();

    internal CancellationToken TickCancellation { get; private set; }

    /// <summary>
    /// If Trap can walk on target.
    /// </summary>
    /// <param name="target">The target.</param>
    public virtual bool CanWalkOn(Point target) => false;

    /// <inheritdoc/>
    public void RegisterHit(IAttacker attacker)
    {
        throw new NotImplementedException("A trap can't be attacked");
    }

    /// <inheritdoc/>
    public void Start()
    {
        this._schedule.Start(this.Npc);
    }

    /// <inheritdoc/>
    public void Pause() => this._schedule.Stop();

    /// <inheritdoc/>
    public void Dispose()
    {
        this._schedule.Stop(permanently: true);
        Volatile.Write(ref this._targetCache, null);
    }

    /// <summary>
    /// Gets all possible targets asynchronously using the cached observer snapshot when available.
    /// </summary>
    /// <returns>The current attackable observers.</returns>
    protected ValueTask<IReadOnlyList<IAttackable>> GetPossibleTargetsAsync()
    {
        if (this.Trap.TryGetObserversSnapshot() is { } snapshot)
        {
            return new ValueTask<IReadOnlyList<IAttackable>>(this.FilterAttackables(snapshot));
        }

        return this.GetPossibleTargetsSlowAsync();
    }

    /// <summary>
    /// Function which is executed in an interval.
    /// </summary>
    protected abstract ValueTask TickAsync();

    private ValueTask RunTickAsync(CancellationToken token)
    {
        this.TickCancellation = token;
        return this.TickAsync();
    }

    private async ValueTask<IReadOnlyList<IAttackable>> GetPossibleTargetsSlowAsync()
    {
        var snapshot = await this.Trap.GetObserversAsync().ConfigureAwait(false);
        return this.FilterAttackables(snapshot);
    }

    private IAttackable[] FilterAttackables(IWorldObserver[] snapshot)
    {
        if (snapshot.Length == 0)
        {
            if (Volatile.Read(ref this._targetCache) is not null)
            {
                Volatile.Write(ref this._targetCache, null);
            }

            return [];
        }

        if (Volatile.Read(ref this._targetCache) is { } cached && ReferenceEquals(cached.Observers, snapshot))
        {
            return cached.Targets;
        }

        var targets = ExtractAttackables(snapshot);
        Volatile.Write(ref this._targetCache, new TargetCache(snapshot, targets));
        return targets;
    }

    private static IAttackable[] ExtractAttackables(IWorldObserver[] observers)
    {
        int count = 0;
        for (int i = 0; i < observers.Length; i++)
        {
            if (observers[i] is IAttackable)
            {
                count++;
            }
        }

        if (count == 0)
        {
            return [];
        }

        var result = new IAttackable[count];
        int index = 0;
        for (int i = 0; i < observers.Length; i++)
        {
            if (observers[i] is IAttackable attackable)
            {
                result[index++] = attackable;
            }
        }

        return result;
    }

    private sealed record TargetCache(IWorldObserver[] Observers, IAttackable[] Targets);
}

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

    /// <summary>
    /// Initializes a new instance of the <see cref="TrapIntelligenceBase"/> class.
    /// </summary>
    /// <param name="map">The map.</param>
    protected TrapIntelligenceBase(GameMap map)
    {
        this.Map = map;
        this._schedule = new(async token =>
        {
            this.TickCancellation = token;
            await this.TickAsync().ConfigureAwait(false);
        });
    }

    /// <summary>
    /// Gets or sets the trap.
    /// </summary>
    public Trap Trap
    {
        get => this._trap ?? throw new InvalidOperationException("Instance is not initialized with a Trap yet");
        set => this._trap = value;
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
    protected IEnumerable<IAttackable> PossibleTargets
    {
        get
        {
            using var read = this.Trap.ObserverLock.ReaderLock();
            return this.Trap.Observers.OfType<IAttackable>().ToArray();
        }
    }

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
    public void Dispose() => this._schedule.Stop(permanently: true);

    /// <summary>
    /// Function which is executed in an interval.
    /// </summary>
    protected abstract ValueTask TickAsync();
}

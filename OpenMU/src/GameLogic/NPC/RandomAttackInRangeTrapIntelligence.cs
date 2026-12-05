// <copyright file="RandomAttackInRangeTrapIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// An AI which attacks a target which is in range of the trap.
/// </summary>
public class RandomAttackInRangeTrapIntelligence : TrapIntelligenceBase
{
    private IAttackable? _currentTarget;

    /// <summary>
    /// Initializes a new instance of the <see cref="RandomAttackInRangeTrapIntelligence"/> class.
    /// </summary>
    /// <param name="map">The map.</param>
    public RandomAttackInRangeTrapIntelligence(GameMap map)
        : base(map)
    {
    }

    /// <inheritdoc />
    protected override async ValueTask TickAsync()
    {
        var observers = await this.Trap.GetObserversAsync().ConfigureAwait(false);
        if (this._currentTarget is not IWorldObserver existing || !this.CanHit(this._currentTarget)
            || Array.IndexOf(observers, existing) < 0)
        {
            this._currentTarget = null;
            double nearest = 100;
            foreach (var observer in observers)
            {
                if (observer is IAttackable target && this.CanHit(target)
                    && target.GetDistanceTo(this.Trap) is var distance && distance < nearest)
                {
                    nearest = distance;
                    this._currentTarget = target;
                }
            }
        }

        if (this._currentTarget is { } next && this.Trap.Definition.AttackRange + 1 >= (ushort)next.GetDistanceTo(
            this.Trap) && this.CanHit(next))
        {
            await this.Trap.AttackAsync(next).ConfigureAwait(false);
        }
    }
}

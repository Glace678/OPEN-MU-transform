// <copyright file="AttackAreaTargetInDirectionTrapIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using MUnique.OpenMU.GameLogic.Views.World;

/// <summary>
/// An AI which attacks all targets in an directed area, when it's triggered by at least one target in range.
/// </summary>
public class AttackAreaTargetInDirectionTrapIntelligence : TrapIntelligenceBase
{
    /// <summary>
    /// Initializes a new instance of the <see cref="AttackAreaTargetInDirectionTrapIntelligence"/> class.
    /// </summary>
    /// <param name="map">The map.</param>
    public AttackAreaTargetInDirectionTrapIntelligence(GameMap map)
        : base(map)
    {
    }

    /// <inheritdoc />
    protected override async ValueTask TickAsync()
    {
        bool attacked = false;
        foreach (var observer in await this.Trap.GetObserversAsync().ConfigureAwait(false))
        {
            if (observer is IAttackable target && this.CanHit(target) && this.Trap.GetDirectionTo(target) == this.Trap.Rotation
                && target.IsInRange(this.Trap.Position, this.Trap.Definition.AttackRange))
            {
                await this.Trap.AttackAsync(target).ConfigureAwait(false);
                attacked = true;
            }
        }

        if (attacked && !this.TickCancellation.IsCancellationRequested && this.Trap.Definition.AttackSkill is { } skill)
        {
            await this.Trap.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(p => p.ShowSkillAnimationAsync(
                this.Trap, null, skill, true), true).ConfigureAwait(false);
        }
    }
}

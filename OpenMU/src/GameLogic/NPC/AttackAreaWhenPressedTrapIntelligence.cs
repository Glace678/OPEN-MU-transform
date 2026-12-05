// <copyright file="AttackAreaWhenPressedTrapIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using MUnique.OpenMU.GameLogic.Views.World;

/// <summary>
/// An AI which attacks all targets in an area, when it's triggered by one target.
/// </summary>
public class AttackAreaWhenPressedTrapIntelligence : TrapIntelligenceBase
{
    /// <summary>
    /// Initializes a new instance of the <see cref="AttackAreaWhenPressedTrapIntelligence"/> class.
    /// </summary>
    /// <param name="map">The map.</param>
    public AttackAreaWhenPressedTrapIntelligence(GameMap map)
        : base(map)
    {
    }

    /// <inheritdoc />
    protected override async ValueTask TickAsync()
    {
        var observers = await this.Trap.GetObserversAsync().ConfigureAwait(false);
        IAttackable? trigger = null;
        foreach (var observer in observers)
        {
            if (observer is IAttackable target && this.CanHit(target) && target.Position == this.Trap.Position)
            {
                trigger = target;
                break;
            }
        }

        if (trigger is null)
        {
            return;
        }

        if (this.Trap.Definition.AttackSkill is { } skill)
        {
            await this.Trap.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(p => p.ShowSkillAnimationAsync(
                this.Trap, trigger, skill, true), true).ConfigureAwait(false);
        }

        foreach (var observer in observers)
        {
            if (observer is IAttackable target && this.CanHit(target)
                && target.IsInRange(this.Trap.Position, this.Trap.Definition.AttackRange))
            {
                await this.Trap.AttackAsync(target).ConfigureAwait(false);
            }
        }
    }
}

// <copyright file="AttackSingleWhenPressedTrapIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// An AI which attacks a single target when it stands on the traps coordinates.
/// </summary>
public class AttackSingleWhenPressedTrapIntelligence : TrapIntelligenceBase
{
    /// <summary>
    /// Initializes a new instance of the <see cref="AttackSingleWhenPressedTrapIntelligence"/> class.
    /// </summary>
    /// <param name="map">The map.</param>
    public AttackSingleWhenPressedTrapIntelligence(GameMap map)
        : base(map)
    {
    }

    /// <inheritdoc />
    protected override async ValueTask TickAsync()
    {
        foreach (var observer in await this.Trap.GetObserversAsync().ConfigureAwait(false))
        {
            if (observer is IAttackable target && this.CanHit(target) && target.Position == this.Trap.Position)
            {
                await this.Trap.AttackAsync(target).ConfigureAwait(false);
            }
        }
    }
}

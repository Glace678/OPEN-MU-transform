// <copyright file="WarpGateAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions;

using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Action to warp to another place through a gate.
/// </summary>
public class WarpGateAction
{
    /// <summary>
    /// Enters the gate.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="gate">The enter gate.</param>
    public async ValueTask EnterGateAsync(Player player, EnterGate gate)
    {
        if (await this.IsWarpLegitAsync(player, gate).ConfigureAwait(false)
            && await player.TryWarpToAsync(gate.TargetGate!).ConfigureAwait(false))
        {
            return;
        }

        await player.InvokeViewPlugInAsync<IMapChangePlugIn>(p => p.MapChangeFailedAsync()).ConfigureAwait(false);
    }

    private async ValueTask<bool> IsWarpLegitAsync(Player player, EnterGate? enterGate)
    {
        if (enterGate?.TargetGate?.Map is null)
        {
            return false;
        }

        if (player.SelectedCharacter is not { } selectedCharacter
            || !player.IsAlive
            || player.CurrentMap is not { } currentMap
            || player.PlayerState.CurrentState != PlayerState.EnteredWorld)
        {
            return false;
        }

        var requirement = selectedCharacter.GetEffectiveMoveLevelRequirement(enterGate.LevelRequirement);
        if (requirement > player.Attributes![Stats.Level])
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.LevelTooLowToEnterMap)).ConfigureAwait(false);
            return false;
        }

        if (enterGate.TargetGate.Map.TryGetRequirementError(player, out var errorMessage))
        {
            await player.ShowBlueMessageAsync(errorMessage).ConfigureAwait(false);
            return false;
        }

        var currentPosition = player.IsWalking ? player.WalkTarget : player.Position;
        var inaccuracy = player.GameContext.Configuration.InfoRange;
        if (!currentMap.Definition.EnterGates.Contains(enterGate)
            || !(this.IsXInRange(currentPosition, enterGate, inaccuracy)
                 && this.IsYInRange(currentPosition, enterGate, inaccuracy)))
        {
            return false;
        }

        return true;
    }

    private bool IsXInRange(Point currentPosition, Gate gate, byte inaccuracy) => currentPosition.X >= gate.X1 - inaccuracy
                                                                                  && currentPosition.X <= gate.X2 + inaccuracy;

    private bool IsYInRange(Point currentPosition, Gate gate, byte inaccuracy) => currentPosition.Y >= gate.Y1 - inaccuracy
                                                                                  && currentPosition.Y <= gate.Y2 + inaccuracy;
}
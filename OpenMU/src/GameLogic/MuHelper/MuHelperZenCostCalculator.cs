// <copyright file="MuHelperZenCostCalculator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.MuHelper;

using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// Calculates the Zen cost for the MU Helper and offline player based on the
/// player's total level and the elapsed stage derived from the server configuration.
/// </summary>
public static class MuHelperZenCostCalculator
{
    /// <summary>
    /// Calculates the Zen amount to charge for the current pay interval.
    /// </summary>
    /// <param name="player">The player being charged.</param>
    /// <param name="configuration">The MU helper server configuration.</param>
    /// <param name="startTimestamp">The timestamp when the session started.</param>
    /// <param name="timeProvider">The optional time provider; defaults to <see cref="Player.TimeProvider"/>.</param>
    /// <returns>The Zen amount to deduct; 0 if the configuration has no cost entries.</returns>
    public static int Calculate(
        Player player,
        MuHelperConfiguration configuration,
        DateTime startTimestamp,
        TimeProvider? timeProvider = null)
    {
        if (configuration.CostPerStage.Count == 0 || configuration.StageInterval <= TimeSpan.Zero)
        {
            return 0;
        }

        var clock = timeProvider ?? player.TimeProvider;
        var nowUtc = clock.GetUtcNow().UtcDateTime;
        var elapsed = nowUtc - startTimestamp;
        if (elapsed < TimeSpan.Zero)
        {
            elapsed = TimeSpan.Zero;
        }

        var currentStage = (int)(elapsed / configuration.StageInterval);
        currentStage = Math.Clamp(currentStage, 0, configuration.CostPerStage.Count - 1);

        var costMultiplier = configuration.CostPerStage[currentStage];
        var totalLevel = player.Level + (int)(player.Attributes?[Stats.MasterLevel] ?? 0);

        return (int)SoloBalance.ScalePrice((long)costMultiplier * totalLevel, player.GameContext.Configuration);
    }
}

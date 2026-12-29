// <copyright file="PollutionSkillPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Handles the pollution skill (book of lagle) of the summoner class. Based on a chance, it may push the targets 2 squares away from the attacker.
/// </summary>
[PlugIn]
[Display(Name = nameof(PlugInResources.PollutionSkillPlugIn_Name),
    Description = nameof(PlugInResources.PollutionSkillPlugIn_Description), ResourceType = typeof(PlugInResources))]
[Guid("97BE0BFD-C55C-4E68-9B2D-12156825481A")]
public class PollutionSkillPlugIn : IAreaSkillPlugIn
{
    /// <inheritdoc />
    public short Key => 225;

    /// <inheritdoc />
    public ValueTask AfterTargetGotAttackedAsync(IAttacker attacker, IAttackable target, SkillEntry skillEntry,
        Point targetAreaCenter, HitInfo? hitInfo)
    {
        return PushTargetSkillHelper.TryPushTargetAsync(attacker, target);
    }
}
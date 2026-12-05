// <copyright file="SkillHitLifetime.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

/// <summary>Identity of a target at selection time. A resurrected actor may reuse both its map and network ID.</summary>
internal readonly struct SkillHitLifetime(IAttackable actor)
{
    private readonly GameMap? _map = actor.CurrentMap;
    private readonly DeathInformation? _lastDeath = actor.LastDeath;

    // DeathInformation is a record; identity, not value equality, separates
    // two lives even when the same attacker and skill killed both of them.
    public bool IsCurrent(IAttackable target) => this._map is not null
        && target.IsAlive && ReferenceEquals(this._map, target.CurrentMap)
        && ReferenceEquals(this._lastDeath, target.LastDeath);
}

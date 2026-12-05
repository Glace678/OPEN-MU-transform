// <copyright file="SummonedMonsterIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// The intelligence for a summoned monster.
/// It's basically the same as for the <see cref="BasicMonsterIntelligence"/>, but chooses monsters as targets.
/// </summary>
public sealed class SummonedMonsterIntelligence : BasicMonsterIntelligence
{
    private readonly Predicate<Monster> _eligible;

    /// <summary>
    /// Initializes a new instance of the <see cref="SummonedMonsterIntelligence"/> class.
    /// </summary>
    /// <param name="owner">The owner.</param>
    public SummonedMonsterIntelligence(Player owner)
    {
        this.Owner = owner;
        this._eligible = m => m.SummonedBy is null && this.IsEligible(m);

        // Summons should be allowed to walk within safezones to follow their owner.
        this.CanWalkOnSafezone = true;
    }

    /// <summary>
    /// Gets the owner of the summoned monster.
    /// </summary>
    public Player Owner { get; }

    /// <inheritdoc />
    public override void RegisterHit(IAttacker attacker)
    {
        if (attacker == this.Owner)
        {
            // Never attack the owner.
            return;
        }

        if (this.CurrentTarget is null
            || attacker.IsInRange(this.Npc.Position, this.Npc.Definition.AttackRange))
        {
            base.RegisterHit(attacker);
        }
    }

    /// <inheritdoc />
    protected override ValueTask<IAttackable?> SearchNextTargetAsync()
    {
        var currentMap = this.Owner.CurrentMap;

        IAttackable? nextTarget = currentMap?.FindNearest<Monster>(this.Owner.Position, 8,
            this._eligible);
        return ValueTask.FromResult(nextTarget);
    }

    /// <inheritdoc />
    protected override async ValueTask<bool> CanAttackAsync()
    {
        var maxDistance = this.CurrentTarget is null ? 2 : 5;
        var distanceToOwner = this.Owner.GetDistanceTo(this.Npc);
        if (!ReferenceEquals(this.Owner.CurrentMap, this.Monster.CurrentMap) || this.Owner.IsTeleporting
            || this.TickCancellation.IsCancellationRequested)
        {
            return false;
        }

        if (distanceToOwner > maxDistance && this.Owner.IsAlive)
        {
            // follow the player
            var target = this.Monster.CurrentMap!.Terrain.GetRandomCoordinate(this.Owner.Position, 2);
            var observers = await this.Monster.GetObserversAsync().ConfigureAwait(false);
            if (this.TickCancellation.IsCancellationRequested || !ReferenceEquals(this.Owner.CurrentMap, this.Monster.CurrentMap))
            {
                return false;
            }

            if (Array.IndexOf(observers, this.Owner) >= 0)
            {
                await this.Monster.WalkToAsync(target, this.TickCancellation).ConfigureAwait(false);
            }
            else
            {
                await this.Monster.MoveNowAsync(target, Views.World.MoveType.Instant, this.TickCancellation).ConfigureAwait(false);
            }

            return false;
        }

        return true;
    }
}
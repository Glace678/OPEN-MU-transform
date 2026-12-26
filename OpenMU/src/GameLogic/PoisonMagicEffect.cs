// <copyright file="PoisonMagicEffect.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// The magic effect for poison, which will damage the character in an interval until the effect ends.
/// </summary>
public sealed class PoisonMagicEffect : MagicEffect
{
    private static readonly TimeSpan TickInterval = TimeSpan.FromMilliseconds(3000);

    /// <summary>
    /// Initializes a new instance of the <see cref="PoisonMagicEffect"/> class.
    /// </summary>
    /// <param name="powerUp">The power up.</param>
    /// <param name="definition">The definition.</param>
    /// <param name="duration">The duration.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="owner">The owner.</param>
    public PoisonMagicEffect(
        IElement powerUp,
        MagicEffectDefinition definition,
        TimeSpan duration,
        IAttacker attacker,
        IAttackable owner)
        : this(TimeProvider.System, powerUp, definition, duration, attacker, owner)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="PoisonMagicEffect"/> class with an explicit clock.
    /// </summary>
    /// <param name="clock">The monotonic lifetime clock.</param>
    /// <param name="powerUp">The power up.</param>
    /// <param name="definition">The definition.</param>
    /// <param name="duration">The duration.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="owner">The owner.</param>
    internal PoisonMagicEffect(
        TimeProvider clock,
        IElement powerUp,
        MagicEffectDefinition definition,
        TimeSpan duration,
        IAttacker attacker,
        IAttackable owner)
        : base(clock, powerUp, definition, duration, TickInterval)
    {
        this.Attacker = attacker;
        this.Owner = owner;
    }

    /// <summary>
    /// Gets the owner of the effect.
    /// </summary>
    public IAttackable Owner { get; }

    /// <summary>
    /// Gets the attacker which applied the effect.
    /// </summary>
    public IAttacker Attacker { get; }

    /// <inheritdoc />
    protected override async ValueTask OnPeriodicTickAsync()
    {
        if (!this.Owner.IsAlive || this.IsExpiring)
        {
            return;
        }

        var damage = this.Owner.Attributes[Stats.CurrentHealth]
            * this.Attacker.Attributes[Stats.PoisonDamageMultiplier];
        if (!float.IsFinite(damage) || damage < 1.0f)
        {
            return;
        }

        await this.Owner.ApplyPoisonDamageAsync(this.Attacker, (uint)damage).ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override void OnPeriodicTickError(Exception exception)
    {
        (this.Owner as ILoggerOwner)?.Logger.LogError(exception, "Error when applying poison damage");
    }
}
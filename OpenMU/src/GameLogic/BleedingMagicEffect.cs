// <copyright file="BleedingMagicEffect.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.AttributeSystem;

/// <summary>
/// The magic effect for bleeding, which will damage the character every second until the effect ends.
/// </summary>
public sealed class BleedingMagicEffect : MagicEffect
{
    private static readonly TimeSpan TickInterval = TimeSpan.FromMilliseconds(1000);
    private readonly float _damage;

    /// <summary>
    /// Initializes a new instance of the <see cref="BleedingMagicEffect"/> class.
    /// </summary>
    /// <param name="powerUp">The power up.</param>
    /// <param name="definition">The definition.</param>
    /// <param name="duration">The duration.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="owner">The owner.</param>
    /// <param name="damage">The bleeding damage.</param>
    public BleedingMagicEffect(
        IElement powerUp,
        MagicEffectDefinition definition,
        TimeSpan duration,
        IAttacker attacker,
        IAttackable owner,
        float damage)
        : this(TimeProvider.System, powerUp, definition, duration, attacker, owner, damage)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="BleedingMagicEffect"/> class with an explicit clock.
    /// </summary>
    /// <param name="clock">The monotonic lifetime clock.</param>
    /// <param name="powerUp">The power up.</param>
    /// <param name="definition">The definition.</param>
    /// <param name="duration">The duration.</param>
    /// <param name="attacker">The attacker.</param>
    /// <param name="owner">The owner.</param>
    /// <param name="damage">The bleeding damage.</param>
    internal BleedingMagicEffect(
        TimeProvider clock,
        IElement powerUp,
        MagicEffectDefinition definition,
        TimeSpan duration,
        IAttacker attacker,
        IAttackable owner,
        float damage)
        : base(clock, powerUp, definition, duration, TickInterval)
    {
        this.Attacker = attacker;
        this.Owner = owner;
        this._damage = damage;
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
        if (!this.Owner.IsAlive || this.IsExpiring || !float.IsFinite(this._damage) || this._damage < 1.0f)
        {
            return;
        }

        await this.Owner.ApplyBleedingDamageAsync(this.Attacker, (uint)this._damage).ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override void OnPeriodicTickError(Exception exception)
    {
        (this.Owner as ILoggerOwner)?.Logger.LogError(exception, "Error when applying bleeding damage");
    }
}
// <copyright file="MagicEffectsList.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections;
using System.Collections.ObjectModel;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Views.World;
using Nito.AsyncEx;

/// <summary>
/// The list of magic effects of a player instance. Automatically applies the power-ups of the effects to the player.
/// </summary>
public class MagicEffectsList : AsyncDisposable
{
    private const byte InvisibleEffectStartIndex = 200;
    private static readonly IReadOnlyDictionary<short, MagicEffect> EmptySnapshot =
        new ReadOnlyDictionary<short, MagicEffect>(new Dictionary<short, MagicEffect>());
    private readonly IAttackable _owner;
    private readonly AsyncLock _addLock = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="MagicEffectsList"/> class.
    /// </summary>
    /// <param name="owner">The attackable which owns this list.</param>
    public MagicEffectsList(IAttackable owner)
    {
        this._owner = owner;
        this._activeEffects = new SortedList<short, MagicEffect>(6);
    }

    private readonly SortedList<short, MagicEffect> _activeEffects;
    private IReadOnlyDictionary<short, MagicEffect> _snapshot = EmptySnapshot;

    /// <summary>
    /// Gets a published immutable snapshot. Readers never enumerate the live sorted list or
    /// synchronously re-enter its asynchronous writer lock from an attribute callback.
    /// </summary>
    public IReadOnlyDictionary<short, MagicEffect> ActiveEffects => Volatile.Read(ref this._snapshot);

    /// <summary>
    /// Gets the active effect with the specified effect number, taking the internal lock so the
    /// read can't observe a concurrent add/remove.
    /// </summary>
    /// <param name="effectNumber">The effect number (key).</param>
    /// <returns>The active effect, or <c>null</c> if no such effect is active.</returns>
    public async ValueTask<MagicEffect?> TryGetEffectAsync(short effectNumber)
    {
        using (await this._addLock.LockAsync().ConfigureAwait(false))
        {
            return this._activeEffects.TryGetValue(effectNumber, out var effect) ? effect : null;
        }
    }

    /// <summary>
    /// Gets the active visible effect ids.
    /// </summary>
    public IList<MagicEffect> VisibleEffects
    {
        get
        {
            var snapshot = this.ActiveEffects;
            if (snapshot.Count == 0)
            {
                return Array.Empty<MagicEffect>();
            }

            List<MagicEffect>? visible = null;
            foreach (var effect in snapshot.Values)
            {
                if (effect.Definition.InformObservers)
                {
                    visible ??= new List<MagicEffect>(snapshot.Count);
                    visible.Add(effect);
                }
            }

            return visible ?? (IList<MagicEffect>)Array.Empty<MagicEffect>();
        }
    }

    /// <summary>
    /// Adds the effect and applies the power ups.
    /// </summary>
    /// <param name="effect">The effect.</param>
    public async ValueTask AddEffectAsync(MagicEffect effect)
    {
        bool added;
        MagicEffect? retired;
        MagicEffect? replacedSubType;
        using (await this._addLock.LockAsync().ConfigureAwait(false))
        {
            (added, retired, replacedSubType) = this.RegisterOrRefreshEffect(effect);
        }

        if (retired is not null)
        {
            await retired.DisposeAsync().ConfigureAwait(false);
        }

        if (replacedSubType is not null)
        {
            await replacedSubType.DisposeAsync().ConfigureAwait(false);
            await this.NotifyEffectDeactivatedAsync(replacedSubType).ConfigureAwait(false);
        }

        if (added)
        {
            if (effect.Id < InvisibleEffectStartIndex && this._owner is IWorldObserver observer)
            {
                await observer.InvokeViewPlugInAsync<IActivateMagicEffectPlugIn>(p => p.ActivateMagicEffectAsync(effect,
                    this._owner)).ConfigureAwait(false);
            }

            if (effect.Id < InvisibleEffectStartIndex && effect.Definition.InformObservers
                && this._owner is IObservable observable)
            {
                await observable.ForEachWorldObserverAsync<IActivateMagicEffectPlugIn>(p => p.ActivateMagicEffectAsync(
                    effect, this._owner), false).ConfigureAwait(false);
            }
        }
        else
        {
            await effect.DisposeAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Clears all active effects.
    /// </summary>
    public async ValueTask ClearAllEffectsAsync()
    {
        MagicEffect[] effects;
        using (await this._addLock.LockAsync().ConfigureAwait(false))
        {
            if (this._activeEffects.Count == 0)
            {
                return;
            }

            effects = new MagicEffect[this._activeEffects.Count];
            this._activeEffects.Values.CopyTo(effects, 0);
            foreach (var effect in effects)
            {
                effect.EffectTimeOut -= this.OnEffectTimeOutAsync;
                this.RemoveEffectPowerUps(effect);
            }

            this._activeEffects.Clear();
            this.PublishSnapshot();
        }

        var shouldNotify = !this.IsDisposing && !this.IsDisposed;
        foreach (var effect in effects)
        {
            await effect.DisposeAsync().ConfigureAwait(false);
            if (shouldNotify)
            {
                await this.NotifyEffectDeactivatedAsync(effect).ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// Clear the effects that produce a specific stat.
    /// </summary>
    /// <param name="stat">The stat produced by effect.</param>
    public async ValueTask ClearAllEffectsProducingSpecificStatAsync(AttributeDefinition stat)
    {
        var effects = await this.GetActiveEffectsSnapshotAsync().ConfigureAwait(false);

        foreach (var effect in effects)
        {
            if (effect.PowerUpElements.Any(p => p.Target == stat))
            {
                await effect.DisposeAsync().ConfigureAwait(false);
            }
        }
    }

    /// <summary>
    /// Clears the effects after death of the player.
    /// </summary>
    public async ValueTask ClearEffectsAfterDeathAsync()
    {
        List<MagicEffect> effectsToRemove;
        using (await this._addLock.LockAsync().ConfigureAwait(false))
        {
            effectsToRemove = this._activeEffects.Values.Where(effect => effect.Definition.StopByDeath).ToList();
        }

        foreach (var effect in effectsToRemove)
        {
            await effect.DisposeAsync().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Tries to get the currently active effect of the specified <see cref="MagicEffectDefinition.SubType"/>.
    /// </summary>
    /// <param name="subType">The <see cref="MagicEffectDefinition.SubType"/>.</param>
    /// <returns>The effect, if found.</returns>
    public async ValueTask<MagicEffect?> TryGetActiveEffectOfSubTypeAsync(byte subType)
    {
        using var l = await this._addLock.LockAsync();
        return this._activeEffects.Values.FirstOrDefault(e => e.Definition.SubType == subType);
    }

    /// <summary>
    /// Gets a snapshot of the active effects.
    /// </summary>
    /// <returns>The active effects at the time the snapshot was taken.</returns>
    public async ValueTask<IReadOnlyList<MagicEffect>> GetActiveEffectsSnapshotAsync()
    {
        using var l = await this._addLock.LockAsync();
        return this._activeEffects.Values.ToList();
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        await this.ClearAllEffectsAsync().ConfigureAwait(false);
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    private async ValueTask OnEffectTimeOutAsync(MagicEffect effect)
    {
        effect.EffectTimeOut -= this.OnEffectTimeOutAsync;
        using (await this._addLock.LockAsync().ConfigureAwait(false))
        {
            if (!this._activeEffects.TryGetValue(effect.Id, out var currentEffect)
                || !ReferenceEquals(currentEffect, effect))
            {
                return;
            }

            this.RemoveRegisteredEffect(effect);
            this.PublishSnapshot();
        }

        await this.NotifyEffectDeactivatedAsync(effect).ConfigureAwait(false);
    }

    private async ValueTask NotifyEffectDeactivatedAsync(MagicEffect effect)
    {
        if (this.IsDisposing || this.IsDisposed || effect.Id >= InvisibleEffectStartIndex)
        {
            return;
        }

        if (this._owner is IWorldObserver observer)
        {
            await observer.InvokeViewPlugInAsync<IDeactivateMagicEffectPlugIn>(
                p => p.DeactivateMagicEffectAsync(effect, this._owner)).ConfigureAwait(false);
        }

        if (effect.Definition.InformObservers && this._owner.IsAlive && this._owner is IObservable observable)
        {
            await observable.ForEachWorldObserverAsync<IDeactivateMagicEffectPlugIn>(
                p => p.DeactivateMagicEffectAsync(effect, this._owner), false).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Updates the effect.
    /// </summary>
    /// <param name="magicEffect">The existing registered effect.</param>
    /// <param name="effect">The new effect.</param>
    /// <returns>Whether the existing effect handled this refresh.</returns>
    private bool TryUpdateEffect(MagicEffect magicEffect, MagicEffect effect)
    {
        if (magicEffect.IsExpiring)
        {
            return false;
        }

        if (IsExistingEffectStronger(magicEffect.Value, effect.Value))
        {
            // No downgrading while the existing effect still owns its lifetime.
            return true;
        }

        //// GMO behaviour would be: RemoveEffect(magicEffect.Id); AddEffectAsync(effect);
        //// I change the existing Timer and Buff Value, without removing the effect itself.
        //// This doesn't only save traffic, it also looks better in game.
        if (!magicEffect.TryRefresh(effect.Duration))
        {
            return false;
        }

        if (magicEffect.PowerUpElements.Select(e => e.Element)
            .SequenceEqual(effect.PowerUpElements.Select(e => e.Element)))
        {
            // if the effect power ups are the same, we can leave it like that
            return true;
        }

        foreach (var powerUp in magicEffect.PowerUpElements)
        {
            this._owner.Attributes.RemoveElement(powerUp.Element, powerUp.Target);
        }

        magicEffect.PowerUpElements = effect.PowerUpElements;
        foreach (var powerUp in magicEffect.PowerUpElements)
        {
            this._owner.Attributes.AddElement(powerUp.Element, powerUp.Target);
        }

        return true;
    }

    private static bool IsExistingEffectStronger(float existingValue, float incomingValue)
    {
        var sameSign = (existingValue >= 0f && incomingValue >= 0f)
            || (existingValue <= 0f && incomingValue <= 0f);
        if (sameSign)
        {
            return MathF.Abs(existingValue) > MathF.Abs(incomingValue);
        }

        return existingValue > incomingValue;
    }

    private (bool Added, MagicEffect? Retired, MagicEffect? ReplacedSubType) RegisterOrRefreshEffect(MagicEffect effect)
    {
        if (this.IsDisposed || this.IsDisposing || effect.IsExpiring)
        {
            return (false, null, null);
        }

        this._activeEffects.TryGetValue(effect.Id, out var existing);
        if (existing is not null && this.TryUpdateEffect(existing, effect))
        {
            return (false, null, null);
        }

        if (existing is not null)
        {
            this.RemoveRegisteredEffect(existing);
        }

        MagicEffect? replacedSubType = null;
        if (effect.Definition.SubType > 0)
        {
            replacedSubType = this._activeEffects.Values.FirstOrDefault(
                active => active.Definition.SubType == effect.Definition.SubType && active.Id != effect.Id);
            if (replacedSubType is not null)
            {
                this.RemoveRegisteredEffect(replacedSubType);
            }
        }

        effect.Logger ??= (this._owner as ILoggerOwner)?.Logger;
        this._activeEffects.Add(effect.Id, effect);
        effect.EffectTimeOut += this.OnEffectTimeOutAsync;
        foreach (var powerUp in effect.PowerUpElements)
        {
            this._owner.Attributes.AddElement(powerUp.Element, powerUp.Target);
        }

        var added = effect.StartTimer();
        if (!added)
        {
            this.RemoveRegisteredEffect(effect);
        }

        this.PublishSnapshot();
        return (added, existing, replacedSubType);
    }

    private void RemoveRegisteredEffect(MagicEffect effect)
    {
        effect.EffectTimeOut -= this.OnEffectTimeOutAsync;
        this._activeEffects.Remove(effect.Id);
        this.RemoveEffectPowerUps(effect);
    }

    private void RemoveEffectPowerUps(MagicEffect effect)
    {
        foreach (var powerUp in effect.PowerUpElements)
        {
            this._owner.Attributes.RemoveElement(powerUp.Element, powerUp.Target);
        }
    }

    private void PublishSnapshot()
        => Volatile.Write(
            ref this._snapshot,
            this._activeEffects.Count == 0
                ? EmptySnapshot
                : new ReadOnlyDictionary<short, MagicEffect>(
                    new Dictionary<short, MagicEffect>(this._activeEffects)));
}

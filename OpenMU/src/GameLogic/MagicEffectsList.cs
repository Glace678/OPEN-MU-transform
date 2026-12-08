// <copyright file="MagicEffectsList.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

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
    private readonly IAttackable _owner;
    private readonly AsyncLock _addLock = new();
    private readonly SortedList<short, MagicEffect> _activeEffects;
    private MagicEffect[] _visibleEffectsSnapshot = Array.Empty<MagicEffect>();

    /// <summary>
    /// Initializes a new instance of the <see cref="MagicEffectsList"/> class.
    /// </summary>
    /// <param name="owner">The attackable which owns this list.</param>
    public MagicEffectsList(IAttackable owner)
    {
        this._owner = owner;
        this._activeEffects = new SortedList<short, MagicEffect>(6);
        this.ActiveEffects = this._activeEffects;
    }

    /// <summary>
    /// Gets the active effects as a read-only view. Mutations must go through the methods of this
    /// class so they stay synchronized with the effect bookkeeping and the internal lock.
    /// </summary>
    public IReadOnlyDictionary<short, MagicEffect> ActiveEffects { get; }

    /// <summary>
    /// Gets an immutable lock-free snapshot of the active visible effects.
    /// </summary>
    public IList<MagicEffect> VisibleEffects => Volatile.Read(ref this._visibleEffectsSnapshot);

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
    /// Adds the effect and applies the power ups.
    /// </summary>
    /// <param name="effect">The effect.</param>
    public async ValueTask AddEffectAsync(MagicEffect effect)
    {
        bool added = false;
        using (await this._addLock.LockAsync().ConfigureAwait(false))
        {
            if (this._activeEffects.ContainsKey(effect.Id))
            {
                this.UpdateEffect(effect);
            }
            else
            {
                added = true;
                this._activeEffects.Add(effect.Id, effect);
                this.RefreshVisibleEffectsSnapshot();
                foreach (var powerUp in effect.PowerUpElements)
                {
                    this._owner.Attributes.AddElement(powerUp.Element, powerUp.Target);
                }
            }
        }

        if (added)
        {
            effect.EffectTimeOut += this.OnEffectTimeOutAsync;
            if (effect.Id < InvisibleEffectStartIndex && this._owner is IWorldObserver observer)
            {
                await observer.InvokeViewPlugInAsync<IActivateMagicEffectPlugIn>(
                    p => p.ActivateMagicEffectAsync(effect, this._owner)).ConfigureAwait(false);
            }

            if (effect.Id < InvisibleEffectStartIndex
                && effect.Definition.InformObservers
                && this._owner is IObservable observable)
            {
                await observable.ForEachWorldObserverAsync<IActivateMagicEffectPlugIn>(
                    p => p.ActivateMagicEffectAsync(effect, this._owner),
                    false).ConfigureAwait(false);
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
        var effects = await this.GetActiveEffectsSnapshotAsync().ConfigureAwait(false);
        foreach (var effect in effects)
        {
            await effect.DisposeAsync().ConfigureAwait(false);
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
        using var l = await this._addLock.LockAsync().ConfigureAwait(false);
        return this._activeEffects.Values.FirstOrDefault(e => e.Definition.SubType == subType);
    }

    /// <summary>
    /// Gets a snapshot of the active effects.
    /// </summary>
    /// <returns>The active effects at the time the snapshot was taken.</returns>
    public async ValueTask<IReadOnlyList<MagicEffect>> GetActiveEffectsSnapshotAsync()
    {
        using var l = await this._addLock.LockAsync().ConfigureAwait(false);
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

            this._activeEffects.Remove(effect.Id);
            this.RefreshVisibleEffectsSnapshot();
            foreach (var powerUp in effect.PowerUpElements)
            {
                this._owner.Attributes.RemoveElement(powerUp.Element, powerUp.Target);
            }
        }

        if (effect.Id >= InvisibleEffectStartIndex)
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
                p => p.DeactivateMagicEffectAsync(effect, this._owner),
                false).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Updates the effect.
    /// </summary>
    /// <param name="effect">The effect.</param>
    private void UpdateEffect(MagicEffect effect)
    {
        MagicEffect magicEffect = this._activeEffects[effect.Id];
        if (magicEffect.Value > effect.Value)
        {
            // no de-buffing allowed
            return;
        }

        //// GMO behaviour would be: RemoveEffect(magicEffect.Id); AddEffectAsync(effect);
        //// I change the existing Timer and Buff Value, without removing the effect itself.
        //// This doesn't only save traffic, it also looks better in game.
        magicEffect.Duration = effect.Duration;
        magicEffect.ResetTimer();

        if (magicEffect.PowerUpElements.Select(e => e.Element)
            .SequenceEqual(effect.PowerUpElements.Select(e => e.Element)))
        {
            // if the effect power ups are the same, we can leave it like that
            return;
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
    }

    private void RefreshVisibleEffectsSnapshot()
    {
        var values = this._activeEffects.Values;
        var visibleCount = 0;
        for (var i = 0; i < values.Count; i++)
        {
            if (values[i].Definition.InformObservers)
            {
                visibleCount++;
            }
        }

        if (visibleCount == 0)
        {
            Volatile.Write(ref this._visibleEffectsSnapshot, Array.Empty<MagicEffect>());
            return;
        }

        var snapshot = new MagicEffect[visibleCount];
        var index = 0;
        for (var i = 0; i < values.Count; i++)
        {
            var candidate = values[i];
            if (candidate.Definition.InformObservers)
            {
                snapshot[index++] = candidate;
            }
        }

        Volatile.Write(ref this._visibleEffectsSnapshot, snapshot);
    }
}

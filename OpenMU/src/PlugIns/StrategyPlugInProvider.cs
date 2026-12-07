// <copyright file="StrategyPlugInProvider.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.PlugIns;

using System.Collections.Immutable;
using System.Diagnostics.CodeAnalysis;
using System.Threading;
using Microsoft.Extensions.Logging;

/// <summary>
/// The implementation for the <see cref="IStrategyPlugInProvider{TKey,TPlugIn}"/> which provides plugins by their key.
/// </summary>
/// <typeparam name="TKey">The type of the key.</typeparam>
/// <typeparam name="TPlugIn">The type of the plugin.</typeparam>
/// <seealso cref="MUnique.OpenMU.PlugIns.IStrategyPlugInProvider{TKey, TPlugIn}" />
/// <seealso cref="IPlugInContainer{TPlugIn}" />
public class StrategyPlugInProvider<TKey, TPlugIn> : PlugInContainerBase<TPlugIn>, IStrategyPlugInProvider<TKey, TPlugIn>
    where TPlugIn : class, IStrategyPlugIn<TKey>
    where TKey : notnull
{
    private ImmutableDictionary<TKey, TPlugIn> _effectiveStrategies = ImmutableDictionary<TKey, TPlugIn>.Empty;

    /// <summary>
    /// Initializes a new instance of the <see cref="StrategyPlugInProvider{TKey, TPlugIn}" /> class.
    /// </summary>
    /// <param name="manager">The plugin manager that manages this instance.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    public StrategyPlugInProvider(PlugInManager manager, ILoggerFactory loggerFactory)
        : base(manager)
    {
        this.Logger = loggerFactory.CreateLogger(this.GetType());
    }

    /// <inheritdoc />
    public IEnumerable<TPlugIn> AvailableStrategies => Volatile.Read(ref this._effectiveStrategies).Values;

    /// <summary>
    /// Gets the logger.
    /// </summary>
    /// <value>
    /// The logger.
    /// </value>
    protected ILogger Logger { get; }

    /// <inheritdoc />
    public TPlugIn? this[TKey key] => this.TryGetPlugIn(key, out var plugIn) ? plugIn : null;

    /// <summary>
    /// Tries the get the plug in with the specified key.
    /// </summary>
    /// <param name="key">The key.</param>
    /// <param name="plugIn">The plugin.</param>
    /// <returns><c>True</c>, if the plugin has been found and returned; Otherwise, <c>false</c>.</returns>
    protected bool TryGetPlugIn(TKey key, [MaybeNullWhen(false)] out TPlugIn plugIn)
        => Volatile.Read(ref this._effectiveStrategies).TryGetValue(key, out plugIn);

    /// <inheritdoc />
    protected override void ActivatePlugIn(TPlugIn plugIn)
    {
        base.ActivatePlugIn(plugIn);
        if (this.TryGetPlugIn(plugIn.Key, out var registeredPlugIn))
        {
            this.Logger.LogWarning(
                $"Plugin {registeredPlugIn} with key {plugIn.Key} was already registered and is active. Plugin {plugIn} will not be effective.");
        }
        else
        {
            this.SetEffectivePlugin(plugIn);
        }
    }

    /// <inheritdoc />
    protected override void DeactivatePlugIn(TPlugIn plugIn)
    {
        base.DeactivatePlugIn(plugIn);
        ImmutableInterlocked.Update(
            ref this._effectiveStrategies,
            static (snapshot, removed) =>
                snapshot.TryGetValue(removed.Key, out var effective) && ReferenceEquals(effective, removed)
                    ? snapshot.Remove(removed.Key)
                    : snapshot,
            plugIn);
    }

    /// <summary>
    /// Sets the effective plugin.
    /// </summary>
    /// <param name="plugIn">The plugin.</param>
    protected void SetEffectivePlugin(TPlugIn plugIn)
    {
        ImmutableInterlocked.Update(
            ref this._effectiveStrategies, static (snapshot, added) => snapshot.SetItem(added.Key, added), plugIn);
    }
}

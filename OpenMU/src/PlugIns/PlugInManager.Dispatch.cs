// <copyright file="PlugInManager.Dispatch.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Build and look up registered plugin points and strategy providers.
// Entry points: GetPlugInPoint, GetActivePlugInsOf, and GetStrategy.
// Collaborators: Runtime proxy generation and activation metadata.
// Invariant: Readers do not construct plugin instances.

namespace MUnique.OpenMU.PlugIns;

using Microsoft.Extensions.DependencyInjection;

/// <summary>
/// The manager for plugins.
/// </summary>
public partial class PlugInManager
{
    /// <summary>
    /// Gets the active plugins of the specified type.
    /// </summary>
    /// <typeparam name="TPlugIn">The type of the plugin.</typeparam>
    /// <returns>The active plugins of the specified type.</returns>
    public IEnumerable<TPlugIn> GetActivePlugInsOf<TPlugIn>()
    {
        if (this._plugInPoints.TryGetValue(typeof(TPlugIn), out var point)
            && point is IPlugInContainer<TPlugIn> container)
        {
            return container.ActivePlugIns;
        }

        return Enumerable.Empty<TPlugIn>();
    }

    /// <summary>
    /// Gets the plugin point which implements <typeparamref name="TPlugIn"/>.
    /// </summary>
    /// <typeparam name="TPlugIn">The type of the plugin.</typeparam>
    /// <returns>
    /// The plugin point which implements <typeparamref name="TPlugIn"/>, if available; Otherwise, <c>null</c>.
    /// </returns>
    public TPlugIn? GetPlugInPoint<TPlugIn>()
        where TPlugIn : class
    {
        if (this._plugInPoints.TryGetValue(typeof(TPlugIn), out var obj) && obj is TPlugIn plugIn)
        {
            return plugIn;
        }

        return null;
    }

    /// <summary>
    /// Gets the strategy plugin.
    /// </summary>
    /// <typeparam name="TKey">The type of the key.</typeparam>
    /// <typeparam name="TStrategy">The type of the strategy.</typeparam>
    /// <returns>The strategy plugin.</returns>
    public IStrategyPlugInProvider<TKey, TStrategy>? GetStrategyProvider<TKey, TStrategy>()
        where TStrategy : class, IStrategyPlugIn<TKey>
    {
        if (this._plugInPoints.TryGetValue(typeof(TStrategy), out var obj)
            && obj is IStrategyPlugInProvider<TKey, TStrategy> plugIn)
        {
            return plugIn;
        }

        return null;
    }

    /// <summary>
    /// Gets the strategy plugin.
    /// </summary>
    /// <typeparam name="TKey">The type of the key.</typeparam>
    /// <typeparam name="TStrategy">The type of the strategy.</typeparam>
    /// <param name="key">The key.</param>
    /// <returns>The strategy plugin of the specified key, if available; Otherwise, <c>null</c>.</returns>
    public TStrategy? GetStrategy<TKey, TStrategy>(TKey key)
        where TStrategy : class, IStrategyPlugIn<TKey>
    {
        return this.GetStrategyProvider<TKey, TStrategy>()?[key];
    }

    /// <summary>
    /// Gets the strategy plugin.
    /// </summary>
    /// <typeparam name="TStrategy">The type of the strategy.</typeparam>
    /// <param name="key">The key.</param>
    /// <returns>The strategy plugin of the specified key, if available; Otherwise, <c>null</c>.</returns>
    public TStrategy? GetStrategy<TStrategy>(string key)
        where TStrategy : class, IStrategyPlugIn<string>
    {
        return this.GetStrategy<string, TStrategy>(key);
    }

    private IPlugInContainer<TPlugInInterface> CreateProxy<TPlugInInterface>()
        where TPlugInInterface : class
    {
        IPlugInContainer<TPlugInInterface> proxy;
        var strategyPlugInInterface = typeof(TPlugInInterface).GetInterfaces().FirstOrDefault(i => i.IsGenericType
            && i.GetGenericTypeDefinition() == typeof(IStrategyPlugIn<>));
        if (strategyPlugInInterface != null)
        {
            var keyType = strategyPlugInInterface.GetGenericArguments()[0];
            var providerType = typeof(StrategyPlugInProvider<,>).MakeGenericType(keyType, typeof(TPlugInInterface));
            proxy = (IPlugInContainer<TPlugInInterface>)ActivatorUtilities.CreateInstance(
                this._serviceContainer, providerType);
        }
        else
        {
            var proxyGenerator = new PlugInProxyTypeGenerator();
            proxy = proxyGenerator.GenerateProxy<TPlugInInterface>(this);
        }

        return proxy;
    }

    private TPlugInClass CreatePlugInInstance<TPlugInClass>()
    {
        return ActivatorUtilities.CreateInstance<TPlugInClass>(this._serviceContainer);
    }
}

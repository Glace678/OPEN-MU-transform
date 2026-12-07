// <copyright file="PlugInManager.Discovery.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Discover and register plugins from runtime assemblies.
// Entry points: DiscoverAndRegisterPlugIns and RegisterPlugIn.
// Collaborators: The plugin proxy factory, service container, and manager registry.
// Invariant: One implementation may be registered at several plugin points.

namespace MUnique.OpenMU.PlugIns;

using System.Reflection;
using System.Runtime.InteropServices;
using Microsoft.Extensions.Logging;
using Nito.Disposables.Internals;

/// <summary>
/// The manager for plugins.
/// </summary>
public partial class PlugInManager
{
    /// <summary>
    /// Discovers and registers all plugins of all loaded assemblies.
    /// </summary>
    public void DiscoverAndRegisterPlugIns()
    {
        var plugIns = this.DiscoverNewPlugIns();
        this.ValidateNoDuplicateGuids(plugIns);
        this.RegisterPlugIns(plugIns);
    }

    /// <summary>
    /// Discovers and registers plugins of the specified assembly.
    /// </summary>
    /// <param name="assembly">The assembly.</param>
    public void DiscoverAndRegisterPlugIns(Assembly assembly)
    {
        var plugIns = this.DiscoverNewPlugIns(this.DiscoverPlugIns(assembly));
        this.ValidateNoDuplicateGuids(plugIns);
        this.RegisterPlugIns(plugIns);
    }

    /// <summary>
    /// Discovers and register plugins of type <typeparamref name="T"/>.
    /// </summary>
    /// <typeparam name="T">The type of the plugins that should be discovered.</typeparam>
    public void DiscoverAndRegisterPlugInsOf<T>()
    {
        var plugIns = this.DiscoverAllPlugIns().Where(type => typeof(T).IsAssignableFrom(type));
        this.RegisterPlugIns(plugIns);
    }

    /// <summary>
    /// Gets the known plugins of the given interface type.
    /// </summary>
    /// <typeparam name="T">
    /// The plugin interface type. Type parameter of a <see cref="CustomPlugInContainerBase{TPlugIn}"/>.
    /// </typeparam>
    /// <returns>The known plugins of the given interface type.</returns>
    public IEnumerable<Type> GetKnownPlugInsOf<T>()
    {
        if (this._knownPlugInsPerInterfaceType.TryGetValue(typeof(T), out var result))
        {
            lock (result)
            {
                return result.ToList();
            }
        }

        return this._knownPlugIns.Values.Where(p => typeof(T).IsAssignableFrom(p));
    }

    /// <summary>
    /// Registers the plugin class for the specified plugin interface.
    /// </summary>
    /// <typeparam name="TPlugInInterface">The type of the plugin interface.</typeparam>
    /// <typeparam name="TPlugInClass">The type of the plugin class.</typeparam>
    public void RegisterPlugIn<TPlugInInterface, TPlugInClass>()
        where TPlugInInterface : class
        where TPlugInClass : class, TPlugInInterface
    {
        this.RegisterPlugInType(typeof(TPlugInClass));
        if (typeof(TPlugInInterface).GetCustomAttribute(typeof(PlugInPointAttribute)) != null)
        {
            var plugIn = this._lastCreatedPlugIn as TPlugInClass ?? this.CreatePlugInInstance<TPlugInClass>();
            this._lastCreatedPlugIn = plugIn;
            this.RegisterPlugInAtPlugInPoint<TPlugInInterface>(plugIn);
        }
        else if (this.GetCustomPlugInPointType(typeof(TPlugInInterface)) is { } customPlugInPointType)
        {
            var plugInList = this._knownPlugInsPerInterfaceType.GetOrAdd(
                customPlugInPointType, static _ => new HashSet<Type>());
            lock (plugInList)
            {
                plugInList.Add(typeof(TPlugInClass));
            }

            this.PlugInActivated?.Invoke(this, new PlugInEventArgs(typeof(TPlugInClass)));
        }
        else
        {
            this._logger.LogWarning(
                "Plugin {PlugInClass} wasn't registered, because it's not an implementation of an interface "
                + "which is marked with PlugInPointAttribute or CustomPlugInContainerAttribute.",
                typeof(TPlugInClass));
        }
    }

    /// <summary>
    /// Registers the plugin instance for the specified plugin point interface.
    /// </summary>
    /// <typeparam name="TPlugInInterface">The type of the plugin interface.</typeparam>
    /// <param name="instance">The instance.</param>
    /// <exception cref="ArgumentException">Plugin Type {instance.GetType()} - instance.</exception>
    public void RegisterPlugInAtPlugInPoint<TPlugInInterface>(TPlugInInterface instance)
        where TPlugInInterface : class
    {
        if (instance.GetType().GetCustomAttribute<GuidAttribute>() is null)
        {
            throw new ArgumentException(
                $"Plugin Type {instance.GetType()} is missing a {typeof(GuidAttribute)}. "
                + "It's required to identify the plugin in the configuration. Otherwise, the plugin "
                + "would get a different Guid every time it gets compiled.",
                nameof(instance));
        }

        var point = this._plugInPoints.GetOrAdd(typeof(TPlugInInterface), _ => this.CreateProxy<TPlugInInterface>());
        if (point is IPlugInContainer<TPlugInInterface> proxy)
        {
            proxy.AddPlugIn(instance, true);
        }
        else
        {
            throw new InvalidPlugInProxyException(point.GetType(), typeof(IPlugInContainer<TPlugInInterface>));
        }

        this.RegisterPlugInType(instance.GetType());
    }

    private void ValidateNoDuplicateGuids(IEnumerable<Type> plugIns)
    {
        var allPlugIns = plugIns.Concat(this._knownPlugIns.Values).Distinct();
        var duplicates = allPlugIns.GroupBy(t => t.GUID).Where(g => g.Count() > 1).ToList();
        if (duplicates.Count == 0)
        {
            return;
        }

        var message = string.Join("; ", duplicates.Select(g =>
            $"{g.Key} used by {string.Join(", ", g.Select(t => t.FullName ?? t.Name))}"));
        throw new DuplicatePlugInGuidException(message);
    }

    private Type? GetCustomPlugInPointType(Type interfaceType)
    {
        if (interfaceType.GetCustomAttribute<CustomPlugInContainerAttribute>() != null)
        {
            return interfaceType;
        }

        return interfaceType.GetInterfaces()
            .FirstOrDefault(i => i.GetCustomAttribute<CustomPlugInContainerAttribute>() != null);
    }

    private void RegisterPlugInType(Type plugInType)
    {
        var plugInTypeId = plugInType.GUID;
        if (this._knownPlugIns.TryAdd(plugInTypeId, plugInType))
        {
            this._activePlugIns.TryAdd(plugInTypeId, plugInType); // registered plugins are by default active
            this._logger.LogDebug("Added known plugin {0}, {1}", plugInTypeId, plugInType);
        }
    }

    private IEnumerable<Type> DiscoverNewPlugIns()
    {
        return this.DiscoverNewPlugIns(this.DiscoverAllPlugIns());
    }

    private IEnumerable<Type> DiscoverNewPlugIns(IEnumerable<Type> allPlugIns)
    {
        var newPlugIns = allPlugIns.Where(plugIn => !this._knownPlugIns.ContainsKey(plugIn.GUID)).ToList();
        return newPlugIns;
    }

    private IEnumerable<Type> DiscoverAllPlugIns()
    {
        return AppDomain.CurrentDomain.GetAssemblies()
            .Where(assembly => assembly.FullName is not null)
            .Where(assembly => !assembly.FullName!.StartsWith("System"))
            .Where(assembly => !assembly.FullName!.StartsWith("Microsoft"))
            .Where(assembly => !assembly.FullName!.StartsWith("Nito"))
            .Where(assembly => !assembly.FullName!.StartsWith("Blazor"))
            .SelectMany(assembly =>
                {
                    try
                    {
                        return assembly.DefinedTypes.Where(type => type.GetCustomAttribute<PlugInAttribute>() != null);
                    }
                    catch (ReflectionTypeLoadException ex)
                    {
                        return ex.Types.WhereNotNull().Where(HasPlugInAttributeSafe);
                    }
                    catch (Exception)
                    {
                        return Enumerable.Empty<Type>();
                    }
                });

        static bool HasPlugInAttributeSafe(Type type)
        {
            try
            {
                return type.GetCustomAttribute<PlugInAttribute>() != null;
            }
            catch
            {
                return false;
            }
        }
    }

    private IEnumerable<Type> DiscoverPlugIns(Assembly assembly)
    {
        return assembly.DefinedTypes.Where(type => type.GetCustomAttribute<PlugInAttribute>() != null);
    }

    private void RegisterPlugIns(IEnumerable<Type> plugIns)
    {
        foreach (var plugIn in plugIns)
        {
            try
            {
                // A plugin usually should be small, but it can implement more than one plugin interface.
                // In this case, we need to register it at every plugin point
                var plugInInterfaces = plugIn.GetInterfaces().Where(t => t.IsInterface
                    && (t.GetCustomAttribute<PlugInPointAttribute>() != null
                    || t.GetCustomAttribute<CustomPlugInContainerAttribute>() != null));
                foreach (var plugInInterface in plugInInterfaces)
                {
                    var genericMethod = this.GetType().GetMethods().FirstOrDefault(mi => mi.IsGenericMethod
                        && mi.Name == nameof(this.RegisterPlugIn))?.MakeGenericMethod(plugInInterface, plugIn);
                    genericMethod?.Invoke(this, []);
                }
            }
            catch (Exception e)
            {
                this._logger.LogError(e, "Couldn't register plugin type {PlugIn}", plugIn);
                this._logger.LogError("TODO: Use ServiceContainer");
            }

            this._lastCreatedPlugIn = null;
        }
    }
}

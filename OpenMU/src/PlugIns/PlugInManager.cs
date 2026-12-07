// <copyright file="PlugInManager.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.PlugIns;

using System.Collections.Concurrent;
using System.ComponentModel.Design;
using System.Runtime.InteropServices;
using System.Text.Json.Serialization;
using Microsoft.Extensions.Logging;

/// <summary>
/// The manager for plugins.
/// </summary>
public partial class PlugInManager
{
    private readonly ILogger<PlugInManager> _logger;
    private readonly ServiceContainer _serviceContainer;
    private readonly ConcurrentDictionary<Type, object> _plugInPoints = new();
    private readonly IDictionary<Guid, Type> _knownPlugIns = new ConcurrentDictionary<Guid, Type>();
    private readonly ConcurrentDictionary<Type, ISet<Type>> _knownPlugInsPerInterfaceType = new();
    private readonly ConcurrentDictionary<Guid, Type> _activePlugIns = new();
    private object? _lastCreatedPlugIn;

    /// <summary>
    /// Initializes a new instance of the <see cref="PlugInManager" /> class.
    /// </summary>
    /// <param name="configurations">The configurations.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    /// <param name="serviceProvider">The service provider.</param>
    /// <param name="customConfigReferenceHandler">The reference handler for references in custom plugin configurations.</param>
    public PlugInManager(
        ICollection<PlugInConfiguration>? configurations,
        ILoggerFactory loggerFactory,
        IServiceProvider? serviceProvider,
        ReferenceHandler? customConfigReferenceHandler)
    {
        // Get all plugin-related assemblies into the runtime compiler's reference set.
        _ = typeof(Nito.AsyncEx.AsyncReaderWriterLock);

        this._logger = loggerFactory.CreateLogger<PlugInManager>();
        this._serviceContainer = new ServiceContainer(serviceProvider);
        this._serviceContainer.AddService(typeof(PlugInManager), this);
        this._serviceContainer.AddService(typeof(ILoggerFactory), loggerFactory);

        this.CustomConfigReferenceHandler = customConfigReferenceHandler;

        if (configurations is not null)
        {
            this.DiscoverAndRegisterPlugIns();
            var loadedAssemblies = new HashSet<string>();
            foreach (var configuration in configurations)
            {
                this.ReadConfiguration(configuration, loadedAssemblies);
            }
        }
    }

    /// <summary>
    /// Occurs when a plugin got deactivated.
    /// </summary>
    public event EventHandler<PlugInEventArgs>? PlugInDeactivated;

    /// <summary>
    /// Occurs when a plugin got activated.
    /// </summary>
    public event EventHandler<PlugInEventArgs>? PlugInActivated;

    /// <summary>
    /// Occurs when the <see cref="PlugInConfiguration.CustomConfiguration"/> has been changed.
    /// </summary>
    public event EventHandler<PlugInConfigurationChangedEventArgs>? PlugInConfigurationChanged;

    /// <summary>
    /// Gets the known plugin types.
    /// </summary>
    /// <value>
    /// The known plugin types.
    /// </value>
    public IEnumerable<Type> KnownPlugInTypes => this._knownPlugIns.Values;

    /// <summary>
    /// Gets the reference handler for references in custom plugin configurations.
    /// </summary>
    public ReferenceHandler? CustomConfigReferenceHandler { get; }

    /// <summary>
    /// Deactivates the plugin of type <typeparamref name="TPlugIn"/>.
    /// </summary>
    /// <typeparam name="TPlugIn">The type of the plugin.</typeparam>
    public void DeactivatePlugIn<TPlugIn>() => this.DeactivatePlugIn(typeof(TPlugIn));

    /// <summary>
    /// Deactivates the plugin of the specified type.
    /// </summary>
    /// <param name="plugIn">The plugin.</param>
    public void DeactivatePlugIn(Type plugIn) => this.DeactivatePlugIn(plugIn.GUID);

    /// <summary>
    /// Deactivates the plugin with the specified type id.
    /// </summary>
    /// <param name="plugInId">The plugin identifier.</param>
    public void DeactivatePlugIn(Guid plugInId)
    {
        if (this._knownPlugIns.TryGetValue(plugInId, out var plugInType))
        {
            this._activePlugIns.TryRemove(plugInId, out _);
            this.PlugInDeactivated?.Invoke(this, new PlugInEventArgs(plugInType));
        }
    }

    /// <summary>
    /// Activates the plugin of type <typeparamref name="TPlugIn"/>.
    /// </summary>
    /// <typeparam name="TPlugIn">The type of the plugin.</typeparam>
    public void ActivatePlugIn<TPlugIn>() => this.ActivatePlugIn(typeof(TPlugIn));

    /// <summary>
    /// Activates the plugin of the specified type.
    /// </summary>
    /// <param name="plugIn">The plugin.</param>
    public void ActivatePlugIn(Type plugIn) => this.ActivatePlugIn(plugIn.GUID);

    /// <summary>
    /// Activates the plugin with the specified type id.
    /// </summary>
    /// <param name="plugInId">The plugin identifier.</param>
    public void ActivatePlugIn(Guid plugInId)
    {
        if (this._knownPlugIns.TryGetValue(plugInId, out var plugInType))
        {
            this._activePlugIns.TryAdd(plugInId, plugInType);
            this.PlugInActivated?.Invoke(this, new PlugInEventArgs(plugInType));
        }
    }

    /// <summary>
    /// Determines whether the specified plugin type is configured as active.
    /// </summary>
    /// <param name="plugInType">Type of the plugin.</param>
    /// <returns>
    ///   <c>true</c> if the specified plugin type is configured as active; otherwise, <c>false</c>.
    /// </returns>
    public bool IsPlugInActive(Type plugInType)
    {
        return this.IsPlugInActive(plugInType.GUID);
    }

    /// <summary>
    /// Determines whether the specified plugin type is configured as active.
    /// </summary>
    /// <param name="plugInTypeId">Identifier of the type of the plugin.</param>
    /// <returns>
    ///   <c>true</c> if the specified plugin type is configured as active; otherwise, <c>false</c>.
    /// </returns>
    public bool IsPlugInActive(Guid plugInTypeId)
    {
        return this._activePlugIns.ContainsKey(plugInTypeId);
    }

    /// <summary>
    /// Exception that is thrown when two different plugin types share the same <see cref="GuidAttribute"/>.
    /// </summary>
    public class DuplicatePlugInGuidException : InvalidOperationException
    {
        /// <summary>
        /// Initializes a new instance of the <see cref="DuplicatePlugInGuidException"/> class.
        /// </summary>
        /// <param name="message">The message.</param>
        public DuplicatePlugInGuidException(string message)
            : base(message)
        {
        }
    }

    /// <summary>
    /// Exception that occurs when the created proxy doesn't implement the expected interface <see cref="IPlugInContainer{TPlugIn}"/>.
    /// </summary>
    /// <seealso cref="System.Exception" />
    public class InvalidPlugInProxyException : Exception
    {
        /// <summary>
        /// Initializes a new instance of the <see cref="InvalidPlugInProxyException"/> class.
        /// </summary>
        /// <param name="type">The actual class type of the proxy.</param>
        /// <param name="expectedType">The expected interface type of the proxy.</param>
        public InvalidPlugInProxyException(Type type, Type expectedType)
        {
            this.Type = type;
            this.ExpectedType = expectedType;
        }

        /// <summary>
        /// Gets the actual class type of the proxy.
        /// </summary>
        /// <value>
        /// The type.
        /// </value>
        public Type Type { get; }

        /// <summary>
        /// Gets the expected interface type of the proxy.
        /// </summary>
        public Type ExpectedType { get; }

        /// <inheritdoc />
        public override string ToString()
        {
            return $"Unexpected plugin proxy type {this.Type}. Expected one of {this.ExpectedType}";
        }
    }
}

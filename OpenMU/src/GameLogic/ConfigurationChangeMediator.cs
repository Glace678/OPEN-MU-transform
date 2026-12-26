// <copyright file="ConfigurationChangeMediator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// A mediator which notifies about configuration changes for registered instances.
/// </summary>
public class ConfigurationChangeMediator : IConfigurationChangeMediator, IConfigurationChangeMediatorListener
{
    private readonly ConcurrentDictionary<Guid, IChangeRegistration> _registrations = new();
    private readonly ConcurrentDictionary<Type, ICreateRegistration> _createRegistrations = new();

    /// <summary>
    /// A non-generic interface for the change-registration.
    /// </summary>
    private interface IChangeRegistration : IDisposable
    {
        /// <summary>
        /// Raises the <see cref="ChangeRegistration{TConfig}"/> event.
        /// </summary>
        ValueTask RaiseOnChangeAsync();

        /// <summary>
        /// Raises the <see cref="ChangeRegistration{TConfig}"/> event.
        /// </summary>
        ValueTask RaiseOnDeleteAsync();
    }

    /// <summary>
    /// An non-generic interface for the <see cref="CreateRegistration{TConfig}"/>.
    /// </summary>
    /// <seealso cref="System.IDisposable" />
    private interface ICreateRegistration : IDisposable
    {
        /// <summary>
        /// Raises the <see cref="ChangeRegistration{TConfig}"/> event.
        /// </summary>
        /// <param name="created">The created configuration.</param>
        ValueTask RaiseOnCreateAsync(object created);
    }

    /// <inheritdoc />
    public IDisposable RegisterObject<TConfig, T>(TConfig config, T obj, Func<Action, TConfig, T,
        ValueTask>? onChange = null, Func<TConfig, T, ValueTask>? onDelete = null)
        where T : class
        where TConfig : class
    {
        var configId = config.GetId();
        var unregistered = 0;
        ChangeRegistration<TConfig>? registered = null;
        AsyncEventHandler<TConfig>? onChangeHandler = null;
        AsyncEventHandler<TConfig>? onDeleteHandler = null;
        onChangeHandler = onChange is not null ? InvokeOnChangeAsync : null;
        onDeleteHandler = onDelete is not null ? InvokeOnDeleteAsync : null;

        while (true)
        {
            var registration = (ChangeRegistration<TConfig>)this._registrations.GetOrAdd(
                configId,
                _ => new ChangeRegistration<TConfig>(config));

            registered = registration;
            if (registration.TryAddSubscriber(onChangeHandler, onDeleteHandler))
            {
                return new Nito.Disposables.Disposable(Unregister);
            }
        }

        void Unregister()
        {
            if (Interlocked.Exchange(ref unregistered, 1) != 0 || registered is null)
            {
                return;
            }

            registered.RemoveSubscriber(
                onChangeHandler,
                onDeleteHandler,
                reg => this._registrations.TryRemove(
                    new KeyValuePair<Guid, IChangeRegistration>(configId, reg)));
        }

        async ValueTask InvokeOnChangeAsync(TConfig changedConfig)
        {
            await onChange!(Unregister, changedConfig, obj).ConfigureAwait(false);
        }

        async ValueTask InvokeOnDeleteAsync(TConfig changedConfig)
        {
            await onDelete!(changedConfig, obj).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public IDisposable RegisterForNew<TConfig, T>(T obj, Func<TConfig, T, ValueTask> onNewConfig)
    {
        var configType = typeof(TConfig);
        var unregistered = 0;
        CreateRegistration<TConfig>? registered = null;
        AsyncEventHandler<TConfig> onCreateHandler = InvokeOnCreateAsync;

        while (true)
        {
            var registration = (CreateRegistration<TConfig>)this._createRegistrations.GetOrAdd(
                configType,
                _ => new CreateRegistration<TConfig>());

            registered = registration;
            if (registration.TryAddSubscriber(onCreateHandler))
            {
                return new Nito.Disposables.Disposable(Unregister);
            }
        }

        void Unregister()
        {
            if (Interlocked.Exchange(ref unregistered, 1) != 0 || registered is null)
            {
                return;
            }

            registered.RemoveSubscriber(
                onCreateHandler,
                reg => this._createRegistrations.TryRemove(
                    new KeyValuePair<Type, ICreateRegistration>(configType, reg)));
        }

        async ValueTask InvokeOnCreateAsync(TConfig config)
        {
            await onNewConfig(config, obj).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public async ValueTask HandleConfigurationChangedAsync(Type type, Guid id, object configuration)
    {
        if (this._registrations.TryGetValue(id, out var registration))
        {
            await registration.RaiseOnChangeAsync().ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public async ValueTask HandleConfigurationAddedAsync(Type type, Guid id, object configuration)
    {
        if (this._createRegistrations.TryGetValue(type, out var createRegistration)
            || (type.BaseType is { } baseType && this._createRegistrations.TryGetValue(baseType, out createRegistration)))
        {
            await createRegistration.RaiseOnCreateAsync(configuration).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public async ValueTask HandleConfigurationRemovedAsync(Type type, Guid id)
    {
        if (this._registrations.Remove(id, out var registration))
        {
            await registration.RaiseOnDeleteAsync().ConfigureAwait(false);
            registration.Dispose();
        }
    }

    /// <summary>
    /// A registration for a change of a configuration.
    /// </summary>
    /// <typeparam name="TConfig">The type of the configuration.</typeparam>
    private class ChangeRegistration<TConfig> : Disposable, IChangeRegistration
        where TConfig : class
    {
        private readonly object _syncRoot = new();
        private bool _isEvicted;
        private int _subscriberCount;

        /// <summary>
        /// Initializes a new instance of the <see cref="ChangeRegistration{TConfig}"/> class.
        /// </summary>
        /// <param name="config">The configuration.</param>
        public ChangeRegistration(TConfig config)
        {
            this.Configuration = config;
        }

        /// <summary>
        /// Occurs when a config has been changed.
        /// </summary>
        private event AsyncEventHandler<TConfig>? OnChange;

        /// <summary>
        /// Occurs when a config has been deleted.
        /// </summary>
        private event AsyncEventHandler<TConfig>? OnDelete;

        /// <summary>
        /// Gets the configuration in which the registration is interested in.
        /// </summary>
        private TConfig Configuration { get; }

        /// <summary>
        /// Atomically subscribes handlers if this shell has not been evicted.
        /// </summary>
        public bool TryAddSubscriber(AsyncEventHandler<TConfig>? onChange, AsyncEventHandler<TConfig>? onDelete)
        {
            lock (this._syncRoot)
            {
                if (this._isEvicted)
                {
                    return false;
                }

                if (onChange is not null)
                {
                    this.OnChange += onChange;
                }

                if (onDelete is not null)
                {
                    this.OnDelete += onDelete;
                }

                this._subscriberCount++;
                return true;
            }
        }

        /// <summary>
        /// Atomically unsubscribes handlers and evicts this shell when the last subscriber leaves.
        /// </summary>
        public void RemoveSubscriber(
            AsyncEventHandler<TConfig>? onChange,
            AsyncEventHandler<TConfig>? onDelete,
            Action<ChangeRegistration<TConfig>> evict)
        {
            lock (this._syncRoot)
            {
                if (onChange is not null)
                {
                    this.OnChange -= onChange;
                }

                if (onDelete is not null)
                {
                    this.OnDelete -= onDelete;
                }

                if (--this._subscriberCount == 0 && !this._isEvicted)
                {
                    this._isEvicted = true;
                    evict(this);
                    this.OnChange = null;
                    this.OnDelete = null;
                }
            }
        }

        /// <inheritdoc />
        public async ValueTask RaiseOnChangeAsync()
        {
            AsyncEventHandler<TConfig>? handlers;
            lock (this._syncRoot)
            {
                handlers = this.OnChange;
            }

            await handlers.SafeInvokeAsync(this.Configuration).ConfigureAwait(false);
        }

        /// <inheritdoc />
        public async ValueTask RaiseOnDeleteAsync()
        {
            AsyncEventHandler<TConfig>? handlers;
            lock (this._syncRoot)
            {
                handlers = this.OnDelete;
            }

            await handlers.SafeInvokeAsync(this.Configuration).ConfigureAwait(false);
        }

        /// <inheritdoc />
        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                lock (this._syncRoot)
                {
                    this._isEvicted = true;
                    this.OnDelete = null;
                    this.OnChange = null;
                }
            }

            base.Dispose(disposing);
        }
    }

    /// <summary>
    /// A registration for a creation of a configuration.
    /// </summary>
    /// <typeparam name="TConfig">The type of the configuration.</typeparam>
    private class CreateRegistration<TConfig> : Disposable, ICreateRegistration
    {
        private readonly object _syncRoot = new();
        private bool _isEvicted;
        private int _subscriberCount;

        /// <summary>
        /// Occurs when a new config of <typeparamref name="TConfig"/> is created.
        /// </summary>
        private event AsyncEventHandler<TConfig>? OnCreate;

        /// <summary>
        /// Atomically subscribes a handler if this shell has not been evicted.
        /// </summary>
        public bool TryAddSubscriber(AsyncEventHandler<TConfig> onCreate)
        {
            lock (this._syncRoot)
            {
                if (this._isEvicted)
                {
                    return false;
                }

                this.OnCreate += onCreate;
                this._subscriberCount++;
                return true;
            }
        }

        /// <summary>
        /// Atomically unsubscribes a handler and evicts this shell when the last subscriber leaves.
        /// </summary>
        public void RemoveSubscriber(
            AsyncEventHandler<TConfig> onCreate,
            Action<CreateRegistration<TConfig>> evict)
        {
            lock (this._syncRoot)
            {
                this.OnCreate -= onCreate;
                if (--this._subscriberCount == 0 && !this._isEvicted)
                {
                    this._isEvicted = true;
                    evict(this);
                    this.OnCreate = null;
                }
            }
        }

        /// <inheritdoc />
        public async ValueTask RaiseOnCreateAsync(object created)
        {
            if (created is not TConfig typed)
            {
                throw new InvalidOperationException("created object is of wrong type");
            }

            AsyncEventHandler<TConfig>? handlers;
            lock (this._syncRoot)
            {
                handlers = this.OnCreate;
            }

            await handlers.SafeInvokeAsync(typed).ConfigureAwait(false);
        }

        /// <inheritdoc />
        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                lock (this._syncRoot)
                {
                    this._isEvicted = true;
                    this.OnCreate = null;
                }
            }

            base.Dispose(disposing);
        }
    }
}
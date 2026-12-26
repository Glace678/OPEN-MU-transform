// <copyright file="ConfigurationTypeRepository.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Collections;
using System.Collections.Concurrent;
using System.IO;
using System.Runtime.CompilerServices;
using System.Threading;
using Microsoft.Extensions.Logging;

using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// A repository which gets its data from the <see cref="EntityDataContext.CurrentGameConfiguration"/>, without additionally touching the database.
/// </summary>
/// <typeparam name="T">The data object type.</typeparam>
internal class ConfigurationTypeRepository<T> : IRepository<T>, IConfigurationTypeRepository
    where T : class
{
    /// <summary>
    /// Per-<see cref="GameConfiguration"/> synchronization gates shared across repository instances so
    /// <see cref="CacheAwareRepositoryProvider.ResetCache"/> swaps never race cache population with deletes
    /// on the underlying configuration collections.
    /// </summary>
    private static readonly ConditionalWeakTable<GameConfiguration, object> ConfigurationLocks = new();

    private readonly IContextAwareRepositoryProvider _repositoryProvider;

    private readonly Func<GameConfiguration, ICollection<T>> _collectionSelector;

    private readonly Func<GameConfiguration, T, bool>? _itemRemover;

    /// <summary>
    /// A cache which holds each <typeparamref name="T"/> in a concurrent dictionary to be able to access it faster by id
    /// without locking on reads.
    /// There is one cache for each <see cref="GameConfiguration"/>, because it could be possible that more than one
    /// <see cref="GameConfiguration"/> could be hosted by one server.
    /// </summary>
    private readonly ConcurrentDictionary<GameConfiguration, ConcurrentDictionary<Guid, T>> _cache = new();

    private readonly ILogger _logger;

    /// <summary>
    /// Initializes a new instance of the <see cref="ConfigurationTypeRepository{T}" /> class.
    /// </summary>
    /// <param name="repositoryProvider">The repository provider.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    /// <param name="collectionSelector">The collection selector which returns the collection of <typeparamref name="T" /> of a <see cref="GameConfiguration" />.</param>
    /// <param name="itemRemover">
    /// An optional remover for collections which are projections (e.g. all quests of all monsters).
    /// It removes the item from its real owning collection; without it a removal on a projected
    /// temporary list would report success but change nothing.
    /// </param>
    public ConfigurationTypeRepository(
        IContextAwareRepositoryProvider repositoryProvider,
        ILoggerFactory loggerFactory,
        Func<GameConfiguration, ICollection<T>> collectionSelector,
        Func<GameConfiguration, T, bool>? itemRemover = null)
    {
        this._repositoryProvider = repositoryProvider;
        this._collectionSelector = collectionSelector;
        this._itemRemover = itemRemover;
        this._logger = loggerFactory.CreateLogger(this.GetType());
    }

    /// <summary>
    /// Gets all objects by using the <see cref="_collectionSelector"/> to the current <see cref="GameConfiguration"/>.
    /// </summary>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>All objects of the repository.</returns>
    public ValueTask<IEnumerable<T>> GetAllAsync(CancellationToken cancellationToken = default)
    {
        return ValueTask.FromResult<IEnumerable<T>>(this._collectionSelector(this.GetCurrentGameConfiguration()));
    }

    /// <inheritdoc/>
    async ValueTask<IEnumerable> IRepository.GetAllAsync(CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        return await this.GetAllAsync(cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc />
    public ValueTask<T?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var configuration = this.GetCurrentGameConfiguration();
        if (!this._cache.TryGetValue(configuration, out var dictionary))
        {
            this.EnsureCacheForCurrentConfiguration();
            if (!this._cache.TryGetValue(configuration, out dictionary))
            {
                return ValueTask.FromResult<T?>(null);
            }
        }

        if (dictionary.TryGetValue(id, out var result))
        {
            return ValueTask.FromResult<T?>(result);
        }

        return ValueTask.FromResult<T?>(null);
    }

    /// <inheritdoc />
    public ValueTask<bool> DeleteAsync(object obj)
    {
        if (obj is not T item)
        {
            return ValueTask.FromResult(false);
        }

        var gameConfiguration = this.GetCurrentGameConfiguration();
        bool removed;
        lock (ConfigurationLocks.GetOrCreateValue(gameConfiguration))
        {
            removed = this._itemRemover is { } itemRemover
                ? itemRemover(gameConfiguration, item)
                : this._collectionSelector(gameConfiguration).Remove(item);
            if (removed && item is IIdentifiable identifiable)
            {
                if (this._cache.TryGetValue(gameConfiguration, out var cachedItems))
                {
                    cachedItems.TryRemove(identifiable.Id, out _);
                }

                ConfigurationIdReferenceResolver.Instance.RemoveReference(identifiable.Id);
            }
        }

        return ValueTask.FromResult(removed);
    }

    /// <inheritdoc />
    public async ValueTask<bool> DeleteAsync(Guid id)
    {
        if (await this.GetByIdAsync(id).ConfigureAwait(false) is { } obj)
        {
            return await this.DeleteAsync(obj).ConfigureAwait(false);
        }

        return false;
    }

    /// <inheritdoc />
    async ValueTask<object?> IRepository.GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        return await this.GetByIdAsync(id, cancellationToken).ConfigureAwait(false);
    }

    /// <summary>
    /// Ensures the cache for the current configuration.
    /// </summary>
    public void EnsureCacheForCurrentConfiguration()
    {
        var configuration = this.GetCurrentGameConfiguration();
        if (this._cache.ContainsKey(configuration))
        {
            return;
        }

        lock (ConfigurationLocks.GetOrCreateValue(configuration))
        {
            if (this._cache.ContainsKey(configuration))
            {
                return;
            }

            var dictionary = new ConcurrentDictionary<Guid, T>();
            foreach (var item in this._collectionSelector(configuration))
            {
                if (item is IIdentifiable identifiable)
                {
                    dictionary[identifiable.Id] = item;
                    ConfigurationIdReferenceResolver.Instance.AddReference(identifiable);
                }
            }

            // Publish the dictionary after populating ConfigurationIdReferenceResolver so readers
            // observing a warmed cache never see missing JSON references.
            this._cache.TryAdd(configuration, dictionary);
        }
    }

    /// <inheritdoc />
    public void UpdateCachedInstances(object changedInstance)
    {
        foreach (var (gameConfiguration, cache) in this._cache)
        {
            if (!cache.TryGetValue(changedInstance.GetId(), out var cachedInstance))
            {
                // This configuration doesn't cache the instance; continue with the others
                // instead of aborting the whole invalidation.
                this._logger.LogDebug("An instance with id {Id} wasn't found in a cached configuration; continuing.",
                    changedInstance.GetId());
                continue;
            }

            if (cachedInstance is not IAssignable<T> assignable)
            {
                // todo: implement this for all types
                this._logger.LogWarning(
                    "Cached instance '{cachedInstance}' couldn't be updated because it doesn't implement {IAssignable}.", cachedInstance, typeof(IAssignable<T>));
                continue;
            }

            assignable.AssignValuesOf((T)changedInstance, gameConfiguration);
            this._logger.LogInformation("Updated cached instance '{cachedInstance}'.", cachedInstance);
        }
    }

    private GameConfiguration GetCurrentGameConfiguration()
    {
        var context = (this._repositoryProvider.ContextStack.GetCurrentContext(
            ) as CachingEntityFrameworkContext)?.Context as EntityDataContext;
        if (context is null)
        {
            throw new InvalidOperationException("This repository can only be used within an account context.");
        }

        return context.CurrentGameConfiguration ?? throw new InvalidOperationException("There is no current configuration.");
    }
}
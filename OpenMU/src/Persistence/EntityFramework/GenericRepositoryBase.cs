// <copyright file="GenericRepositoryBase.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Collections;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.ChangeTracking;
using Microsoft.EntityFrameworkCore.Metadata;
using Microsoft.Extensions.Logging;

/// <summary>
/// Base class for a generic repository which wraps the access to the DBSet of the <see cref="EntityDataContext"/>.
/// Entities are getting eagerly (=completely) loaded automatically.
/// </summary>
/// <typeparam name="T">The type which this repository should manage.</typeparam>
internal abstract class GenericRepositoryBase<T> : IRepository<T>, ILoadByProperty, IContextStackProvider
    where T : class
{
    private const int MaxBatchKeyCount = 1000;

    private readonly ILogger _logger;

    /// <summary>
    /// Initializes a new instance of the <see cref="GenericRepositoryBase{T}" /> class.
    /// </summary>
    /// <param name="repositoryProvider">The repository provider.</param>
    /// <param name="logger">The logger.</param>
    protected GenericRepositoryBase(IContextAwareRepositoryProvider repositoryProvider, ILogger logger)
    {
        this._logger = logger;
        this.RepositoryProvider = repositoryProvider;
        using var completeContext = new EntityDataContext();
        this.FullEntityType = completeContext.Model.FindEntityType(typeof(T))
            ?? throw new InvalidOperationException($"{typeof(T)} is not included in the model");
    }

    /// <inheritdoc/>
    IContextStack IContextStackProvider.ContextStack => this.RepositoryProvider.ContextStack;

    /// <summary>
    /// Gets the repository provider.
    /// </summary>
    protected IContextAwareRepositoryProvider RepositoryProvider { get; }

    /// <summary>
    /// Gets the complete meta model of the entity type in <see cref="EntityDataContext"/>.
    /// </summary>
    protected IEntityType FullEntityType { get; }

    /// <inheritdoc/>
    public async ValueTask<bool> DeleteAsync(Guid id)
    {
        using var context = this.GetContext();
        var item = await context.Context.Set<T>().FindAsync(id).ConfigureAwait(false);
        if (item is null)
        {
            this._logger.LogDebug("Object with id {Id} could not be found.", id);
            return false;
        }

        var entry = context.Context.Remove(item);

        // If this wrapper owns the underlying DbContext (no outer unit of work on the context stack),
        // disposing it below would silently drop the deletion - EF never saves on dispose. Persist it
        // here. When an outer context is borrowed (IsContextOwner == false), the outer unit of work is
        // responsible for calling SaveChangesAsync, so we must not flush it prematurely.
        if (context.IsContextOwner)
        {
            await context.SaveChangesAsync().ConfigureAwait(false);
        }

        return entry is not null;
    }

    /// <inheritdoc/>
    public async ValueTask<bool> DeleteAsync(object obj)
    {
        using var context = this.GetContext();
        var entry = context.Context.Remove(obj);

        // If this wrapper owns the underlying DbContext (no outer unit of work on the context stack),
        // disposing it below would silently drop the deletion - EF never saves on dispose. Persist it
        // here. When an outer context is borrowed (IsContextOwner == false), the outer unit of work is
        // responsible for calling SaveChangesAsync, so we must not flush it prematurely.
        if (context.IsContextOwner)
        {
            await context.SaveChangesAsync().ConfigureAwait(false);
        }

        return entry is not null;
    }

    /// <inheritdoc/>
    async ValueTask<IEnumerable> IRepository.GetAllAsync(CancellationToken cancellationToken = default)
    {
        return await this.GetAllAsync(cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public virtual async ValueTask<IEnumerable<T>> GetAllAsync(CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();

        using var context = this.GetContext();
        var result = await context.Context.Set<T>().ToListAsync(cancellationToken).ConfigureAwait(false);
        await this.LoadDependentDataAsync(result, context.Context, cancellationToken).ConfigureAwait(false);
        var autoDetect = context.Context.ChangeTracker.AutoDetectChangesEnabled;
        try
        {
            context.Context.ChangeTracker.AutoDetectChangesEnabled = false;
            var newItems = context.Context.ChangeTracker.Entries<T>()
                .Where(e => e.State == EntityState.Added)
                .Select(e => e.Entity);
            result.AddRange(newItems);
        }
        finally
        {
            context.Context.ChangeTracker.AutoDetectChangesEnabled = autoDetect;
        }

        return result;
    }

    /// <inheritdoc/>
    public virtual async ValueTask<T?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        using var context = this.GetContext();

        var result = await context.Context.Set<T>().FindAsync(id, cancellationToken).ConfigureAwait(false);
        if (result is null)
        {
            this._logger.LogDebug("Object with id {Id} could not be found.", id);
        }
        else
        {
            await this.LoadDependentDataAsync(result, context.Context, cancellationToken).ConfigureAwait(false);
        }

        return result;
    }

    /// <inheritdoc/>
    async ValueTask<object?> IRepository.GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        return await this.GetByIdAsync(id, cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public virtual async ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsAsync(
        IReadOnlyCollection<Guid> ids,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (ids.Count == 0)
        {
            return new Dictionary<Guid, object>();
        }

        var distinctIds = CollectDistinctNonEmptyIds(ids);
        if (distinctIds.Count == 0)
        {
            return new Dictionary<Guid, object>();
        }

        var primaryKeyProperty = this.FullEntityType.FindPrimaryKey()?.Properties[0];
        if (primaryKeyProperty is null || primaryKeyProperty.ClrType != typeof(Guid))
        {
            return await this.GetByIdsFallbackAsync(distinctIds, cancellationToken).ConfigureAwait(false);
        }

        using var context = this.GetContext();
        var autoDetect = context.Context.ChangeTracker.AutoDetectChangesEnabled;
        context.Context.ChangeTracker.AutoDetectChangesEnabled = false;
        try
        {
            var results = ResolveLocallyTrackedById(context.Context, primaryKeyProperty.Name, distinctIds);
            var missingIds = distinctIds.Where(id => !results.ContainsKey(id)).ToList();

            foreach (var chunk in missingIds.Chunk(MaxBatchKeyCount))
            {
                var chunkEntities = await context.Context.Set<T>()
                    .Where(o => chunk.Contains(EF.Property<Guid>(o, primaryKeyProperty.Name)))
                    .ToListAsync(cancellationToken)
                    .ConfigureAwait(false);

                foreach (var entity in chunkEntities)
                {
                    if (TryGetGuidProperty(context.Context, entity, primaryKeyProperty.Name, out var entityId))
                    {
                        results[entityId] = entity;
                    }
                }
            }

            if (results.Count > 0)
            {
                await this.LoadDependentDataAsync(results.Values, context.Context, cancellationToken)
                    .ConfigureAwait(false);
            }

            return results;
        }
        finally
        {
            context.Context.ChangeTracker.AutoDetectChangesEnabled = autoDetect;
        }
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable> LoadByPropertyAsync(IProperty property, object propertyValue,
        CancellationToken cancellationToken = default)
    {
        using var context = this.GetContext();
        var result = (await this.LoadByPropertyInternalAsync(property, propertyValue, context.Context,
            cancellationToken).ConfigureAwait(false)).OfType<T>().ToList();
        await this.LoadDependentDataAsync(result, context.Context, cancellationToken).ConfigureAwait(false);
        return result;
    }

    /// <inheritdoc/>
    public virtual async ValueTask<IReadOnlyDictionary<Guid, IReadOnlyList<object>>> LoadByPropertyValuesAsync(
        IProperty property,
        IReadOnlyCollection<Guid> propertyValues,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (propertyValues.Count == 0)
        {
            return new Dictionary<Guid, IReadOnlyList<object>>();
        }

        var distinctValues = propertyValues.Distinct().ToList();
        using var context = this.GetContext();
        var autoDetect = context.Context.ChangeTracker.AutoDetectChangesEnabled;
        context.Context.ChangeTracker.AutoDetectChangesEnabled = false;
        try
        {
            var loaded = await this.LoadByPropertyValuesInternalAsync(
                property, distinctValues, context.Context, cancellationToken).ConfigureAwait(false);

            if (loaded.Count == 0)
            {
                return new Dictionary<Guid, IReadOnlyList<object>>();
            }

            await this.LoadDependentDataAsync(loaded, context.Context, cancellationToken).ConfigureAwait(false);
            return GroupByGuidProperty(context.Context, loaded, property.Name);
        }
        finally
        {
            context.Context.ChangeTracker.AutoDetectChangesEnabled = autoDetect;
        }
    }

    /// <summary>
    /// Gets the navigations which should be considered when loading the data.
    /// By default, we just load what the meta model of the current context contains.
    /// </summary>
    /// <param name="entityEntry">The entity entry.</param>
    /// <returns>The navigations which should be considered when loading the data.</returns>
    protected virtual IEnumerable<INavigationBase> GetNavigations(EntityEntry entityEntry)
    {
        if (entityEntry.Context is ITypedContext)
        {
            return entityEntry.Metadata.GetNavigations();
        }

        return this.FullEntityType.GetNavigations();
    }

    /// <summary>
    /// Loads the dependent data of the object from the corresponding repositories.
    /// </summary>
    /// <param name="obj">The object.</param>
    /// <param name="currentContext">The current context with which the object got loaded. It is necessary to retrieve the foreign key ids.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    protected virtual async ValueTask LoadDependentDataAsync(object obj, DbContext currentContext, CancellationToken cancellationToken)
    {
        var entityEntry = currentContext.Entry(obj);

        foreach (var navigation in this.GetNavigations(entityEntry).OfType<INavigation>())
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (!navigation.IsCollection && navigation.GetClrValue(obj) is null)
            {
                if (IsTypedContextBackReference(currentContext, entityEntry, navigation))
                {
                    // prevents endless loop.
                    continue;
                }

                if (this.FullEntityType.FindPrimaryKey()?.Properties[0] == navigation.ForeignKey.Properties[0])
                {
                    // The entity type is a many-to-many join entity and the property of the navigation is the "owner" of it.
                    // Therefore, we don't need to load it. It would be nice to set the object reference somehow, though.
                }
                else
                {
                    await this.LoadNavigationPropertyAsync(entityEntry, navigation, cancellationToken).ConfigureAwait(false);
                    navigation.SetIsLoadedWhenNoTracking(obj);
                }
            }
        }

        foreach (var collection in entityEntry.Collections.Where(c => !c.IsLoaded))
        {
            if (collection.Metadata is INavigation metadata)
            {
                if (IsTypedContextBackReference(currentContext, entityEntry, metadata))
                {
                    // prevents endless loop.
                    continue;
                }

                await this.LoadCollectionAsync(entityEntry, metadata, currentContext, cancellationToken).ConfigureAwait(false);
                collection.IsLoaded = true;
            }
        }
    }

    /// <summary>
    /// Loads the dependent data of the objects from the corresponding repositories using batched queries per navigation level.
    /// </summary>
    /// <param name="loadedObjects">The loaded objects.</param>
    /// <param name="currentContext">The current context with which the objects got loaded. It is necessary to retrieve the foreign key ids.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    protected virtual async ValueTask LoadDependentDataAsync(IEnumerable loadedObjects, DbContext currentContext,
        CancellationToken cancellationToken)
    {
        var autoDetect = currentContext.ChangeTracker.AutoDetectChangesEnabled;
        currentContext.ChangeTracker.AutoDetectChangesEnabled = false;
        try
        {
            var entries = new System.Collections.Generic.List<EntityEntry>();
            foreach (var obj in loadedObjects)
            {
                cancellationToken.ThrowIfCancellationRequested();
                if (obj is not null)
                {
                    entries.Add(currentContext.Entry(obj));
                }
            }

            if (entries.Count == 0)
            {
                return;
            }

            await this.LoadReferenceNavigationsBatchAsync(entries, currentContext, cancellationToken)
                .ConfigureAwait(false);
            await this.LoadCollectionsBatchAsync(entries, currentContext, cancellationToken).ConfigureAwait(false);
        }
        finally
        {
            currentContext.ChangeTracker.AutoDetectChangesEnabled = autoDetect;
        }
    }

    /// <summary>
    /// Loads entities sequentially via <see cref="GetByIdAsync(Guid, CancellationToken)"/> for the distinct non-empty IDs.
    /// </summary>
    /// <param name="ids">The primary key values to load.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>A dictionary mapping each found ID to its loaded entity.</returns>
    protected ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsSequentialAsync(
        IReadOnlyCollection<Guid> ids,
        CancellationToken cancellationToken = default)
    {
        var distinctIds = CollectDistinctNonEmptyIds(ids);
        if (distinctIds.Count == 0)
        {
            return ValueTask.FromResult<IReadOnlyDictionary<Guid, object>>(new Dictionary<Guid, object>());
        }

        return this.GetByIdsFallbackAsync(distinctIds, cancellationToken);
    }

    /// <summary>
    /// Batch-loads all unloaded collection navigations across the specified entity entries.
    /// </summary>
    /// <param name="entries">The entity entries whose collections should be loaded.</param>
    /// <param name="currentContext">The current context with which the entries were loaded.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    protected async ValueTask LoadCollectionsBatchAsync(
        IReadOnlyList<EntityEntry> entries,
        DbContext currentContext,
        CancellationToken cancellationToken)
    {
        var collectionsByNavigation = GroupUnloadedCollections(entries, currentContext);
        foreach (var group in collectionsByNavigation)
        {
            cancellationToken.ThrowIfCancellationRequested();
            await this.LoadCollectionNavigationBatchAsync(
                group.Navigation, group.Entries, currentContext, cancellationToken).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Loads the navigation collection.
    /// </summary>
    /// <param name="entityEntry">The entity entry.</param>
    /// <param name="navigation">The navigation.</param>
    /// <param name="context">The context.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    protected virtual async ValueTask LoadCollectionAsync(EntityEntry entityEntry, INavigation navigation,
        DbContext context, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();

        var foreignKeyProperty = navigation.ForeignKey.Properties[0];
        var loadStatusAware = navigation.GetClrValue<ILoadingStatusAwareList>(entityEntry.Entity);
        if (loadStatusAware?.LoadingStatus == LoadingStatus.Loaded || loadStatusAware?.LoadingStatus == LoadingStatus.Loading)
        {
            // already loaded or loading
            return;
        }

        if (loadStatusAware is null && navigation.GetClrValue(entityEntry.Entity) != null)
        {
            // already loaded or loading
            return;
        }

        if (loadStatusAware is null)
        {
            throw new InvalidOperationException($"The collection is not implementing {nameof(ILoadingStatusAware)}");
        }

        loadStatusAware.LoadingStatus = LoadingStatus.Loading;

        try
        {
            if (this.RepositoryProvider.GetRepository(foreignKeyProperty.DeclaringType.ClrType) is ILoadByProperty repository)
            {
                var foreignKeyValue = entityEntry.Property(navigation.ForeignKey.PrincipalKey.Properties[0].Name).CurrentValue;
                if (foreignKeyValue is { })
                {
                    var items = await repository.LoadByPropertyAsync(foreignKeyProperty, foreignKeyValue,
                        cancellationToken).ConfigureAwait(false);
                    AddUniqueItems(loadStatusAware, items);
                }

                loadStatusAware.LoadingStatus = LoadingStatus.Loaded;
            }
            else
            {
                this._logger.LogWarning("No repository found which supports loading by foreign key for type {ClrType}.",
                    foreignKeyProperty.DeclaringType.ClrType);
                loadStatusAware.LoadingStatus = LoadingStatus.Failed;
            }
        }
        catch
        {
            loadStatusAware.LoadingStatus = LoadingStatus.Unloaded;
            throw;
        }
    }

    /// <summary>
    /// Loads the data navigation property and sets it in the entity.
    /// </summary>
    /// <param name="entityEntry">The entity entry from the context.</param>
    /// <param name="navigation">The navigation property.</param>
    /// <param name="cancellationToken">The cancellation token.</param>
    protected virtual async ValueTask LoadNavigationPropertyAsync(EntityEntry entityEntry,
        IReadOnlyNavigation navigation, CancellationToken cancellationToken)
    {
        if (navigation.ForeignKey.DeclaringEntityType != navigation.DeclaringEntityType)
        {
            // inverse property
            return;
        }

        var keyProperty = navigation.ForeignKey.Properties[0];
        var idValue = entityEntry.Property(keyProperty.Name).CurrentValue;

        Guid id = (idValue as Guid?) ?? Guid.Empty;
        if (id != Guid.Empty)
        {
            var currentValue = navigation.GetClrValue(entityEntry.Entity);
            if (currentValue is IIdentifiable identifiable && identifiable.Id == id)
            {
                // loaded already
                return;
            }

            var repository = this.TryResolveRepository(navigation.TargetEntityType.ClrType);
            if (repository != null)
            {
                if (!navigation.TrySetClrValue(entityEntry.Entity, await repository.GetByIdAsync(id, cancellationToken)
                    .ConfigureAwait(false)))
                {
                    this._logger.LogError("Could not find setter for navigation {Navigation}", navigation);
                }
            }
            else
            {
                this._logger.LogError("Repository not found for navigation target type {TargetEntityType}.", navigation.TargetEntityType);
            }
        }
    }

    /// <summary>
    /// Gets a context to work with. If no context is currently registered at the repository provider, a new one is getting created.
    /// </summary>
    /// <returns>The context.</returns>
    protected abstract EntityFrameworkContextBase GetContext();

    private static bool IsTypedContextBackReference(
        DbContext currentContext,
        EntityEntry entityEntry,
        INavigation navigation)
    {
        return currentContext is ITypedContext editContext
            && editContext.RootType != navigation.DeclaringEntityType
            && editContext.IsBackReference(entityEntry.Metadata.ClrType);
    }

    private static System.Collections.Generic.List<Guid> CollectDistinctNonEmptyIds(IReadOnlyCollection<Guid> ids)
    {
        var seen = new HashSet<Guid>(ids.Count);
        var distinct = new System.Collections.Generic.List<Guid>(ids.Count);
        foreach (var id in ids)
        {
            if (id != Guid.Empty && seen.Add(id))
            {
                distinct.Add(id);
            }
        }

        return distinct;
    }

    private static Dictionary<Guid, object> ResolveLocallyTrackedById(
        DbContext context,
        string primaryKeyPropertyName,
        IReadOnlyCollection<Guid> requestedIds)
    {
        var requestedSet = new HashSet<Guid>(requestedIds);
        var results = new Dictionary<Guid, object>();
        foreach (var entry in context.ChangeTracker.Entries<T>())
        {
            if (entry.State is EntityState.Detached or EntityState.Deleted)
            {
                continue;
            }

            if (entry.Property(primaryKeyPropertyName).CurrentValue is Guid id && requestedSet.Contains(id))
            {
                results[id] = entry.Entity;
            }
        }

        return results;
    }

    private static bool TryGetGuidProperty(DbContext context, object entity, string propertyName, out Guid value)
    {
        if (context.Entry(entity).Property(propertyName).CurrentValue is Guid guid)
        {
            value = guid;
            return true;
        }

        value = Guid.Empty;
        return false;
    }

    private static Dictionary<Guid, IReadOnlyList<object>> GroupByGuidProperty(
        DbContext context,
        System.Collections.Generic.List<T> entities,
        string propertyName)
    {
        var grouped = new Dictionary<Guid, System.Collections.Generic.List<object>>();
        foreach (var entity in entities)
        {
            if (!TryGetGuidProperty(context, entity, propertyName, out var key))
            {
                continue;
            }

            if (!grouped.TryGetValue(key, out var bucket))
            {
                bucket = new System.Collections.Generic.List<object>();
                grouped[key] = bucket;
            }

            bucket.Add(entity);
        }

        var result = new Dictionary<Guid, IReadOnlyList<object>>(grouped.Count);
        foreach (var (key, bucket) in grouped)
        {
            result[key] = bucket;
        }

        return result;
    }

    private static System.Collections.Generic.List<CollectionNavigationGroup> GroupUnloadedCollections(
        IReadOnlyList<EntityEntry> entries,
        DbContext currentContext)
    {
        var grouped = new Dictionary<INavigation, System.Collections.Generic.List<CollectionEntry>>();
        var order = new System.Collections.Generic.List<INavigation>();

        foreach (var entityEntry in entries)
        {
            foreach (var collection in entityEntry.Collections.Where(c => !c.IsLoaded))
            {
                if (collection.Metadata is not INavigation metadata)
                {
                    continue;
                }

                if (IsTypedContextBackReference(currentContext, entityEntry, metadata))
                {
                    continue;
                }

                if (!grouped.TryGetValue(metadata, out var list))
                {
                    list = new System.Collections.Generic.List<CollectionEntry>();
                    grouped[metadata] = list;
                    order.Add(metadata);
                }

                list.Add(collection);
            }
        }

        var result = new System.Collections.Generic.List<CollectionNavigationGroup>(order.Count);
        foreach (var navigation in order)
        {
            result.Add(new CollectionNavigationGroup(navigation, grouped[navigation]));
        }

        return result;
    }

    private static void AddUniqueItems(ILoadingStatusAwareList target, IEnumerable items)
    {
        var existing = new HashSet<object>(target.Count);
        foreach (var existingItem in target)
        {
            if (existingItem is not null)
            {
                existing.Add(existingItem);
            }
        }

        foreach (var item in items)
        {
            if (item is not null && existing.Add(item))
            {
                target.Add(item);
            }
        }
    }

    private async ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsFallbackAsync(
        IReadOnlyList<Guid> distinctIds,
        CancellationToken cancellationToken)
    {
        var results = new Dictionary<Guid, object>(distinctIds.Count);
        foreach (var id in distinctIds)
        {
            if (await this.GetByIdAsync(id, cancellationToken).ConfigureAwait(false) is { } entity)
            {
                results[id] = entity;
            }
        }

        return results;
    }

    private async ValueTask LoadReferenceNavigationsBatchAsync(
        IReadOnlyList<EntityEntry> entries,
        DbContext currentContext,
        CancellationToken cancellationToken)
    {
        var primaryKeyProperty = this.FullEntityType.FindPrimaryKey()?.Properties[0];
        var navigations = this.GetNavigations(entries[0]).OfType<INavigation>();

        foreach (var navigation in navigations)
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (navigation.IsCollection || primaryKeyProperty == navigation.ForeignKey.Properties[0])
            {
                continue;
            }

            await this.LoadSingleReferenceNavigationBatchAsync(
                entries, navigation, currentContext, cancellationToken).ConfigureAwait(false);
        }
    }

    private async ValueTask LoadSingleReferenceNavigationBatchAsync(
        IReadOnlyList<EntityEntry> entries,
        INavigation navigation,
        DbContext currentContext,
        CancellationToken cancellationToken)
    {
        var isInverse = navigation.ForeignKey.DeclaringEntityType != navigation.DeclaringEntityType;
        var keyPropertyName = navigation.ForeignKey.Properties[0].Name;
        var pendingTargets = new System.Collections.Generic.List<(EntityEntry Entry, Guid TargetId)>();
        var entriesToMarkLoaded = new System.Collections.Generic.List<object>();

        foreach (var entityEntry in entries)
        {
            if (navigation.GetClrValue(entityEntry.Entity) is not null)
            {
                continue;
            }

            if (IsTypedContextBackReference(currentContext, entityEntry, navigation))
            {
                continue;
            }

            entriesToMarkLoaded.Add(entityEntry.Entity);
            if (isInverse)
            {
                continue;
            }

            var idValue = entityEntry.Property(keyPropertyName).CurrentValue;
            var id = (idValue as Guid?) ?? Guid.Empty;
            if (id != Guid.Empty)
            {
                pendingTargets.Add((entityEntry, id));
            }
        }

        if (pendingTargets.Count > 0)
        {
            await this.ResolveAndAssignReferencesAsync(navigation, pendingTargets, cancellationToken)
                .ConfigureAwait(false);
        }

        foreach (var entity in entriesToMarkLoaded)
        {
            navigation.SetIsLoadedWhenNoTracking(entity);
        }
    }

    private async ValueTask ResolveAndAssignReferencesAsync(
        INavigation navigation,
        IReadOnlyList<(EntityEntry Entry, Guid TargetId)> pendingTargets,
        CancellationToken cancellationToken)
    {
        var repository = this.TryResolveRepository(navigation.TargetEntityType.ClrType);
        if (repository is null)
        {
            this._logger.LogError(
                "Repository not found for navigation target type {TargetEntityType}.",
                navigation.TargetEntityType);
            return;
        }

        var distinctIds = CollectDistinctNonEmptyIds(pendingTargets.Select(t => t.TargetId).ToList());
        IReadOnlyDictionary<Guid, object> loadedById;
        if (repository is ILoadByProperty batchRepository)
        {
            loadedById = await batchRepository.GetByIdsAsync(distinctIds, cancellationToken).ConfigureAwait(false);
        }
        else
        {
            var resolved = new Dictionary<Guid, object>(distinctIds.Count);
            foreach (var id in distinctIds)
            {
                if (await repository.GetByIdAsync(id, cancellationToken).ConfigureAwait(false) is { } loaded)
                {
                    resolved[id] = loaded;
                }
            }

            loadedById = resolved;
        }

        foreach (var (entityEntry, targetId) in pendingTargets)
        {
            loadedById.TryGetValue(targetId, out var targetEntity);
            if (!navigation.TrySetClrValue(entityEntry.Entity, targetEntity))
            {
                this._logger.LogError("Could not find setter for navigation {Navigation}", navigation);
            }
        }
    }

    private async ValueTask LoadCollectionNavigationBatchAsync(
        INavigation navigation,
        IReadOnlyList<CollectionEntry> collectionEntries,
        DbContext currentContext,
        CancellationToken cancellationToken)
    {
        var foreignKeyProperty = navigation.ForeignKey.Properties[0];
        var principalKeyName = navigation.ForeignKey.PrincipalKey.Properties[0].Name;
        var pendingLoads = new System.Collections.Generic.List<PendingCollectionLoad>();

        foreach (var collection in collectionEntries)
        {
            var entity = collection.EntityEntry.Entity;
            var loadStatusAware = navigation.GetClrValue<ILoadingStatusAwareList>(entity);
            if (loadStatusAware?.LoadingStatus is LoadingStatus.Loaded or LoadingStatus.Loading)
            {
                collection.IsLoaded = true;
                continue;
            }

            if (loadStatusAware is null && navigation.GetClrValue(entity) is not null)
            {
                collection.IsLoaded = true;
                continue;
            }

            if (loadStatusAware is null)
            {
                throw new InvalidOperationException(
                    $"The collection is not implementing {nameof(ILoadingStatusAware)}");
            }

            loadStatusAware.LoadingStatus = LoadingStatus.Loading;
            var parentKey = collection.EntityEntry.Property(principalKeyName).CurrentValue;
            pendingLoads.Add(new PendingCollectionLoad(collection, loadStatusAware, parentKey));
        }

        if (pendingLoads.Count == 0)
        {
            return;
        }

        try
        {
            var childRepo = this.RepositoryProvider.GetRepository(foreignKeyProperty.DeclaringType.ClrType);
            if (childRepo is not ILoadByProperty repository)
            {
                this._logger.LogWarning(
                    "No repository found which supports loading by foreign key for type {ClrType}.",
                    foreignKeyProperty.DeclaringType.ClrType);
                foreach (var pending in pendingLoads)
                {
                    pending.List.LoadingStatus = LoadingStatus.Failed;
                    pending.Collection.IsLoaded = true;
                }

                return;
            }

            await this.PopulateCollectionBatchAsync(
                repository, foreignKeyProperty, pendingLoads, cancellationToken).ConfigureAwait(false);
        }
        catch
        {
            foreach (var pending in pendingLoads)
            {
                pending.List.LoadingStatus = LoadingStatus.Unloaded;
            }

            throw;
        }
    }

    private async ValueTask PopulateCollectionBatchAsync(
        ILoadByProperty repository,
        IProperty foreignKeyProperty,
        IReadOnlyList<PendingCollectionLoad> pendingLoads,
        CancellationToken cancellationToken)
    {
        var guidParentKeys = pendingLoads
            .Select(p => p.ParentKey)
            .OfType<Guid>()
            .Distinct()
            .ToList();

        IReadOnlyDictionary<Guid, IReadOnlyList<object>> groupedByParent =
            guidParentKeys.Count > 0
                ? await repository.LoadByPropertyValuesAsync(foreignKeyProperty, guidParentKeys, cancellationToken)
                    .ConfigureAwait(false)
                : new Dictionary<Guid, IReadOnlyList<object>>();

        foreach (var pending in pendingLoads)
        {
            if (pending.ParentKey is Guid guidKey)
            {
                if (groupedByParent.TryGetValue(guidKey, out var items))
                {
                    AddUniqueItems(pending.List, items);
                }
            }
            else if (pending.ParentKey is not null)
            {
                var items = await repository.LoadByPropertyAsync(
                    foreignKeyProperty, pending.ParentKey, cancellationToken).ConfigureAwait(false);
                AddUniqueItems(pending.List, items);
            }

            pending.List.LoadingStatus = LoadingStatus.Loaded;
            pending.Collection.IsLoaded = true;
        }
    }

    private IRepository? TryResolveRepository(Type targetType)
    {
        try
        {
            return this.RepositoryProvider.GetRepository(targetType);
        }
        catch (RepositoryNotFoundException ex)
        {
            this._logger.LogError(ex, "Repository not found: {Message}", ex.Message);
            return null;
        }
    }

    private async ValueTask<IEnumerable> LoadByPropertyInternalAsync(IProperty property, object propertyValue,
        DbContext context, CancellationToken cancellationToken)
    {
        if (property.ClrType == typeof(Guid))
        {
            return await context.Set<T>().Where(o => EF.Property<Guid>(o, property.Name) == (Guid)propertyValue)
                .ToListAsync(cancellationToken).ConfigureAwait(false);
        }

        if (property.ClrType == typeof(Guid?))
        {
            return await context.Set<T>().Where(o => EF.Property<Guid?>(o, property.Name) == (Guid?)propertyValue)
                .ToListAsync(cancellationToken).ConfigureAwait(false);
        }

        return Enumerable.Empty<object>();
    }

    private async ValueTask<System.Collections.Generic.List<T>> LoadByPropertyValuesInternalAsync(
        IProperty property,
        IReadOnlyList<Guid> distinctValues,
        DbContext context,
        CancellationToken cancellationToken)
    {
        var results = new System.Collections.Generic.List<T>();
        if (property.ClrType == typeof(Guid))
        {
            foreach (var chunk in distinctValues.Chunk(MaxBatchKeyCount))
            {
                var chunkItems = await context.Set<T>()
                    .Where(o => chunk.Contains(EF.Property<Guid>(o, property.Name)))
                    .ToListAsync(cancellationToken)
                    .ConfigureAwait(false);
                results.AddRange(chunkItems);
            }

            return results;
        }

        if (property.ClrType == typeof(Guid?))
        {
            foreach (var chunk in distinctValues.Chunk(MaxBatchKeyCount))
            {
                var chunkItems = await context.Set<T>()
                    .Where(o => EF.Property<Guid?>(o, property.Name).HasValue
                        && chunk.Contains(EF.Property<Guid?>(o, property.Name)!.Value))
                    .ToListAsync(cancellationToken)
                    .ConfigureAwait(false);
                results.AddRange(chunkItems);
            }

            return results;
        }

        return results;
    }

    private readonly record struct CollectionNavigationGroup(
        INavigation Navigation,
        System.Collections.Generic.List<CollectionEntry> Entries);

    private readonly record struct PendingCollectionLoad(
        CollectionEntry Collection,
        ILoadingStatusAwareList List,
        object? ParentKey);
}
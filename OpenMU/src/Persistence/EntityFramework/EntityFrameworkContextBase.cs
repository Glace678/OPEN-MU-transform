// <copyright file="EntityFrameworkContextBase.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Collections;
using System.Reflection;
using System.Runtime.ExceptionServices;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.ChangeTracking;
using Microsoft.EntityFrameworkCore.Metadata;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.DataModel.Composition;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.Persistence.EntityFramework.Model;
using Nito.AsyncEx;
using Nito.Disposables;

/// <summary>
/// Abstract base class for an <see cref="IContext"/> which uses an <see cref="DbContext"/>.
/// </summary>
internal class EntityFrameworkContextBase : IContext
{
    private readonly bool _isOwner;
    private readonly IConfigurationChangeListener? _changeListener;
    private readonly AsyncLock _lock = new();
    private readonly object _postCommitActionsLock = new();
    private readonly ILogger _logger;
    private List<Func<ValueTask>>? _postCommitActions;
    private bool _isDisposed;
    private int _notificationSuspensions;

    /// <summary>
    /// Initializes a new instance of the <see cref="EntityFrameworkContextBase" /> class.
    /// </summary>
    /// <param name="context">The db context.</param>
    /// <param name="repositoryProvider">The repository provider.</param>
    /// <param name="isOwner">If set to <c>true</c>, this instance owns the <see cref="Context" />. That means it will be disposed when this instance will be disposed.</param>
    /// <param name="changeListener">The change listener.</param>
    /// <param name="logger">The logger.</param>
    protected EntityFrameworkContextBase(DbContext context, IContextAwareRepositoryProvider repositoryProvider,
        bool isOwner, IConfigurationChangeListener? changeListener, ILogger logger)
    {
        this.Context = context;
        this.RepositoryProvider = repositoryProvider;
        this._isOwner = isOwner;
        this._changeListener = changeListener;
        this._logger = logger;

        // Ensure that the model is created.
        _ = context.Model;
    }

    /// <summary>
    /// Finalizes an instance of the <see cref="EntityFrameworkContextBase"/> class.
    /// </summary>
    ~EntityFrameworkContextBase() => this.Dispose(false);

    /// <inheritdoc />
    public bool HasChanges
    {
        get
        {
            using var l = this._lock.Lock();
            return this.Context.ChangeTracker.HasChanges();
        }
    }

    /// <summary>
    /// Gets the entity framework context.
    /// </summary>
    internal DbContext Context { get; }

    /// <summary>
    /// Gets a value indicating whether this instance owns the underlying <see cref="Context" />
    /// (i.e. disposing this instance disposes the DbContext). When it does, standalone repository
    /// operations (such as a delete) must be persisted by this instance before it is disposed.
    /// </summary>
    internal bool IsContextOwner => this._isOwner;

    /// <summary>
    /// Gets the repository provider.
    /// </summary>
    protected IContextAwareRepositoryProvider RepositoryProvider { get; }

    /// <summary>
    /// Gets the lock synchronizing access to <see cref="Context"/>.
    /// </summary>
    protected AsyncLock Lock => this._lock;

    /// <inheritdoc/>
    public async ValueTask<bool> SaveChangesAsync(CancellationToken cancellationToken = default)
    {
        // A player's entities can be mutated by game logic on a flow that is not serialized against
        // this save (for example item destruction on an attacker's thread during combat). Such a
        // concurrent mutation makes change detection throw while it enumerates a tracked collection.
        // The mutation is a single, quick operation, so a bounded retry lands on a stable moment
        // instead of failing the whole save - which would otherwise leave the session unpersisted and
        // roll the player back on relog.
        // Keep each write attempt and its failed-write reconciliation in the same
        // lock scope, then release the lock before retry backoff delays so waiting
        // callers are not blocked across Task.Delay.
        const int maxAttempts = 3;
        var attempt = 0;
        while (true)
        {
            attempt++;
            int retryDelayMs;
            using (await this._lock.LockAsync(cancellationToken).ConfigureAwait(false))
            {
                try
                {
                    var result = await this.SaveChangesCoreAsync(cancellationToken).ConfigureAwait(false);
                    if (result)
                    {
                        await this.RunPostCommitActionsAsync().ConfigureAwait(false);
                    }

                    return result;
                }
                catch (DbUpdateConcurrencyException ex) when (attempt < maxAttempts)
                {
                    this._logger.LogWarning(ex,
                        "Optimistic concurrency conflict while saving (attempt {Attempt}/{MaxAttempts}); merging and retrying.", attempt, maxAttempts);
                    await this.ReconcileConcurrencyConflictAsync(ex, cancellationToken).ConfigureAwait(false);
                    retryDelayMs = attempt * 10;
                }
                catch (InvalidOperationException ex) when (attempt < maxAttempts && IsConcurrentEnumerationConflict(ex))
                {
                    // A player's entities can be mutated by game logic on a non-serialized flow (e.g.
                    // item destruction on an attacker's combat thread), so change detection can fail
                    // while enumerating a tracked collection. Nothing is stale or conflicting here, so
                    // the correct handling is a plain retry on a stable moment. We must NOT Reload:
                    // that would discard the caller's pending changes and silently lose the save.
                    this._logger.LogWarning(ex,
                        "Concurrent collection change while saving (attempt {Attempt}/{MaxAttempts}); retrying without reloading.", attempt, maxAttempts);
                    retryDelayMs = attempt * 10;
                }
            }

            await Task.Delay(retryDelayMs, cancellationToken).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    public IDisposable SuspendChangeNotifications()
    {
        Interlocked.Increment(ref this._notificationSuspensions);
        return new Disposable(() => Interlocked.Decrement(ref this._notificationSuspensions));
    }

    /// <inheritdoc />
    public bool Detach(object item)
    {
        using var l = this._lock.Lock();
        return this.DetachInternal(item);
    }

    /// <inheritdoc />
    public void Attach(object item)
    {
        using var l = this._lock.Lock();
        this.Context.Attach(item);
    }

    /// <inheritdoc />
    public Action CaptureTrackingState(object item)
    {
        using var lease = this._lock.Lock();
        var entries = new List<(EntityEntry Entry, EntityState State, PropertyValues Original, string[] Modified)>();
        var visited = new HashSet<object>(ReferenceEqualityComparer.Instance);
        Capture(item);
        return () =>
        {
            using var restoreLease = this._lock.Lock();
            foreach (var (entry, state, original, modified) in entries)
            {
                // A nonempty GuidV7 does not imply that an INSERT ever committed.
                entry.State = state;
                entry.OriginalValues.SetValues(original);
                if (state == EntityState.Modified)
                {
                    foreach (var property in entry.Properties)
                    {
                        property.IsModified = modified.Contains(property.Metadata.Name, StringComparer.Ordinal);
                    }
                }
            }
        };

        void Capture(object entity)
        {
            if (!visited.Add(entity))
            {
                return;
            }

            var entry = this.Context.Entry(entity);
            entries.Add((entry, entry.State, entry.OriginalValues.Clone(),
                entry.Properties.Where(property => property.IsModified).Select(property => property.Metadata.Name).ToArray()));
            this.ForEachAggregate(entity, Capture);
        }
    }

    /// <inheritdoc />
    public async ValueTask<bool> AttachMoneyBalanceAsync(Guid itemStorageId, int newMoney, CancellationToken cancellationToken = default)
    {
        using var l = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);

        // The item storage entity type must be mapped by this context (the trade context maps it).
        // Configuration / friend / guild / in-memory contexts do not support it; the default
        // interface implementation already covers those, guard again so an unsupported context
        // reports false instead of throwing on Attach.
        if (!this.IsSupporting(typeof(ItemStorage)))
        {
            return false;
        }

        var existingEntry = this.Context.ChangeTracker.Entries<ItemStorage>()
            .FirstOrDefault(e => e.Entity.Id == itemStorageId);
        if (existingEntry is not null)
        {
            existingEntry.Entity.Money = newMoney;
            if (existingEntry.State == EntityState.Unchanged)
            {
                existingEntry.Property(x => x.Money).IsModified = true;
            }

            return true;
        }

        // Attach a detached shadow of the wallet row (Id + Money only) and mark only Money modified, so the
        // next SaveChanges issues a single UPDATE data."ItemStorage"."Money" WHERE "Id" = @id, in the
        // very same transaction as the traded item transfer. The live player contexts keep tracking
        // their own instance and will re-write the same value on their next periodic save.
        var shadow = new ItemStorage { Id = itemStorageId, Money = newMoney };
        this.Context.Attach(shadow);
        this.Context.Entry(shadow).Property(x => x.Money).IsModified = true;
        return true;
    }

    /// <inheritdoc />
    public T CreateNew<T>(params object?[] args)
        where T : class
    {
        using var l = this._lock.Lock();
        var instance = typeof(CachingEntityFrameworkContext).Assembly.CreateNew<T>(args);
        this.Context.Add(instance);
        return instance;
    }

    /// <inheritdoc />
    public object CreateNew(Type type, params object?[] args)
    {
        using var l = this._lock.Lock();
        var instance = typeof(CachingEntityFrameworkContext).Assembly.CreateNew(type, args);
        this.Context.Add(instance);
        return instance;
    }

    /// <inheritdoc/>
    public async ValueTask<bool> DeleteAsync<T>(T obj, CancellationToken cancellationToken = default)
        where T : class
    {
        cancellationToken.ThrowIfCancellationRequested();
        using var l = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);

        var result = false;
        var entry = this.Context.Entry(obj);
        if (entry.State == EntityState.Detached)
        {
            this.Context.Attach(obj);
            entry = this.Context.Entry(obj);
        }

        switch (entry.State)
        {
            case EntityState.Detached:
                return true;
            case EntityState.Added:
                this.DetachInternal(obj);
                break;
            default:
                this.Context.Remove(obj);
                this.ForEachAggregate(obj, a => this.Context.Remove(a));
                break;
        }

        result = true;

        return result;
    }

    /// <inheritdoc/>
    public async Task<T?> GetByIdAsync<T>(Guid id, CancellationToken cancellationToken = default)
        where T : class
    {
        using var l = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);
        using var context = this.RepositoryProvider.ContextStack.UseContext(this);
        return await this.GetRepository<T>().GetByIdAsync(id, cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async Task<object?> GetByIdAsync(Guid id, Type type, CancellationToken cancellationToken)
    {
        using var l = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);
        using var context = this.RepositoryProvider.ContextStack.UseContext(this);
        return await this.GetRepository(type).GetByIdAsync(id, cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable<T>> GetAsync<T>(CancellationToken cancellationToken)
        where T : class
    {
        using var l = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);
        using var context = this.RepositoryProvider.ContextStack.UseContext(this);
        return await this.GetRepository<T>().GetAllAsync(cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<IEnumerable> GetAsync(Type type, CancellationToken cancellationToken)
    {
        using var l = await this._lock.LockAsync(cancellationToken).ConfigureAwait(false);
        using var context = this.RepositoryProvider.ContextStack.UseContext(this);
        return await this.GetRepository(type).GetAllAsync(cancellationToken).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public bool IsSupporting(Type type)
    {
        var currentSearchType = type;
        do
        {
            if (currentSearchType is null)
            {
                break;
            }

            if (this.Context.Model.FindLeastDerivedEntityTypes(currentSearchType).FirstOrDefault() is not null)
            {
                return true;
            }

            if (currentSearchType.Name != currentSearchType.BaseType?.Name)
            {
                break;
            }

            currentSearchType = currentSearchType.BaseType;
        }
        while (currentSearchType != typeof(object));

        return false;
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        if (!this._isDisposed)
        {
            this.Dispose(true);
        }

        this._isDisposed = true;
        GC.SuppressFinalize(this);
    }

    /// <summary>
    /// Determines whether changes of an entity type are published as configuration changes.
    /// </summary>
    /// <param name="entityType">The entity type.</param>
    /// <returns><see langword="true"/> when the entity belongs to the configuration schema.</returns>
    internal static bool PublishesConfigurationChanges(IReadOnlyEntityType entityType)
        => entityType.GetSchema() == SchemaNames.Configuration;

    /// <summary>
    /// Registers an asynchronous callback to run once <see cref="SaveChangesAsync"/> commits.
    /// If the context is disposed or saving fails without committing, the callback is discarded.
    /// </summary>
    /// <param name="action">The post-commit action to invoke.</param>
    internal void RegisterPostCommitAction(Func<ValueTask> action)
    {
        lock (this._postCommitActionsLock)
        {
            this._postCommitActions ??= new List<Func<ValueTask>>();
            this._postCommitActions.Add(action);
        }
    }

    /// <summary>
    /// Releases unmanaged and - optionally - managed resources.
    /// </summary>
    /// <param name="dispose"><c>true</c> to release both managed and unmanaged resources; <c>false</c> to release only unmanaged resources.</param>
    protected virtual void Dispose(bool dispose)
    {
        if (!dispose)
        {
            return;
        }

        lock (this._postCommitActionsLock)
        {
            this._postCommitActions = null;
        }

        if (!this._isOwner)
        {
            return;
        }

        this.Context.Dispose();
    }

    private async ValueTask RunPostCommitActionsAsync()
    {
        List<Func<ValueTask>>? actions;
        lock (this._postCommitActionsLock)
        {
            actions = this._postCommitActions;
            this._postCommitActions = null;
        }

        if (actions is null)
        {
            return;
        }

        foreach (var action in actions)
        {
            await action().ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Determines whether the exception is the specific "collection modified while enumerating"
    /// race which can happen when change detection enumerates a tracked collection while another
    /// thread mutates the player's entities. Other InvalidOperationExceptions are deterministic
    /// bugs and must not be retried.
    /// </summary>
    /// <param name="exception">The exception thrown by the save.</param>
    /// <returns><c>true</c> if the save can safely be retried without reloading anything.</returns>
    private static bool IsConcurrentEnumerationConflict(Exception exception)
    {
        return exception is InvalidOperationException
            && exception.Message.Contains("Collection was modified", StringComparison.Ordinal);
    }

    private async ValueTask ReconcileConcurrencyConflictAsync(
        DbUpdateConcurrencyException ex,
        CancellationToken cancellationToken)
    {
        // Only the rows EF identified are stale. Do not DetectChanges or
        // snapshot every attribute, navigation and bag item in the session.
        foreach (var entry in ex.Entries)
        {
            if (entry.State is not (EntityState.Modified or EntityState.Deleted))
            {
                ExceptionDispatchInfo.Capture(ex).Throw();
            }

            var database = await entry.GetDatabaseValuesAsync(cancellationToken).ConfigureAwait(false);
            if (database is null)
            {
                if (entry.State != EntityState.Deleted)
                {
                    // Do not report a successful save or resurrect a row
                    // which someone else removed. Keep local intent tracked.
                    ExceptionDispatchInfo.Capture(ex).Throw();
                }

                entry.State = EntityState.Detached; // already deleted
                continue;
            }

            var unchanged = entry.State == EntityState.Modified
                ? entry.Properties.Where(p => !p.IsModified && !p.Metadata.IsPrimaryKey()).ToArray()
                : [];
            entry.OriginalValues.SetValues(database);
            foreach (var property in unchanged)
            {
                property.CurrentValue = database[property.Metadata];
                property.IsModified = false;
            }
        }
    }

    private async ValueTask<bool> SaveChangesCoreAsync(CancellationToken cancellationToken)
    {
        var tracker = this.Context.ChangeTracker;
        bool fence = ProjectedConfiguration.HasProjections;
        // EF runs snapshot detection inside SaveChanges, after SavingChanges
        // interceptors. Validate that actual write set before SQL, rather than
        // triggering an extra full DetectChanges pass up front.
        void ValidateWriteSet()
        {
            var enabled = tracker.AutoDetectChangesEnabled;
            try
            {
                tracker.AutoDetectChangesEnabled = false;
                if (tracker.HasChanges() && tracker.Entries().Any(entry =>
                        entry.State is EntityState.Added or EntityState.Modified or EntityState.Deleted
                        && ProjectedConfiguration.IsFrozen(entry.Entity)))
                {
                    throw new InvalidOperationException("A SoloTides runtime configuration object cannot be written to the database.");
                }
            }
            finally
            {
                tracker.AutoDetectChangesEnabled = enabled;
            }
        }

        void OnDetected(object? _, DetectedChangesEventArgs __) => ValidateWriteSet();

        // when we have a change publisher attached, we want to get the changed entries before accepting them.
        // Otherwise, we can accept them.
        var acceptChanges = true;

        object? sender = null;
        SavedChangesEventArgs? args = null;
        if (this._changeListener is { })
        {
            this.Context.SavedChanges += OnSavedChanges;
            acceptChanges = false;
        }

        try
        {
            if (fence)
            {
                if (tracker.AutoDetectChangesEnabled)
                {
                    tracker.DetectedAllChanges += OnDetected;
                }
                else
                {
                    ValidateWriteSet();
                }
            }

            await this.Context.SaveChangesAsync(acceptChanges, cancellationToken).ConfigureAwait(false);

            if (args is not null)
            {
                await this.OnSavedChangesAsync(sender, args).ConfigureAwait(false);
            }
        }
        finally
        {
            if (fence)
            {
                tracker.DetectedAllChanges -= OnDetected;
            }

            this.Context.SavedChanges -= OnSavedChanges;
        }

        return true;

        void OnSavedChanges(object? s, SavedChangesEventArgs e)
        {
            sender = s;
            args = e;
        }
    }

    private bool DetachInternal(object item)
    {
        var entry = this.Context.Entry(item);
        if (entry is null)
        {
            return false;
        }

        var previousState = entry.State;
        entry.State = EntityState.Detached;
        this.ForEachAggregate(item, obj => this.DetachInternal(obj));

        return previousState != EntityState.Added;
    }

    private IRepository<T> GetRepository<T>()
        where T : class
    {
        if (this.RepositoryProvider.GetRepository<T>() is { } repository)
        {
            return repository;
        }

        throw new RepositoryNotFoundException(typeof(T));
    }

    private IRepository GetRepository(Type type)
    {
        if (this.RepositoryProvider.GetRepository(type) is { } repository)
        {
            return repository;
        }

        throw new RepositoryNotFoundException(type);
    }

    private void ForEachAggregate(object obj, Action<object> action)
    {
        var aggregateProperties = obj.GetType()
            .GetProperties(BindingFlags.FlattenHierarchy | BindingFlags.Public | BindingFlags.Instance)
            .Where(p => p.GetCustomAttribute<MemberOfAggregateAttribute>() is { }
                        || p.Name.StartsWith("Joined"));
        foreach (var propertyInfo in aggregateProperties)
        {
            var propertyValue = propertyInfo.GetMethod?.Invoke(obj, []);
            if (propertyValue is IEnumerable enumerable)
            {
                foreach (var value in enumerable)
                {
                    action(value);
                }
            }
            else if (propertyValue is { })
            {
                action(propertyValue);
            }
        }
    }

    [System.Diagnostics.CodeAnalysis.SuppressMessage("Usage", "VSTHRD100:Avoid async void methods",
        Justification = "Catching all Exceptions.")]
    private async ValueTask OnSavedChangesAsync(object? sender, SavedChangesEventArgs e)
    {
        try
        {
            if (this._changeListener is null || this._notificationSuspensions > 0)
            {
                // should never be the case
                return;
            }

            if (e.EntitiesSavedCount == 0)
            {
                // why are we getting this event then anyway?
                return;
            }

            var changedEntries = this.Context.ChangeTracker.Entries()
                .Where(entity => entity.State != EntityState.Unchanged
                                 && PublishesConfigurationChanges(entity.Metadata))
                .ToList();
            foreach (var entry in changedEntries)
            {
                var (parent, parentCollectionNavigation) = this.GetParentInformation(entry);

                switch (entry.State)
                {
                    case EntityState.Added:
                        await this._changeListener.ConfigurationAddedAsync(entry.Metadata.ClrType, entry.Entity.GetId(),
                            entry.Entity, parent, parentCollectionNavigation).ConfigureAwait(false);
                        break;
                    case EntityState.Deleted:
                        await this._changeListener.ConfigurationRemovedAsync(entry.Metadata.ClrType,
                            entry.Entity.GetId(), parent, parentCollectionNavigation).ConfigureAwait(false);
                        break;
                    case EntityState.Modified:
                        await this._changeListener.ConfigurationChangedAsync(entry.Metadata.ClrType,
                            entry.Entity.GetId(), entry.Entity, parent).ConfigureAwait(false);
                        break;
                    default:
                        // no change publishing required.
                        break;
                }

                if (parent is not null && parent is not Model.GameConfiguration && parent is not Guid)
                {
                    await this._changeListener.ConfigurationChangedAsync(parent.GetType(), parent.GetId(), parent, null)
                        .ConfigureAwait(false);
                }
            }
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Unexpected error publishing changes.");
        }
        finally
        {
            try
            {
                this.Context.ChangeTracker.AcceptAllChanges();
            }
            catch (Exception ex)
            {
                this._logger.LogError(ex, "Unexpected error when accepting all saved changes.");
            }
        }
    }

    private (object? Parent, INavigationBase? ParentCollectionNavigation) GetParentInformation(EntityEntry entry)
    {
        var propertyToParent = entry.Properties
            .FirstOrDefault(p => p.Metadata.IsForeignKey()
                                 && (p.Metadata.IsShadowProperty()
                                     || p.Metadata.PropertyInfo?.GetCustomAttribute<IsLinkToParentAttribute>(
                                     ) is not null));

        var parentId = (Guid?)(propertyToParent?.CurrentValue ?? propertyToParent?.OriginalValue);
        if (parentId is null)
        {
            return (null, null);
        }

        object? parent = null;
        INavigationBase? parentCollectionNavigation = null;
        var parentEntry = this.Context.ChangeTracker.Entries().FirstOrDefault(e => e.Entity.GetId() == parentId);
        if (parentEntry is not null && propertyToParent is not null)
        {
            parent = parentEntry.Entity;
            var parentCollection = parentEntry.Collections
                .FirstOrDefault(c => c.Metadata.IsCollection
                                     && (c.Metadata as INavigation)?.ForeignKey == propertyToParent.Metadata.GetContainingForeignKeys().FirstOrDefault());
            parentCollectionNavigation = parentCollection?.Metadata;
        }

        return (parent ?? parentId, parentCollectionNavigation);
    }
}

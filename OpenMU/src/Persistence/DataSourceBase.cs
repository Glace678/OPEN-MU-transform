// <copyright file="DataSourceBase.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence;

using System.Collections;
using System.Diagnostics;
using System.Threading;
using Microsoft.Extensions.Logging;
using Nito.AsyncEx;

/// <summary>
/// Provider which provides the latest <typeparamref name="TOwner" /> and its containing
/// child objects.
/// </summary>
/// <typeparam name="TOwner">The type of the owner.</typeparam>
/// <remarks>
/// Approach: One context for each composition root type. When child data is going to be edited, the whole type
/// should be loaded.
/// </remarks>
public abstract class DataSourceBase<TOwner> : IDataSource<TOwner>
    where TOwner : class
{
    private readonly ILogger<DataSourceBase<TOwner>> _logger;

    private readonly AsyncLock _loadLock = new();

    private readonly object _disposeSync = new();

    private IContext? _context;

    private volatile OwnerSnapshot? _snapshot;

    private bool _isDisposed;

    private int _activeOperations;

    /// <summary>
    /// Initializes a new instance of the <see cref="DataSourceBase{TOwner}"/> class.
    /// </summary>
    /// <param name="logger">The logger.</param>
    /// <param name="persistenceContextProvider">The persistence context provider.</param>
    protected DataSourceBase(
        ILogger<DataSourceBase<TOwner>> logger,
        IPersistenceContextProvider persistenceContextProvider)
    {
        this._logger = logger;
        this.ContextProvider = persistenceContextProvider;
    }

    /// <summary>
    /// Gets the mapping of a <see cref="Type"/> to their <see cref="IEnumerable{T}"/> of the <typeparamref name="TOwner"/>.
    /// </summary>
    protected abstract IReadOnlyDictionary<Type, Func<TOwner, IEnumerable>> TypeToEnumerables { get; }

    /// <summary>
    /// Gets the <see cref="IPersistenceContextProvider"/> which can be used to create new contexts.
    /// </summary>
    protected IPersistenceContextProvider ContextProvider { get; }

    /// <inheritdoc />
    public bool IsSupporting(Type type)
    {
        return this.TypeToEnumerables.ContainsKey(type);
    }

    /// <inheritdoc />
    async ValueTask<TOwner> IDataSource<TOwner>.GetOwnerAsync(Guid ownerId, CancellationToken cancellationToken)
    {
        return (TOwner)(await this.GetOwnerAsync(ownerId, cancellationToken).ConfigureAwait(false));
    }

    /// <inheritdoc />
    public async ValueTask<IContext> GetContextAsync(CancellationToken cancellationToken)
    {
        this.ThrowIfDisposed();
        using var l = await this._loadLock.LockAsync(cancellationToken).ConfigureAwait(false);
        this.EnterOperation();
        try
        {
            return await this.GetOrCreateContextCoreAsync(cancellationToken).ConfigureAwait(false);
        }
        finally
        {
            this.ExitOperation();
        }
    }

    /// <inheritdoc />
    public async ValueTask<object> GetOwnerAsync(Guid ownerId = default, CancellationToken cancellationToken = default)
    {
        this.ThrowIfDisposed();
        using var l = await this._loadLock.LockAsync(cancellationToken).ConfigureAwait(false);
        this.EnterOperation();
        try
        {
            return await this.GetOwnerCoreAsync(ownerId, cancellationToken).ConfigureAwait(false);
        }
        finally
        {
            this.ExitOperation();
        }
    }

    /// <inheritdoc />
    public async ValueTask DiscardChangesAsync()
    {
        if (this.IsDisposed())
        {
            return;
        }

        using var l = await this._loadLock.LockAsync().ConfigureAwait(false);
        if (!this.TryEnterOperation())
        {
            return;
        }

        try
        {
            if (this._context?.HasChanges is true)
            {
                // next time, we have to load again.
                // if we would be able to clone objects, that wouldn't be necessary.
                this.ResetLocked();
            }
        }
        finally
        {
            this.ExitOperation();
        }
    }

    /// <inheritdoc />
    public async ValueTask ForceDiscardChangesAsync()
    {
        if (this.IsDisposed())
        {
            return;
        }

        using var l = await this._loadLock.LockAsync().ConfigureAwait(false);
        if (!this.TryEnterOperation())
        {
            return;
        }

        try
        {
            this.ResetLocked();
        }
        finally
        {
            this.ExitOperation();
        }
    }

    /// <inheritdoc />
    public IEnumerable<T> GetAll<T>()
    {
        return this.GetAll(typeof(T)).OfType<T>();
    }

    /// <inheritdoc />
    public IEnumerable GetAll(Type type)
    {
        var snapshot = this._snapshot ?? throw new InvalidOperationException("config is not loaded.");

        if (this.TypeToEnumerables.TryGetValue(type, out var getter))
        {
            return getter(snapshot.Owner);
        }

        throw new ArgumentOutOfRangeException(
            $"The type {type} is not registered as child of the {nameof(OwnerSnapshot.Owner)}",
            nameof(type));
    }

    /// <inheritdoc />
    public IIdentifiable? Get(Guid id)
    {
        var snapshot = this._snapshot ?? throw new InvalidOperationException("owner is not loaded.");
        if (snapshot.SubObjects.TryGetValue(id, out var obj))
        {
            return obj;
        }

        return null;
    }

    /// <inheritdoc />
    public void Dispose()
    {
        IContext? contextToDispose = null;
        lock (this._disposeSync)
        {
            this._isDisposed = true;
            this._snapshot = null;
            if (this._activeOperations == 0)
            {
                contextToDispose = this._context;
                this._context = null;
            }
        }

        contextToDispose?.Dispose();
    }

    /// <summary>
    /// Creates a new <see cref="IContext"/>.
    /// </summary>
    /// <returns>The created <see cref="IContext"/>.</returns>
    protected virtual ValueTask<IContext> CreateNewContextAsync()
    {
        return ValueTask.FromResult(this.ContextProvider.CreateNewContext());
    }

    /// <summary>
    /// Creates a new <see cref="IContext"/>.
    /// </summary>
    /// <param name="cancellationToken">The cancellation token.</param>
    /// <returns>The created <see cref="IContext"/>.</returns>
    protected virtual ValueTask<IContext> CreateNewContextAsync(CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        return this.CreateNewContextAsync();
    }

    private async ValueTask<object> GetOwnerCoreAsync(Guid ownerId, CancellationToken cancellationToken)
    {
        var currentSnapshot = this._snapshot;
        if (currentSnapshot is not null
            && (ownerId == Guid.Empty || currentSnapshot.Owner.GetId() == ownerId))
        {
            return currentSnapshot.Owner;
        }

        var switchedOwner = currentSnapshot is not null;
        if (switchedOwner)
        {
            this.DisposeContextLocked();
        }

        TOwner? owner;
        var stopwatch = Stopwatch.StartNew();
        try
        {
            var context = await this.GetOrCreateContextCoreAsync(cancellationToken).ConfigureAwait(false);
            this._logger.LogDebug("Loading owner ...");
            owner = ownerId == Guid.Empty
                ? (await context.GetAsync<TOwner>(cancellationToken).ConfigureAwait(false)).FirstOrDefault()
                : await context.GetByIdAsync<TOwner>(ownerId, cancellationToken).ConfigureAwait(false);
        }
        catch
        {
            if (switchedOwner)
            {
                this._snapshot = null;
            }

            throw;
        }

        stopwatch.Stop();
        this._logger.LogDebug("Loaded owner in {duration}", stopwatch.Elapsed);
        if (owner is null)
        {
            this._snapshot = null;
            throw new InvalidOperationException("Owner not found");
        }

        this.PublishSnapshot(new OwnerSnapshot(owner, this.BuildDictionary(owner)));
        return owner;
    }

    private async ValueTask<IContext> GetOrCreateContextCoreAsync(CancellationToken cancellationToken)
    {
        if (this._context is { } existingContext)
        {
            return existingContext;
        }

        var createdContext = await this.CreateNewContextAsync(cancellationToken).ConfigureAwait(false);
        lock (this._disposeSync)
        {
            this._context = createdContext;
        }

        return createdContext;
    }

    private IReadOnlyDictionary<Guid, IIdentifiable> BuildDictionary(TOwner owner)
    {
        var result = new Dictionary<Guid, IIdentifiable>();

        foreach (var (type, objects) in this.TypeToEnumerables)
        {
            foreach (var obj in objects(owner).OfType<IIdentifiable>())
            {
                if (!result.TryAdd(obj.Id, obj))
                {
                    this._logger.LogDebug($"Duplicate key {obj.Id}, type {type}.");
                }
            }
        }

        return result;
    }

    private void PublishSnapshot(OwnerSnapshot snapshot)
    {
        lock (this._disposeSync)
        {
            if (!this._isDisposed)
            {
                this._snapshot = snapshot;
            }
        }
    }

    private void DisposeContextLocked()
    {
        IContext? contextToDispose;
        lock (this._disposeSync)
        {
            contextToDispose = this._context;
            this._context = null;
        }

        contextToDispose?.Dispose();
    }

    private void ResetLocked()
    {
        IContext? contextToDispose;
        lock (this._disposeSync)
        {
            this._snapshot = null;
            contextToDispose = this._context;
            this._context = null;
        }

        contextToDispose?.Dispose();
    }

    private bool IsDisposed()
    {
        lock (this._disposeSync)
        {
            return this._isDisposed;
        }
    }

    private void ThrowIfDisposed()
    {
        ObjectDisposedException.ThrowIf(this.IsDisposed(), this);
    }

    private void EnterOperation()
    {
        lock (this._disposeSync)
        {
            ObjectDisposedException.ThrowIf(this._isDisposed, this);
            this._activeOperations++;
        }
    }

    private bool TryEnterOperation()
    {
        lock (this._disposeSync)
        {
            if (this._isDisposed)
            {
                return false;
            }

            this._activeOperations++;
            return true;
        }
    }

    private void ExitOperation()
    {
        IContext? contextToDispose = null;
        lock (this._disposeSync)
        {
            this._activeOperations--;
            if (this._isDisposed && this._activeOperations == 0)
            {
                this._snapshot = null;
                contextToDispose = this._context;
                this._context = null;
            }
        }

        contextToDispose?.Dispose();
    }

    private sealed class OwnerSnapshot
    {
        public OwnerSnapshot(TOwner owner, IReadOnlyDictionary<Guid, IIdentifiable> subObjects)
        {
            this.Owner = owner;
            this.SubObjects = subObjects;
        }

        public TOwner Owner { get; }

        public IReadOnlyDictionary<Guid, IIdentifiable> SubObjects { get; }
    }
}
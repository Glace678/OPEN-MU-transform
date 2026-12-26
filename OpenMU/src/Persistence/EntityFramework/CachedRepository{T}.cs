// <copyright file="CachedRepository{T}.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Collections;
using System.Collections.Concurrent;
using System.Threading;

/// <summary>
/// A repository which caches all of its data in memory.
/// </summary>
/// <typeparam name="T">The type of the business object.</typeparam>
public class CachedRepository<T> : IRepository<T>
    where T : class, IIdentifiable
{
    private readonly ConcurrentDictionary<Guid, T> _cache;

    private readonly SemaphoreSlim _loadLock = new(1, 1);

    private readonly object _snapshotLock = new();

    private readonly HashSet<Guid> _deletedDuringLoad = new();

    private T[] _snapshot = [];

    private bool _allLoaded;

    private Task? _loadingTask;

    /// <summary>
    /// Initializes a new instance of the <see cref="CachedRepository{T}"/> class.
    /// </summary>
    /// <param name="baseRepository">The base repository.</param>
    public CachedRepository(IRepository<T> baseRepository)
    {
        this.BaseRepository = baseRepository;

        this._cache = new ConcurrentDictionary<Guid, T>();
    }

    /// <summary>
    /// Gets the underlying base repository.
    /// </summary>
    protected IRepository<T> BaseRepository { get; }

    /// <inheritdoc/>
    ValueTask<IEnumerable> IRepository.GetAllAsync(CancellationToken cancellationToken = default)
    {
        if (cancellationToken.IsCancellationRequested)
        {
            return ValueTask.FromCanceled<IEnumerable>(cancellationToken);
        }

        if (Volatile.Read(ref this._allLoaded))
        {
            return ValueTask.FromResult<IEnumerable>(Volatile.Read(ref this._snapshot));
        }

        return this.GetAllNonGenericSlowAsync(cancellationToken);
    }

    /// <inheritdoc/>
    public ValueTask<IEnumerable<T>> GetAllAsync(CancellationToken cancellationToken = default)
    {
        if (cancellationToken.IsCancellationRequested)
        {
            return ValueTask.FromCanceled<IEnumerable<T>>(cancellationToken);
        }

        if (Volatile.Read(ref this._allLoaded))
        {
            return ValueTask.FromResult<IEnumerable<T>>(Volatile.Read(ref this._snapshot));
        }

        return this.GetAllSlowAsync(cancellationToken);
    }

    /// <inheritdoc/>
    public ValueTask<T?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        if (cancellationToken.IsCancellationRequested)
        {
            return ValueTask.FromCanceled<T?>(cancellationToken);
        }

        if (Volatile.Read(ref this._allLoaded))
        {
            this._cache.TryGetValue(id, out var cached);
            return ValueTask.FromResult(cached);
        }

        return this.GetByIdSlowAsync(id, cancellationToken);
    }

    /// <inheritdoc/>
    ValueTask<object?> IRepository.GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
    {
        if (cancellationToken.IsCancellationRequested)
        {
            return ValueTask.FromCanceled<object?>(cancellationToken);
        }

        if (Volatile.Read(ref this._allLoaded))
        {
            this._cache.TryGetValue(id, out var cached);
            return ValueTask.FromResult<object?>(cached);
        }

        return this.GetByIdNonGenericSlowAsync(id, cancellationToken);
    }

    /// <inheritdoc/>
    public async ValueTask<bool> DeleteAsync(object obj)
    {
        if (obj is not IIdentifiable identifiable)
        {
            return false;
        }

        return await this.DeleteAsync(identifiable.Id).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public async ValueTask<bool> DeleteAsync(Guid id)
    {
        if (!await this.BaseRepository.DeleteAsync(id).ConfigureAwait(false))
        {
            return false;
        }

        if (this.BaseRepository is IContextStackProvider contextStackProvider
            && contextStackProvider.ContextStack.GetCurrentContext() is EntityFrameworkContextBase outerContext)
        {
            outerContext.RegisterPostCommitAction(() => this.EvictAfterCommitAsync(id));
            return true;
        }

        await this.EvictAfterCommitAsync(id).ConfigureAwait(false);
        return true;
    }

    /// <summary>
    /// Adds the object to the cache.
    /// </summary>
    /// <param name="id">The identifier.</param>
    /// <param name="obj">The object.</param>
    protected virtual void AddToCache(Guid id, T obj)
    {
        // Correct semantics: if the exact same instance is already cached, the call is idempotent;
        // a *different* instance with the same id is the real conflict and must throw. Note that
        // BasicModel entities override Equals(object) by Id, so ReferenceEquals is required here.
        lock (this._snapshotLock)
        {
            if (this._cache.TryGetValue(id, out var value))
            {
                if (ReferenceEquals(value, obj))
                {
                    return;
                }

                throw new ArgumentException("Another object with the same id is already in cache.");
            }

            if (this._cache.TryAdd(id, obj) && Volatile.Read(ref this._allLoaded))
            {
                Volatile.Write(ref this._snapshot, this._cache.Values.ToArray());
            }
        }
    }

    /// <summary>
    /// Removes the object from cache.
    /// </summary>
    /// <param name="id">The identifier.</param>
    protected virtual void RemoveFromCache(Guid id)
    {
        lock (this._snapshotLock)
        {
            if (this._cache.TryRemove(id, out _) && Volatile.Read(ref this._allLoaded))
            {
                Volatile.Write(ref this._snapshot, this._cache.Values.ToArray());
            }
        }
    }

    private async ValueTask<IEnumerable> GetAllNonGenericSlowAsync(CancellationToken cancellationToken)
    {
        return await this.GetAllSlowAsync(cancellationToken).ConfigureAwait(false);
    }

    private async ValueTask<object?> GetByIdNonGenericSlowAsync(Guid id, CancellationToken cancellationToken)
    {
        return await this.GetByIdSlowAsync(id, cancellationToken).ConfigureAwait(false);
    }

    private async ValueTask<IEnumerable<T>> GetAllSlowAsync(CancellationToken cancellationToken)
    {
        var loadingTask = await this.GetOrStartLoadingTaskAsync(cancellationToken).ConfigureAwait(false);
        if (loadingTask is not null)
        {
            await loadingTask.WaitAsync(cancellationToken).ConfigureAwait(false);
        }

        return Volatile.Read(ref this._snapshot);
    }

    private async ValueTask<T?> GetByIdSlowAsync(Guid id, CancellationToken cancellationToken)
    {
        var loadingTask = await this.GetOrStartLoadingTaskAsync(cancellationToken).ConfigureAwait(false);
        if (loadingTask is not null)
        {
            await loadingTask.WaitAsync(cancellationToken).ConfigureAwait(false);
        }

        this._cache.TryGetValue(id, out var result);
        return result;
    }

    private async ValueTask<Task?> GetOrStartLoadingTaskAsync(CancellationToken cancellationToken)
    {
        await this._loadLock.WaitAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            if (Volatile.Read(ref this._allLoaded))
            {
                return null;
            }

            return this._loadingTask ??= this.StartIsolatedLoadAsync();
        }
        finally
        {
            this._loadLock.Release();
        }
    }

    private Task StartIsolatedLoadAsync()
    {
        // Prevent the first caller's AsyncLocal ContextStack (and its DbContext lifetime)
        // from flowing into the shared load task so caller cancellation/disposal cannot
        // poison _loadingTask for other concurrent waiters.
        if (ExecutionContext.IsFlowSuppressed())
        {
            return Task.Run(this.LoadAllAsync);
        }

        using (ExecutionContext.SuppressFlow())
        {
            return Task.Run(this.LoadAllAsync);
        }
    }

    private async Task LoadAllAsync()
    {
        try
        {
            IEnumerable<T> values = await this.BaseRepository.GetAllAsync(CancellationToken.None).ConfigureAwait(false);
            await this._loadLock.WaitAsync().ConfigureAwait(false);
            try
            {
                foreach (var obj in values)
                {
                    if (!this._deletedDuringLoad.Contains(obj.Id) && !this._cache.ContainsKey(obj.Id))
                    {
                        this.AddToCache(obj.Id, obj);
                    }
                }

                this._deletedDuringLoad.Clear();
                lock (this._snapshotLock)
                {
                    Volatile.Write(ref this._snapshot, this._cache.Values.ToArray());
                    Volatile.Write(ref this._allLoaded, true);
                }

                this._loadingTask = null;
            }
            finally
            {
                this._loadLock.Release();
            }
        }
        catch
        {
            await this._loadLock.WaitAsync().ConfigureAwait(false);
            try
            {
                this._deletedDuringLoad.Clear();
                this._loadingTask = null;
            }
            finally
            {
                this._loadLock.Release();
            }

            throw;
        }
    }

    private async ValueTask EvictAfterCommitAsync(Guid id)
    {
        await this._loadLock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (!Volatile.Read(ref this._allLoaded) && this._loadingTask is not null)
            {
                this._deletedDuringLoad.Add(id);
            }

            this.RemoveFromCache(id);
        }
        finally
        {
            this._loadLock.Release();
        }
    }
}
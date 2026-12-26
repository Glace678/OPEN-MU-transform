// <copyright file="CachedRepositoryCommitEvictionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.EntityFramework;

/// <summary>
/// Deterministic regression tests for <see cref="CachedRepository{T}"/> post-commit eviction
/// alignment with <see cref="EntityFrameworkContextBase"/> and isolated context loading.
/// </summary>
[TestFixture]
public class CachedRepositoryCommitEvictionTests
{
    /// <summary>
    /// Deleting inside an outer unit of work that is disposed without saving keeps the cached entity intact.
    /// </summary>
    [Test]
    public async Task OuterUnitOfWorkRollbackWithoutSaveKeepsCacheEntryIntactAsync()
    {
        var entity = new CachedRow { Id = Guid.NewGuid(), Name = "alpha" };
        var contextStack = new ContextStack();
        var baseRepository = new ContextAwareFakeRepository(contextStack, entity);
        var repository = new CachedRepository<CachedRow>(baseRepository);

        Assert.That(await repository.GetByIdAsync(entity.Id).ConfigureAwait(false), Is.SameAs(entity));

        using (var db = CreateFakeDb())
        using (var outerContext = CreateEntityFrameworkContext(db, contextStack))
        using (contextStack.UseContext(outerContext))
        {
            Assert.That(await repository.DeleteAsync(entity.Id).ConfigureAwait(false), Is.True);

            // Cache must still hold the entity before SaveChangesAsync commits.
            Assert.That(await repository.GetByIdAsync(entity.Id).ConfigureAwait(false), Is.SameAs(entity));
        }

        // Outer unit of work was disposed without SaveChangesAsync -> entity remains cached.
        Assert.That(await repository.GetByIdAsync(entity.Id).ConfigureAwait(false), Is.SameAs(entity));
        var snapshot = (CachedRow[])await repository.GetAllAsync().ConfigureAwait(false);
        Assert.That(snapshot, Has.Length.EqualTo(1));
        Assert.That(snapshot[0], Is.SameAs(entity));
    }

    /// <summary>
    /// Deleting inside an outer unit of work whose SaveChangesAsync throws keeps the cached entity intact,
    /// and a subsequent successful SaveChangesAsync evicts it.
    /// </summary>
    [Test]
    public async Task OuterUnitOfWorkFailedSaveKeepsCacheAndSubsequentCommitEvictsAsync()
    {
        var first = new CachedRow { Id = Guid.NewGuid(), Name = "first" };
        var second = new CachedRow { Id = Guid.NewGuid(), Name = "second" };
        var contextStack = new ContextStack();
        var baseRepository = new ContextAwareFakeRepository(contextStack, first, second);
        var repository = new CachedRepository<CachedRow>(baseRepository);

        var initialSnapshot = (CachedRow[])await repository.GetAllAsync().ConfigureAwait(false);
        Assert.That(initialSnapshot, Has.Length.EqualTo(2));

        using var db = CreateFakeDb();
        db.FailOnSave = true;
        using var outerContext = CreateEntityFrameworkContext(db, contextStack);
        using (contextStack.UseContext(outerContext))
        {
            Assert.That(await repository.DeleteAsync(first.Id).ConfigureAwait(false), Is.True);

            Assert.ThrowsAsync<DbUpdateException>(async () => await outerContext.SaveChangesAsync().ConfigureAwait(false));

            // Failed save must not evict the entry.
            Assert.That(await repository.GetByIdAsync(first.Id).ConfigureAwait(false), Is.SameAs(first));
            Assert.That(await repository.GetAllAsync().ConfigureAwait(false), Is.SameAs(initialSnapshot));

            // Once SaveChangesAsync commits, the cache entry is evicted and snapshot rebuilt.
            db.FailOnSave = false;
            Assert.That(await outerContext.SaveChangesAsync().ConfigureAwait(false), Is.True);
        }

        Assert.That(await repository.GetByIdAsync(first.Id).ConfigureAwait(false), Is.Null);
        Assert.That(await repository.GetByIdAsync(second.Id).ConfigureAwait(false), Is.SameAs(second));
        var updatedSnapshot = (CachedRow[])await repository.GetAllAsync().ConfigureAwait(false);
        Assert.That(updatedSnapshot, Is.Not.SameAs(initialSnapshot));
        Assert.That(updatedSnapshot, Has.Length.EqualTo(1));
        Assert.That(updatedSnapshot[0], Is.SameAs(second));
    }

    /// <summary>
    /// A standalone delete with no outer context on ContextStack commits and evicts immediately.
    /// </summary>
    [Test]
    public async Task StandaloneDeleteWithoutOuterContextEvictsImmediatelyAsync()
    {
        var entity = new CachedRow { Id = Guid.NewGuid(), Name = "standalone" };
        var contextStack = new ContextStack();
        var baseRepository = new ContextAwareFakeRepository(contextStack, entity);
        var repository = new CachedRepository<CachedRow>(baseRepository);

        Assert.That(await repository.GetByIdAsync(entity.Id).ConfigureAwait(false), Is.SameAs(entity));
        Assert.That(await repository.DeleteAsync(entity.Id).ConfigureAwait(false), Is.True);
        Assert.That(await repository.GetByIdAsync(entity.Id).ConfigureAwait(false), Is.Null);
        Assert.That(await repository.GetAllAsync().ConfigureAwait(false), Is.Empty);
    }

    /// <summary>
    /// First-caller cancellation and EntityFrameworkContext disposal during shared LoadAllAsync
    /// does not poison _loadingTask because LoadAllAsync runs outside the caller's ContextStack.
    /// </summary>
    [Test]
    public async Task FirstCallerEfContextDisposalDuringLoadDoesNotPoisonWaitingCallerAsync()
    {
        var entity = new CachedRow { Id = Guid.NewGuid(), Name = "isolated" };
        var contextStack = new ContextStack();
        var loadStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseLoad = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var baseRepository = new ContextAwareFakeRepository(contextStack, entity)
        {
            LoadStarted = loadStarted,
            ReleaseLoad = releaseLoad,
        };
        var repository = new CachedRepository<CachedRow>(baseRepository);

        using var firstCts = new CancellationTokenSource();
        var firstCaller = Task.Run(async () =>
        {
            using var db = CreateFakeDb();
            using var outerContext = CreateEntityFrameworkContext(db, contextStack);
            using (contextStack.UseContext(outerContext))
            {
                await repository.GetAllAsync(firstCts.Token).ConfigureAwait(false);
            }
        });

        await loadStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var secondCaller = repository.GetByIdAsync(entity.Id).AsTask();
        firstCts.Cancel();
        Assert.ThrowsAsync<TaskCanceledException>(async () => await firstCaller.ConfigureAwait(false));

        releaseLoad.SetResult();
        var result = await secondCaller.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(result, Is.SameAs(entity));
        Assert.That(baseRepository.ObservedOuterContextDuringLoad, Is.False);
    }

    private static FakeSaveDbContext CreateFakeDb()
    {
        var options = new DbContextOptionsBuilder<FakeSaveDbContext>()
            .UseNpgsql("Host=127.0.0.1;Port=1;Database=unused")
            .Options;
        return new FakeSaveDbContext(options);
    }

    private static EntityFrameworkContext CreateEntityFrameworkContext(DbContext db, IContextStack contextStack)
    {
        var provider = new NonCachingRepositoryProvider(NullLoggerFactory.Instance, null, null, contextStack);
        return new EntityFrameworkContext(db, NullLoggerFactory.Instance, provider, isOwner: true, changeListener: null);
    }

    private sealed class CachedRow : IIdentifiable
    {
        public Guid Id { get; set; }

        public string Name { get; set; } = string.Empty;
    }

    private sealed class FakeSaveDbContext(DbContextOptions<FakeSaveDbContext> options) : DbContext(options)
    {
        public bool FailOnSave { get; set; }

        public bool IsDisposed { get; private set; }

        public override Task<int> SaveChangesAsync(bool acceptAllChangesOnSuccess, CancellationToken cancellationToken = default)
        {
            if (this.IsDisposed)
            {
                throw new ObjectDisposedException(nameof(FakeSaveDbContext));
            }

            if (this.FailOnSave)
            {
                throw new DbUpdateException("Simulated save failure.");
            }

            return Task.FromResult(1);
        }

        public override void Dispose()
        {
            this.IsDisposed = true;
            base.Dispose();
        }
    }

    private sealed class ContextAwareFakeRepository : IRepository<CachedRow>, IContextStackProvider
    {
        private readonly System.Collections.Generic.List<CachedRow> _rows;

        public ContextAwareFakeRepository(IContextStack contextStack, params CachedRow[] rows)
        {
            this.ContextStack = contextStack;
            this._rows = rows.ToList();
        }

        public IContextStack ContextStack { get; }

        public TaskCompletionSource? LoadStarted { get; init; }

        public TaskCompletionSource? ReleaseLoad { get; init; }

        public bool ObservedOuterContextDuringLoad { get; private set; }

        public async ValueTask<IEnumerable<CachedRow>> GetAllAsync(CancellationToken cancellationToken = default)
        {
            var borrowed = this.ContextStack.GetCurrentContext() as EntityFrameworkContextBase;
            if (borrowed is not null)
            {
                this.ObservedOuterContextDuringLoad = true;
            }

            this.LoadStarted?.TrySetResult();
            if (this.ReleaseLoad is not null)
            {
                await this.ReleaseLoad.Task.WaitAsync(cancellationToken).ConfigureAwait(false);
            }

            if (borrowed?.Context is FakeSaveDbContext { IsDisposed: true })
            {
                throw new ObjectDisposedException(nameof(FakeSaveDbContext));
            }

            return this._rows.ToArray();
        }

        public ValueTask<CachedRow?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
            => ValueTask.FromResult(this._rows.FirstOrDefault(r => r.Id == id));

        public ValueTask<bool> DeleteAsync(object obj)
            => obj is IIdentifiable identifiable ? this.DeleteAsync(identifiable.Id) : ValueTask.FromResult(false);

        public ValueTask<bool> DeleteAsync(Guid id)
        {
            var exists = this._rows.Any(r => r.Id == id);
            if (!exists)
            {
                return ValueTask.FromResult(false);
            }

            // Standalone delete commits immediately; outer context defers commit to SaveChangesAsync.
            if (this.ContextStack.GetCurrentContext() is null)
            {
                this._rows.RemoveAll(r => r.Id == id);
            }

            return ValueTask.FromResult(true);
        }

        async ValueTask<IEnumerable> IRepository.GetAllAsync(CancellationToken cancellationToken)
            => await this.GetAllAsync(cancellationToken).ConfigureAwait(false);

        ValueTask<object?> IRepository.GetByIdAsync(Guid id, CancellationToken cancellationToken)
            => ValueTask.FromResult<object?>(this._rows.FirstOrDefault(r => r.Id == id));
    }
}

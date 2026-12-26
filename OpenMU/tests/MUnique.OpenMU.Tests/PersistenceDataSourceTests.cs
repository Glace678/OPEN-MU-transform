// <copyright file="PersistenceDataSourceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections;
using System.Threading;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.Persistence;
using BasicAccount = MUnique.OpenMU.Persistence.BasicModel.Account;
using BasicCharacter = MUnique.OpenMU.Persistence.BasicModel.Character;
using BasicGameConfiguration = MUnique.OpenMU.Persistence.BasicModel.GameConfiguration;

/// <summary>
/// Regression tests for <see cref="DataSourceBase{TOwner}"/> and <see cref="AccountDataSource"/>
/// covering owner-switch context resets, lock-free snapshot reads, deferred disposal, and cancellation.
/// </summary>
[TestFixture]
public class PersistenceDataSourceTests
{
    /// <summary>
    /// Verifies that switching <see cref="AccountDataSource"/> across three accounts
    /// disposes each previous context and keeps tracked <see cref="Account"/> entries capped at 1.
    /// </summary>
    [Test]
    public async Task AccountDataSource_OwnerSwitchAcrossThreeAccounts_TracksOnlySingleAccountAsync()
    {
        var accounts = new[]
        {
            CreateAccount("acc-1", "Char1"),
            CreateAccount("acc-2", "Char2"),
            CreateAccount("acc-3", "Char3"),
        };
        var byId = accounts.ToDictionary(a => a.Id);
        var createdContexts = new List<TrackedContextHandle>();

        var contextProvider = new Mock<IPersistenceContextProvider>();
        contextProvider
            .Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
            .Returns(() =>
            {
                var handle = CreateTrackedPlayerContext(id => Task.FromResult<Account?>(byId.GetValueOrDefault(id)));
                createdContexts.Add(handle);
                return handle.Context;
            });

        var configSource = CreateGameConfigSourceMock();
        using var dataSource = new AccountDataSource(
            NullLogger<DataSourceBase<Account>>.Instance,
            contextProvider.Object,
            configSource.Object);

        for (var i = 0; i < accounts.Length; i++)
        {
            var loaded = (Account)await dataSource.GetOwnerAsync(accounts[i].Id).ConfigureAwait(false);
            Assert.That(loaded.GetId(), Is.EqualTo(accounts[i].Id));
            Assert.That(createdContexts, Has.Count.EqualTo(i + 1));
            Assert.That(createdContexts[i].TrackedAccountIds, Has.Count.EqualTo(1));
            Assert.That(createdContexts[i].DisposeCount, Is.EqualTo(0));

            for (var prev = 0; prev < i; prev++)
            {
                Assert.That(createdContexts[prev].DisposeCount, Is.EqualTo(1));
            }
        }

        // Re-requesting the same owner or Guid.Empty reuses the active context without reset.
        var sameOwner = (Account)await dataSource.GetOwnerAsync(accounts[2].Id).ConfigureAwait(false);
        var emptyIdOwner = (Account)await dataSource.GetOwnerAsync(Guid.Empty).ConfigureAwait(false);
        Assert.That(sameOwner.GetId(), Is.EqualTo(accounts[2].Id));
        Assert.That(emptyIdOwner.GetId(), Is.EqualTo(accounts[2].Id));
        Assert.That(createdContexts, Has.Count.EqualTo(3));
        Assert.That(createdContexts[2].DisposeCount, Is.EqualTo(0));

        // Snapshot only exposes the active owner's sub-objects.
        var activeChar = accounts[2].Characters.First();
        var staleChar = accounts[0].Characters.First();
        Assert.That(dataSource.Get(activeChar.GetId()), Is.SameAs(activeChar));
        Assert.That(dataSource.Get(staleChar.GetId()), Is.Null);
    }

    /// <summary>
    /// Verifies that <see cref="DataSourceBase{TOwner}.Get(Guid)"/> and <see cref="DataSourceBase{TOwner}.GetAll{T}"/>
    /// read the latest immutable snapshot immediately without blocking while
    /// <see cref="DataSourceBase{TOwner}.GetOwnerAsync"/> is awaiting a slow database query.
    /// </summary>
    [Test]
    public async Task Get_DuringSlowOwnerSwitch_CompletesImmediatelyWithoutBlockingAsync()
    {
        var account1 = CreateAccount("acc-slow-1", "HeroOne");
        var account2 = CreateAccount("acc-slow-2", "HeroTwo");
        var char1Id = account1.Characters.First().GetId();
        var char2Id = account2.Characters.First().GetId();

        var secondQueryStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSecondQuery = new TaskCompletionSource<Account?>(TaskCreationOptions.RunContinuationsAsynchronously);

        var contextProvider = new Mock<IPersistenceContextProvider>();
        contextProvider
            .Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
            .Returns(() => CreateTrackedPlayerContext(id =>
            {
                if (id == account1.Id)
                {
                    return Task.FromResult<Account?>(account1);
                }

                secondQueryStarted.TrySetResult();
                return releaseSecondQuery.Task;
            }).Context);

        using var dataSource = new AccountDataSource(
            NullLogger<DataSourceBase<Account>>.Instance,
            contextProvider.Object,
            CreateGameConfigSourceMock().Object);

        await dataSource.GetOwnerAsync(account1.Id).ConfigureAwait(false);

        var switchTask = dataSource.GetOwnerAsync(account2.Id).AsTask();
        await secondQueryStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Concurrent reads must complete immediately while GetOwnerAsync holds _loadLock.
        var readResult = await Task.Run(() => dataSource.Get(char1Id))
            .WaitAsync(TimeSpan.FromSeconds(2))
            .ConfigureAwait(false);
        var allCharacters = await Task.Run(() => dataSource.GetAll<Character>().ToList())
            .WaitAsync(TimeSpan.FromSeconds(2))
            .ConfigureAwait(false);

        Assert.That(switchTask.IsCompleted, Is.False);
        Assert.That(readResult, Is.Not.Null);
        Assert.That(readResult!.Id, Is.EqualTo(char1Id));
        Assert.That(allCharacters.Select(c => c.GetId()), Is.EquivalentTo(new[] { char1Id }));

        releaseSecondQuery.SetResult(account2);
        await switchTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(dataSource.Get(char2Id)?.Id, Is.EqualTo(char2Id));
        Assert.That(dataSource.Get(char1Id), Is.Null);
    }

    /// <summary>
    /// Verifies that <see cref="DataSourceBase{TOwner}.Get(Guid)"/> does not block on <c>_loadLock</c>
    /// during the initial load when no snapshot has been published yet.
    /// </summary>
    [Test]
    public async Task Get_DuringInitialSlowLoad_DoesNotBlockOnLoadLockAsync()
    {
        var account1 = CreateAccount("acc-init", "InitHero");
        var queryStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseQuery = new TaskCompletionSource<Account?>(TaskCreationOptions.RunContinuationsAsynchronously);

        var contextProvider = new Mock<IPersistenceContextProvider>();
        contextProvider
            .Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
            .Returns(() => CreateTrackedPlayerContext(_ =>
            {
                queryStarted.TrySetResult();
                return releaseQuery.Task;
            }).Context);

        using var dataSource = new AccountDataSource(
            NullLogger<DataSourceBase<Account>>.Instance,
            contextProvider.Object,
            CreateGameConfigSourceMock().Object);

        var loadTask = dataSource.GetOwnerAsync(account1.Id).AsTask();
        await queryStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var thrown = await Task.Run<Exception?>(() =>
            {
                try
                {
                    _ = dataSource.Get(account1.Id);
                    return null;
                }
                catch (Exception ex)
                {
                    return ex;
                }
            })
            .WaitAsync(TimeSpan.FromSeconds(2))
            .ConfigureAwait(false);

        Assert.That(loadTask.IsCompleted, Is.False);
        Assert.That(thrown, Is.TypeOf<InvalidOperationException>());

        releaseQuery.SetResult(account1);
        await loadTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that calling <see cref="DataSourceBase{TOwner}.Dispose"/> while
    /// <see cref="DataSourceBase{TOwner}.GetOwnerAsync"/> is actively querying does not dispose
    /// the underlying context mid-query and disposes it once the load finishes.
    /// </summary>
    [Test]
    public async Task Dispose_DuringActiveLoad_DefersContextDisposalUntilLoadCompletesAsync()
    {
        var account1 = CreateAccount("acc-dispose", "DisposeHero");
        var queryStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseQuery = new TaskCompletionSource<Account?>(TaskCreationOptions.RunContinuationsAsynchronously);
        var createdContexts = new List<TrackedContextHandle>();

        var contextProvider = new Mock<IPersistenceContextProvider>();
        contextProvider
            .Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
            .Returns(() =>
            {
                var handle = CreateTrackedPlayerContext(_ =>
                {
                    queryStarted.TrySetResult();
                    return releaseQuery.Task;
                });
                createdContexts.Add(handle);
                return handle.Context;
            });

        var dataSource = new AccountDataSource(
            NullLogger<DataSourceBase<Account>>.Instance,
            contextProvider.Object,
            CreateGameConfigSourceMock().Object);

        var loadTask = dataSource.GetOwnerAsync(account1.Id).AsTask();
        await queryStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Dispose while query is in flight: must return immediately and NOT dispose context yet.
        dataSource.Dispose();
        Assert.That(createdContexts, Has.Count.EqualTo(1));
        Assert.That(createdContexts[0].DisposeCount, Is.EqualTo(0));

        // Completing the in-flight query must succeed without ObjectDisposedException,
        // and deferred disposal must clean up the context on exit.
        releaseQuery.SetResult(account1);
        var loaded = await loadTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(loaded, Is.SameAs(account1));
        Assert.That(createdContexts[0].DisposeCount, Is.EqualTo(1));

        // Second Dispose is idempotent and subsequent loads reject with ObjectDisposedException.
        dataSource.Dispose();
        Assert.That(createdContexts[0].DisposeCount, Is.EqualTo(1));
        Assert.ThrowsAsync<ObjectDisposedException>(
            async () => await dataSource.GetOwnerAsync(account1.Id).ConfigureAwait(false));
        Assert.That(createdContexts, Has.Count.EqualTo(1));
    }

    /// <summary>
    /// Verifies that <see cref="DataSourceBase{TOwner}.GetOwnerAsync"/> forwards the caller's
    /// <see cref="CancellationToken"/> to <see cref="IContext.GetAsync{T}(CancellationToken)"/>.
    /// </summary>
    [Test]
    public void GetOwnerAsync_WithGuidEmpty_ForwardsCancellationTokenToGetAsync()
    {
        using var cts = new CancellationTokenSource();
        CancellationToken observedToken = default;

        var context = new Mock<IContext>();
        context
            .Setup(c => c.GetAsync<GameConfiguration>(It.IsAny<CancellationToken>()))
            .Returns((CancellationToken ct) =>
            {
                observedToken = ct;
                cts.Cancel();
                ct.ThrowIfCancellationRequested();
                return ValueTask.FromResult<IEnumerable<GameConfiguration>>(Array.Empty<GameConfiguration>());
            });

        var contextProvider = new Mock<IPersistenceContextProvider>();
        contextProvider.Setup(p => p.CreateNewContext()).Returns(context.Object);

        using var dataSource = new GameConfigurationDataSource(
            NullLogger<GameConfigurationDataSource>.Instance,
            contextProvider.Object);

        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await dataSource.GetOwnerAsync(Guid.Empty, cts.Token).ConfigureAwait(false));
        Assert.That(observedToken, Is.EqualTo(cts.Token));
    }

    /// <summary>
    /// Verifies that <see cref="AccountDataSource.CreateNewContextAsync(CancellationToken)"/> forwards
    /// the caller's <see cref="CancellationToken"/> to <see cref="IDataSource{GameConfiguration}.GetOwnerAsync"/>.
    /// </summary>
    [Test]
    public void AccountDataSource_CreateNewContextAsync_ForwardsCancellationToken()
    {
        using var cts = new CancellationTokenSource();
        CancellationToken observedToken = default;

        var configSource = new Mock<IDataSource<GameConfiguration>>();
        configSource
            .Setup(s => s.GetOwnerAsync(Guid.Empty, It.IsAny<CancellationToken>()))
            .Returns((Guid _, CancellationToken ct) =>
            {
                observedToken = ct;
                cts.Cancel();
                ct.ThrowIfCancellationRequested();
                return ValueTask.FromResult<GameConfiguration>(new BasicGameConfiguration());
            });

        var contextProvider = new Mock<IPersistenceContextProvider>();
        using var dataSource = new AccountDataSource(
            NullLogger<DataSourceBase<Account>>.Instance,
            contextProvider.Object,
            configSource.Object);

        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await dataSource.GetOwnerAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.That(observedToken, Is.EqualTo(cts.Token));
        contextProvider.Verify(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()), Times.Never);
    }

    /// <summary>
    /// Verifies that existing subclasses overriding the parameterless
    /// <see cref="DataSourceBase{TOwner}.CreateNewContextAsync()"/> remain source-compatible.
    /// </summary>
    [Test]
    public async Task LegacySubclassOverridingParameterlessCreateNewContextAsync_RemainsCompatibleAsync()
    {
        var account = CreateAccount("acc-legacy", "LegacyHero");
        var handle = CreateTrackedPlayerContext(id => Task.FromResult<Account?>(id == account.Id ? account : null));
        var contextProvider = new Mock<IPersistenceContextProvider>();

        using var dataSource = new LegacyAccountDataSource(
            NullLogger<DataSourceBase<Account>>.Instance,
            contextProvider.Object,
            handle.Context);

        var loaded = (Account)await dataSource.GetOwnerAsync(account.Id).ConfigureAwait(false);
        Assert.That(loaded, Is.SameAs(account));
        Assert.That(dataSource.ParameterlessCreateCalls, Is.EqualTo(1));
    }

    private static BasicAccount CreateAccount(string loginName, string characterName)
    {
        var account = new BasicAccount
        {
            Id = Guid.NewGuid(),
            LoginName = loginName,
        };
        var character = new BasicCharacter
        {
            Id = Guid.NewGuid(),
            Name = characterName,
        };
        account.Characters.Add(character);
        return account;
    }

    private static Mock<IDataSource<GameConfiguration>> CreateGameConfigSourceMock()
    {
        var config = new BasicGameConfiguration { Id = Guid.NewGuid() };
        var mock = new Mock<IDataSource<GameConfiguration>>();
        mock.Setup(s => s.GetOwnerAsync(Guid.Empty, It.IsAny<CancellationToken>()))
            .Returns(ValueTask.FromResult<GameConfiguration>(config));
        return mock;
    }

    private static TrackedContextHandle CreateTrackedPlayerContext(Func<Guid, Task<Account?>> loader)
    {
        var trackedIds = new HashSet<Guid>();
        var disposeCount = 0;

        var mock = new Mock<IPlayerContext>();
        mock.Setup(c => c.GetByIdAsync<Account>(It.IsAny<Guid>(), It.IsAny<CancellationToken>()))
            .Returns(async (Guid id, CancellationToken ct) =>
            {
                ObjectDisposedException.ThrowIf(Volatile.Read(ref disposeCount) > 0, mock.Object);
                ct.ThrowIfCancellationRequested();
                var account = await loader(id).ConfigureAwait(false);
                ObjectDisposedException.ThrowIf(Volatile.Read(ref disposeCount) > 0, mock.Object);
                if (account is not null)
                {
                    trackedIds.Add(account.GetId());
                }

                return account;
            });
        mock.Setup(c => c.Dispose()).Callback(() => Interlocked.Increment(ref disposeCount));

        return new TrackedContextHandle(mock.Object, trackedIds, () => Volatile.Read(ref disposeCount));
    }

    private sealed class TrackedContextHandle
    {
        private readonly Func<int> _getDisposeCount;

        public TrackedContextHandle(
            IPlayerContext context,
            IReadOnlyCollection<Guid> trackedAccountIds,
            Func<int> getDisposeCount)
        {
            this.Context = context;
            this.TrackedAccountIds = trackedAccountIds;
            this._getDisposeCount = getDisposeCount;
        }

        public IPlayerContext Context { get; }

        public IReadOnlyCollection<Guid> TrackedAccountIds { get; }

        public int DisposeCount => this._getDisposeCount();
    }

    private sealed class LegacyAccountDataSource : DataSourceBase<Account>
    {
        private static readonly IReadOnlyDictionary<Type, Func<Account, IEnumerable>> Enumerables =
            new Dictionary<Type, Func<Account, IEnumerable>>
            {
                { typeof(Account), a => Enumerable.Repeat(a, 1) },
            };

        private readonly IContext _context;

        public LegacyAccountDataSource(
            ILogger<DataSourceBase<Account>> logger,
            IPersistenceContextProvider persistenceContextProvider,
            IContext context)
            : base(logger, persistenceContextProvider)
        {
            this._context = context;
        }

        public int ParameterlessCreateCalls { get; private set; }

        protected override IReadOnlyDictionary<Type, Func<Account, IEnumerable>> TypeToEnumerables => Enumerables;

        protected override ValueTask<IContext> CreateNewContextAsync()
        {
            this.ParameterlessCreateCalls++;
            return ValueTask.FromResult(this._context);
        }
    }
}

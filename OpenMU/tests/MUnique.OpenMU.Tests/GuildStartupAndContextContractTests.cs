// <copyright file="GuildStartupAndContextContractTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GuildServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>
/// Regression tests for safe guild container startup publication order, cleanup on failure,
/// and <see cref="GuildServerInMemoryContext"/> cancellation handling.
/// </summary>
[TestFixture]
public class GuildStartupAndContextContractTests
{
    private sealed class InterceptingGuildContextProvider(
        InMemoryPersistenceContextProvider inner,
        Func<Guid, CancellationToken, ValueTask<IReadOnlyDictionary<Guid, string>>?>? onGetMemberNames = null,
        Action<TrackingGuildContext>? onContextCreated = null) : IPersistenceContextProvider
    {
        public IRepositoryProvider RepositoryProvider => inner.RepositoryProvider;

        public IContext CreateNewContext() => inner.CreateNewContext();

        public IContext CreateNewContext(DataModel.Configuration.GameConfiguration gameConfiguration)
            => inner.CreateNewContext(gameConfiguration);

        public IContext CreateNewTradeContext() => inner.CreateNewTradeContext();

        public IPlayerContext CreateNewPlayerContext(DataModel.Configuration.GameConfiguration gameConfiguration)
            => inner.CreateNewPlayerContext(gameConfiguration);

        public IConfigurationContext CreateNewConfigurationContext() => inner.CreateNewConfigurationContext();

        public IFriendServerContext CreateNewFriendServerContext() => inner.CreateNewFriendServerContext();

        public IGuildServerContext CreateNewGuildContext()
        {
            var wrapped = new TrackingGuildContext(inner.CreateNewGuildContext(), onGetMemberNames);
            onContextCreated?.Invoke(wrapped);
            return wrapped;
        }

        public IContext CreateNewTypedContext(Type itemType, bool useCache, DataModel.Configuration.GameConfiguration? gameConfiguration = null)
            => inner.CreateNewTypedContext(itemType, useCache, gameConfiguration);
    }

    private sealed class TrackingGuildContext(
        IGuildServerContext inner,
        Func<Guid, CancellationToken, ValueTask<IReadOnlyDictionary<Guid, string>>?>? onGetMemberNames) : IGuildServerContext
    {
        public bool IsDisposed { get; private set; }

        public List<object> AttachedObjects { get; } = [];

        public bool HasChanges => inner.HasChanges;

        public IDisposable SuspendChangeNotifications() => inner.SuspendChangeNotifications();

        public ValueTask<bool> SaveChangesAsync(CancellationToken cancellationToken = default)
            => inner.SaveChangesAsync(cancellationToken);

        public bool Detach(object item) => inner.Detach(item);

        public void Attach(object item)
        {
            this.AttachedObjects.Add(item);
            inner.Attach(item);
        }

        public T CreateNew<T>(params object?[] args)
            where T : class
            => inner.CreateNew<T>(args);

        public object CreateNew(Type type, params object?[] args)
            => inner.CreateNew(type, args);

        public ValueTask<bool> DeleteAsync<T>(T obj, CancellationToken cancellationToken = default)
            where T : class
            => inner.DeleteAsync(obj, cancellationToken);

        public Task<T?> GetByIdAsync<T>(Guid id, CancellationToken cancellationToken = default)
            where T : class
            => inner.GetByIdAsync<T>(id, cancellationToken);

        public Task<object?> GetByIdAsync(Guid id, Type type, CancellationToken cancellationToken = default)
            => inner.GetByIdAsync(id, type, cancellationToken);

        public ValueTask<IEnumerable<T>> GetAsync<T>(CancellationToken cancellationToken = default)
            where T : class
            => inner.GetAsync<T>(cancellationToken);

        public ValueTask<System.Collections.IEnumerable> GetAsync(Type type, CancellationToken cancellationToken = default)
            => inner.GetAsync(type, cancellationToken);

        public bool IsSupporting(Type type) => inner.IsSupporting(type);

        public ValueTask<bool> GuildWithNameExistsAsync(string name, CancellationToken cancellationToken = default)
            => inner.GuildWithNameExistsAsync(name, cancellationToken);

        public ValueTask<IReadOnlyDictionary<Guid, string>> GetMemberNamesAsync(
            Guid guildId, CancellationToken cancellationToken = default)
        {
            if (onGetMemberNames?.Invoke(guildId, cancellationToken) is { } overrideTask)
            {
                return overrideTask;
            }

            return inner.GetMemberNamesAsync(guildId, cancellationToken);
        }

        public ValueTask<IReadOnlyList<DataModel.Entities.Guild>> GetAlliancesAsync(
            Guid guildId, CancellationToken cancellationToken = default)
            => inner.GetAlliancesAsync(guildId, cancellationToken);

        public void Dispose()
        {
            this.IsDisposed = true;
            inner.Dispose();
        }
    }

    /// <summary>
    /// Verifies that <see cref="GuildServer"/> does not publish a guild container until
    /// <see cref="IGuildServerContext.GetMemberNamesAsync"/> completes.
    /// </summary>
    [Test]
    public async Task CreateGuildContainerDoesNotPublishBeforeLoadMemberNamesCompletesAsync()
    {
        var baseProvider = new InMemoryPersistenceContextProvider();
        var (guildId, masterId) = await SeedGuildAsync(baseProvider, "Alpha", "MasterA").ConfigureAwait(false);

        var enteredGetMemberNames = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseGetMemberNames = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var provider = new InterceptingGuildContextProvider(
            baseProvider,
            onGetMemberNames: (id, ct) => id == guildId ? WaitThenLoadAsync(baseProvider, id, enteredGetMemberNames, releaseGetMemberNames, ct) : null);

        var server = new GuildServer(new Mock<IGuildChangePublisher>().Object, provider, NullLogger<GuildServer>.Instance);

        var loadTask = server.GetGuildIdAsync(guildId).AsTask();
        await enteredGetMemberNames.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Container must not be visible while LoadMemberNamesAsync is still in flight.
        Assert.That(await server.GetGuildIdByNameAsync("Alpha").ConfigureAwait(false), Is.EqualTo(0U));

        releaseGetMemberNames.SetResult();
        var runtimeId = await loadTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(runtimeId, Is.Not.EqualTo(0U));
        Assert.That(await server.GetGuildIdByNameAsync("Alpha").ConfigureAwait(false), Is.EqualTo(runtimeId));
        var members = await server.GetGuildListAsync(runtimeId).ConfigureAwait(false);
        Assert.That(members.Single().PlayerName, Is.EqualTo("MasterA"));
        Assert.That(masterId, Is.Not.EqualTo(Guid.Empty));
    }

    /// <summary>
    /// Verifies that if <see cref="IGuildServerContext.GetMemberNamesAsync"/> throws during startup,
    /// the guild context is disposed and no container is published.
    /// </summary>
    [Test]
    public async Task CreateGuildContainerDisposesContextWhenLoadMemberNamesThrowsAsync()
    {
        var baseProvider = new InMemoryPersistenceContextProvider();
        var (guildId, _) = await SeedGuildAsync(baseProvider, "Beta", "MasterB").ConfigureAwait(false);
        var createdContexts = new List<TrackingGuildContext>();

        var provider = new InterceptingGuildContextProvider(
            baseProvider,
            onGetMemberNames: (_, _) => ValueTask.FromException<IReadOnlyDictionary<Guid, string>>(
                new InvalidOperationException("Simulated member load failure.")),
            onContextCreated: createdContexts.Add);

        var server = new GuildServer(new Mock<IGuildChangePublisher>().Object, provider, NullLogger<GuildServer>.Instance);

        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await server.GetGuildIdAsync(guildId).ConfigureAwait(false));

        Assert.Multiple(() =>
        {
            Assert.That(createdContexts, Has.Count.EqualTo(1));
            Assert.That(createdContexts[0].IsDisposed, Is.True);
            Assert.That(server.GetGuildIdByNameAsync("Beta").Result, Is.EqualTo(0U));
        });
    }

    /// <summary>
    /// Verifies that allied guild containers are not published before their member names finish loading
    /// and that the initiating guild is not attached a second time during alliance loading.
    /// </summary>
    [Test]
    public async Task LoadAllianceMembersDefersPublicationAndDoesNotDuplicateInitiatorAsync()
    {
        var baseProvider = new InMemoryPersistenceContextProvider();
        var (masterGuildId, _) = await SeedGuildAsync(baseProvider, "MasterG", "MasterOne").ConfigureAwait(false);
        var (allyGuildId, _) = await SeedGuildAsync(baseProvider, "AllyG", "AllyOne", masterGuildId).ConfigureAwait(false);

        var allyLoadingStarted = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseAllyLoading = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var createdContexts = new List<TrackingGuildContext>();

        var provider = new InterceptingGuildContextProvider(
            baseProvider,
            onGetMemberNames: (id, ct) => id == allyGuildId ? WaitThenLoadAsync(baseProvider, id, allyLoadingStarted, releaseAllyLoading, ct) : null,
            onContextCreated: createdContexts.Add);

        var server = new GuildServer(new Mock<IGuildChangePublisher>().Object, provider, NullLogger<GuildServer>.Instance);

        var loadTask = server.GetGuildIdAsync(masterGuildId).AsTask();
        await allyLoadingStarted.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Neither the initiator nor the ally should be published before startup queries finish.
        var masterPendingId = await server.GetGuildIdByNameAsync("MasterG").ConfigureAwait(false);
        var allyPendingId = await server.GetGuildIdByNameAsync("AllyG").ConfigureAwait(false);
        Assert.Multiple(() =>
        {
            Assert.That(masterPendingId, Is.EqualTo(0U));
            Assert.That(allyPendingId, Is.EqualTo(0U));
        });

        releaseAllyLoading.SetResult();
        var masterRuntimeId = await loadTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var allyRuntimeId = await server.GetGuildIdByNameAsync("AllyG").ConfigureAwait(false);

        Assert.Multiple(() =>
        {
            Assert.That(masterRuntimeId, Is.Not.EqualTo(0U));
            Assert.That(allyRuntimeId, Is.Not.EqualTo(0U));
            Assert.That(createdContexts, Has.Count.EqualTo(2));
            Assert.That(createdContexts[1].AttachedObjects.OfType<DataModel.Entities.Guild>().Select(g => g.Id), Is.EqualTo(new[] { allyGuildId }));
        });
    }

    /// <summary>
    /// Verifies that <see cref="GuildServerInMemoryContext"/> honors cancelled tokens on all three methods.
    /// </summary>
    [Test]
    public void InMemoryContextCancelledTokenThrowsOperationCanceled()
    {
        var provider = new InMemoryPersistenceContextProvider();
        using var context = provider.CreateNewGuildContext();
        using var cts = new CancellationTokenSource();
        cts.Cancel();

        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await context.GuildWithNameExistsAsync("Any", cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await context.GetMemberNamesAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await context.GetAlliancesAsync(Guid.NewGuid(), cts.Token).ConfigureAwait(false));
    }

    private static async ValueTask<IReadOnlyDictionary<Guid, string>> WaitThenLoadAsync(
        InMemoryPersistenceContextProvider baseProvider,
        Guid guildId,
        TaskCompletionSource started,
        TaskCompletionSource release,
        CancellationToken cancellationToken)
    {
        started.TrySetResult();
        await release.Task.ConfigureAwait(false);
        using var readContext = baseProvider.CreateNewGuildContext();
        return await readContext.GetMemberNamesAsync(guildId, cancellationToken).ConfigureAwait(false);
    }

    private static async Task<(Guid GuildId, Guid MasterId)> SeedGuildAsync(
        InMemoryPersistenceContextProvider provider,
        string guildName,
        string masterName,
        Guid? allianceMasterGuildId = null)
    {
        using var context = provider.CreateNewContext();
        var masterCharacter = context.CreateNew<Character>();
        masterCharacter.Name = masterName;

        var guild = context.CreateNew<DataModel.Entities.Guild>();
        guild.Name = guildName;
        guild.Logo = new byte[16];

        var member = context.CreateNew<DataModel.Entities.GuildMember>(masterCharacter.Id);
        member.GuildId = guild.Id;
        member.Status = GuildPosition.GuildMaster;
        guild.Members.Add(member);

        if (allianceMasterGuildId is { } masterId)
        {
            var masterGuild = await context.GetByIdAsync<DataModel.Entities.Guild>(masterId).ConfigureAwait(false);
            guild.AllianceGuild = masterGuild;
            if (masterGuild is not null && masterGuild.AllianceGuild is null)
            {
                masterGuild.AllianceGuild = masterGuild;
            }
        }

        await context.SaveChangesAsync().ConfigureAwait(false);
        return (guild.Id, masterCharacter.Id);
    }
}

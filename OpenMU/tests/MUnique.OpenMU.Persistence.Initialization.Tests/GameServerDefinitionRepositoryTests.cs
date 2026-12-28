// <copyright file="GameServerDefinitionRepositoryTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Metadata;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// Deterministic unit tests for <see cref="GameServerDefinitionRepository"/> batch and fallback dependent loading.
/// </summary>
[TestFixture]
public class GameServerDefinitionRepositoryTests
{
    /// <summary>
    /// Verifies batched loading deduplicates IDs, ignores non-matching types,
    /// and switches <see cref="EntityDataContext.CurrentGameConfiguration"/> before each group's server config load.
    /// </summary>
    [Test]
    public async Task LoadDependentDataAsync_BatchRepository_DeduplicatesFiltersAndSwitchesGameConfigPerGroupAsync()
    {
        var gameConfigIdA = Guid.NewGuid();
        var gameConfigIdB = Guid.NewGuid();
        var missingGameConfigId = Guid.NewGuid();
        var serverConfigIdA1 = Guid.NewGuid();
        var serverConfigIdB1 = Guid.NewGuid();
        var wrongTypeServerConfigId = Guid.NewGuid();

        var gameConfigA = new GameConfiguration { Id = gameConfigIdA };
        var gameConfigB = new GameConfiguration { Id = gameConfigIdB };
        var serverConfigA1 = new GameServerConfiguration { Id = serverConfigIdA1 };
        var serverConfigB1 = new GameServerConfiguration { Id = serverConfigIdB1 };

        using var dbContext = new TestEntityDataContext();
        var observedGameConfigs = new List<GameConfiguration?>();

        var gameConfigRepo = new FakeBatchRepository(
            new Dictionary<Guid, object>
            {
                [gameConfigIdA] = gameConfigA,
                [gameConfigIdB] = gameConfigB,
                [missingGameConfigId] = new object(),
            });
        var serverConfigRepo = new FakeBatchRepository(
            new Dictionary<Guid, object>
            {
                [serverConfigIdA1] = serverConfigA1,
                [serverConfigIdB1] = serverConfigB1,
                [wrongTypeServerConfigId] = new object(),
            },
            () => observedGameConfigs.Add(dbContext.CurrentGameConfiguration));

        var provider = new FakeRepositoryProvider(gameConfigRepo, serverConfigRepo);
        var repository = new TestableGameServerDefinitionRepository(provider);

        var def1 = CreateDefinition(dbContext, gameConfigIdA, serverConfigIdA1);
        var def2 = CreateDefinition(dbContext, gameConfigIdA, serverConfigIdA1);
        var def3 = CreateDefinition(dbContext, gameConfigIdB, serverConfigIdB1);
        var def4 = CreateDefinition(dbContext, gameConfigIdB, wrongTypeServerConfigId);
        var def5 = CreateDefinition(dbContext, missingGameConfigId, null);

        await repository.InvokeLoadDependentDataAsync(
            new[] { def1, def2, def3, def4, def5 },
            dbContext,
            CancellationToken.None).ConfigureAwait(false);

        Assert.That(gameConfigRepo.BatchCalls, Has.Count.EqualTo(1));
        Assert.That(
            gameConfigRepo.BatchCalls[0],
            Is.EqualTo(new[] { gameConfigIdA, gameConfigIdB, missingGameConfigId }));

        Assert.That(serverConfigRepo.BatchCalls, Has.Count.EqualTo(2));
        Assert.That(serverConfigRepo.BatchCalls[0], Is.EqualTo(new[] { serverConfigIdA1 }));
        Assert.That(serverConfigRepo.BatchCalls[1], Is.EqualTo(new[] { serverConfigIdB1, wrongTypeServerConfigId }));
        Assert.That(observedGameConfigs, Is.EqualTo(new GameConfiguration?[] { gameConfigA, gameConfigB }));

        Assert.That(def1.RawGameConfiguration, Is.SameAs(gameConfigA));
        Assert.That(def2.RawGameConfiguration, Is.SameAs(gameConfigA));
        Assert.That(def3.RawGameConfiguration, Is.SameAs(gameConfigB));
        Assert.That(def4.RawGameConfiguration, Is.SameAs(gameConfigB));
        Assert.That(def5.RawGameConfiguration, Is.Null);

        Assert.That(def1.ServerConfiguration, Is.SameAs(serverConfigA1));
        Assert.That(def2.ServerConfiguration, Is.SameAs(serverConfigA1));
        Assert.That(def3.ServerConfiguration, Is.SameAs(serverConfigB1));
        Assert.That(def4.ServerConfiguration, Is.Null);
        Assert.That(def5.ServerConfiguration, Is.Null);
    }

    /// <summary>
    /// Verifies fallback single-item loading via <see cref="IRepository.GetByIdAsync"/> deduplicates IDs
    /// and ignores null or mismatched entity types.
    /// </summary>
    [Test]
    public async Task LoadDependentDataAsync_NonBatchRepository_FallsBackToGetByIdAndFiltersTypesAsync()
    {
        var gameConfigId = Guid.NewGuid();
        var serverConfigId = Guid.NewGuid();
        var wrongTypeId = Guid.NewGuid();

        var gameConfig = new GameConfiguration { Id = gameConfigId };
        var serverConfig = new GameServerConfiguration { Id = serverConfigId };

        using var dbContext = new TestEntityDataContext();
        var gameConfigRepo = new FakeSingleRepository(
            new Dictionary<Guid, object?>
            {
                [gameConfigId] = gameConfig,
            });
        var serverConfigRepo = new FakeSingleRepository(
            new Dictionary<Guid, object?>
            {
                [serverConfigId] = serverConfig,
                [wrongTypeId] = new object(),
            });

        var provider = new FakeRepositoryProvider(gameConfigRepo, serverConfigRepo);
        var repository = new TestableGameServerDefinitionRepository(provider);

        var def1 = CreateDefinition(dbContext, gameConfigId, serverConfigId);
        var def2 = CreateDefinition(dbContext, gameConfigId, serverConfigId);
        var def3 = CreateDefinition(dbContext, gameConfigId, wrongTypeId);

        await repository.InvokeLoadDependentDataAsync(
            new[] { def1, def2, def3 },
            dbContext,
            CancellationToken.None).ConfigureAwait(false);

        Assert.That(gameConfigRepo.RequestedIds, Is.EqualTo(new[] { gameConfigId }));
        Assert.That(serverConfigRepo.RequestedIds, Is.EqualTo(new[] { serverConfigId, wrongTypeId }));

        Assert.That(def1.RawGameConfiguration, Is.SameAs(gameConfig));
        Assert.That(def2.RawGameConfiguration, Is.SameAs(gameConfig));
        Assert.That(def1.ServerConfiguration, Is.SameAs(serverConfig));
        Assert.That(def2.ServerConfiguration, Is.SameAs(serverConfig));
        Assert.That(def3.ServerConfiguration, Is.Null);
    }

    /// <summary>
    /// Verifies that definitions with all-null foreign keys skip GameConfiguration repository resolution
    /// and issue zero repository queries.
    /// </summary>
    [Test]
    public async Task LoadDependentDataAsync_AllNullForeignKeys_SkipsRepositoryQueriesAsync()
    {
        using var dbContext = new TestEntityDataContext();
        var gameConfigRepo = new FakeBatchRepository(new Dictionary<Guid, object>());
        var serverConfigRepo = new FakeBatchRepository(new Dictionary<Guid, object>());

        var provider = new FakeRepositoryProvider(gameConfigRepo, serverConfigRepo);
        var repository = new TestableGameServerDefinitionRepository(provider);

        var def1 = CreateDefinition(dbContext, null, null);
        var def2 = CreateDefinition(dbContext, null, null);

        await repository.InvokeLoadDependentDataAsync(
            new[] { def1, def2 },
            dbContext,
            CancellationToken.None).ConfigureAwait(false);

        Assert.That(provider.RequestedTypes, Does.Not.Contain(typeof(GameConfiguration)));
        Assert.That(gameConfigRepo.BatchCalls, Is.Empty);
        Assert.That(serverConfigRepo.BatchCalls, Is.Empty);
        Assert.That(def1.RawGameConfiguration, Is.Null);
        Assert.That(def1.ServerConfiguration, Is.Null);
    }

    private static GameServerDefinition CreateDefinition(
        DbContext dbContext,
        Guid? gameConfigId,
        Guid? serverConfigId)
    {
        var definition = new GameServerDefinition
        {
            Id = Guid.NewGuid(),
            GameConfigurationId = gameConfigId,
            ServerConfigurationId = serverConfigId,
        };

        var entry = dbContext.Entry(definition);
        foreach (var collection in entry.Collections)
        {
            collection.IsLoaded = true;
        }

        return definition;
    }

    private sealed class TestEntityDataContext : EntityDataContext
    {
        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            optionsBuilder.UseNpgsql("Host=127.0.0.1;Database=unused;Username=unused;Password=unused");
        }
    }

    private sealed class TestableGameServerDefinitionRepository : GameServerDefinitionRepository
    {
        public TestableGameServerDefinitionRepository(IContextAwareRepositoryProvider repositoryProvider)
            : base(repositoryProvider, NullLoggerFactory.Instance)
        {
        }

        public ValueTask InvokeLoadDependentDataAsync(
            IEnumerable loadedObjects,
            DbContext currentContext,
            CancellationToken cancellationToken)
        {
            return this.LoadDependentDataAsync(loadedObjects, currentContext, cancellationToken);
        }
    }

    private sealed class FakeRepositoryProvider : IContextAwareRepositoryProvider
    {
        private readonly IRepository _gameConfigRepo;
        private readonly IRepository _serverConfigRepo;

        public FakeRepositoryProvider(IRepository gameConfigRepo, IRepository serverConfigRepo)
        {
            this._gameConfigRepo = gameConfigRepo;
            this._serverConfigRepo = serverConfigRepo;
        }

        public IContextStack ContextStack { get; } = new ContextStack();

        public List<Type> RequestedTypes { get; } = new();

        public IRepository<T>? GetRepository<T>()
            where T : class
            => this.GetRepository(typeof(T)) as IRepository<T>;

        public IRepository? GetRepository(Type objectType)
        {
            this.RequestedTypes.Add(objectType);
            if (objectType == typeof(GameConfiguration))
            {
                return this._gameConfigRepo;
            }

            if (objectType == typeof(GameServerConfiguration))
            {
                return this._serverConfigRepo;
            }

            return null;
        }

        public TRepository? GetRepository<T, TRepository>()
            where T : class
            where TRepository : IRepository
            => this.GetRepository(typeof(T)) is TRepository typed ? typed : default;
    }

    private sealed class FakeBatchRepository : IRepository, ILoadByProperty
    {
        private readonly IReadOnlyDictionary<Guid, object> _store;
        private readonly Action? _onGetByIds;

        public FakeBatchRepository(IReadOnlyDictionary<Guid, object> store, Action? onGetByIds = null)
        {
            this._store = store;
            this._onGetByIds = onGetByIds;
        }

        public List<IReadOnlyList<Guid>> BatchCalls { get; } = new();

        public ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsAsync(
            IReadOnlyCollection<Guid> ids,
            CancellationToken cancellationToken = default)
        {
            this._onGetByIds?.Invoke();
            this.BatchCalls.Add(ids.ToList());
            var result = new Dictionary<Guid, object>();
            foreach (var id in ids)
            {
                if (this._store.TryGetValue(id, out var value))
                {
                    result[id] = value;
                }
            }

            return ValueTask.FromResult<IReadOnlyDictionary<Guid, object>>(result);
        }

        public ValueTask<object?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
            => throw new InvalidOperationException("Batch repository should use GetByIdsAsync.");

        public ValueTask<bool> DeleteAsync(object obj) => throw new NotSupportedException();

        public ValueTask<bool> DeleteAsync(Guid id) => throw new NotSupportedException();

        public ValueTask<IEnumerable> GetAllAsync(CancellationToken cancellationToken = default)
            => throw new NotSupportedException();

        public ValueTask<IEnumerable> LoadByPropertyAsync(
            IProperty property,
            object propertyValue,
            CancellationToken cancellationToken = default)
            => throw new NotSupportedException();

        public ValueTask<IReadOnlyDictionary<Guid, IReadOnlyList<object>>> LoadByPropertyValuesAsync(
            IProperty property,
            IReadOnlyCollection<Guid> propertyValues,
            CancellationToken cancellationToken = default)
            => throw new NotSupportedException();
    }

    private sealed class FakeSingleRepository : IRepository
    {
        private readonly IReadOnlyDictionary<Guid, object?> _store;

        public FakeSingleRepository(IReadOnlyDictionary<Guid, object?> store)
        {
            this._store = store;
        }

        public List<Guid> RequestedIds { get; } = new();

        public ValueTask<object?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
        {
            this.RequestedIds.Add(id);
            return ValueTask.FromResult(this._store.TryGetValue(id, out var value) ? value : null);
        }

        public ValueTask<bool> DeleteAsync(object obj) => throw new NotSupportedException();

        public ValueTask<bool> DeleteAsync(Guid id) => throw new NotSupportedException();

        public ValueTask<IEnumerable> GetAllAsync(CancellationToken cancellationToken = default)
            => throw new NotSupportedException();
    }
}

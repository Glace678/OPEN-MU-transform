// <copyright file="BatchRepositoryLoadingTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections;
using System.Diagnostics;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Diagnostics;
using Microsoft.EntityFrameworkCore.Metadata;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using MUnique.OpenMU.Persistence.EntityFramework.Model;
using MUnique.OpenMU.Persistence.Json;
using MUnique.OpenMU.PlugIns;
using Npgsql;
using EfLetterHeader = MUnique.OpenMU.Persistence.EntityFramework.Model.LetterHeader;

/// <summary>
/// Contract and PostgreSQL 16 integration tests for OMU-07 batched repository loading and single-context deletion.
/// </summary>
[TestFixture]
[NonParallelizable]
public class BatchRepositoryLoadingTests
{
    private const string EnvVarName = "OPENMU_OMU07_TEST_PG";

    /// <summary>
    /// Verifies that <see cref="GenericRepositoryBase{T}.GetByIdsSequentialAsync"/> deduplicates IDs in
    /// first-seen order, skips <see cref="Guid.Empty"/>, omits missing rows, and short-circuits empty inputs.
    /// </summary>
    [Test]
    public async Task GetByIdsSequentialDeduplicatesSkipsEmptyAndOmitsMissingRowsAsync()
    {
        var repoProvider = new TestCachingRepositoryProvider(NullLoggerFactory.Instance);
        var id1 = Guid.NewGuid();
        var id2 = Guid.NewGuid();
        var missingId = Guid.NewGuid();
        var entity1 = new GameClientDefinition { Id = id1, Description = "Client-1" };
        var entity2 = new GameClientDefinition { Id = id2, Description = "Client-2" };

        var entities = new Dictionary<Guid, GameClientDefinition>
        {
            [id1] = entity1,
            [id2] = entity2,
        };

        var repo = new SequentialFallbackStubRepository<GameClientDefinition>(
            repoProvider,
            NullLoggerFactory.Instance,
            (id, _) => ValueTask.FromResult(entities.GetValueOrDefault(id)));

        var emptyResult = await repo.GetByIdsAsync(Array.Empty<Guid>());
        var onlyEmptyGuidResult = await repo.GetByIdsAsync([Guid.Empty, Guid.Empty]);

        Assert.That(emptyResult, Is.Empty);
        Assert.That(onlyEmptyGuidResult, Is.Empty);
        Assert.That(repo.RequestedIds, Is.Empty);

        var result = await repo.GetByIdsAsync([Guid.Empty, id1, missingId, id1, id2, Guid.Empty, id2, missingId]);

        Assert.That(repo.RequestedIds, Is.EqualTo(new[] { id1, missingId, id2 }));
        Assert.That(result.Count, Is.EqualTo(2));
        Assert.That(result[id1], Is.SameAs(entity1));
        Assert.That(result[id2], Is.SameAs(entity2));
        Assert.That(result.ContainsKey(missingId), Is.False);
    }

    /// <summary>
    /// Verifies that <see cref="GenericRepositoryBase{T}.GetByIdsSequentialAsync"/> propagates exceptions
    /// and cancellation from <see cref="GenericRepositoryBase{T}.GetByIdAsync"/> without swallowing them.
    /// </summary>
    [Test]
    public void GetByIdsSequentialPropagatesExceptionsAndCancellation()
    {
        var repoProvider = new TestCachingRepositoryProvider(NullLoggerFactory.Instance);
        var id1 = Guid.NewGuid();
        var id2 = Guid.NewGuid();
        var id3 = Guid.NewGuid();

        var throwingRepo = new SequentialFallbackStubRepository<GameClientDefinition>(
            repoProvider,
            NullLoggerFactory.Instance,
            (id, _) => id == id2
                ? throw new InvalidOperationException("boom")
                : ValueTask.FromResult<GameClientDefinition?>(new GameClientDefinition { Id = id }));

        var ex = Assert.ThrowsAsync<InvalidOperationException>(
            async () => await throwingRepo.GetByIdsAsync([id1, id2, id3]));
        Assert.That(ex?.Message, Is.EqualTo("boom"));
        Assert.That(throwingRepo.RequestedIds, Is.EqualTo(new[] { id1, id2 }));

        using var cts = new CancellationTokenSource();
        cts.Cancel();

        var cancelingRepo = new SequentialFallbackStubRepository<GameClientDefinition>(
            repoProvider,
            NullLoggerFactory.Instance,
            (_, ct) =>
            {
                ct.ThrowIfCancellationRequested();
                return ValueTask.FromResult<GameClientDefinition?>(null);
            });

        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await cancelingRepo.GetByIdsAsync([id1, id2], cts.Token));
        Assert.That(cancelingRepo.RequestedIds, Is.EqualTo(new[] { id1 }));
    }

    /// <summary>
    /// Verifies that JSON repositories delegating to <see cref="GenericRepositoryBase{T}.GetByIdsSequentialAsync"/>
    /// return an empty dictionary without touching a database context when given empty or <see cref="Guid.Empty"/> inputs.
    /// </summary>
    [Test]
    public async Task JsonRepositoriesGetByIdsShortCircuitEmptyInputsAsync()
    {
        var repoProvider = new TestCachingRepositoryProvider(NullLoggerFactory.Instance);
        var accountRepo = new AccountRepository(repoProvider, NullLoggerFactory.Instance);
        var configRepo = new GameConfigurationRepository(repoProvider, NullLoggerFactory.Instance, null);
        var cachingConfigRepo = new CachingGameConfigurationRepository(repoProvider, NullLoggerFactory.Instance);

        Guid[] emptyInputs = [Guid.Empty, Guid.Empty];

        Assert.That(await accountRepo.GetByIdsAsync(Array.Empty<Guid>()), Is.Empty);
        Assert.That(await accountRepo.GetByIdsAsync(emptyInputs), Is.Empty);
        Assert.That(await configRepo.GetByIdsAsync(Array.Empty<Guid>()), Is.Empty);
        Assert.That(await configRepo.GetByIdsAsync(emptyInputs), Is.Empty);
        Assert.That(await cachingConfigRepo.GetByIdsAsync(Array.Empty<Guid>()), Is.Empty);
        Assert.That(await cachingConfigRepo.GetByIdsAsync(emptyInputs), Is.Empty);
    }

    /// <summary>
    /// Verifies that <see cref="GenericRepositoryBase{T}.DeleteAsync(Guid)"/> opens a single context
    /// and does not hydrate dependent graphs.
    /// </summary>
    [Test]
    public async Task DeleteByIdUsesSingleContextWithoutHydratingDependentsAsync()
    {
        var connectionString = Environment.GetEnvironmentVariable(EnvVarName);
        if (string.IsNullOrWhiteSpace(connectionString))
        {
            Assert.Ignore($"Set {EnvVarName} to a disposable PostgreSQL 16 database to run this test.");
            return;
        }

        await EnsureInitializedDatabaseAsync(connectionString);

        var provider = new PersistenceContextProvider(NullLoggerFactory.Instance, null);
        Guid clientId;
        using (var setupContext = provider.CreateNewContext())
        {
            var client = setupContext.CreateNew<MUnique.OpenMU.DataModel.Configuration.GameClientDefinition>();
            client.Description = "OMU07-Delete-Target";
            client.Season = 6;
            client.Episode = 3;
            await setupContext.SaveChangesAsync();
            clientId = ((IIdentifiable)client).Id;
        }

        var repoProvider = new TestCachingRepositoryProvider(NullLoggerFactory.Instance);
        var spyRepo = new SpyCachingRepository<GameClientDefinition>(repoProvider, NullLoggerFactory.Instance);

        using var counter = new EfSqlCommandCounter();
        var deleted = await spyRepo.DeleteAsync(clientId);

        Assert.That(deleted, Is.True);
        Assert.That(spyRepo.GetContextCallCount, Is.EqualTo(1), "DeleteAsync(Guid) must open only one context.");
        Assert.That(spyRepo.LoadDependentCalls, Is.EqualTo(0), "DeleteAsync(Guid) must not hydrate dependent graphs.");
        Assert.That(counter.Count, Is.EqualTo(2), "Expected 1 PK lookup SELECT + 1 DELETE statement.");

        var missingDelete = await spyRepo.DeleteAsync(clientId);
        Assert.That(missingDelete, Is.False);
    }

    /// <summary>
    /// Verifies batched loading, chunking (> 1,000 IDs), graph equivalence, SQL command counts,
    /// and >= 5 A/B benchmark runs on PostgreSQL 16.
    /// </summary>
    [Test]
    public async Task PostgreSqlBatchedLoadingReducesQueriesAndLatencyAsync()
    {
        var connectionString = Environment.GetEnvironmentVariable(EnvVarName);
        if (string.IsNullOrWhiteSpace(connectionString))
        {
            Assert.Ignore($"Set {EnvVarName} to a disposable PostgreSQL 16 database to run this test.");
            return;
        }

        await EnsureInitializedDatabaseAsync(connectionString);
        var letterHeaderId = await EnsureSyntheticLetterAsync(connectionString);

        await VerifyGameServerDefinitionBatchAsync();
        await VerifyLetterBodyBatchAsync(letterHeaderId);
        await VerifyChunkingOverThousandIdsAsync();
    }

    private static async Task<Guid> GetFirstCharacterIdAsync(string connectionString)
    {
        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync();
        await using var cmd = new NpgsqlCommand("""select "Id" from data."Character" limit 1""", conn);
        return (Guid)(await cmd.ExecuteScalarAsync())!;
    }

    private static async Task EnsureInitializedDatabaseAsync(string connectionString)
    {
        if (!ConnectionConfigurator.IsInitialized)
        {
            ConnectionConfigurator.Initialize(new LocalConnectionProvider(connectionString));
            JsonConverterRegistry.RegisterConverter(new LocalizedStringJsonConverter());
            JsonConverterRegistry.RegisterConverter(new BinaryAsHexJsonConverter());
        }

        await using var conn = new NpgsqlConnection(connectionString);
        await conn.OpenAsync();
        await using var cmd = new NpgsqlCommand(
            "select count(*) from pg_catalog.pg_tables where schemaname = 'config' and tablename = 'GameServerDefinition'",
            conn);
        var exists = Convert.ToInt64(await cmd.ExecuteScalarAsync()) > 0;
        if (exists)
        {
            return;
        }

        var provider = new PersistenceContextProvider(NullLoggerFactory.Instance, null);
        using (await provider.ReCreateDatabaseAsync(dropExistingDatabase: false))
        {
            await new VersionSeasonSix.DataInitialization(provider, NullLoggerFactory.Instance)
                .CreateInitialDataAsync(5, true);
        }
    }

    private static async Task<Guid> EnsureSyntheticLetterAsync(string connectionString)
    {
        var provider = new PersistenceContextProvider(NullLoggerFactory.Instance, null);
        using var configContext = provider.CreateNewConfigurationContext();
        var gameConfig = (await configContext.GetAsync<MUnique.OpenMU.DataModel.Configuration.GameConfiguration>()).First();

        using var checkContext = provider.CreateNewPlayerContext(gameConfig);
        var existingHeaders = (await checkContext.GetAsync<MUnique.OpenMU.Interfaces.LetterHeader>()).ToList();
        var existing = existingHeaders.FirstOrDefault(h => h.Subject == "OMU07-BENCH-LETTER");
        if (existing is not null)
        {
            return existing.Id;
        }

        var charClass = gameConfig.CharacterClasses.First();
        var itemDefs = gameConfig.Items.Take(10).ToList();
        var optionTypes = gameConfig.ItemOptionTypes.Take(3).ToList();

        var header = checkContext.CreateNew<MUnique.OpenMU.Interfaces.LetterHeader>();
        header.Subject = "OMU07-BENCH-LETTER";
        header.SenderName = "BenchSender";
        header.ReceiverName = "BenchReceiver";
        header.LetterDate = DateTime.UtcNow;
        if (header is MUnique.OpenMU.Persistence.EntityFramework.Model.LetterHeader efHeader)
        {
            var receiverId = await GetFirstCharacterIdAsync(connectionString);
            efHeader.ReceiverId = receiverId;
        }

        var appearance = checkContext.CreateNew<MUnique.OpenMU.DataModel.Entities.AppearanceData>();
        appearance.CharacterClass = charClass;
        for (int i = 0; i < itemDefs.Count; i++)
        {
            var equipped = checkContext.CreateNew<MUnique.OpenMU.DataModel.Entities.ItemAppearance>();
            equipped.Definition = itemDefs[i];
            equipped.ItemSlot = (byte)i;
            equipped.Level = (byte)(i % 13);
            foreach (var opt in optionTypes)
            {
                equipped.VisibleOptions.Add(opt);
            }

            appearance.EquippedItems.Add(equipped);
        }

        var body = checkContext.CreateNew<MUnique.OpenMU.DataModel.Entities.LetterBody>();
        body.Header = header;
        body.SenderAppearance = appearance;
        body.Message = "OMU-07 benchmark payload";

        await checkContext.SaveChangesAsync();
        return header.Id;
    }

    private static async Task VerifyGameServerDefinitionBatchAsync()
    {
        var batchedCounts = new List<int>();
        var baselineCounts = new List<int>();
        var batchedMs = new List<double>();
        var baselineMs = new List<double>();
        var batchedBytes = new List<long>();
        var baselineBytes = new List<long>();

        var batchedSnapshot = await RunGameServerDefinitionLoadAsync(useBaseline: false);
        var baselineSnapshot = await RunGameServerDefinitionLoadAsync(useBaseline: true);
        TestContext.Progress.WriteLine($"[GSD Snapshot] Baseline SQL ({baselineSnapshot.SqlCount}): {string.Join(" | ", baselineSnapshot.Commands)}");
        TestContext.Progress.WriteLine($"[GSD Snapshot] Batched  SQL ({batchedSnapshot.SqlCount}): {string.Join(" | ", batchedSnapshot.Commands)}");
        Assert.That(batchedSnapshot.Summary, Is.EqualTo(baselineSnapshot.Summary));

        for (int run = 0; run < 7; run++)
        {
            var baseResult = await RunGameServerDefinitionLoadAsync(useBaseline: true);
            baselineCounts.Add(baseResult.SqlCount);
            baselineMs.Add(baseResult.ElapsedMs);
            baselineBytes.Add(baseResult.AllocatedBytes);

            var batchResult = await RunGameServerDefinitionLoadAsync(useBaseline: false);
            batchedCounts.Add(batchResult.SqlCount);
            batchedMs.Add(batchResult.ElapsedMs);
            batchedBytes.Add(batchResult.AllocatedBytes);
        }

        ReportMetrics("GetAllAsync<GameServerDefinition> (N=5)", baselineCounts, batchedCounts, baselineMs, batchedMs, baselineBytes, batchedBytes);
        Assert.That(batchedCounts.Min(), Is.LessThan(baselineCounts.Min()),
            "Batched GameServerDefinition load must issue fewer SQL commands than N+1 baseline.");
    }

    private static async Task VerifyLetterBodyBatchAsync(Guid letterHeaderId)
    {
        var batchedCounts = new List<int>();
        var baselineCounts = new List<int>();
        var batchedMs = new List<double>();
        var baselineMs = new List<double>();
        var batchedBytes = new List<long>();
        var baselineBytes = new List<long>();

        var batchedSnapshot = await RunLetterBodyLoadAsync(letterHeaderId, useBaseline: false);
        var baselineSnapshot = await RunLetterBodyLoadAsync(letterHeaderId, useBaseline: true);
        TestContext.Progress.WriteLine($"[Letter Snapshot] Baseline SQL ({baselineSnapshot.SqlCount})");
        TestContext.Progress.WriteLine($"[Letter Snapshot] Batched  SQL ({batchedSnapshot.SqlCount})");
        Assert.That(batchedSnapshot.Summary, Is.EqualTo(baselineSnapshot.Summary));

        for (int run = 0; run < 7; run++)
        {
            var baseResult = await RunLetterBodyLoadAsync(letterHeaderId, useBaseline: true);
            baselineCounts.Add(baseResult.SqlCount);
            baselineMs.Add(baseResult.ElapsedMs);
            baselineBytes.Add(baseResult.AllocatedBytes);

            var batchResult = await RunLetterBodyLoadAsync(letterHeaderId, useBaseline: false);
            batchedCounts.Add(batchResult.SqlCount);
            batchedMs.Add(batchResult.ElapsedMs);
            batchedBytes.Add(batchResult.AllocatedBytes);
        }

        ReportMetrics("LetterBodyRepository.GetBodyByHeaderIdAsync (10 items)", baselineCounts, batchedCounts, baselineMs, batchedMs, baselineBytes, batchedBytes);
        Assert.That(batchedCounts.Min(), Is.LessThan(baselineCounts.Min()),
            "Batched LetterBody load must issue fewer SQL commands than N+1 baseline.");
    }

    private static async Task VerifyChunkingOverThousandIdsAsync()
    {
        var repoProvider = new TestCachingRepositoryProvider(NullLoggerFactory.Instance);
        var repo = new CachingGenericRepository<GameClientDefinition>(repoProvider, NullLoggerFactory.Instance);
        var ids = Enumerable.Range(0, 1050).Select(_ => Guid.NewGuid()).ToList();

        using var counter = new EfSqlCommandCounter();
        var loaded = await repo.GetByIdsAsync(ids);

        Assert.That(loaded.Count, Is.EqualTo(0));
        Assert.That(counter.Count, Is.EqualTo(2), "1,050 distinct IDs must execute exactly 2 chunks of <= 1,000 IDs.");
    }

    private static async Task<RunMeasurement> RunGameServerDefinitionLoadAsync(bool useBaseline)
    {
        CachingRepositoryProvider repoProvider = useBaseline
            ? new BaselineNPlusOneRepositoryProvider(NullLoggerFactory.Instance)
            : new TestCachingRepositoryProvider(NullLoggerFactory.Instance);

        using var dbContext = new EntityDataContext();
        using var efContext = new CachingEntityFrameworkContext(
            dbContext, repoProvider, false, null, NullLogger<CachingEntityFrameworkContext>.Instance);
        using var scope = repoProvider.ContextStack.UseContext(efContext);

        // Warm GameConfiguration cache identically for both A and B so SQL counts measure graph loading.
        var configRepo = repoProvider.GetRepository<GameConfiguration>()!;
        var configs = (await configRepo.GetAllAsync()).ToList();
        dbContext.CurrentGameConfiguration = configs.First();
        repoProvider.EnsureCachesForCurrentGameConfiguration();

        using var counter = new EfSqlCommandCounter();
        var allocBefore = GC.GetTotalAllocatedBytes(precise: false);
        var sw = Stopwatch.StartNew();

        var repo = repoProvider.GetRepository<GameServerDefinition>()!;
        var defs = (await repo.GetAllAsync()).OrderBy(d => d.ServerID).ToList();

        sw.Stop();
        var allocAfter = GC.GetTotalAllocatedBytes(precise: false);

        var summary = string.Join("|", defs.Select(d =>
            $"{d.ServerID}:{d.RawEndpoints.Count}:{d.RawEndpoints.Count(e => e.RawClient != null)}:{d.RawGameConfiguration != null}:{d.RawServerConfiguration?.Maps.Count ?? -1}"));
        return new RunMeasurement(counter.Count, sw.Elapsed.TotalMilliseconds, allocAfter - allocBefore, summary, counter.Commands);
    }

    private static async Task<RunMeasurement> RunLetterBodyLoadAsync(Guid headerId, bool useBaseline)
    {
        CachingRepositoryProvider repoProvider = useBaseline
            ? new BaselineNPlusOneRepositoryProvider(NullLoggerFactory.Instance)
            : new TestCachingRepositoryProvider(NullLoggerFactory.Instance);

        using var dbContext = new EntityDataContext();
        using var efContext = new CachingEntityFrameworkContext(
            dbContext, repoProvider, false, null, NullLogger<CachingEntityFrameworkContext>.Instance);
        using var scope = repoProvider.ContextStack.UseContext(efContext);

        var configRepo = repoProvider.GetRepository<GameConfiguration>()!;
        var configs = (await configRepo.GetAllAsync()).ToList();
        dbContext.CurrentGameConfiguration = configs.First();
        repoProvider.EnsureCachesForCurrentGameConfiguration();

        using var counter = new EfSqlCommandCounter();
        var allocBefore = GC.GetTotalAllocatedBytes(precise: false);
        var sw = Stopwatch.StartNew();

        var repo = (LetterBodyRepository)repoProvider.GetRepository(typeof(LetterBody))!;
        var body = await repo.GetBodyByHeaderIdAsync(headerId);

        sw.Stop();
        var allocAfter = GC.GetTotalAllocatedBytes(precise: false);

        Assert.That(body, Is.Not.Null);
        var items = body!.RawSenderAppearance?.RawEquippedItems.OrderBy(i => i.ItemSlot).ToList() ?? [];
        var summary = $"{body.Message}:{body.RawHeader?.Subject}:{body.RawSenderAppearance?.RawCharacterClass?.Name}:{items.Count}:{items.Sum(i => i.VisibleOptions.Count)}";
        return new RunMeasurement(counter.Count, sw.Elapsed.TotalMilliseconds, allocAfter - allocBefore, summary, counter.Commands);
    }

    private static void ReportMetrics(
        string label,
        List<int> baseSql,
        List<int> batchSql,
        List<double> baseMs,
        List<double> batchMs,
        List<long> baseBytes,
        List<long> batchBytes)
    {
        TestContext.Progress.WriteLine($"=== {label} (7 A/B runs) ===");
        TestContext.Progress.WriteLine(
            $"  Baseline: SQL={baseSql[0]}, p50={Percentile(baseMs, 50):F3}ms, p95={Percentile(baseMs, 95):F3}ms, p99={Percentile(baseMs, 99):F3}ms, alloc={baseBytes.Average() / 1024.0:F1}KB");
        TestContext.Progress.WriteLine(
            $"  Batched : SQL={batchSql[0]}, p50={Percentile(batchMs, 50):F3}ms, p95={Percentile(batchMs, 95):F3}ms, p99={Percentile(batchMs, 99):F3}ms, alloc={batchBytes.Average() / 1024.0:F1}KB");
    }

    private static double Percentile(List<double> values, double percentile)
    {
        var sorted = values.OrderBy(v => v).ToArray();
        var index = (int)Math.Ceiling(percentile / 100.0 * sorted.Length) - 1;
        return sorted[Math.Clamp(index, 0, sorted.Length - 1)];
    }

    private readonly record struct RunMeasurement(int SqlCount, double ElapsedMs, long AllocatedBytes, string Summary, IReadOnlyList<string> Commands);

    private sealed class LocalConnectionProvider(string connectionString) : IDatabaseConnectionSettingProvider
    {
        public Task? Initialization => null;

        public Task InitializeAsync(CancellationToken cancellationToken) => Task.CompletedTask;

        public ConnectionSetting GetConnectionSetting<TContextType>()
            where TContextType : DbContext
            => this.GetConnectionSetting(typeof(TContextType));

        public ConnectionSetting GetConnectionSetting(Type contextType) => new()
        {
            ContextTypeName = contextType.FullName,
            ConnectionString = connectionString,
        };
    }

    private sealed class TestCachingRepositoryProvider : CachingRepositoryProvider, ICacheAwareRepositoryProvider
    {
        public TestCachingRepositoryProvider(Microsoft.Extensions.Logging.ILoggerFactory loggerFactory)
            : this(loggerFactory, new ForwardingParentProvider(new ContextStack()))
        {
        }

        private TestCachingRepositoryProvider(
            Microsoft.Extensions.Logging.ILoggerFactory loggerFactory,
            ForwardingParentProvider parent)
            : base(loggerFactory, parent)
        {
            parent.Target = this;
        }

        public void ResetCache()
        {
        }

        public ValueTask UpdateCachedInstanceAsync(object changedInstance) => ValueTask.CompletedTask;

        protected override void Initialize()
        {
            base.Initialize();
            this.RegisterRepository(new LetterBodyRepository(this, this.LoggerFactory));
            this.RegisterRepository(new CachingGenericRepository<EfLetterHeader>(this, this.LoggerFactory));
            this.RegisterRepository(new CachingGenericRepository<AppearanceData>(this, this.LoggerFactory));
            this.RegisterRepository(new CachingGenericRepository<ItemAppearance>(this, this.LoggerFactory));
            this.RegisterRepository(new CachingGenericRepository<ItemAppearanceItemOptionType>(this, this.LoggerFactory));
            this.RegisterRepository(new CachingGenericRepository<GameServerConfigurationGameMapDefinition>(this, this.LoggerFactory));
        }
    }

    private sealed class BaselineNPlusOneRepositoryProvider : CachingRepositoryProvider, ICacheAwareRepositoryProvider
    {
        public BaselineNPlusOneRepositoryProvider(Microsoft.Extensions.Logging.ILoggerFactory loggerFactory)
            : this(loggerFactory, new ForwardingParentProvider(new ContextStack()))
        {
        }

        private BaselineNPlusOneRepositoryProvider(
            Microsoft.Extensions.Logging.ILoggerFactory loggerFactory,
            ForwardingParentProvider parent)
            : base(loggerFactory, parent)
        {
            parent.Target = this;
        }

        public void ResetCache()
        {
        }

        public ValueTask UpdateCachedInstanceAsync(object changedInstance) => ValueTask.CompletedTask;

        protected override void Initialize()
        {
            base.Initialize();
            this.ReplaceRepo(typeof(GameServerDefinition), new BaselineGameServerDefinitionRepository(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(GameServerConfiguration), new BaselineGenericRepository<GameServerConfiguration>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(GameClientDefinition), new BaselineGenericRepository<GameClientDefinition>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(GameServerEndpoint), new BaselineGenericRepository<GameServerEndpoint>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(GameServerConfigurationGameMapDefinition), new BaselineGenericRepository<GameServerConfigurationGameMapDefinition>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(LetterBody), new BaselineLetterBodyRepository(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(EfLetterHeader), new BaselineGenericRepository<EfLetterHeader>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(AppearanceData), new BaselineGenericRepository<AppearanceData>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(ItemAppearance), new BaselineGenericRepository<ItemAppearance>(this, this.LoggerFactory));
            this.ReplaceRepo(typeof(ItemAppearanceItemOptionType), new BaselineGenericRepository<ItemAppearanceItemOptionType>(this, this.LoggerFactory));
        }

        private void ReplaceRepo(Type modelType, IRepository repository)
        {
            this.Repositories[modelType] = repository;
            if (modelType.BaseType is { } baseType && baseType != typeof(object))
            {
                this.Repositories[baseType] = repository;
            }
        }

        protected override IRepository CreateGenericRepository(Type entityType, IContextAwareRepositoryProvider repositoryProvider)
        {
            var repoType = typeof(BaselineGenericRepository<>).MakeGenericType(entityType);
            return (IRepository)Activator.CreateInstance(repoType, this, this.LoggerFactory)!;
        }
    }

    private sealed class ForwardingParentProvider(IContextStack contextStack) : IContextAwareRepositoryProvider
    {
        public IContextAwareRepositoryProvider? Target { get; set; }

        public IContextStack ContextStack { get; } = contextStack;

        public IRepository<T>? GetRepository<T>()
            where T : class
            => this.Target?.GetRepository<T>();

        public IRepository? GetRepository(Type objectType)
            => this.Target?.GetRepository(objectType);

        public TRepository? GetRepository<T, TRepository>()
            where T : class
            where TRepository : IRepository
            => this.Target is not null ? this.Target.GetRepository<T, TRepository>() : default;
    }

    private sealed class BaselineGenericRepository<T> : CachingGenericRepository<T>
        where T : class
    {
        public BaselineGenericRepository(IContextAwareRepositoryProvider repositoryProvider, Microsoft.Extensions.Logging.ILoggerFactory loggerFactory)
            : base(repositoryProvider, loggerFactory)
        {
        }

        protected override async ValueTask LoadDependentDataAsync(
            IEnumerable loadedObjects,
            DbContext currentContext,
            CancellationToken cancellationToken)
        {
            foreach (var obj in loadedObjects)
            {
                await this.LoadDependentDataAsync(obj, currentContext, cancellationToken).ConfigureAwait(false);
            }
        }
    }

    private sealed class BaselineLetterBodyRepository : LetterBodyRepository
    {
        public BaselineLetterBodyRepository(IContextAwareRepositoryProvider repositoryProvider, Microsoft.Extensions.Logging.ILoggerFactory loggerFactory)
            : base(repositoryProvider, loggerFactory)
        {
        }

        protected override async ValueTask LoadDependentDataAsync(
            IEnumerable loadedObjects,
            DbContext currentContext,
            CancellationToken cancellationToken)
        {
            foreach (var obj in loadedObjects)
            {
                await this.LoadDependentDataAsync(obj, currentContext, cancellationToken).ConfigureAwait(false);
            }
        }
    }

    private sealed class BaselineGameServerDefinitionRepository : CachingGenericRepository<GameServerDefinition>
    {
        public BaselineGameServerDefinitionRepository(IContextAwareRepositoryProvider repositoryProvider, Microsoft.Extensions.Logging.ILoggerFactory loggerFactory)
            : base(repositoryProvider, loggerFactory)
        {
        }

        protected override async ValueTask LoadDependentDataAsync(
            IEnumerable loadedObjects,
            DbContext currentContext,
            CancellationToken cancellationToken)
        {
            foreach (var obj in loadedObjects)
            {
                await this.LoadDependentDataAsync(obj, currentContext, cancellationToken).ConfigureAwait(false);
            }
        }

        protected override async ValueTask LoadDependentDataAsync(
            object obj,
            DbContext currentContext,
            CancellationToken cancellationToken)
        {
            if (obj is not GameServerDefinition definition)
            {
                return;
            }

            var entityEntry = currentContext.Entry(obj);
            foreach (var collection in entityEntry.Collections.Where(c => !c.IsLoaded && c.Metadata is INavigation))
            {
                await this.LoadCollectionAsync(entityEntry, (INavigation)collection.Metadata, currentContext, cancellationToken)
                    .ConfigureAwait(false);
                collection.IsLoaded = true;
            }

            if (definition.GameConfigurationId.HasValue)
            {
                definition.RawGameConfiguration = await this.RepositoryProvider.GetRepository<GameConfiguration>()!
                    .GetByIdAsync(definition.GameConfigurationId.Value, cancellationToken).ConfigureAwait(false);
                if (currentContext is EntityDataContext context)
                {
                    context.CurrentGameConfiguration = definition.RawGameConfiguration;
                }
            }

            if (definition.ServerConfigurationId.HasValue)
            {
                definition.ServerConfiguration = await this.RepositoryProvider.GetRepository<GameServerConfiguration>()!
                    .GetByIdAsync(definition.ServerConfigurationId.Value, cancellationToken).ConfigureAwait(false);
            }
        }
    }

    private sealed class SequentialFallbackStubRepository<T> : CachingGenericRepository<T>
        where T : class
    {
        private readonly Func<Guid, CancellationToken, ValueTask<T?>> _loadById;

        public SequentialFallbackStubRepository(
            IContextAwareRepositoryProvider repositoryProvider,
            Microsoft.Extensions.Logging.ILoggerFactory loggerFactory,
            Func<Guid, CancellationToken, ValueTask<T?>> loadById)
            : base(repositoryProvider, loggerFactory)
        {
            this._loadById = loadById;
        }

        public List<Guid> RequestedIds { get; } = new();

        public override ValueTask<T?> GetByIdAsync(Guid id, CancellationToken cancellationToken = default)
        {
            this.RequestedIds.Add(id);
            return this._loadById(id, cancellationToken);
        }

        public override ValueTask<IReadOnlyDictionary<Guid, object>> GetByIdsAsync(
            IReadOnlyCollection<Guid> ids,
            CancellationToken cancellationToken = default)
        {
            return this.GetByIdsSequentialAsync(ids, cancellationToken);
        }
    }

    private sealed class SpyCachingRepository<T> : CachingGenericRepository<T>
        where T : class
    {
        public SpyCachingRepository(IContextAwareRepositoryProvider repositoryProvider, Microsoft.Extensions.Logging.ILoggerFactory loggerFactory)
            : base(repositoryProvider, loggerFactory)
        {
        }

        public int GetContextCallCount { get; private set; }

        public int LoadDependentCalls { get; private set; }

        protected override EntityFrameworkContextBase GetContext()
        {
            this.GetContextCallCount++;
            return base.GetContext();
        }

        protected override ValueTask LoadDependentDataAsync(object obj, DbContext currentContext, CancellationToken cancellationToken)
        {
            this.LoadDependentCalls++;
            return base.LoadDependentDataAsync(obj, currentContext, cancellationToken);
        }

        protected override ValueTask LoadDependentDataAsync(IEnumerable loadedObjects, DbContext currentContext, CancellationToken cancellationToken)
        {
            this.LoadDependentCalls++;
            return base.LoadDependentDataAsync(loadedObjects, currentContext, cancellationToken);
        }
    }

    private sealed class EfSqlCommandCounter : IDisposable, IObserver<DiagnosticListener>, IObserver<KeyValuePair<string, object?>>
    {
        private readonly IDisposable _allListenersSubscription;
        private readonly List<IDisposable> _efSubscriptions = new();

        public EfSqlCommandCounter()
        {
            this._allListenersSubscription = DiagnosticListener.AllListeners.Subscribe(this);
        }

        public int Count { get; private set; }

        public List<string> Commands { get; } = new();

        public void OnCompleted()
        {
        }

        public void OnError(Exception error)
        {
        }

        public void OnNext(DiagnosticListener listener)
        {
            if (listener.Name == DbLoggerCategory.Name)
            {
                this._efSubscriptions.Add(listener.Subscribe(this));
            }
        }

        public void OnNext(KeyValuePair<string, object?> value)
        {
            if (value.Key == RelationalEventId.CommandExecuting.Name)
            {
                this.Count++;
                if (value.Value is CommandEventData cmdData)
                {
                    var text = cmdData.Command.CommandText.Replace('\n', ' ').Replace('\r', ' ');
                    this.Commands.Add(text.Length > 100 ? text[..100] : text);
                }
            }
        }

        public void Dispose()
        {
            foreach (var sub in this._efSubscriptions)
            {
                sub.Dispose();
            }

            this._allListenersSubscription.Dispose();
        }
    }
}

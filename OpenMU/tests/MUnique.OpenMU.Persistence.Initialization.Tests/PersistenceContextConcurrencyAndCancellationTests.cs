// <copyright file="PersistenceContextConcurrencyAndCancellationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Data;
using System.Data.Common;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Diagnostics;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Model;
using MUnique.OpenMU.Persistence.InMemory;
using Npgsql;

/// <summary>
/// Regression tests for OMU-07: ReceiverId projection, retry-backoff lock release,
/// synchronized HasChanges and GetDefaultGameConfigurationIdAsync, and CancellationToken propagation.
/// </summary>
[TestFixture]
[NonParallelizable]
public class PersistenceContextConcurrencyAndCancellationTests
{
    private sealed class CounterRow
    {
        public int Id { get; set; }

        public int Value { get; set; }

        public int Version { get; set; }
    }

    private sealed class CounterDbContext(DbContextOptions<CounterDbContext> options) : DbContext(options)
    {
        protected override void OnModelCreating(ModelBuilder modelBuilder)
        {
            modelBuilder.Entity<CounterRow>(entity =>
            {
                entity.ToTable("omu07_counter");
                entity.HasKey(row => row.Id);
                entity.Property(row => row.Id).ValueGeneratedNever();
                entity.Property(row => row.Version).IsConcurrencyToken();
            });
        }
    }

    private sealed class RetryTriggeringDbContext : DbContext
    {
        private readonly Action _onFirstSaveFailed;
        private int _attempts;

        public RetryTriggeringDbContext(Action onFirstSaveFailed)
            : base(new DbContextOptionsBuilder<RetryTriggeringDbContext>()
                .UseNpgsql("Host=127.0.0.1;Port=1;Database=unused").Options)
        {
            this._onFirstSaveFailed = onFirstSaveFailed;
        }

        public int Attempts => Volatile.Read(ref this._attempts);

        public override Task<int> SaveChangesAsync(bool acceptAllChangesOnSuccess, CancellationToken cancellationToken = default)
        {
            var attempt = Interlocked.Increment(ref this._attempts);
            if (attempt == 1)
            {
                this._onFirstSaveFailed();
                throw new InvalidOperationException("Collection was modified; enumeration operation may not execute.");
            }

            return Task.FromResult(0);
        }
    }

    private sealed class SqlCaptureInterceptor : DbCommandInterceptor
    {
        private readonly List<string> _sql = [];

        public IReadOnlyList<string> Sql
        {
            get
            {
                lock (this._sql)
                {
                    return this._sql.ToArray();
                }
            }
        }

        public override ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<DbDataReader> result,
            CancellationToken cancellationToken = default)
        {
            lock (this._sql)
            {
                this._sql.Add(command.CommandText);
            }

            return ValueTask.FromResult(result);
        }
    }

    private sealed class PgEntityDataContext(string connectionString, params IInterceptor[] interceptors) : EntityDataContext
    {
        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            optionsBuilder.UseNpgsql(connectionString);
            if (interceptors.Length > 0)
            {
                optionsBuilder.AddInterceptors(interceptors);
            }
        }
    }

    private sealed class PgAccountContext(string connectionString, params IInterceptor[] interceptors) : AccountContext
    {
        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            optionsBuilder.UseNpgsql(connectionString);
            if (interceptors.Length > 0)
            {
                optionsBuilder.AddInterceptors(interceptors);
            }
        }
    }

    private sealed class PgConfigurationContextWithInterceptor(string connectionString, IInterceptor interceptor)
        : ConfigurationContext
    {
        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            optionsBuilder.UseNpgsql(connectionString).AddInterceptors(interceptor);
        }
    }

    private sealed class DelayedConfigurationReaderInterceptor(int delayMs) : DbCommandInterceptor
    {
        private int _inFlight;
        private int _maxConcurrent;

        public int MaxConcurrent => Volatile.Read(ref this._maxConcurrent);

        public override async ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<DbDataReader> result,
            CancellationToken cancellationToken = default)
        {
            var current = Interlocked.Increment(ref this._inFlight);
            UpdateMax(ref this._maxConcurrent, current);
            try
            {
                await Task.Delay(delayMs, cancellationToken).ConfigureAwait(false);
                return result;
            }
            finally
            {
                Interlocked.Decrement(ref this._inFlight);
            }
        }

        private static void UpdateMax(ref int target, int candidate)
        {
            int snapshot;
            while ((snapshot = Volatile.Read(ref target)) < candidate)
            {
                if (Interlocked.CompareExchange(ref target, candidate, snapshot) == snapshot)
                {
                    return;
                }
            }
        }
    }

    private sealed class TrackingBlockingDbContext : DbContext
    {
        public TaskCompletionSource EnteredSave { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public TaskCompletionSource ReleaseSave { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public TrackingBlockingDbContext()
            : base(new DbContextOptionsBuilder<TrackingBlockingDbContext>()
                .UseNpgsql("Host=127.0.0.1;Port=1;Database=unused").Options)
        {
        }

        public override async Task<int> SaveChangesAsync(bool acceptAllChangesOnSuccess, CancellationToken cancellationToken = default)
        {
            this.EnteredSave.TrySetResult();
            await this.ReleaseSave.Task.WaitAsync(cancellationToken).ConfigureAwait(false);
            return 0;
        }
    }

    /// <summary>
    /// Verifies SaveChangesAsync releases _lock before Task.Delay retry backoff and re-acquires it for the retry.
    /// </summary>
    [Test]
    public async Task SaveChangesAsync_ReleasesLockDuringRetryBackoffAsync()
    {
        var enteredBackoff = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        using var db = new RetryTriggeringDbContext(() => enteredBackoff.TrySetResult());
        using var context = Wrap(db);

        var saveTask = context.SaveChangesAsync().AsTask();
        await enteredBackoff.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // HasChanges acquires _lock synchronously; it must succeed during the retry backoff
        // before attempt 2 runs (or without deadlocking).
        var observedDuringRetry = context.HasChanges;
        Assert.That(observedDuringRetry, Is.False);

        var saved = await saveTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(saved, Is.True);
        Assert.That(db.Attempts, Is.EqualTo(2));
    }

    /// <summary>
    /// Verifies DeleteAsync propagates OperationCanceledException for pre-cancelled tokens and while waiting on a contended lock.
    /// </summary>
    [Test]
    public async Task DeleteAsync_PropagatesCancellationInEfAndInMemoryAsync()
    {
        using var preCanceled = new CancellationTokenSource();
        preCanceled.Cancel();

        var inMemoryProvider = new InMemoryPersistenceContextProvider();
        using var inMemoryContext = inMemoryProvider.CreateNewContext();
        var item = inMemoryContext.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        Assert.Throws<OperationCanceledException>(() =>
            inMemoryContext.DeleteAsync(item, preCanceled.Token).GetAwaiter().GetResult());

        using var efDb = new EntityDataContext();
        using var efContext = new PlayerContext(
            efDb,
            new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
            NullLogger<PlayerContext>.Instance);
        var efItem = efContext.CreateNew<MUnique.OpenMU.DataModel.Entities.Item>();
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await efContext.DeleteAsync(efItem, preCanceled.Token).ConfigureAwait(false));

        // Contended lock: cancel while DeleteAsync is waiting for _lock held by SaveChangesAsync.
        using var blockingDb = new TrackingBlockingDbContext();
        using var blockingContext = Wrap(blockingDb);
        var saveTask = blockingContext.SaveChangesAsync().AsTask();
        await blockingDb.EnteredSave.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        using var waitCts = new CancellationTokenSource(TimeSpan.FromMilliseconds(40));
        Assert.ThrowsAsync<TaskCanceledException>(async () =>
            await blockingContext.DeleteAsync(new object(), waitCts.Token).ConfigureAwait(false));

        blockingDb.ReleaseSave.TrySetResult();
        await saveTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies ApplyAllPendingUpdatesAsync and ReCreateDatabaseAsync propagate OperationCanceledException in both providers.
    /// </summary>
    [Test]
    public void MigrationAndRecreateMethods_PropagateCancellation()
    {
        using var cts = new CancellationTokenSource();
        cts.Cancel();

        var inMemory = new InMemoryPersistenceContextProvider();
        Assert.ThrowsAsync<TaskCanceledException>(async () =>
            await inMemory.ApplyAllPendingUpdatesAsync(cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<TaskCanceledException>(async () =>
            await inMemory.ReCreateDatabaseAsync(true, cts.Token).ConfigureAwait(false));

        var ef = new PersistenceContextProvider(NullLoggerFactory.Instance, null);
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await ef.ApplyAllPendingUpdatesAsync(cts.Token).ConfigureAwait(false));
        Assert.ThrowsAsync<OperationCanceledException>(async () =>
            await ef.ReCreateDatabaseAsync(true, cts.Token).ConfigureAwait(false));
    }

    /// <summary>
    /// Deterministic PostgreSQL 16 verification for CanSaveLetterAsync:
    /// selects only "Id" from data."Character", tracks 0 Character entities, persists FK, and returns false for missing receivers.
    /// </summary>
    [Test]
    public async Task CanSaveLetterAsync_OnPostgres16_ProjectsOnlyId_TracksZeroCharacters_AndPersistsFkAsync()
    {
        var baseCs = RequirePostgresConnectionString();
        await WithDisposableDatabaseAsync(baseCs, async dbCs =>
        {
            await using (var migrationDb = new PgEntityDataContext(dbCs))
            {
                await migrationDb.Database.EnsureCreatedAsync().ConfigureAwait(false);
            }

            var receiverId = Guid.NewGuid();
            const string receiverName = "Omu07Recv";

            await SeedMinimalReceiverAsync(dbCs, receiverId, receiverName).ConfigureAwait(false);

            var sqlCapture = new SqlCaptureInterceptor();
            await using var accountDb = new PgAccountContext(dbCs, sqlCapture);
            using var playerContext = new PlayerContext(
                accountDb,
                new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
                NullLogger<PlayerContext>.Instance);

            Assert.That(accountDb.ChangeTracker.Entries<Character>().Count(), Is.Zero);

            var letterHeader = playerContext.CreateNew<MUnique.OpenMU.Interfaces.LetterHeader>();
            letterHeader.ReceiverName = receiverName;
            letterHeader.SenderName = "Omu07Send";
            letterHeader.Subject = "Subject";
            letterHeader.LetterDate = DateTime.UtcNow;

            var canSave = await playerContext.CanSaveLetterAsync(letterHeader).ConfigureAwait(false);
            Assert.That(canSave, Is.True);
            Assert.That(accountDb.ChangeTracker.Entries<Character>().Count(), Is.Zero,
                "CanSaveLetterAsync must not track receiver Character entities.");

            var persistentHeader = (LetterHeader)letterHeader;
            Assert.That(persistentHeader.ReceiverId, Is.EqualTo(receiverId));
            Assert.That(persistentHeader.Receiver, Is.Null);

            var receiverQuery = sqlCapture.Sql.Last(sql => sql.Contains("\"Character\"", StringComparison.Ordinal));
            var selectClause = receiverQuery[..receiverQuery.IndexOf("FROM", StringComparison.OrdinalIgnoreCase)];
            Assert.That(selectClause, Does.Contain("\"Id\""));
            Assert.That(selectClause, Does.Not.Contain("\"Name\""));
            Assert.That(selectClause, Does.Not.Contain("\"AccountId\""));
            Assert.That(selectClause, Does.Not.Contain(","));

            Assert.That(await playerContext.SaveChangesAsync().ConfigureAwait(false), Is.True);

            await using var verifyConn = new NpgsqlConnection(dbCs);
            await verifyConn.OpenAsync().ConfigureAwait(false);
            await using var cmd = new NpgsqlCommand(
                """SELECT "ReceiverId" FROM data."LetterHeader" WHERE "Id" = @id""",
                verifyConn);
            cmd.Parameters.AddWithValue("id", persistentHeader.Id);
            var storedReceiverId = (Guid?)await cmd.ExecuteScalarAsync().ConfigureAwait(false);
            Assert.That(storedReceiverId, Is.EqualTo(receiverId));

            var missingHeader = playerContext.CreateNew<MUnique.OpenMU.Interfaces.LetterHeader>();
            missingHeader.ReceiverName = "DoesNotExist";
            Assert.That(await playerContext.CanSaveLetterAsync(missingHeader).ConfigureAwait(false), Is.False);
            Assert.That(accountDb.ChangeTracker.Entries<Character>().Count(), Is.Zero);
        }).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies concurrent SaveChangesAsync + HasChanges and concurrent GetDefaultGameConfigurationIdAsync
    /// execute on real PostgreSQL 16 with zero EF Core concurrent-access exceptions.
    /// </summary>
    [Test]
    public async Task ConcurrentHasChanges_SaveChanges_AndGetDefaultGameConfigurationId_OnPostgres16_SucceedAsync()
    {
        var baseCs = RequirePostgresConnectionString();
        await WithDisposableDatabaseAsync(baseCs, async dbCs =>
        {
            await using (var migrationDb = new PgEntityDataContext(dbCs))
            {
                await migrationDb.Database.EnsureCreatedAsync().ConfigureAwait(false);
            }

            var configId = Guid.NewGuid();
            await using (var seedDb = new PgEntityDataContext(dbCs))
            {
                seedDb.Add(new GameConfiguration { Id = configId });
                await seedDb.SaveChangesAsync().ConfigureAwait(false);
            }

            var delayInterceptor = new DelayedConfigurationReaderInterceptor(15);
            await using var configDb = new PgConfigurationContextWithInterceptor(dbCs, delayInterceptor);
            using var configContext = new GameConfigurationContext(
                configDb,
                new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
                NullLogger<GameConfigurationContext>.Instance);

            var configTasks = Enumerable.Range(0, 8)
                .Select(_ => configContext.GetDefaultGameConfigurationIdAsync().AsTask())
                .ToArray();
            var ids = await Task.WhenAll(configTasks).WaitAsync(TimeSpan.FromSeconds(15)).ConfigureAwait(false);
            Assert.That(ids, Has.All.EqualTo(configId));
            Assert.That(delayInterceptor.MaxConcurrent, Is.EqualTo(1),
                "GetDefaultGameConfigurationIdAsync must serialize DbContext access under Lock.");

            await using var pg = new NpgsqlConnection(dbCs);
            await pg.OpenAsync().ConfigureAwait(false);
            await using var counterDb = new CounterDbContext(
                new DbContextOptionsBuilder<CounterDbContext>().UseNpgsql(pg).Options);
            using var efContext = Wrap(counterDb);
            await counterDb.Database.ExecuteSqlRawAsync("""
                CREATE TEMP TABLE omu07_counter ("Id" int primary key, "Value" int not null, "Version" int not null);
                INSERT INTO omu07_counter VALUES (1, 0, 1);
                """).ConfigureAwait(false);
            var row = await counterDb.Set<CounterRow>().SingleAsync(r => r.Id == 1).ConfigureAwait(false);

            using var stopCts = new CancellationTokenSource();
            var readerTask = Task.Run(() =>
            {
                while (!stopCts.IsCancellationRequested)
                {
                    _ = efContext.HasChanges;
                }
            });

            try
            {
                for (var i = 0; i < 40; i++)
                {
                    row.Value++;
                    Assert.That(await efContext.SaveChangesAsync().ConfigureAwait(false), Is.True);
                }
            }
            finally
            {
                stopCts.Cancel();
                await readerTask.ConfigureAwait(false);
            }
        }).ConfigureAwait(false);
    }

    private static EntityFrameworkContext Wrap(DbContext db) => new(
        db,
        NullLoggerFactory.Instance,
        new NonCachingRepositoryProvider(NullLoggerFactory.Instance, null, null, new ContextStack()),
        false,
        null);

    private static string RequirePostgresConnectionString()
    {
        var cs = Environment.GetEnvironmentVariable("OPENMU_FRAME4_TEST_PG");
        if (string.IsNullOrWhiteSpace(cs))
        {
            Assert.Ignore("Requires OPENMU_FRAME4_TEST_PG pointing to a disposable PostgreSQL 16 instance.");
        }

        return cs!;
    }

    private static async Task WithDisposableDatabaseAsync(string baseConnectionString, Func<string, Task> action)
    {
        var adminBuilder = new NpgsqlConnectionStringBuilder(baseConnectionString);
        var tempDbName = $"omu07_test_{Guid.NewGuid():N}";
        await using (var adminConn = new NpgsqlConnection(adminBuilder.ConnectionString))
        {
            await adminConn.OpenAsync().ConfigureAwait(false);
            await using var createCmd = new NpgsqlCommand($"CREATE DATABASE \"{tempDbName}\"", adminConn);
            await createCmd.ExecuteNonQueryAsync().ConfigureAwait(false);
        }

        var dbBuilder = new NpgsqlConnectionStringBuilder(baseConnectionString) { Database = tempDbName };
        try
        {
            await action(dbBuilder.ConnectionString).ConfigureAwait(false);
        }
        finally
        {
            NpgsqlConnection.ClearAllPools();
            await using var adminConn = new NpgsqlConnection(adminBuilder.ConnectionString);
            await adminConn.OpenAsync().ConfigureAwait(false);
            await using var dropCmd = new NpgsqlCommand(
                $"DROP DATABASE IF EXISTS \"{tempDbName}\" WITH (FORCE)",
                adminConn);
            await dropCmd.ExecuteNonQueryAsync().ConfigureAwait(false);
        }
    }

    private static async Task SeedMinimalReceiverAsync(
        string connectionString,
        Guid receiverId,
        string receiverName)
    {
        await using var seedDb = new PgEntityDataContext(connectionString);
        var gameConfig = new GameConfiguration { Id = Guid.NewGuid() };
        var characterClass = new CharacterClass
        {
            Id = Guid.NewGuid(),
            Number = 0,
            Name = "DW",
            CanGetCreated = true,
        };
        gameConfig.RawCharacterClasses.Add(characterClass);

        var account = new Account
        {
            Id = Guid.NewGuid(),
            LoginName = "omu07_acc",
            PasswordHash = "hash",
            SecurityCode = string.Empty,
            EMail = string.Empty,
            RegistrationDate = DateTime.UtcNow,
            VaultPassword = string.Empty,
        };
        var receiver = new Character
        {
            Id = receiverId,
            Name = receiverName,
            CharacterSlot = 0,
            CreateDate = DateTime.UtcNow,
            RawCharacterClass = characterClass,
        };
        account.RawCharacters.Add(receiver);

        seedDb.Add(gameConfig);
        seedDb.Add(account);
        await seedDb.SaveChangesAsync().ConfigureAwait(false);
    }
}

// <copyright file="AccountRepositoryLoginQueryTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections;
using System.Collections.Concurrent;
using System.Data;
using System.Data.Common;
using System.Diagnostics;
using System.Threading;
using BCrypt.Net;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.Diagnostics;
using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Model;
using Npgsql;

/// <summary>
/// Regression tests for OMU-07: consolidated login credential query,
/// shared stateless JSON loader components, and direct Character.AccountId projection.
/// </summary>
[TestFixture]
[NonParallelizable]
internal class AccountRepositoryLoginQueryTests
{
    /// <summary>
    /// Verifies that login projects all four credential columns in roundtrip 1
    /// and returns null on missing account or wrong password without extra queries.
    /// </summary>
    [Test]
    public async Task LoginQueryProjectsAllFourCredentialsAndShortCircuitsOnAuthFailureAsync()
    {
        var accountId = Guid.NewGuid();
        var passwordHash = BCrypt.HashPassword("correct-password", workFactor: 4);
        var observer = new StubReaderObserver();
        using var db = new SqlProbeContext(observer);
        using var playerContext = CreatePlayerContext(db);

        observer.EnqueueEmpty();
        var missingResult = await playerContext
            .GetAccountByLoginNameAsync("MissingUser", "any-password")
            .ConfigureAwait(false);
        Assert.That(missingResult, Is.Null);
        Assert.That(observer.Commands, Has.Count.EqualTo(1));
        AssertLoginCredentialProjectionSql(observer.Commands[0]);

        observer.EnqueueRow(
            ("Id", accountId),
            ("PasswordHash", passwordHash),
            ("RecoveryCodeHash", "recovery-hash-1"),
            ("SecurityCode", "sec-hash-1"),
            ("VaultPassword", "vault-hash-1"));
        var wrongPasswordResult = await playerContext
            .GetAccountByLoginNameAsync("TestUser", "wrong-password")
            .ConfigureAwait(false);
        Assert.That(wrongPasswordResult, Is.Null);
        Assert.That(observer.Commands, Has.Count.EqualTo(2));
        AssertLoginCredentialProjectionSql(observer.Commands[1]);
    }

    /// <summary>
    /// Verifies that character lookup queries Character.AccountId directly without an EXISTS subquery
    /// over Account, and returns null for missing or orphaned characters.
    /// </summary>
    [Test]
    public async Task GetAccountByCharacterNameProjectsAccountIdDirectlyAndHandlesMissingOrOrphanedAsync()
    {
        var observer = new StubReaderObserver();
        using var db = new SqlProbeContext(observer);
        using var playerContext = CreatePlayerContext(db);

        observer.EnqueueEmpty();
        var missing = await playerContext.GetAccountByCharacterNameAsync("NoSuchHero").ConfigureAwait(false);
        Assert.That(missing, Is.Null);
        Assert.That(observer.Commands, Has.Count.EqualTo(1));
        AssertCharacterAccountIdProjectionSql(observer.Commands[0]);

        observer.EnqueueRow(("AccountId", DBNull.Value));
        var orphaned = await playerContext.GetAccountByCharacterNameAsync("OrphanedHero").ConfigureAwait(false);
        Assert.That(orphaned, Is.Null);
        Assert.That(observer.Commands, Has.Count.EqualTo(2));
        AssertCharacterAccountIdProjectionSql(observer.Commands[1]);
    }

    /// <summary>
    /// Verifies against a real PostgreSQL 16 database that login executes 2 SQL roundtrips,
    /// populates all four credential fields, character lookup projects AccountId,
    /// orphaned characters return null, and concurrent logins do not race.
    /// </summary>
    [Test]
    public async Task PostgreSqlLoginRoundTripsCredentialsCharacterLookupAndConcurrencyAsync()
    {
        var baseConnectionString = Environment.GetEnvironmentVariable("OPENMU_FRAME4_TEST_PG");
        if (string.IsNullOrWhiteSpace(baseConnectionString))
        {
            Assert.Ignore("Requires a disposable PostgreSQL 16 connection via OPENMU_FRAME4_TEST_PG.");
        }

        var dbName = $"omu07_test_{Guid.NewGuid():N}";
        await using var testDatabase = await DisposablePostgresDatabase
            .CreateAsync(baseConnectionString, dbName)
            .ConfigureAwait(false);

        var fixture = new SeedFixture(
            Guid.NewGuid(),
            "Omu07Acc",
            "omu07-secret-password",
            BCrypt.HashPassword("omu07-secret-password", workFactor: 4),
            "omu07-recovery-hash-0123456789abcdef",
            "omu07-security-code",
            "omu07-vault-password",
            "Omu07Hero",
            "Omu07Orph");

        await SeedAccountAndCharactersAsync(testDatabase.ConnectionString, fixture).ConfigureAwait(false);
        await AssertLoginUsesTwoRoundTripsAsync(testDatabase.ConnectionString, fixture).ConfigureAwait(false);
        await AssertGetByIdFallbackAsync(testDatabase.ConnectionString, fixture).ConfigureAwait(false);
        await AssertCharacterLookupAsync(testDatabase.ConnectionString, fixture).ConfigureAwait(false);
        await AssertConcurrentLoginsAsync(testDatabase.ConnectionString, fixture).ConfigureAwait(false);
    }

    private static async Task AssertLoginUsesTwoRoundTripsAsync(string connectionString, SeedFixture fixture)
    {
        var loginEfCommands = new List<string>();
        var commandCounter = new NpgsqlCommandCounterLoggerFactory();
        await using var dataSource = new NpgsqlDataSourceBuilder(connectionString)
            .UseLoggerFactory(commandCounter)
            .Build();
        await using var db = new LiveProbeContext(dataSource, new RecordingInterceptor(loginEfCommands));
        using var playerContext = CreatePlayerContext(db);

        var loggedIn = await playerContext
            .GetAccountByLoginNameAsync(fixture.LoginName.ToUpperInvariant(), fixture.Password)
            .ConfigureAwait(false);

        AssertCredentialsMatch(loggedIn, fixture);
        Assert.That(loginEfCommands, Has.Count.EqualTo(1), "Login must skip the separate EF credential query.");
        AssertLoginCredentialProjectionSql(loginEfCommands[0]);
        Assert.That(commandCounter.ExecutedCommands, Is.EqualTo(2), "Login must execute exactly 2 PostgreSQL roundtrips.");
    }

    private static async Task AssertGetByIdFallbackAsync(string connectionString, SeedFixture fixture)
    {
        var byIdEfCommands = new List<string>();
        await using var db = new LiveProbeContext(connectionString, new RecordingInterceptor(byIdEfCommands));
        using var playerContext = CreatePlayerContext(db);

        var loaded = await playerContext
            .GetByIdAsync<DataModel.Entities.Account>(fixture.AccountId, CancellationToken.None)
            .ConfigureAwait(false);

        AssertCredentialsMatch(loaded, fixture);
        Assert.That(byIdEfCommands, Has.Count.EqualTo(1), "Direct GetByIdAsync must keep credential reload.");
    }

    private static async Task AssertCharacterLookupAsync(string connectionString, SeedFixture fixture)
    {
        var charEfCommands = new List<string>();
        await using var db = new LiveProbeContext(connectionString, new RecordingInterceptor(charEfCommands));
        using var playerContext = CreatePlayerContext(db);

        var byChar = await playerContext
            .GetAccountByCharacterNameAsync(fixture.LinkedCharName)
            .ConfigureAwait(false);

        AssertCredentialsMatch(byChar, fixture);
        AssertCharacterAccountIdProjectionSql(charEfCommands[0]);

        var orphan = await playerContext
            .GetAccountByCharacterNameAsync(fixture.OrphanCharName)
            .ConfigureAwait(false);
        Assert.That(orphan, Is.Null);
    }

    private static async Task AssertConcurrentLoginsAsync(string connectionString, SeedFixture fixture)
    {
        var tasks = Enumerable.Range(0, 8).Select(async _ =>
        {
            await using var db = new LiveProbeContext(connectionString, null);
            using var playerContext = CreatePlayerContext(db);
            return await playerContext
                .GetAccountByLoginNameAsync(fixture.LoginName, fixture.Password)
                .ConfigureAwait(false);
        });

        var accounts = await Task.WhenAll(tasks).ConfigureAwait(false);
        foreach (var account in accounts)
        {
            AssertCredentialsMatch(account, fixture);
        }
    }

    private static void AssertCredentialsMatch(DataModel.Entities.Account? account, SeedFixture fixture)
    {
        Assert.That(account, Is.Not.Null);
        Assert.That(account!.LoginName, Is.EqualTo(fixture.LoginName));
        Assert.That(account.PasswordHash, Is.EqualTo(fixture.PasswordHash));
        Assert.That(account.RecoveryCodeHash, Is.EqualTo(fixture.RecoveryCodeHash));
        Assert.That(account.SecurityCode, Is.EqualTo(fixture.SecurityCode));
        Assert.That(account.VaultPassword, Is.EqualTo(fixture.VaultPassword));
    }

    private static void AssertLoginCredentialProjectionSql(string sql)
    {
        Assert.That(sql, Does.Contain("\"Id\""));
        Assert.That(sql, Does.Contain("\"PasswordHash\""));
        Assert.That(sql, Does.Contain("\"RecoveryCodeHash\""));
        Assert.That(sql, Does.Contain("\"SecurityCode\""));
        Assert.That(sql, Does.Contain("\"VaultPassword\""));
    }

    private static void AssertCharacterAccountIdProjectionSql(string sql)
    {
        Assert.That(sql, Does.Contain("\"Character\""));
        Assert.That(sql, Does.Contain("\"AccountId\""));
        Assert.That(sql, Does.Not.Contain("EXISTS"));
        Assert.That(sql, Does.Not.Contain("\"Account\""));
    }

    private static PlayerContext CreatePlayerContext(DbContext context) => new(
        context,
        new NonCachingRepositoryProvider(NullLoggerFactory.Instance, null, null, new ContextStack()),
        NullLogger<PlayerContext>.Instance);

    private static async Task SeedAccountAndCharactersAsync(string connectionString, SeedFixture fixture)
    {
        await using var db = new LiveProbeContext(connectionString, null);
        var characterClass = new CharacterClass
        {
            Id = Guid.NewGuid(),
            Name = "DarkKnight",
            Number = 16,
            CanGetCreated = true,
            LevelRequirementByCreation = 0,
            CreationAllowedFlag = 0,
            HomeMapId = null,
        };
        var account = new Account
        {
            Id = fixture.AccountId,
            LoginName = fixture.LoginName,
            PasswordHash = fixture.PasswordHash,
            RecoveryCodeHash = fixture.RecoveryCodeHash,
            SecurityCode = fixture.SecurityCode,
            VaultPassword = fixture.VaultPassword,
            EMail = "omu07@example.invalid",
            LanguageIsoCode = "en",
            RegistrationDate = DateTime.UtcNow,
        };
        var linkedChar = new Character
        {
            Id = Guid.NewGuid(),
            Name = fixture.LinkedCharName,
            CharacterSlot = 0,
            RawCharacterClass = characterClass,
            CreateDate = DateTime.UtcNow,
        };
        var orphanChar = new Character
        {
            Id = Guid.NewGuid(),
            Name = fixture.OrphanCharName,
            CharacterSlot = 1,
            RawCharacterClass = characterClass,
            CreateDate = DateTime.UtcNow,
        };
        account.RawCharacters.Add(linkedChar);
        db.Add(characterClass);
        db.Add(account);
        db.Add(orphanChar);
        await db.SaveChangesAsync().ConfigureAwait(false);
    }

    private sealed record SeedFixture(
        Guid AccountId,
        string LoginName,
        string Password,
        string PasswordHash,
        string RecoveryCodeHash,
        string SecurityCode,
        string VaultPassword,
        string LinkedCharName,
        string OrphanCharName);

    private sealed class NpgsqlCommandCounterLoggerFactory : ILoggerFactory
    {
        private int _executedCommands;

        public int ExecutedCommands => Volatile.Read(ref this._executedCommands);

        public void AddProvider(ILoggerProvider provider)
        {
        }

        public ILogger CreateLogger(string categoryName) => new CommandLogger(this, categoryName);

        public void Dispose()
        {
        }

        private void RecordCommand() => Interlocked.Increment(ref this._executedCommands);

        private sealed class CommandLogger : ILogger
        {
            private readonly NpgsqlCommandCounterLoggerFactory _owner;
            private readonly bool _isCommandCategory;

            public CommandLogger(NpgsqlCommandCounterLoggerFactory owner, string categoryName)
            {
                this._owner = owner;
                this._isCommandCategory = string.Equals(categoryName, "Npgsql.Command", StringComparison.Ordinal);
            }

            public IDisposable? BeginScope<TState>(TState state)
                where TState : notnull => null;

            public bool IsEnabled(LogLevel logLevel) => this._isCommandCategory && logLevel >= LogLevel.Debug;

            public void Log<TState>(
                LogLevel logLevel,
                EventId eventId,
                TState state,
                Exception? exception,
                Func<TState, Exception?, string> formatter)
            {
                if (this._isCommandCategory && eventId.Id == 2001)
                {
                    this._owner.RecordCommand();
                }
            }
        }
    }

    private sealed class LiveProbeContext : EntityDataContext
    {
        private readonly string? _connectionString;
        private readonly NpgsqlDataSource? _dataSource;
        private readonly DbCommandInterceptor? _interceptor;

        public LiveProbeContext(string connectionString, DbCommandInterceptor? interceptor)
        {
            this._connectionString = connectionString;
            this._interceptor = interceptor;
        }

        public LiveProbeContext(NpgsqlDataSource dataSource, DbCommandInterceptor? interceptor)
        {
            this._dataSource = dataSource;
            this._interceptor = interceptor;
        }

        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            if (this._dataSource is not null)
            {
                optionsBuilder.UseNpgsql(this._dataSource);
            }
            else
            {
                optionsBuilder.UseNpgsql(this._connectionString);
            }

            if (this._interceptor is not null)
            {
                optionsBuilder.AddInterceptors(this._interceptor);
            }
        }
    }

    private sealed class RecordingInterceptor : DbCommandInterceptor
    {
        private readonly List<string> _commands;

        public RecordingInterceptor(List<string> commands)
        {
            this._commands = commands;
        }

        public override ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<DbDataReader> result,
            CancellationToken cancellationToken = default)
        {
            this._commands.Add(command.CommandText);
            return ValueTask.FromResult(result);
        }
    }

    private sealed class DisposablePostgresDatabase : IAsyncDisposable
    {
        private readonly string _adminConnectionString;
        private readonly string _databaseName;

        private DisposablePostgresDatabase(string adminConnectionString, string databaseName, string connectionString)
        {
            this._adminConnectionString = adminConnectionString;
            this._databaseName = databaseName;
            this.ConnectionString = connectionString;
        }

        public string ConnectionString { get; }

        public static async Task<DisposablePostgresDatabase> CreateAsync(string baseConnectionString, string databaseName)
        {
            var adminBuilder = new NpgsqlConnectionStringBuilder(baseConnectionString);
            var testBuilder = new NpgsqlConnectionStringBuilder(baseConnectionString) { Database = databaseName };
            await using (var adminConn = new NpgsqlConnection(adminBuilder.ConnectionString))
            {
                await adminConn.OpenAsync().ConfigureAwait(false);
                await using var createCmd = adminConn.CreateCommand();
                createCmd.CommandText = $"CREATE DATABASE \"{databaseName}\"";
                await createCmd.ExecuteNonQueryAsync().ConfigureAwait(false);
            }

            await using (var migrateDb = new LiveProbeContext(testBuilder.ConnectionString, null))
            {
                await migrateDb.Database.EnsureCreatedAsync().ConfigureAwait(false);
            }

            return new DisposablePostgresDatabase(
                adminBuilder.ConnectionString,
                databaseName,
                testBuilder.ConnectionString);
        }

        public async ValueTask DisposeAsync()
        {
            NpgsqlConnection.ClearAllPools();
            await using var adminConn = new NpgsqlConnection(this._adminConnectionString);
            await adminConn.OpenAsync().ConfigureAwait(false);
            await using var dropCmd = adminConn.CreateCommand();
            dropCmd.CommandText = $"DROP DATABASE IF EXISTS \"{this._databaseName}\" WITH (FORCE);";
            await dropCmd.ExecuteNonQueryAsync().ConfigureAwait(false);
        }
    }

    private sealed class SqlProbeContext : EntityDataContext
    {
        private readonly StubReaderObserver _observer;

        public SqlProbeContext(StubReaderObserver observer)
        {
            this._observer = observer;
        }

        protected override void OnConfiguring(DbContextOptionsBuilder optionsBuilder)
        {
            const string dummyConnection =
                "Host=never-connect.invalid;Database=unit-test;Username=unit-test;Password=unused;Timeout=1";
            optionsBuilder.UseNpgsql(dummyConnection)
                .AddInterceptors(new NeverOpenConnection(), this._observer);
        }
    }

    private sealed class NeverOpenConnection : DbConnectionInterceptor
    {
        public override ValueTask<InterceptionResult> ConnectionOpeningAsync(
            DbConnection connection,
            ConnectionEventData eventData,
            InterceptionResult result,
            CancellationToken cancellationToken = default)
        {
            return ValueTask.FromResult(InterceptionResult.Suppress());
        }
    }

    private sealed class StubReaderObserver : DbCommandInterceptor
    {
        private readonly Queue<StubDataReader> _readers = new();

        public List<string> Commands { get; } = new();

        public void EnqueueEmpty() => this._readers.Enqueue(new StubDataReader());

        public void EnqueueRow(params (string Name, object Value)[] columns) => this._readers.Enqueue(new StubDataReader(columns));

        public override ValueTask<InterceptionResult<DbDataReader>> ReaderExecutingAsync(
            DbCommand command,
            CommandEventData eventData,
            InterceptionResult<DbDataReader> result,
            CancellationToken cancellationToken = default)
        {
            this.Commands.Add(command.CommandText);
            return ValueTask.FromResult(InterceptionResult<DbDataReader>.SuppressWithResult(this._readers.Dequeue()));
        }
    }

    private sealed class StubDataReader : DbDataReader
    {
        private readonly (string Name, object Value)[]? _row;
        private bool _read;

        public StubDataReader((string Name, object Value)[]? row = null)
        {
            this._row = row;
        }

        public override int FieldCount => this._row?.Length ?? 0;

        public override bool HasRows => this._row is not null;

        public override bool IsClosed => false;

        public override int RecordsAffected => 0;

        public override int Depth => 0;

        public override object this[int ordinal] => this.GetValue(ordinal);

        public override object this[string name] => this.GetValue(this.GetOrdinal(name));

        public override bool Read()
        {
            if (this._read || this._row is null)
            {
                return false;
            }

            this._read = true;
            return true;
        }

        public override Task<bool> ReadAsync(CancellationToken cancellationToken) => Task.FromResult(this.Read());

        public override bool NextResult() => false;

        public override Task<bool> NextResultAsync(CancellationToken cancellationToken) => Task.FromResult(false);

        public override bool IsDBNull(int ordinal) => this.GetValue(ordinal) is DBNull;

        public override Task<bool> IsDBNullAsync(int ordinal, CancellationToken cancellationToken) => Task.FromResult(this.IsDBNull(ordinal));

        public override object GetValue(int ordinal) => this._row![ordinal].Value;

        public override Guid GetGuid(int ordinal) => (Guid)this.GetValue(ordinal);

        public override string GetString(int ordinal) => (string)this.GetValue(ordinal);

        public override string GetName(int ordinal) => this._row![ordinal].Name;

        public override int GetOrdinal(string name) => Array.FindIndex(this._row!, column => column.Name == name);

        public override Type GetFieldType(int ordinal) => this.GetValue(ordinal).GetType();

        public override string GetDataTypeName(int ordinal) => this.GetFieldType(ordinal).Name;

        public override T GetFieldValue<T>(int ordinal) => (T)this.GetValue(ordinal);

        public override Task<T> GetFieldValueAsync<T>(int ordinal, CancellationToken cancellationToken) => Task.FromResult(this.GetFieldValue<T>(ordinal));

        public override bool GetBoolean(int ordinal) => (bool)this.GetValue(ordinal);

        public override byte GetByte(int ordinal) => (byte)this.GetValue(ordinal);

        public override long GetBytes(int ordinal, long dataOffset, byte[]? buffer, int bufferOffset, int length) => throw new NotSupportedException();

        public override char GetChar(int ordinal) => (char)this.GetValue(ordinal);

        public override long GetChars(int ordinal, long dataOffset, char[]? buffer, int bufferOffset, int length) => throw new NotSupportedException();

        public override DateTime GetDateTime(int ordinal) => (DateTime)this.GetValue(ordinal);

        public override decimal GetDecimal(int ordinal) => (decimal)this.GetValue(ordinal);

        public override double GetDouble(int ordinal) => (double)this.GetValue(ordinal);

        public override float GetFloat(int ordinal) => (float)this.GetValue(ordinal);

        public override short GetInt16(int ordinal) => (short)this.GetValue(ordinal);

        public override int GetInt32(int ordinal) => (int)this.GetValue(ordinal);

        public override long GetInt64(int ordinal) => (long)this.GetValue(ordinal);

        public override int GetValues(object[] values) => throw new NotSupportedException();

        public override IEnumerator GetEnumerator() => throw new NotSupportedException();
    }
}

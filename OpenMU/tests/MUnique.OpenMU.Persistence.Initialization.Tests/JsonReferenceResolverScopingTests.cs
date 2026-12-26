// <copyright file="JsonReferenceResolverScopingTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.IO;
using System.Reflection;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using MUnique.OpenMU.Persistence.EntityFramework.Model;
using MUnique.OpenMU.Persistence.Json;
using MUnique.OpenMU.PlugIns;
using Npgsql;

/// <summary>
/// Unit and isolated PostgreSQL 16 regression tests for per-load JSON reference resolver scoping.
/// </summary>
[TestFixture]
[NonParallelizable]
public class JsonReferenceResolverScopingTests
{
    private const string PgEnvVar = "OPENMU_OMU07_TEST_PG";

    /// <summary>
    /// Verifies that <see cref="CachingReferenceHandler"/> isolates per-load resolvers
    /// across sequential and concurrent deserializations while preserving
    /// <see cref="ConfigurationIdReferenceResolver.Instance"/>.
    /// </summary>
    [Test]
    public async Task CachingReferenceHandlerIsolatesPerLoadResolversAndPreservesConfigurationCacheAsync()
    {
        const int workerCount = 16;
        var cachedItemDef = new ItemDefinition
        {
            Id = Guid.NewGuid(),
            Group = 14,
            Number = 13,
            Name = "Jewel of Bless",
        };
        ConfigurationIdReferenceResolver.Instance.AddReference(cachedItemDef);

        try
        {
            var accountJson = CreateAccountJson(cachedItemDef.Id, out var accountId, out var charId, out var itemId);
            var handler = new CachingReferenceHandler();
            var deserializer = new EntityFramework.Json.JsonObjectDeserializer();
            var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

            var tasks = Enumerable.Range(0, workerCount)
                .Select(_ => Task.Run(async () =>
                {
                    await startGate.Task.ConfigureAwait(false);
                    using var stream = new MemoryStream(accountJson);
                    var account = deserializer.Deserialize<Account>(stream, handler);
                    Assert.That(handler.Current, Is.Null);
                    return account!;
                }))
                .ToArray();

            startGate.SetResult();
            var accounts = await Task.WhenAll(tasks).ConfigureAwait(false);

            var uniqueAccounts = new HashSet<object>(ReferenceEqualityComparer.Instance);
            var uniqueCharacters = new HashSet<object>(ReferenceEqualityComparer.Instance);
            foreach (var account in accounts)
            {
                Assert.That(account.Id, Is.EqualTo(accountId));
                Assert.That(uniqueAccounts.Add(account), Is.True, "Cross-task Account aliasing detected.");

                var character = account.RawCharacters.Single();
                Assert.That(character.Id, Is.EqualTo(charId));
                Assert.That(uniqueCharacters.Add(character), Is.True, "Cross-task Character aliasing detected.");

                var item = character.RawInventory!.RawItems.Single();
                Assert.That(item.Id, Is.EqualTo(itemId));
                Assert.That(
                    ReferenceEquals(item.RawDefinition, cachedItemDef),
                    Is.True,
                    "ConfigurationIdReferenceResolver.Instance must continue serving shared config objects.");
            }

            Assert.That(handler.Current, Is.Null);
            Assert.That(
                ReferenceEquals(
                    ConfigurationIdReferenceResolver.Instance.ResolveReference(cachedItemDef.Id.ToString()),
                    cachedItemDef),
                Is.True,
                "Per-load cleanup must not clear ConfigurationIdReferenceResolver.Instance.");
        }
        finally
        {
            ConfigurationIdReferenceResolver.Instance.RemoveReference(cachedItemDef.Id);
        }
    }

    /// <summary>
    /// Deterministic PostgreSQL 16 regression test verifying that sequential and concurrent
    /// loads through shared <see cref="GameConfigurationJsonObjectLoader"/> and
    /// <see cref="AccountJsonObjectLoader"/> instances return isolated object graphs with
    /// intact circular references and cleared async-local resolver slots.
    /// </summary>
    [Test]
    [Category("Integration")]
    public async Task PostgreSqlSharedLoadersIsolateContextsAndConcurrentLoadsAsync()
    {
        var connectionString = Environment.GetEnvironmentVariable(PgEnvVar);
        if (string.IsNullOrWhiteSpace(connectionString))
        {
            Assert.Ignore($"Set {PgEnvVar} to an isolated loopback PostgreSQL 16 connection string.");
            return;
        }

        var settings = new NpgsqlConnectionStringBuilder(connectionString);
        Assert.That(settings.Host, Is.AnyOf("127.0.0.1", "::1", "localhost"));

        await InitializeDatabaseAsync(settings.ConnectionString).ConfigureAwait(false);
        var (configId, accountId, cachedItemDef) = await SeedTestGraphAsync().ConfigureAwait(false);
        ConfigurationIdReferenceResolver.Instance.AddReference(cachedItemDef);

        try
        {
            var sharedConfigLoader = new GameConfigurationJsonObjectLoader();
            var sharedAccountLoader = new AccountJsonObjectLoader();
            var configHandler = GetReferenceHandler(sharedConfigLoader);
            var accountHandler = GetReferenceHandler(sharedAccountLoader);

            await VerifySequentialContextIsolationAsync(sharedConfigLoader, configHandler, configId)
                .ConfigureAwait(false);
            await VerifyConcurrentSharedLoadersAsync(
                sharedConfigLoader,
                sharedAccountLoader,
                configHandler,
                accountHandler,
                configId,
                accountId,
                cachedItemDef).ConfigureAwait(false);
        }
        finally
        {
            ConfigurationIdReferenceResolver.Instance.RemoveReference(cachedItemDef.Id);
        }
    }

    private static async Task VerifySequentialContextIsolationAsync(
        GameConfigurationJsonObjectLoader sharedConfigLoader,
        IIdReferenceHandler configHandler,
        Guid configId)
    {
        await using var ctx1 = new EntityDataContext();
        await using var ctx2 = new EntityDataContext();
        await ctx1.Database.OpenConnectionAsync().ConfigureAwait(false);
        await ctx2.Database.OpenConnectionAsync().ConfigureAwait(false);

        var cfg1 = (await sharedConfigLoader.LoadObjectAsync<GameConfiguration>(configId, ctx1)
            .ConfigureAwait(false))!;
        Assert.That(configHandler.Current, Is.Null, "Current must be null after LoadObjectAsync.");

        var cfg2 = (await sharedConfigLoader.LoadObjectAsync<GameConfiguration>(configId, ctx2)
            .ConfigureAwait(false))!;
        Assert.That(configHandler.Current, Is.Null, "Current must be null after LoadObjectAsync.");

        Assert.That(ReferenceEquals(cfg1, cfg2), Is.False);
        AssertConfigurationGraphIntact(cfg1, configId);
        AssertConfigurationGraphIntact(cfg2, configId);

        ctx1.Attach(cfg1);
        ctx2.Attach(cfg2);
        cfg1.MaximumLevel = 999;
        Assert.That(cfg2.MaximumLevel, Is.EqualTo(400));

        var allConfigs = (await sharedConfigLoader.LoadAllObjectsAsync<GameConfiguration>(ctx1)
            .ConfigureAwait(false)).ToList();
        Assert.That(configHandler.Current, Is.Null, "Current must be null after LoadAllObjectsAsync.");
        Assert.That(allConfigs, Has.Count.EqualTo(1));
        Assert.That(ReferenceEquals(allConfigs[0], cfg1), Is.False);
        Assert.That(ReferenceEquals(allConfigs[0], cfg2), Is.False);
        AssertConfigurationGraphIntact(allConfigs[0], configId);
    }

    private static async Task VerifyConcurrentSharedLoadersAsync(
        GameConfigurationJsonObjectLoader sharedConfigLoader,
        AccountJsonObjectLoader sharedAccountLoader,
        IIdReferenceHandler configHandler,
        IIdReferenceHandler accountHandler,
        Guid configId,
        Guid accountId,
        ItemDefinition cachedItemDef)
    {
        const int concurrentWorkers = 12;
        const int roundsPerWorker = 3;
        var gate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        var configTasks = Enumerable.Range(0, concurrentWorkers)
            .Select(_ => LoadConfigsWorkerAsync(gate.Task, sharedConfigLoader, configHandler, configId, roundsPerWorker))
            .ToArray();
        var accountTasks = Enumerable.Range(0, concurrentWorkers)
            .Select(_ => LoadAccountsWorkerAsync(gate.Task, sharedAccountLoader, accountHandler, accountId, roundsPerWorker))
            .ToArray();

        gate.SetResult();
        var allConfigs = (await Task.WhenAll(configTasks).ConfigureAwait(false)).SelectMany(x => x).ToList();
        var allAccounts = (await Task.WhenAll(accountTasks).ConfigureAwait(false)).SelectMany(x => x).ToList();

        var uniqueConfigs = new HashSet<object>(ReferenceEqualityComparer.Instance);
        foreach (var cfg in allConfigs)
        {
            Assert.That(uniqueConfigs.Add(cfg), Is.True, "Concurrent GameConfiguration aliasing detected.");
        }

        var uniqueAccounts = new HashSet<object>(ReferenceEqualityComparer.Instance);
        foreach (var account in allAccounts)
        {
            Assert.That(account.Id, Is.EqualTo(accountId));
            Assert.That(uniqueAccounts.Add(account), Is.True, "Concurrent Account aliasing detected.");
            var item = account.RawCharacters.Single().RawInventory!.RawItems.Single();
            Assert.That(ReferenceEquals(item.RawDefinition, cachedItemDef), Is.True);
        }

        Assert.That(configHandler.Current, Is.Null);
        Assert.That(accountHandler.Current, Is.Null);
        Assert.That(
            ReferenceEquals(
                ConfigurationIdReferenceResolver.Instance.ResolveReference(cachedItemDef.Id.ToString()),
                cachedItemDef),
            Is.True);
    }

    private static async Task<List<GameConfiguration>> LoadConfigsWorkerAsync(
        Task startGate,
        GameConfigurationJsonObjectLoader loader,
        IIdReferenceHandler handler,
        Guid configId,
        int rounds)
    {
        await startGate.ConfigureAwait(false);
        var loaded = new List<GameConfiguration>(rounds);
        for (var round = 0; round < rounds; round++)
        {
            await using var ctx = new EntityDataContext();
            await ctx.Database.OpenConnectionAsync().ConfigureAwait(false);
            var cfg = (await loader.LoadObjectAsync<GameConfiguration>(configId, ctx).ConfigureAwait(false))!;
            Assert.That(handler.Current, Is.Null);
            AssertConfigurationGraphIntact(cfg, configId);
            loaded.Add(cfg);
        }

        return loaded;
    }

    private static async Task<List<Account>> LoadAccountsWorkerAsync(
        Task startGate,
        AccountJsonObjectLoader loader,
        IIdReferenceHandler handler,
        Guid accountId,
        int rounds)
    {
        await startGate.ConfigureAwait(false);
        var loaded = new List<Account>(rounds);
        for (var round = 0; round < rounds; round++)
        {
            await using var ctx = new EntityDataContext();
            await ctx.Database.OpenConnectionAsync().ConfigureAwait(false);
            var account = (await loader.LoadObjectAsync<Account>(accountId, ctx).ConfigureAwait(false))!;
            Assert.That(handler.Current, Is.Null);
            loaded.Add(account);
        }

        return loaded;
    }

    private static IIdReferenceHandler GetReferenceHandler(JsonObjectLoader loader)
    {
        var field = typeof(JsonObjectLoader).GetField("_referenceHandler", BindingFlags.Instance | BindingFlags.NonPublic);
        Assert.That(field, Is.Not.Null);
        return (IIdReferenceHandler)field!.GetValue(loader)!;
    }

    private static void AssertConfigurationGraphIntact(GameConfiguration cfg, Guid expectedId)
    {
        Assert.That(cfg.Id, Is.EqualTo(expectedId));
        Assert.That(cfg.RawItems, Has.Count.EqualTo(40));
        Assert.That(cfg.RawMaps, Has.Count.EqualTo(1));
        var map = cfg.RawMaps.Single();
        Assert.That(ReferenceEquals(map, map.RawSafezoneMap), Is.True);
        Assert.That(map.RawExitGates, Has.Count.EqualTo(1));
        Assert.That(ReferenceEquals(map, map.RawExitGates.Single().RawMap), Is.True);
    }

    private static async Task InitializeDatabaseAsync(string connectionString)
    {
        if (!ConnectionConfigurator.IsInitialized)
        {
            ConnectionConfigurator.Initialize(new StaticConnectionStringProvider(connectionString));
        }

        JsonConverterRegistry.RegisterConverter(new LocalizedStringJsonConverter());
        JsonConverterRegistry.RegisterConverter(new BinaryAsHexJsonConverter());

        var provider = new PersistenceContextProvider(NullLoggerFactory.Instance, null);
        using (await provider.ReCreateDatabaseAsync(dropExistingDatabase: false).ConfigureAwait(false))
        {
            // Schema created.
        }
    }

    private static async Task<(Guid ConfigId, Guid AccountId, ItemDefinition CachedItemDef)> SeedTestGraphAsync()
    {
        var configId = Guid.NewGuid();
        var mapId = Guid.NewGuid();
        var gateId = Guid.NewGuid();
        var accountId = Guid.NewGuid();
        var charId = Guid.NewGuid();
        var invId = Guid.NewGuid();
        var itemId = Guid.NewGuid();

        var config = new GameConfiguration
        {
            Id = configId,
            MaximumLevel = 400,
        };

        var map = new GameMapDefinition
        {
            Id = mapId,
            Number = 0,
            Name = "Lorencia",
        };
        map.RawSafezoneMap = map;
        var exitGate = new ExitGate
        {
            Id = gateId,
            RawMap = map,
            X1 = 120,
            Y1 = 120,
            X2 = 130,
            Y2 = 130,
        };
        map.RawExitGates.Add(exitGate);
        config.RawMaps.Add(map);

        ItemDefinition firstItemDef = null!;
        for (short i = 0; i < 40; i++)
        {
            var itemDef = new ItemDefinition
            {
                Id = Guid.NewGuid(),
                Group = 14,
                Number = i,
                Name = $"Item-{i}",
                Width = 1,
                Height = 1,
            };
            config.RawItems.Add(itemDef);
            firstItemDef ??= itemDef;
        }

        var charClass = new CharacterClass
        {
            Id = Guid.NewGuid(),
            Number = 0,
            Name = "Dark Knight",
            RawHomeMap = map,
        };
        config.RawCharacterClasses.Add(charClass);

        var inventory = new ItemStorage { Id = invId };
        inventory.RawItems.Add(new Item
        {
            Id = itemId,
            ItemSlot = 12,
            Durability = 1,
            RawDefinition = firstItemDef,
        });

        var character = new Character
        {
            Id = charId,
            Name = "Omu07Hero",
            CharacterSlot = 0,
            RawCharacterClass = charClass,
            RawCurrentMap = map,
            RawInventory = inventory,
        };

        var account = new Account
        {
            Id = accountId,
            LoginName = "omu07_user",
            PasswordHash = "test_hash",
            SecurityCode = "1234",
        };
        account.RawCharacters.Add(character);

        await using var ctx = new EntityDataContext();
        ctx.Add(config);
        ctx.Add(account);
        await ctx.SaveChangesAsync().ConfigureAwait(false);

        return (configId, accountId, firstItemDef);
    }

    private static byte[] CreateAccountJson(
        Guid itemDefinitionId,
        out Guid accountId,
        out Guid charId,
        out Guid itemId)
    {
        accountId = Guid.NewGuid();
        charId = Guid.NewGuid();
        var storageId = Guid.NewGuid();
        itemId = Guid.NewGuid();
        var json =
            $$"""
            {
              "$id": "{{accountId}}",
              "LoginName": "unit_account",
              "RawCharacters": [
                {
                  "$id": "{{charId}}",
                  "Name": "UnitHero",
                  "RawInventory": {
                    "$id": "{{storageId}}",
                    "RawItems": [
                      {
                        "$id": "{{itemId}}",
                        "ItemSlot": 12,
                        "RawDefinition": { "$ref": "{{itemDefinitionId}}" }
                      }
                    ]
                  }
                }
              ]
            }
            """;
        return Encoding.UTF8.GetBytes(json);
    }

    private sealed class StaticConnectionStringProvider : IDatabaseConnectionSettingProvider
    {
        private readonly string _connectionString;

        public StaticConnectionStringProvider(string connectionString)
        {
            this._connectionString = connectionString;
        }

        public Task? Initialization => null;

        public Task InitializeAsync(System.Threading.CancellationToken cancellationToken) => Task.CompletedTask;

        public ConnectionSetting GetConnectionSetting<TContextType>()
            where TContextType : DbContext =>
            this.GetConnectionSetting(typeof(TContextType));

        public ConnectionSetting GetConnectionSetting(Type contextType) =>
            new()
            {
                ContextTypeName = contextType.Name,
                ConnectionString = this._connectionString,
                DatabaseEngine = DatabaseEngine.Npgsql,
            };
    }
}

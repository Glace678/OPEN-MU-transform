// <copyright file="SoloTidesProjectionPgTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.PlugIns;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using Npgsql;

/// <summary>Opt-in roundtrip on a brand-new isolated loopback database. No database or schema is dropped.</summary>
[TestFixture, NonParallelizable]
public class SoloTidesProjectionPgTests
{
    private const string Database = "openmu_solo_projection_test";

    [Test]
    public async Task ProjectPlayRestartOffWithoutChangingConfigurationRowsAsync()
    {
        var raw = Environment.GetEnvironmentVariable("OPENMU_EMPTY_SOLO_PROJECTION_TEST_CS");
        if (string.IsNullOrEmpty(raw))
        {
            Assert.Ignore("Requires a new empty loopback PostgreSQL database named " + Database);
            return;
        }

        var settings = new NpgsqlConnectionStringBuilder(raw);
        Assert.That(settings.Host, Is.AnyOf("127.0.0.1","::1"), "test accepts only a single loopback IP literal");
        Assert.That(settings.Database, Is.EqualTo(Database));
        Assert.That(ConnectionConfigurator.IsInitialized, Is.False, "run this test alone in a fresh process");
        await using var conn = new NpgsqlConnection(settings.ConnectionString);
        await conn.OpenAsync();
        async Task<object?> Scalar(string sql)
        {
            await using var cmd = new NpgsqlCommand(sql,conn);
            return await cmd.ExecuteScalarAsync();
        }

        Assert.That(await Scalar("select current_database()"), Is.EqualTo(Database));
        Assert.That(await Scalar("select count(*) from pg_catalog.pg_tables where schemaname not in ('pg_catalog','information_schema')"), Is.EqualTo(0L),
            "will not modify an existing database: provision a new disposable database");
        ConnectionConfigurator.Initialize(new LocalSettings(settings.ConnectionString));
        JsonConverterRegistry.RegisterConverter(new LocalizedStringJsonConverter());
        JsonConverterRegistry.RegisterConverter(new BinaryAsHexJsonConverter());
        var db = new PersistenceContextProvider(NullLoggerFactory.Instance, null);
        using (await db.ReCreateDatabaseAsync(dropExistingDatabase:false))
        {
            await new VersionSeasonSix.DataInitialization(db,NullLoggerFactory.Instance).CreateInitialDataAsync(1,true);
        }

        async Task<string[]> Fingerprint(string schema)
        {
            var tables = new List<string>();
            await using (var cmd = new NpgsqlCommand("select tablename from pg_catalog.pg_tables where schemaname=@s order by tablename",conn))
            {
                cmd.Parameters.AddWithValue("s", schema);
                await using var reader = await cmd.ExecuteReaderAsync();
                while (await reader.ReadAsync()) tables.Add(reader.GetString(0));
            }

            Assert.That(tables, Is.Not.Empty);
            using var identifiers = new NpgsqlCommandBuilder();
            var rows = new List<string>();
            foreach (var table in tables)
            {
                var name = identifiers.QuoteIdentifier(schema) + "." + identifiers.QuoteIdentifier(table);
                // Exclude only the ONE intentionally mutable character field from the stock save fingerprint.
                var value = schema=="data" && table=="Character" ? "(to_jsonb(t)-'SoloTidesCleared')" : "to_jsonb(t)";
                var sql = $"select count(*)::text || ':' || coalesce(md5(string_agg(h,'' order by h)),'empty') from (select md5(({value})::text) h from {name} t) grouped";
                rows.Add(table + ":" + await Scalar(sql));
            }
            return rows.ToArray();
        }

        async Task<GameConfiguration> Read(PersistenceContextProvider provider)
        {
            using var context = provider.CreateNewConfigurationContext();
            return (await context.GetAsync<GameConfiguration>()).Single();
        }

        var beforeConfig = await Fingerprint("config");
        var beforeSave = await Fingerprint("data");
        var heroName = (string)(await Scalar("""select "Name" from data."Character" order by "Name" limit 1"""))!;
        Assert.That(heroName, Is.Not.Null.And.Not.Empty);
        var stock = await Read(db);
        SoloTidesRuntimeProjection.RejectLegacySolo(stock);
        var stockPower = stock.Items.Sum(i => i.BasePowerUpAttributes.Sum(p=>(double)p.BaseValue));
        await SoloTidesRuntimeProjection.InstallAsync(stock);
        await SoloTidesRuntimeProjection.InstallAsync(stock);
        Assert.That(SoloTides.IsEnabled(stock),Is.True);
        Assert.That(stock.Items.Sum(i=>i.BasePowerUpAttributes.Sum(p=>(double)p.BaseValue)),Is.Not.EqualTo(stockPower));
        var gear = stock.Items.First(x=>x.ItemSlot is not null);
        using (var attempted = db.CreateNewContext(stock))
        {
            attempted.Attach(gear);
            var old = gear.DropLevel;
            gear.DropLevel++;
            Assert.ThrowsAsync<InvalidOperationException>(async () => await attempted.SaveChangesAsync());
            gear.DropLevel = old;
        }

        using (var save=db.CreateNewPlayerContext(stock))
        {
            var account=await save.GetAccountByCharacterNameAsync(heroName);
            var hero=account!.Characters.Single(x=>x.Name==heroName);
            Assert.That(hero.SoloTidesCleared,Is.False);
            hero.SoloTidesCleared=true;
            Assert.That(await save.SaveChangesAsync(),Is.True);
        }

        Assert.That(await Fingerprint("config"),Is.EqualTo(beforeConfig));
        Assert.That(await Fingerprint("data"),Is.EqualTo(beforeSave));
        ConfigurationIdReferenceResolver.Instance.Clear();
        var fresh=new PersistenceContextProvider(NullLoggerFactory.Instance,null);
        var reloaded=await Read(fresh);
        Assert.That(SoloTides.IsEnabled(reloaded),Is.False);
        Assert.That(reloaded.Items.Sum(i=>i.BasePowerUpAttributes.Sum(p=>(double)p.BaseValue)),Is.EqualTo(stockPower));
        using var saved=fresh.CreateNewPlayerContext(reloaded);
        var reloadedAccount=await saved.GetAccountByCharacterNameAsync(heroName);
        Assert.That(reloadedAccount!.Characters.Single(x=>x.Name==heroName).SoloTidesCleared,Is.True);
        TestContext.Progress.WriteLine($"SOLO_TIDES_PG stockTables={beforeConfig.Length} dataTables={beforeSave.Length} restartOff=true");
    }

    private sealed class LocalSettings(string value) : IDatabaseConnectionSettingProvider
    {
        public Task? Initialization=>null;
        public Task InitializeAsync(CancellationToken cancellationToken)=>Task.CompletedTask;
        public ConnectionSetting GetConnectionSetting<T>() where T:DbContext=>this.GetConnectionSetting(typeof(T));
        public ConnectionSetting GetConnectionSetting(Type t)=>new(){ContextTypeName=t.Name, ConnectionString=value,DatabaseEngine=DatabaseEngine.Npgsql};
    }
}

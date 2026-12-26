// <copyright file="ConfigFileDatabaseConnectionStringProviderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.IO;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.AdminAuth;
using Npgsql;

/// <summary>
/// Tests for <see cref="ConfigFileDatabaseConnectionStringProvider"/> covering per-role pool budgets,
/// Npgsql auto-prepare defaults, differentiated OLTP command timeouts, and environment overrides.
/// </summary>
[TestFixture]
[NonParallelizable]
public class ConfigFileDatabaseConnectionStringProviderTests
{
    private static readonly string[] ManagedVariables =
    [
        ConfigFileDatabaseConnectionStringProvider.ConnectionSettingsFileVariableName,
        "DB_HOST",
        "DB_ADMIN_USER",
        "DB_ADMIN_PW",
        "OPENMU_DB_ADMIN_PASSWORD",
        "OPENMU_DB_CONFIG_PASSWORD",
        "OPENMU_DB_ACCOUNT_PASSWORD",
        "OPENMU_DB_FRIEND_PASSWORD",
        "OPENMU_DB_GUILD_PASSWORD",
        ConfigFileDatabaseConnectionStringProvider.AdminMaxPoolSizeVariableName,
        ConfigFileDatabaseConnectionStringProvider.ConfigMaxPoolSizeVariableName,
        ConfigFileDatabaseConnectionStringProvider.AccountMaxPoolSizeVariableName,
        ConfigFileDatabaseConnectionStringProvider.FriendMaxPoolSizeVariableName,
        ConfigFileDatabaseConnectionStringProvider.GuildMaxPoolSizeVariableName,
        ConfigFileDatabaseConnectionStringProvider.MaxAutoPrepareVariableName,
        ConfigFileDatabaseConnectionStringProvider.OltpCommandTimeoutVariableName,
    ];

    private readonly Dictionary<string, string?> savedEnvironment = new();

    /// <summary>
    /// Captures and initializes deterministic test environment variables before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this.savedEnvironment.Clear();
        foreach (var variable in ManagedVariables)
        {
            this.savedEnvironment[variable] = Environment.GetEnvironmentVariable(variable);
            Environment.SetEnvironmentVariable(variable, null);
        }

        Environment.SetEnvironmentVariable("OPENMU_DB_ADMIN_PASSWORD", "test-admin-pw");
        Environment.SetEnvironmentVariable("OPENMU_DB_CONFIG_PASSWORD", "test-config-pw");
        Environment.SetEnvironmentVariable("OPENMU_DB_ACCOUNT_PASSWORD", "test-account-pw");
        Environment.SetEnvironmentVariable("OPENMU_DB_FRIEND_PASSWORD", "test-friend-pw");
        Environment.SetEnvironmentVariable("OPENMU_DB_GUILD_PASSWORD", "test-guild-pw");
    }

    /// <summary>
    /// Restores the original process environment after each test.
    /// </summary>
    [TearDown]
    public void TearDown()
    {
        foreach (var pair in this.savedEnvironment)
        {
            Environment.SetEnvironmentVariable(pair.Key, pair.Value);
        }
    }

    /// <summary>
    /// Verifies default ConnectionSettings.xml values enforce per-role pool budgets under 100 total,
    /// auto-prepare on OLTP/config contexts, differentiated command timeouts, and shared pool keys.
    /// </summary>
    [Test]
    public void DefaultConnectionSettingsEnforcePoolBudgetsAutoPrepareAndTimeouts()
    {
        var provider = new ConfigFileDatabaseConnectionStringProvider();

        var entity = Parse(provider, typeof(EntityDataContext));
        var adminPanel = Parse(provider, typeof(AdminPanelContext));
        var typed = Parse(provider, typeof(TypedContext));
        var config = Parse(provider, typeof(ConfigurationContext));
        var account = Parse(provider, typeof(AccountContext));
        var trade = Parse(provider, typeof(TradeContext));
        var friend = Parse(provider, typeof(FriendContext));
        var guild = Parse(provider, typeof(GuildContext));

        var totalRolePoolBudget = entity.MaxPoolSize
            + config.MaxPoolSize
            + account.MaxPoolSize
            + friend.MaxPoolSize
            + guild.MaxPoolSize;

        Assert.Multiple(() =>
        {
            Assert.That(entity.MaxPoolSize, Is.EqualTo(15));
            Assert.That(config.MaxPoolSize, Is.EqualTo(15));
            Assert.That(account.MaxPoolSize, Is.EqualTo(35));
            Assert.That(friend.MaxPoolSize, Is.EqualTo(10));
            Assert.That(guild.MaxPoolSize, Is.EqualTo(10));
            Assert.That(totalRolePoolBudget, Is.LessThan(100));

            Assert.That(account.ConnectionString, Is.EqualTo(trade.ConnectionString));
            Assert.That(entity.ConnectionString, Is.EqualTo(adminPanel.ConnectionString));
            Assert.That(entity.ConnectionString, Is.EqualTo(typed.ConnectionString));

            Assert.That(config.MaxAutoPrepare, Is.EqualTo(64));
            Assert.That(config.AutoPrepareMinUsages, Is.EqualTo(2));
            Assert.That(account.MaxAutoPrepare, Is.EqualTo(64));
            Assert.That(account.AutoPrepareMinUsages, Is.EqualTo(2));
            Assert.That(friend.MaxAutoPrepare, Is.EqualTo(64));
            Assert.That(friend.AutoPrepareMinUsages, Is.EqualTo(2));
            Assert.That(guild.MaxAutoPrepare, Is.EqualTo(64));
            Assert.That(guild.AutoPrepareMinUsages, Is.EqualTo(2));

            Assert.That(account.CommandTimeout, Is.EqualTo(30));
            Assert.That(trade.CommandTimeout, Is.EqualTo(30));
            Assert.That(friend.CommandTimeout, Is.EqualTo(30));
            Assert.That(guild.CommandTimeout, Is.EqualTo(30));
            Assert.That(entity.CommandTimeout, Is.EqualTo(120));
            Assert.That(adminPanel.CommandTimeout, Is.EqualTo(120));
            Assert.That(typed.CommandTimeout, Is.EqualTo(120));
            Assert.That(config.CommandTimeout, Is.EqualTo(120));
        });
    }

    /// <summary>
    /// Verifies defaults are still enforced when a custom XML file omits pool, auto-prepare, and timeout keys.
    /// </summary>
    [Test]
    public void OmittedTuningKeysReceivePerRoleDefaults()
    {
        var tempFile = WriteMinimalSettingsFile();
        try
        {
            Environment.SetEnvironmentVariable(
                ConfigFileDatabaseConnectionStringProvider.ConnectionSettingsFileVariableName,
                tempFile);

            var provider = new ConfigFileDatabaseConnectionStringProvider();
            var entity = Parse(provider, typeof(EntityDataContext));
            var config = Parse(provider, typeof(ConfigurationContext));
            var account = Parse(provider, typeof(AccountContext));
            var trade = Parse(provider, typeof(TradeContext));
            var friend = Parse(provider, typeof(FriendContext));
            var guild = Parse(provider, typeof(GuildContext));

            Assert.Multiple(() =>
            {
                Assert.That(entity.MaxPoolSize, Is.EqualTo(15));
                Assert.That(entity.CommandTimeout, Is.EqualTo(120));
                Assert.That(config.MaxPoolSize, Is.EqualTo(15));
                Assert.That(config.MaxAutoPrepare, Is.EqualTo(64));
                Assert.That(config.AutoPrepareMinUsages, Is.EqualTo(2));
                Assert.That(config.CommandTimeout, Is.EqualTo(120));
                Assert.That(account.MaxPoolSize, Is.EqualTo(35));
                Assert.That(account.MaxAutoPrepare, Is.EqualTo(64));
                Assert.That(account.AutoPrepareMinUsages, Is.EqualTo(2));
                Assert.That(account.CommandTimeout, Is.EqualTo(30));
                Assert.That(account.ConnectionString, Is.EqualTo(trade.ConnectionString));
                Assert.That(friend.MaxPoolSize, Is.EqualTo(10));
                Assert.That(friend.CommandTimeout, Is.EqualTo(30));
                Assert.That(guild.MaxPoolSize, Is.EqualTo(10));
                Assert.That(guild.CommandTimeout, Is.EqualTo(30));
            });
        }
        finally
        {
            File.Delete(tempFile);
        }
    }

    /// <summary>
    /// Verifies optional environment variables override pool size, auto-prepare limit, and OLTP timeout.
    /// </summary>
    [Test]
    public void EnvironmentOverridesApplyToTargetRoles()
    {
        Environment.SetEnvironmentVariable("DB_HOST", "db.internal");
        Environment.SetEnvironmentVariable("DB_ADMIN_USER", "custom_admin");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.AdminMaxPoolSizeVariableName,
            "20");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.ConfigMaxPoolSizeVariableName,
            "12");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.AccountMaxPoolSizeVariableName,
            "50");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.FriendMaxPoolSizeVariableName,
            "8");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.GuildMaxPoolSizeVariableName,
            "9");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.MaxAutoPrepareVariableName,
            "96");
        Environment.SetEnvironmentVariable(
            ConfigFileDatabaseConnectionStringProvider.OltpCommandTimeoutVariableName,
            "15");

        var provider = new ConfigFileDatabaseConnectionStringProvider();
        var entity = Parse(provider, typeof(EntityDataContext));
        var config = Parse(provider, typeof(ConfigurationContext));
        var account = Parse(provider, typeof(AccountContext));
        var trade = Parse(provider, typeof(TradeContext));
        var friend = Parse(provider, typeof(FriendContext));
        var guild = Parse(provider, typeof(GuildContext));

        Assert.Multiple(() =>
        {
            Assert.That(entity.Host, Is.EqualTo("db.internal"));
            Assert.That(entity.Username, Is.EqualTo("custom_admin"));
            Assert.That(entity.MaxPoolSize, Is.EqualTo(20));
            Assert.That(entity.CommandTimeout, Is.EqualTo(120));

            Assert.That(config.MaxPoolSize, Is.EqualTo(12));
            Assert.That(config.MaxAutoPrepare, Is.EqualTo(96));
            Assert.That(config.CommandTimeout, Is.EqualTo(120));

            Assert.That(account.MaxPoolSize, Is.EqualTo(50));
            Assert.That(account.MaxAutoPrepare, Is.EqualTo(96));
            Assert.That(account.CommandTimeout, Is.EqualTo(15));
            Assert.That(account.ConnectionString, Is.EqualTo(trade.ConnectionString));

            Assert.That(friend.MaxPoolSize, Is.EqualTo(8));
            Assert.That(friend.CommandTimeout, Is.EqualTo(15));
            Assert.That(guild.MaxPoolSize, Is.EqualTo(9));
            Assert.That(guild.CommandTimeout, Is.EqualTo(15));
        });
    }

    /// <summary>
    /// Verifies non-positive or non-numeric tuning environment variables fail fast.
    /// </summary>
    /// <param name="variableName">The environment variable under test.</param>
    /// <param name="invalidValue">The invalid value to reject.</param>
    [TestCase(ConfigFileDatabaseConnectionStringProvider.AccountMaxPoolSizeVariableName, "0")]
    [TestCase(ConfigFileDatabaseConnectionStringProvider.AccountMaxPoolSizeVariableName, "-5")]
    [TestCase(ConfigFileDatabaseConnectionStringProvider.MaxAutoPrepareVariableName, "abc")]
    [TestCase(ConfigFileDatabaseConnectionStringProvider.OltpCommandTimeoutVariableName, "0")]
    [TestCase(ConfigFileDatabaseConnectionStringProvider.OltpCommandTimeoutVariableName, "-1")]
    public void InvalidTuningEnvironmentVariablesThrow(string variableName, string invalidValue)
    {
        Environment.SetEnvironmentVariable(variableName, invalidValue);
        var provider = new ConfigFileDatabaseConnectionStringProvider();

        var ex = Assert.Throws<InvalidOperationException>(
            () => provider.GetConnectionSetting<AccountContext>());
        Assert.That(ex!.Message, Does.Contain(variableName));
    }

    /// <summary>
    /// Verifies fail-fast credential validation remains active when a required password is missing.
    /// </summary>
    [Test]
    public void MissingPasswordStillFailsFast()
    {
        Environment.SetEnvironmentVariable("OPENMU_DB_ACCOUNT_PASSWORD", null);
        var provider = new ConfigFileDatabaseConnectionStringProvider();

        Assert.Throws<InvalidOperationException>(
            () => provider.GetConnectionSetting<AccountContext>());
    }

    private static NpgsqlConnectionStringBuilder Parse(
        ConfigFileDatabaseConnectionStringProvider provider,
        Type contextType)
    {
        var setting = provider.GetConnectionSetting(contextType);
        return new NpgsqlConnectionStringBuilder(setting.ConnectionString);
    }

    private static string WriteMinimalSettingsFile()
    {
        var path = Path.Combine(Path.GetTempPath(), $"openmu-minimal-conn-{Guid.NewGuid():N}.xml");
        const string xml = """
            <?xml version="1.0" encoding="utf-8" ?>
            <ConnectionSettings xmlns="http://www.munique.net/ConnectionSettings">
              <Connections>
                <Connection>
                  <ContextTypeName>MUnique.OpenMU.Persistence.EntityFramework.EntityDataContext</ContextTypeName>
                  <ConnectionString>Server=localhost;Port=5432;User Id=postgres;Password=__SET_BY_ENV__;Database=openmu;</ConnectionString>
                  <DatabaseEngine>Npgsql</DatabaseEngine>
                </Connection>
                <Connection>
                  <ContextTypeName>MUnique.OpenMU.Persistence.EntityFramework.ConfigurationContext</ContextTypeName>
                  <ConnectionString>Server=localhost;Port=5432;User Id=config;Password=__SET_BY_ENV__;Database=openmu;</ConnectionString>
                  <DatabaseEngine>Npgsql</DatabaseEngine>
                </Connection>
                <Connection>
                  <ContextTypeName>MUnique.OpenMU.Persistence.EntityFramework.AccountContext</ContextTypeName>
                  <ConnectionString>Server=localhost;Port=5432;User Id=account;Password=__SET_BY_ENV__;Database=openmu;</ConnectionString>
                  <DatabaseEngine>Npgsql</DatabaseEngine>
                </Connection>
                <Connection>
                  <ContextTypeName>MUnique.OpenMU.Persistence.EntityFramework.TradeContext</ContextTypeName>
                  <ConnectionString>Server=localhost;Port=5432;User Id=account;Password=__SET_BY_ENV__;Database=openmu;</ConnectionString>
                  <DatabaseEngine>Npgsql</DatabaseEngine>
                </Connection>
                <Connection>
                  <ContextTypeName>MUnique.OpenMU.Persistence.EntityFramework.FriendContext</ContextTypeName>
                  <ConnectionString>Server=localhost;Port=5432;User Id=friend;Password=__SET_BY_ENV__;Database=openmu;</ConnectionString>
                  <DatabaseEngine>Npgsql</DatabaseEngine>
                </Connection>
                <Connection>
                  <ContextTypeName>MUnique.OpenMU.Persistence.EntityFramework.GuildContext</ContextTypeName>
                  <ConnectionString>Server=localhost;Port=5432;User Id=guild;Password=__SET_BY_ENV__;Database=openmu;</ConnectionString>
                  <DatabaseEngine>Npgsql</DatabaseEngine>
                </Connection>
              </Connections>
            </ConnectionSettings>
            """;
        File.WriteAllText(path, xml);
        return path;
    }
}

// <copyright file="OfflinePlayerManagerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Offline;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Tests for <see cref="OfflinePlayerManager"/>.
/// </summary>
[TestFixture]
public class OfflinePlayerManagerTests
{
    private const string TestUserLoginName = "test";
    private const string TestPassword = "secret-password";
    private const string TestCharacterName = "testChar";

    private IGameContext _gameContext = null!;
    private IPersistenceContextProvider _contextProvider = null!;

    /// <summary>
    /// Sets up a fresh game context before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._gameContext = GameContextTestHelper.CreateGameContext();
        this._contextProvider = this._gameContext.PersistenceContextProvider;
    }

    /// <summary>
    /// Tests that <see cref="OfflinePlayerManager.StartAsync"/> returns true on success.
    /// </summary>
    [Test]
    public async ValueTask StartAsync_WithValidPlayer_ReturnsTrueAsync()
    {
        // Arrange
        var manager = new OfflinePlayerManager();
        var realPlayer = await this.CreatePlayerWithPersistedAccountAsync().ConfigureAwait(false);
        realPlayer.TryAddMoney(1_000_000);
        realPlayer.Attributes![Stats.Level] = 100;

        // Act
        var result = await manager.StartAsync(realPlayer, TestUserLoginName).ConfigureAwait(false);

        // Assert
        Assert.That(result, Is.True);
        Assert.That(manager.IsActive(TestUserLoginName), Is.True);
    }

    /// <summary>
    /// Tests that <see cref="OfflinePlayerManager.StartAsync"/> fails if the player has insufficient Zen.
    /// </summary>
    [Test]
    public async ValueTask StartAsync_WithInsufficientZen_ReturnsFalseAsync()
    {
        // Arrange
        var manager = new OfflinePlayerManager();
        var realPlayer = await this.CreatePlayerWithPersistedAccountAsync().ConfigureAwait(false);
        realPlayer.Money = 0; // No money
        realPlayer.Attributes![Stats.Level] = 100;

        // Act
        var result = await manager.StartAsync(realPlayer, TestUserLoginName).ConfigureAwait(false);

        // Assert
        Assert.That(result, Is.False);
        Assert.That(manager.IsActive(TestUserLoginName), Is.False);
    }

    /// <summary>
    /// Tests that <see cref="OfflinePlayerManager.StopAsync(string)"/> successfully stops a session.
    /// </summary>
    [Test]
    public async ValueTask StopAsync_WhenSessionActive_StopsSuccessfullyAsync()
    {
        // Arrange
        var manager = new OfflinePlayerManager();
        var realPlayer = await this.CreatePlayerWithPersistedAccountAsync().ConfigureAwait(false);
        realPlayer.TryAddMoney(1_000_000);
        realPlayer.Attributes![Stats.Level] = 100;

        var started = await manager.StartAsync(realPlayer, TestUserLoginName).ConfigureAwait(false);
        Assert.That(started, Is.True);
        Assert.That(manager.IsActive(TestUserLoginName), Is.True);

        // Act
        await manager.StopAsync(TestUserLoginName).ConfigureAwait(false);

        // Assert
        Assert.That(manager.IsActive(TestUserLoginName), Is.False);
    }

    /// <summary>
    /// Verifies that when <see cref="OfflinePlayer.StopAsync"/> throws during <see cref="OfflinePlayerManager.StopAsync(string)"/>,
    /// the lane is cleared, the owner is disposed, the login server slot is released, and subsequent login handover
    /// and offline restart succeed.
    /// </summary>
    [Test]
    public async Task StopAsync_WhenOwnerStopThrows_ClearsLaneAndAllowsHandoverAndRestartAsync()
    {
        var persistence = new InMemoryPersistenceContextProvider();
        var loginServer = new InMemoryLoginServer();
        var server = CreateServerContext(serverId: 1, persistence, loginServer);
        await SeedServerAccountAsync(persistence, server.Configuration, initialMoney: 500_000).ConfigureAwait(false);

        ThrowingStopOfflinePlayer? throwingOwner = null;
        server.OfflinePlayerManager.OfflinePlayerFactory = ctx =>
        {
            if (throwingOwner is null)
            {
                throwingOwner = new ThrowingStopOfflinePlayer(ctx, failInit: false);
                return throwingOwner;
            }

            return new OfflinePlayer(ctx);
        };

        var realPlayer = await CreateEnteredServerPlayerAsync(server).ConfigureAwait(false);
        Assert.That(await server.OfflinePlayerManager.StartAsync(realPlayer, TestUserLoginName).ConfigureAwait(false), Is.True);
        Assert.That(server.OfflinePlayerManager.IsActive(TestUserLoginName), Is.True);

        var handoverClient = await CreateLoginScreenPlayerAsync(server).ConfigureAwait(false);
        var loginAction = new LoginAction();
        await loginAction.LoginAsync(handoverClient, TestUserLoginName, TestPassword).ConfigureAwait(false);

        Assert.That(handoverClient.LastLoginResult, Is.EqualTo(LoginResult.ConnectionError));
        Assert.That(throwingOwner!.IsDisposed, Is.True);
        Assert.That(server.OfflinePlayerManager.IsActive(TestUserLoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.TrackedAccountGateCount, Is.Zero);
        Assert.That((await loginServer.GetSnapshotAsync().ConfigureAwait(false)).ContainsKey(TestUserLoginName), Is.False);

        var retryClient = await CreateLoginScreenPlayerAsync(server).ConfigureAwait(false);
        await loginAction.LoginAsync(retryClient, TestUserLoginName, TestPassword).ConfigureAwait(false);
        Assert.That(retryClient.LastLoginResult, Is.EqualTo(LoginResult.Ok));
        Assert.That(retryClient.Account, Is.Not.Null);
        await loginServer.LogOffAsync(TestUserLoginName, server.Id).ConfigureAwait(false);

        var restartPlayer = await CreateEnteredServerPlayerAsync(server).ConfigureAwait(false);
        Assert.That(await server.OfflinePlayerManager.StartAsync(restartPlayer, TestUserLoginName).ConfigureAwait(false), Is.True);
        Assert.That(server.OfflinePlayerManager.IsActive(TestUserLoginName), Is.True);

        await server.OfflinePlayerManager.StopAsync(TestUserLoginName).ConfigureAwait(false);
        Assert.That(server.OfflinePlayerManager.IsActive(TestUserLoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.TrackedAccountGateCount, Is.Zero);
    }

    /// <summary>
    /// Verifies that when rollback <see cref="OfflinePlayer.StopAsync"/> throws during a failed
    /// <see cref="OfflinePlayerManager.StartAsync"/>, the rollback ghost is still disposed, the login server slot
    /// is released, and the initial Zen fee is refunded.
    /// </summary>
    [Test]
    public async Task StartAsync_WhenRollbackGhostStopThrows_DisposesGhostReleasesLoginAndRefundsZenAsync()
    {
        const int initialMoney = 100_000;
        var persistence = new InMemoryPersistenceContextProvider();
        var loginServer = new InMemoryLoginServer();
        var server = CreateServerContext(serverId: 1, persistence, loginServer);
        ConfigureMuHelperCost(server, costPerStage: 10);
        await SeedServerAccountAsync(persistence, server.Configuration, initialMoney).ConfigureAwait(false);

        ThrowingStopOfflinePlayer? rollbackGhost = null;
        server.OfflinePlayerManager.OfflinePlayerFactory = ctx =>
        {
            rollbackGhost = new ThrowingStopOfflinePlayer(ctx, failInit: true);
            return rollbackGhost;
        };

        var realPlayer = await CreateEnteredServerPlayerAsync(server).ConfigureAwait(false);
        realPlayer.Attributes![Stats.Level] = 100;

        var started = await server.OfflinePlayerManager.StartAsync(realPlayer, TestUserLoginName).ConfigureAwait(false);

        Assert.That(started, Is.False);
        Assert.That(rollbackGhost, Is.Not.Null);
        Assert.That(rollbackGhost!.StopAttempted, Is.True);
        Assert.That(rollbackGhost.IsDisposed, Is.True);
        Assert.That(server.OfflinePlayerManager.IsActive(TestUserLoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.TrackedAccountGateCount, Is.Zero);
        Assert.That((await loginServer.GetSnapshotAsync().ConfigureAwait(false)).ContainsKey(TestUserLoginName), Is.False);

        using var verifyCtx = persistence.CreateNewPlayerContext(server.Configuration);
        var account = await verifyCtx.GetAccountByLoginNameAsync(TestUserLoginName).ConfigureAwait(false);
        var character = account!.Characters.First(c => c.Name == TestCharacterName);
        Assert.That(character.Inventory!.Money, Is.EqualTo(initialMoney));
    }

    /// <summary>
    /// Verifies that starting an offline session registers the account on <see cref="ILoginServer"/>,
    /// blocks duplicate login from another <see cref="GameServerContext"/>, and releases the registration on stop.
    /// </summary>
    [Test]
    public async Task StartAsync_RegistersLoginServerSlot_BlocksCrossServerLoginAndReleasesOnStopAsync()
    {
        var persistence = new InMemoryPersistenceContextProvider();
        var loginServer = new InMemoryLoginServer();
        var server1 = CreateServerContext(serverId: 1, persistence, loginServer);
        var server2 = CreateServerContext(serverId: 2, persistence, loginServer);
        await SeedServerAccountAsync(persistence, server1.Configuration, initialMoney: 500_000).ConfigureAwait(false);

        var realPlayer = await CreateEnteredServerPlayerAsync(server1).ConfigureAwait(false);
        Assert.That(await server1.OfflinePlayerManager.StartAsync(realPlayer, TestUserLoginName).ConfigureAwait(false), Is.True);

        var snapshotDuringOffline = await loginServer.GetSnapshotAsync().ConfigureAwait(false);
        Assert.That(snapshotDuringOffline.TryGetValue(TestUserLoginName, out var registeredServerId), Is.True);
        Assert.That(registeredServerId, Is.EqualTo(server1.Id));

        var crossServerClient = await CreateLoginScreenPlayerAsync(server2).ConfigureAwait(false);
        var loginAction = new LoginAction();
        await loginAction.LoginAsync(crossServerClient, TestUserLoginName, TestPassword).ConfigureAwait(false);

        Assert.That(crossServerClient.LastLoginResult, Is.EqualTo(LoginResult.AccountAlreadyConnected));
        Assert.That(crossServerClient.Account, Is.Null);
        Assert.That(server1.OfflinePlayerManager.IsActive(TestUserLoginName), Is.True);

        await server1.OfflinePlayerManager.StopAsync(TestUserLoginName).ConfigureAwait(false);
        Assert.That((await loginServer.GetSnapshotAsync().ConfigureAwait(false)).ContainsKey(TestUserLoginName), Is.False);

        var afterStopClient = await CreateLoginScreenPlayerAsync(server2).ConfigureAwait(false);
        await loginAction.LoginAsync(afterStopClient, TestUserLoginName, TestPassword).ConfigureAwait(false);
        Assert.That(afterStopClient.LastLoginResult, Is.EqualTo(LoginResult.Ok));
        Assert.That(afterStopClient.Account, Is.Not.Null);
    }

    private static GameServerContext CreateServerContext(
        byte serverId,
        InMemoryPersistenceContextProvider persistence,
        ILoginServer loginServer)
    {
        using var cfgCtx = persistence.CreateNewContext();
        var gameConfig = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        gameConfig.MaximumPartySize = 5;
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.MaximumVaultMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);
        gameConfig.GlobalBaseAttributeValues.Add(
            cfgCtx.CreateNew<ConstValueAttribute>(1, Stats.MoneyAmountRate, AggregateType.AddRaw));

        var mapDef = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        mapDef.Number = 0;
        mapDef.Name = "Lorencia";
        mapDef.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(mapDef);
        gameConfig.CharacterClasses.Add(TransitionTestData.CreateClass(cfgCtx, mapDef, true));

        var serverDef = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameServerDefinition>();
        serverDef.ServerID = serverId;
        serverDef.GameConfiguration = gameConfig;
        serverDef.ServerConfiguration =
            cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameServerConfiguration>();
        serverDef.ServerConfiguration.MaximumPlayers = 100;
        serverDef.ServerConfiguration.Maps.Add(mapDef);

        var plugInConfigs = new List<PlugInConfiguration>
        {
            new()
            {
                TypeId = new Guid("E90A72C3-0459-4323-B6D3-171F88D35542"),
                IsActive = true,
            },
        };

        var mapInitializer = new MapInitializer(
            gameConfig,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var server = new GameServerContext(
            serverDef,
            Mock.Of<IGuildServer>(),
            Mock.Of<IEventPublisher>(),
            loginServer,
            Mock.Of<IFriendServer>(),
            persistence,
            mapInitializer,
            NullLoggerFactory.Instance,
            new PlugInManager(plugInConfigs, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = server.PlugInManager;
        mapInitializer.PathFinderPool = server.PathFinderPool;
        return server;
    }

    private static void ConfigureMuHelperCost(GameServerContext server, int costPerStage)
    {
        var feature = server.FeaturePlugIns.GetPlugIn<MuHelperFeaturePlugIn>()!;
        feature.Configuration = new MuHelperConfiguration
        {
            PayInterval = TimeSpan.FromHours(1),
            StageInterval = TimeSpan.FromHours(2),
            CostPerStage = [costPerStage],
        };
    }

    private static async ValueTask SeedServerAccountAsync(
        IPersistenceContextProvider persistence,
        GameConfiguration config,
        int initialMoney)
    {
        using var ctx = persistence.CreateNewPlayerContext(config);
        var account = ctx.CreateNew<Account>();
        account.LoginName = TestUserLoginName;
        account.PasswordHash = BCrypt.Net.BCrypt.HashPassword(TestPassword);
        account.State = AccountState.Normal;

        var character = ctx.CreateNew<Character>();
        character.Name = TestCharacterName;
        character.CharacterClass = config.CharacterClasses.First();
        character.CurrentMap = config.Maps.First();
        character.PositionX = 11;
        character.PositionY = 11;
        character.Inventory = ctx.CreateNew<ItemStorage>();
        character.Inventory.Money = initialMoney;
        foreach (var attr in character.CharacterClass.StatAttributes)
        {
            character.Attributes.Add(ctx.CreateNew<StatAttribute>(attr.Attribute!, attr.BaseValue));
        }

        account.Characters.Add(character);
        await ctx.SaveChangesAsync().ConfigureAwait(false);
    }

    private static async ValueTask<RecordingLoginPlayer> CreateEnteredServerPlayerAsync(GameServerContext server)
    {
        var player = new RecordingLoginPlayer(server);
        player.PlayerDisconnected += async outgoing =>
        {
            await server.LoginServer.LogOffAsync(TestUserLoginName, server.Id).ConfigureAwait(false);
            await outgoing.DisposeAsync().ConfigureAwait(false);
        };

        await server.AddPlayerAsync(player).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        var account = await player.PersistenceContext.GetAccountByLoginNameAsync(TestUserLoginName).ConfigureAwait(false);
        player.Account = account;
        player.IsAlive = true;
        await server.LoginServer.TryLoginAsync(TestUserLoginName, server.Id).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(account!.Characters.First()).ConfigureAwait(false);
        return player;
    }

    private static async ValueTask<RecordingLoginPlayer> CreateLoginScreenPlayerAsync(GameServerContext server)
    {
        var player = new RecordingLoginPlayer(server);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        return player;
    }

    /// <summary>
    /// Creates a player whose account is stored in the in-memory repository,
    /// so that <see cref="OfflinePlayer.InitializeAsync"/> can find it.
    /// </summary>
    private async ValueTask<Player> CreatePlayerWithPersistedAccountAsync()
    {
        var config = this._gameContext.Configuration;

        // Create persisted account + character in the in-memory repository.
        using (var ctx = this._contextProvider.CreateNewPlayerContext(config))
        {
            var account = ctx.CreateNew<Account>();
            account.LoginName = TestUserLoginName;

            var character = ctx.CreateNew<Character>();
            character.Name = TestCharacterName;

            if (config.CharacterClasses.FirstOrDefault() is { } existingClass)
            {
                character.CharacterClass = existingClass;
            }
            else
            {
                // Build a minimal CharacterClass so OnPlayerEnteredWorldAsync does not throw.
                var characterClass = ctx.CreateNew<CharacterClass>();
                characterClass.HomeMap = config.Maps.FirstOrDefault();
                character.CharacterClass = characterClass;
            }

            account.Characters.Add(character);
            await ctx.SaveChangesAsync().ConfigureAwait(false);
        }

        var player = await PlayerTestHelper.CreatePlayerAsync(this._gameContext).ConfigureAwait(false);
        player.Account!.LoginName = TestUserLoginName;

        // Ensure the mock character name matches the persisted one.
        var mockCharacter = player.SelectedCharacter!;
        mockCharacter.Name = TestCharacterName;
        mockCharacter.CharacterClass ??= player.Account.UnlockedCharacterClasses.FirstOrDefault();
        if (mockCharacter.CharacterClass is null && config.CharacterClasses.FirstOrDefault() is { } cc)
        {
            mockCharacter.CharacterClass = cc;
        }

        return player;
    }

    private sealed class InMemoryLoginServer : ILoginServer
    {
        private readonly Dictionary<string, byte> _connectedAccounts = new(StringComparer.OrdinalIgnoreCase);
        private readonly object _sync = new();

        public ValueTask<Dictionary<string, byte>> GetSnapshotAsync()
        {
            lock (this._sync)
            {
                return ValueTask.FromResult(new Dictionary<string, byte>(
                    this._connectedAccounts,
                    StringComparer.OrdinalIgnoreCase));
            }
        }

        public Task<bool> TryLoginAsync(string accountName, byte serverId)
        {
            lock (this._sync)
            {
                if (this._connectedAccounts.ContainsKey(accountName))
                {
                    return Task.FromResult(false);
                }

                this._connectedAccounts.Add(accountName, serverId);
                return Task.FromResult(true);
            }
        }

        public ValueTask LogOffAsync(string accountName, byte serverId)
        {
            lock (this._sync)
            {
                if (this._connectedAccounts.TryGetValue(accountName, out var currentServerId)
                    && currentServerId == serverId)
                {
                    this._connectedAccounts.Remove(accountName);
                }
            }

            return ValueTask.CompletedTask;
        }
    }

    private sealed class ThrowingStopOfflinePlayer(IGameContext gameContext, bool failInit)
        : OfflinePlayer(gameContext)
    {
        public bool StopAttempted { get; private set; }

        public override ValueTask StopAsync()
        {
            this.StopAttempted = true;
            throw new InvalidOperationException("Simulated stop failure.");
        }

        protected override void StartIntelligence()
        {
            if (failInit)
            {
                throw new InvalidOperationException("Simulated initialization failure.");
            }

            base.StartIntelligence();
        }
    }

    private sealed class RecordingLoginPlayer : Player
    {
        private readonly RecordingViewContainer _views;

        public RecordingLoginPlayer(IGameContext gameContext)
            : base(gameContext)
        {
            this._views = new RecordingViewContainer(new RecordingLoginView(this), new NoOpLogoutView());
        }

        public LoginResult? LastLoginResult { get; set; }

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => this._views;

        private sealed class RecordingViewContainer(
            IShowLoginResultPlugIn loginView,
            ILogoutPlugIn logoutView) : ICustomPlugInContainer<IViewPlugIn>
        {
            private readonly MockViewPlugInContainer _fallback = new();

            public T? GetPlugIn<T>()
                where T : class, IViewPlugIn
            {
                if (typeof(T) == typeof(IShowLoginResultPlugIn))
                {
                    return (T)loginView;
                }

                if (typeof(T) == typeof(ILogoutPlugIn))
                {
                    return (T)logoutView;
                }

                return this._fallback.GetPlugIn<T>();
            }
        }

        private sealed class RecordingLoginView(RecordingLoginPlayer owner) : IShowLoginResultPlugIn
        {
            public ValueTask ShowLoginResultAsync(LoginResult loginResult)
            {
                owner.LastLoginResult = loginResult;
                return ValueTask.CompletedTask;
            }
        }

        private sealed class NoOpLogoutView : ILogoutPlugIn
        {
            public ValueTask LogoutAsync(LogoutType logoutType) => ValueTask.CompletedTask;
        }
    }
}

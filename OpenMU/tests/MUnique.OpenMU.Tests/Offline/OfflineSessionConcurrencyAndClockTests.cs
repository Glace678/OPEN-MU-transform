// <copyright file="OfflineSessionConcurrencyAndClockTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Offline;

using System.Collections.Concurrent;
using System.Threading;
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
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Deterministic concurrency barrier and virtual clock tests for <see cref="OfflinePlayerManager"/>,
/// <see cref="OfflinePlayer"/>, <see cref="OfflinePlayerMuHelper"/>, and <see cref="LoginAction"/>.
/// </summary>
[TestFixture]
public class OfflineSessionConcurrencyAndClockTests
{
    private const string LoginName = "RaceUser";
    private const string Password = "secret-password";
    private const string CharacterName = "RaceHero";

    /// <summary>
    /// Verifies Defect A fix: while <see cref="OfflinePlayerManager.StartAsync"/> is paused mid-save
    /// disconnecting the real player, no uninitialized sentinel is exposed and a concurrent reconnect
    /// waits until startup finishes and cleanly stops/saves the offline session before reading DB state.
    /// </summary>
    [Test]
    public async Task StartAsync_MidDisconnectSave_BlocksConcurrentLoginUntilCommittedAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var (server, persistence, _) = CreateServerEnvironment(clock);
        await SeedAccountAsync(persistence, server.Configuration, initialMoney: 500_000).ConfigureAwait(false);

        var realPlayer = await CreateEnteredRealPlayerAsync(server).ConfigureAwait(false);
        var saveEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSave = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        persistence.SetNextSaveBarrier(saveEntered, releaseSave);

        var startTask = server.OfflinePlayerManager.StartAsync(realPlayer, LoginName).AsTask();
        await saveEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(server.OfflinePlayerManager.IsActive(LoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.OfflinePlayers, Is.Empty);

        var reconnecting = await CreateLoginScreenPlayerAsync(server).ConfigureAwait(false);
        var loginAction = new LoginAction();
        var loginTask = loginAction.LoginAsync(reconnecting, LoginName, Password).AsTask();
        await Task.Yield();
        Assert.That(loginTask.IsCompleted, Is.False);

        releaseSave.SetResult();
        var started = await startTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await loginTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(started, Is.True);
        Assert.That(reconnecting.LastLoginResult, Is.EqualTo(LoginResult.Ok));
        Assert.That(reconnecting.Account, Is.Not.Null);
        Assert.That(server.OfflinePlayerManager.IsActive(LoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.TrackedAccountGateCount, Is.EqualTo(0));
    }

    /// <summary>Shutdown joins a starting handover without ever publishing the partially initialized owner.</summary>
    [Test]
    public async Task ShutdownDuringOutgoingSaveJoinsBeforeReturningAsync()
    {
        var persistence = new BarrierPersistenceProvider();
        var host = CreateHost(persistence);
        var listener = new InProcessListener();
        host.AddListener(listener);
        await host.StartAsync().ConfigureAwait(false);
        var server = (GameServerContext)host.Context;
        await SeedAccountAsync(persistence, server.Configuration, initialMoney: 500_000).ConfigureAwait(false);
        var real = await CreateEnteredRealPlayerAsync(server, listener).ConfigureAwait(false);
        Assert.That(await real.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        var entered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        persistence.SetNextSaveBarrier(entered, release);
        var manager = server.OfflinePlayerManager;
        var command = new OfflineLevelingChatCommandPlugIn();
        var packet = real.RunPersistenceExclusiveAsync(async () =>
        {
            await command.HandleCommandAsync(real, command.Key).ConfigureAwait(false);
            Assert.That(manager.TrackedAccountGateCount, Is.EqualTo(1), "reserve before a new login can overtake");
        }).AsTask();
        await entered.Task.WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
        var stopped = host.ShutdownAsync().AsTask();
        try
        {
            Assert.That(stopped.IsCompleted, Is.False);
            await packet.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        }
        finally
        {
            release.TrySetResult();
            await stopped.WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
        }

        Assert.That(real.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
        Assert.That(manager.OfflinePlayers, Is.Empty);
        Assert.That(host.ServerState, Is.EqualTo(ServerState.Stopped));
        Assert.That(server.PlayerCount, Is.Zero);
        Assert.That(manager.TrackedAccountGateCount, Is.Zero);
    }

    /// <summary>
    /// Verifies Defect B fix: two concurrent <see cref="LoginAction"/> requests racing to preempt an active
    /// offline session are strictly serialized behind the account gate;
    /// neither reads the account before the offline session finishes saving, and exactly one login succeeds.
    /// </summary>
    [Test]
    public async Task ConcurrentLogins_DuringOfflineHandover_WaitForOfflineSaveAndAllowSingleWinnerAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var (server, persistence, _) = CreateServerEnvironment(clock);
        await SeedAccountAsync(persistence, server.Configuration, initialMoney: 500_000).ConfigureAwait(false);

        var realPlayer = await CreateEnteredRealPlayerAsync(server).ConfigureAwait(false);
        var started = await server.OfflinePlayerManager.StartAsync(realPlayer, LoginName).ConfigureAwait(false);
        Assert.That(started, Is.True);

        var saveEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseSave = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        persistence.SetNextSaveBarrier(saveEntered, releaseSave);
        var baselineVersion = persistence.CommittedSaveCount;

        var clientA = await CreateLoginScreenPlayerAsync(server).ConfigureAwait(false);
        var clientB = await CreateLoginScreenPlayerAsync(server).ConfigureAwait(false);
        var loginAction = new LoginAction();

        var loginTaskA = loginAction.LoginAsync(clientA, LoginName, Password).AsTask();
        await saveEntered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var loginTaskB = loginAction.LoginAsync(clientB, LoginName, Password).AsTask();
        await Task.Yield();
        Assert.That(loginTaskB.IsCompleted, Is.False);

        persistence.ClearObservedReadVersions();
        releaseSave.SetResult();
        await Task.WhenAll(loginTaskA, loginTaskB).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var results = new[] { clientA.LastLoginResult, clientB.LastLoginResult };
        Assert.That(results, Has.One.EqualTo(LoginResult.Ok));
        Assert.That(results, Has.One.EqualTo(LoginResult.AccountAlreadyConnected));
        Assert.That(persistence.ObservedReadVersions, Is.Not.Empty);
        Assert.That(persistence.ObservedReadVersions, Is.All.GreaterThan(baselineVersion));
    }

    /// <summary>
    /// Verifies Defect C fix: a delayed generation-1 instance self-stop lease never kills a newly started
    /// generation-2 offline session for the same account, and stopping generation-2 leaves zero leaked gates.
    /// </summary>
    [Test]
    public async Task StaleGenerationLeaseStop_DoesNotTerminateNewerOfflineSessionAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var (server, persistence, _) = CreateServerEnvironment(clock);
        await SeedAccountAsync(persistence, server.Configuration, initialMoney: 800_000).ConfigureAwait(false);

        var playerGen1 = await CreateEnteredRealPlayerAsync(server).ConfigureAwait(false);
        Assert.That(await server.OfflinePlayerManager.StartAsync(playerGen1, LoginName).ConfigureAwait(false), Is.True);
        Assert.That(server.OfflinePlayerManager.TryGetPlayer(LoginName, out var offlineGen1), Is.True);
        var staleLease = offlineGen1!.SessionLease!;

        await server.OfflinePlayerManager.StopAsync(LoginName).ConfigureAwait(false);
        Assert.That(server.OfflinePlayerManager.IsActive(LoginName), Is.False);

        var playerGen2 = await CreateEnteredRealPlayerAsync(server).ConfigureAwait(false);
        Assert.That(await server.OfflinePlayerManager.StartAsync(playerGen2, LoginName).ConfigureAwait(false), Is.True);
        Assert.That(server.OfflinePlayerManager.TryGetPlayer(LoginName, out var offlineGen2), Is.True);
        Assert.That(offlineGen2!.SessionLease!.Generation, Is.GreaterThan(staleLease.Generation));

        var stoppedByStale = await server.OfflinePlayerManager.StopAsync(staleLease).ConfigureAwait(false);
        Assert.That(stoppedByStale, Is.False);
        Assert.That(server.OfflinePlayerManager.IsActive(LoginName), Is.True);

        await server.OfflinePlayerManager.StopAsync(LoginName).ConfigureAwait(false);
        Assert.That(server.OfflinePlayerManager.IsActive(LoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.TrackedAccountGateCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Fast-forwards 6 hours on <see cref="ManualVirtualTimeProvider"/> in milliseconds to verify
    /// multi-stage Zen fee escalation, aggression/revenge/death-site avoidance decay, and bankruptcy self-stop.
    /// </summary>
    [Test]
    public async Task VirtualClock_FastForwardsSixHoursOfZenEscalationMemoryDecayAndSelfStopAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var (server, persistence, _) = CreateServerEnvironment(clock);
        ConfigureMuHelperStages(server);
        await SeedAccountAsync(persistence, server.Configuration, initialMoney: 3_500).ConfigureAwait(false);

        var realPlayer = await CreateEnteredRealPlayerAsync(server).ConfigureAwait(false);
        realPlayer.Attributes![Stats.Level] = 10;
        Assert.That(await server.OfflinePlayerManager.StartAsync(realPlayer, LoginName).ConfigureAwait(false), Is.True);
        Assert.That(server.OfflinePlayerManager.TryGetPlayer(LoginName, out var offline), Is.True);
        offline!.Attributes![Stats.Level] = 10;

        await clock.AdvanceSteppedAsync(TimeSpan.FromSeconds(2), TimeSpan.FromMilliseconds(250)).ConfigureAwait(false);
        await Task.Delay(15).ConfigureAwait(false);
        var moneyAfterWarmup = offline.Money;

        var attacker = await CreateAggressorOnMapAsync(server, new Point(10, 10)).ConfigureAwait(false);
        offline.RegisterAggressor(attacker);
        Assert.That(offline.RecentAggressor, Is.SameAs(attacker));

        await AdvanceUntilNextFeeDeductionAsync(clock, offline, moneyAfterWarmup).ConfigureAwait(false);
        Assert.That(offline.Money, Is.LessThan(moneyAfterWarmup));
        Assert.That(offline.RecentAggressor, Is.Null);

        VerifyRevengeAndAvoidanceVirtualExpiry(clock, offline, attacker);

        offline.Money = 150;
        await AdvanceUntilBankruptcySelfStopAsync(clock, server).ConfigureAwait(false);

        Assert.That(server.OfflinePlayerManager.IsActive(LoginName), Is.False);
        Assert.That(server.OfflinePlayerManager.TrackedAccountGateCount, Is.EqualTo(0));
    }

    private static async ValueTask<Player> CreateAggressorOnMapAsync(GameServerContext server, Point position)
    {
        var attacker = await PlayerTestHelper.CreatePlayerAsync(server).ConfigureAwait(false);
        attacker.SelectedCharacter!.Name = "AggressorHero";
        var gate = new MUnique.OpenMU.Persistence.BasicModel.ExitGate
        {
            Map = server.Configuration.Maps.First(),
            X1 = position.X,
            X2 = position.X,
            Y1 = position.Y,
            Y2 = position.Y,
        };

        await attacker.WarpToAsync(gate).ConfigureAwait(false);
        await attacker.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        return attacker;
    }

    private static async ValueTask AdvanceUntilNextFeeDeductionAsync(
        ManualVirtualTimeProvider clock,
        OfflinePlayer offline,
        int baselineMoney)
    {
        await clock.AdvanceSteppedAsync(TimeSpan.FromMinutes(65), TimeSpan.FromMinutes(10)).ConfigureAwait(false);
        for (var spin = 0; spin < 40 && offline.Money >= baselineMoney; spin++)
        {
            clock.Advance(TimeSpan.FromMinutes(1));
            await Task.Delay(5).ConfigureAwait(false);
        }
    }

    private static void VerifyRevengeAndAvoidanceVirtualExpiry(
        ManualVirtualTimeProvider clock,
        OfflinePlayer offline,
        Player attacker)
    {
        offline.RegisterDeathByPlayer(attacker);
        offline.ArmRevengeAfterRespawn();
        Assert.That(offline.TryGetRevengeDestination(offline.CurrentMap!.Definition, out _), Is.True);
        clock.Advance(TimeSpan.FromMinutes(4));
        Assert.That(offline.TryGetRevengeDestination(offline.CurrentMap.Definition, out _), Is.False);

        offline.RegisterDeathByPlayer(attacker);
        Assert.That(offline.TryGetDeathSiteToAvoid(offline.CurrentMap.Definition, out _), Is.True);
        clock.Advance(TimeSpan.FromMinutes(11));
        Assert.That(offline.TryGetDeathSiteToAvoid(offline.CurrentMap.Definition, out _), Is.False);
    }

    private static async ValueTask AdvanceUntilBankruptcySelfStopAsync(
        ManualVirtualTimeProvider clock,
        GameServerContext server)
    {
        for (var step = 0; step < 20 && server.OfflinePlayerManager.IsActive(LoginName); step++)
        {
            await clock.AdvanceSteppedAsync(TimeSpan.FromMinutes(30), TimeSpan.FromMinutes(10)).ConfigureAwait(false);
            await Task.Delay(10).ConfigureAwait(false);
        }

        for (var wait = 0; wait < 50 && server.OfflinePlayerManager.IsActive(LoginName); wait++)
        {
            await Task.Delay(10).ConfigureAwait(false);
        }
    }

    private static (GameServerContext Server, BarrierPersistenceProvider Persistence, InMemoryLoginTracker Logins)
        CreateServerEnvironment(TimeProvider clock)
    {
        var persistence = new BarrierPersistenceProvider();
        var serverDef = CreateDefinition(persistence);
        var gameConfig = serverDef.GameConfiguration!;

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
        var loginTracker = new InMemoryLoginTracker();
        var server = new GameServerContext(
            serverDef,
            new Mock<IGuildServer>().Object,
            new Mock<IEventPublisher>().Object,
            loginTracker.CreateMock().Object,
            new Mock<IFriendServer>().Object,
            persistence,
            mapInitializer,
            NullLoggerFactory.Instance,
            new PlugInManager(plugInConfigs, NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator())
        {
            TimeProvider = clock,
        };
        mapInitializer.PlugInManager = server.PlugInManager;
        mapInitializer.PathFinderPool = server.PathFinderPool;
        return (server, persistence, loginTracker);
    }

    private static GameServerDefinition CreateDefinition(BarrierPersistenceProvider persistence)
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
        var gate = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.ExitGate>();
        gate.Map = mapDef;
        gate.X1 = 10;
        gate.X2 = 12;
        gate.Y1 = 10;
        gate.Y2 = 12;
        gate.IsSpawnGate = true;
        mapDef.ExitGates.Add(gate);
        gameConfig.Maps.Add(mapDef);

        gameConfig.CharacterClasses.Add(TransitionTestData.CreateClass(cfgCtx, mapDef, true));

        var serverDef = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameServerDefinition>();
        serverDef.GameConfiguration = gameConfig;
        serverDef.ServerConfiguration =
            cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameServerConfiguration>();
        serverDef.ServerConfiguration.MaximumPlayers = 100;
        serverDef.ServerConfiguration.Maps.Add(mapDef);
        return serverDef;
    }

    private static GameServer CreateHost(BarrierPersistenceProvider persistence)
        => new(
            CreateDefinition(persistence),
            Mock.Of<IGuildServer>(),
            Mock.Of<IEventPublisher>(),
            new InMemoryLoginTracker().CreateMock().Object,
            persistence,
            Mock.Of<IFriendServer>(),
            NullLoggerFactory.Instance,
            new PlugInManager([], NullLoggerFactory.Instance, null, null),
            new ConfigurationChangeMediator());

    private static void ConfigureMuHelperStages(GameServerContext server)
    {
        var feature = server.FeaturePlugIns.GetPlugIn<MuHelperFeaturePlugIn>()!;
        feature.Configuration = new MuHelperConfiguration
        {
            PayInterval = TimeSpan.FromHours(1),
            StageInterval = TimeSpan.FromHours(2),
            CostPerStage = [10, 50, 200],
        };
    }

    private static async ValueTask SeedAccountAsync(
        BarrierPersistenceProvider persistence,
        GameConfiguration config,
        int initialMoney)
    {
        using var ctx = persistence.CreateNewPlayerContext(config);
        var account = ctx.CreateNew<Account>();
        account.LoginName = LoginName;
        account.PasswordHash = BCrypt.Net.BCrypt.HashPassword(Password);
        account.State = AccountState.Normal;

        var character = ctx.CreateNew<Character>();
        character.Name = CharacterName;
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

    private static async ValueTask<TrackingTestPlayer> CreateEnteredRealPlayerAsync(
        GameServerContext server,
        InProcessListener? listener = null)
    {
        var player = new TrackingTestPlayer(server);
        if (listener is null)
        {
            player.PlayerDisconnected += async outgoing =>
            {
                await server.LoginServer.LogOffAsync(LoginName, server.Id).ConfigureAwait(false);
                await outgoing.DisposeAsync().ConfigureAwait(false);
            };
            await server.AddPlayerAsync(player).ConfigureAwait(false);
            await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        }
        else
        {
            await listener.AcceptAsync(player).ConfigureAwait(false);
        }

        var account = await player.PersistenceContext.GetAccountByLoginNameAsync(LoginName).ConfigureAwait(false);
        player.Account = account;
        player.IsAlive = true;
        await server.LoginServer.TryLoginAsync(LoginName, server.Id).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(account!.Characters.First()).ConfigureAwait(false);
        return player;
    }

    private static async ValueTask<TrackingTestPlayer> CreateLoginScreenPlayerAsync(GameServerContext server)
    {
        var player = new TrackingTestPlayer(server);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        return player;
    }

    private sealed class InProcessListener : IGameServerListener
    {
        public event AsyncEventHandler<PlayerConnectedEventArgs>? PlayerConnected;

        public ValueTask AcceptAsync(Player player)
            => this.PlayerConnected.SafeInvokeAsync(new PlayerConnectedEventArgs(player));

        public ValueTask StartAsync() => ValueTask.CompletedTask;

        public void Stop()
        {
        }
    }

    private sealed class TrackingTestPlayer : Player
    {
        private readonly TrackingViewContainer _views;

        public TrackingTestPlayer(IGameContext gameContext)
            : base(gameContext)
        {
            this._views = new TrackingViewContainer(new RecordingLoginView(this), new NoOpLogoutView());
        }

        public LoginResult? LastLoginResult { get; set; }

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => this._views;

        private sealed class TrackingViewContainer(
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

        private sealed class RecordingLoginView(TrackingTestPlayer owner) : IShowLoginResultPlugIn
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

    private sealed class InMemoryLoginTracker
    {
        private readonly HashSet<string> _online = new(StringComparer.OrdinalIgnoreCase);
        private readonly object _lock = new();

        public Mock<ILoginServer> CreateMock()
        {
            var mock = new Mock<ILoginServer>();
            mock.Setup(s => s.TryLoginAsync(It.IsAny<string>(), It.IsAny<byte>()))
                .Returns<string, byte>((accountName, _) =>
                {
                    lock (this._lock)
                    {
                        return Task.FromResult(this._online.Add(accountName));
                    }
                });
            mock.Setup(s => s.LogOffAsync(It.IsAny<string>(), It.IsAny<byte>()))
                .Returns<string, byte>((accountName, _) =>
                {
                    lock (this._lock)
                    {
                        this._online.Remove(accountName);
                        return ValueTask.CompletedTask;
                    }
                });
            return mock;
        }
    }

    private sealed class BarrierPersistenceProvider : IPersistenceContextProvider
    {
        private readonly InMemoryPersistenceContextProvider _inner = new();
        private readonly object _sync = new();
        private readonly ConcurrentQueue<int> _observedReads = new();
        private TaskCompletionSource? _saveEntered;
        private TaskCompletionSource? _releaseSave;
        private int _committedSaves;

        public IRepositoryProvider RepositoryProvider => this._inner.RepositoryProvider;

        public int CommittedSaveCount => Volatile.Read(ref this._committedSaves);

        public IReadOnlyCollection<int> ObservedReadVersions => this._observedReads.ToArray();

        public void SetNextSaveBarrier(TaskCompletionSource saveEntered, TaskCompletionSource releaseSave)
        {
            lock (this._sync)
            {
                this._saveEntered = saveEntered;
                this._releaseSave = releaseSave;
            }
        }

        public void ClearObservedReadVersions()
        {
            while (this._observedReads.TryDequeue(out _))
            {
            }
        }

        public IContext CreateNewContext() => this._inner.CreateNewContext();

        public IContext CreateNewContext(GameConfiguration gameConfiguration)
            => this._inner.CreateNewContext(gameConfiguration);

        public IConfigurationContext CreateNewConfigurationContext()
            => this._inner.CreateNewConfigurationContext();

        public IContext CreateNewTradeContext() => this._inner.CreateNewTradeContext();

        public IPlayerContext CreateNewPlayerContext(GameConfiguration gameConfiguration)
            => new BarrierPlayerContext(this, (InMemoryRepositoryProvider)this._inner.RepositoryProvider);

        public IFriendServerContext CreateNewFriendServerContext()
            => this._inner.CreateNewFriendServerContext();

        public IGuildServerContext CreateNewGuildContext()
            => this._inner.CreateNewGuildContext();

        public IContext CreateNewTypedContext(Type editType, bool useCache, GameConfiguration? gameConfiguration = null)
            => this._inner.CreateNewTypedContext(editType, useCache, gameConfiguration);

        internal async ValueTask OnSaveAsync()
        {
            TaskCompletionSource? entered;
            TaskCompletionSource? release;
            lock (this._sync)
            {
                entered = this._saveEntered;
                release = this._releaseSave;
                this._saveEntered = null;
                this._releaseSave = null;
            }

            if (entered is not null && release is not null)
            {
                entered.TrySetResult();
                await release.Task.ConfigureAwait(false);
            }

        }

        internal void RecordCommit() => Interlocked.Increment(ref this._committedSaves);

        internal void RecordRead()
        {
            this._observedReads.Enqueue(this.CommittedSaveCount);
        }
    }

    private sealed class BarrierPlayerContext(
        BarrierPersistenceProvider owner,
        InMemoryRepositoryProvider provider) : PlayerInMemoryContext(provider), IPlayerContext
    {
        async ValueTask<bool> IContext.SaveChangesAsync(CancellationToken cancellationToken)
        {
            await owner.OnSaveAsync().ConfigureAwait(false);
            var saved = await this.SaveChangesAsync(cancellationToken).ConfigureAwait(false);
            if (saved)
            {
                owner.RecordCommit();
            }

            return saved;
        }

        async ValueTask<Account?> IPlayerContext.GetAccountByLoginNameAsync(
            string loginName,
            CancellationToken cancellationToken)
        {
            owner.RecordRead();
            return await this.GetAccountByLoginNameAsync(loginName, cancellationToken).ConfigureAwait(false);
        }
    }
}

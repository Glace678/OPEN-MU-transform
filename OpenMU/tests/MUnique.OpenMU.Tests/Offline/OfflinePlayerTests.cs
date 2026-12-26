// <copyright file="OfflinePlayerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Offline;

using System.Reflection;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>
/// Tests for <see cref="OfflinePlayer"/>.
/// </summary>
[TestFixture]
public class OfflinePlayerTests
{
    private const string TestLoginName = "offlineTestUser";
    private const string TestCharacterName = "offlineTestChar";

    private IGameContext _gameContext = null!;

    /// <summary>
    /// Sets up a fresh game context before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._gameContext = GameContextTestHelper.CreateGameContext();
    }

    /// <summary>
    /// Tests that the offline player is created and started successfully.
    /// </summary>
    [Test]
    public async ValueTask InitializesSuccessfullyAsync()
    {
        // Arrange
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);

        // Assert
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(player.SelectedCharacter, Is.Not.Null);
    }

    /// <summary>
    /// Tests that <see cref="OfflinePlayer.StopAsync"/> cleans up resources.
    /// </summary>
    [Test]
    public async ValueTask StopAsync_CleansUpAsync()
    {
        // Arrange
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);

        // Act
        await player.StopAsync().ConfigureAwait(false);

        // Assert
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
    }

    /// <summary>
    /// Verifies that calling <see cref="OfflinePlayer.DisposeAsync"/> directly without
    /// <see cref="OfflinePlayer.InternalDisconnectAsync"/> disposes intelligence, leaves zero active timers,
    /// and produces zero ticks when the virtual clock advances.
    /// </summary>
    [Test]
    public async Task DisposeAsync_WithoutDisconnect_DisposesIntelligenceAndStopsTimersAndTicksAsync()
    {
        var clock = new TrackingVirtualTimeProvider();
        await this.SeedPersistedAccountAsync().ConfigureAwait(false);
        var player = new TickCountingOfflinePlayer(this._gameContext, clock);

        Assert.That(await player.InitializeAsync(TestLoginName, TestCharacterName).ConfigureAwait(false), Is.True);
        var intelligence = GetIntelligenceField(player);
        Assert.That(intelligence, Is.Not.Null);
        Assert.That(intelligence!.IsDisposed, Is.False);

        await clock.AdvanceSteppedAsync(TimeSpan.FromSeconds(2), TimeSpan.FromMilliseconds(250)).ConfigureAwait(false);
        Assert.That(player.TickCount, Is.GreaterThan(0));
        Assert.That(clock.ActiveTimerCount, Is.GreaterThan(0));

        await player.DisposeAsync().ConfigureAwait(false);

        Assert.That(GetIntelligenceField(player), Is.Null);
        Assert.That(intelligence.IsDisposed, Is.True);
        Assert.That(clock.ActiveTimerCount, Is.Zero);

        var ticksAtDispose = player.TickCount;
        await clock.AdvanceSteppedAsync(TimeSpan.FromSeconds(5), TimeSpan.FromMilliseconds(250)).ConfigureAwait(false);
        Assert.That(player.TickCount, Is.EqualTo(ticksAtDispose));
    }

    /// <summary>
    /// Verifies that <see cref="OfflinePlayer.InternalDisconnectAsync"/> awaits intelligence disposal
    /// before <c>base.InternalDisconnectAsync()</c> persists character state.
    /// </summary>
    [Test]
    public async Task InternalDisconnectAsync_AwaitsIntelligenceDisposalBeforeSavingProgressAsync()
    {
        var clock = new TrackingVirtualTimeProvider();
        var probePersistence = new SaveObservationPersistenceProvider();
        var gameContext = CreateGameContextWithPersistence(probePersistence);
        await SeedPersistedAccountAsync(gameContext).ConfigureAwait(false);

        var player = new TickCountingOfflinePlayer(gameContext, clock);
        Assert.That(await player.InitializeAsync(TestLoginName, TestCharacterName).ConfigureAwait(false), Is.True);
        var intelligence = GetIntelligenceField(player)!;

        var tickEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseTick = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        player.PendingBotActions.Enqueue(async () =>
        {
            tickEntered.TrySetResult();
            await releaseTick.Task.ConfigureAwait(false);
        });

        await AdvanceUntilSignaledAsync(clock, tickEntered.Task).ConfigureAwait(false);

        var saveObserved = false;
        var intelligenceDisposedAtSave = false;
        probePersistence.OnSave = () =>
        {
            saveObserved = true;
            intelligenceDisposedAtSave = intelligence.IsDisposed;
        };

        var stopTask = player.StopAsync().AsTask();
        await Task.Delay(25).ConfigureAwait(false);
        Assert.That(saveObserved, Is.False);
        Assert.That(stopTask.IsCompleted, Is.False);

        releaseTick.TrySetResult();
        await stopTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(saveObserved, Is.True);
        Assert.That(intelligenceDisposedAtSave, Is.True);
        Assert.That(intelligence.IsDisposed, Is.True);
        Assert.That(clock.ActiveTimerCount, Is.Zero);
    }

    /// <summary>
    /// Verifies that repeated and concurrent <see cref="OfflinePlayer.DisposeAsync"/> calls are idempotent.
    /// </summary>
    [Test]
    public async Task DisposeAsync_ConcurrentAndRepeatedCalls_AreIdempotentAsync()
    {
        var clock = new TrackingVirtualTimeProvider();
        await this.SeedPersistedAccountAsync().ConfigureAwait(false);
        var player = new TickCountingOfflinePlayer(this._gameContext, clock);
        Assert.That(await player.InitializeAsync(TestLoginName, TestCharacterName).ConfigureAwait(false), Is.True);
        var intelligence = GetIntelligenceField(player)!;

        await Task.WhenAll(player.DisposeAsync().AsTask(), player.DisposeAsync().AsTask()).ConfigureAwait(false);
        await player.DisposeAsync().ConfigureAwait(false);

        Assert.That(player.IsDisposed, Is.True);
        Assert.That(intelligence.IsDisposed, Is.True);
        Assert.That(clock.ActiveTimerCount, Is.Zero);
    }

    private static OfflinePlayerMuHelper? GetIntelligenceField(OfflinePlayer player)
    {
        var field = typeof(OfflinePlayer).GetField("_intelligence", BindingFlags.Instance | BindingFlags.NonPublic);
        return (OfflinePlayerMuHelper?)field!.GetValue(player);
    }

    private static async Task AdvanceUntilSignaledAsync(TrackingVirtualTimeProvider clock, Task signal)
    {
        for (var i = 0; i < 20 && !signal.IsCompleted; i++)
        {
            await clock.AdvanceSteppedAsync(TimeSpan.FromMilliseconds(500), TimeSpan.FromMilliseconds(250))
                .ConfigureAwait(false);
        }

        await signal.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
    }

    private static GameContext CreateGameContextWithPersistence(IPersistenceContextProvider persistenceProvider)
    {
        using var cfgCtx = persistenceProvider.CreateNewContext();
        var gameConfig = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        var mapDef = cfgCtx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        mapDef.Number = 0;
        mapDef.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(mapDef);
        gameConfig.MaximumPartySize = 5;
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);
        gameConfig.CharacterClasses.Add(TransitionTestData.CreateClass(cfgCtx, mapDef, true));

        var mapInitializer = new MapInitializer(
            gameConfig,
            new Microsoft.Extensions.Logging.Abstractions.NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var context = new GameContext(
            gameConfig,
            persistenceProvider,
            mapInitializer,
            new Microsoft.Extensions.Logging.Abstractions.NullLoggerFactory(),
            new MUnique.OpenMU.PlugIns.PlugInManager(
                null,
                new Microsoft.Extensions.Logging.Abstractions.NullLoggerFactory(),
                null,
                null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = context.PlugInManager;
        mapInitializer.PathFinderPool = context.PathFinderPool;
        return context;
    }

    private ValueTask SeedPersistedAccountAsync() => SeedPersistedAccountAsync(this._gameContext);

    private static async ValueTask SeedPersistedAccountAsync(IGameContext gameContext)
    {
        var config = gameContext.Configuration;
        using var ctx = gameContext.PersistenceContextProvider.CreateNewPlayerContext(config);
        var account = ctx.CreateNew<Account>();
        account.LoginName = TestLoginName;

        var character = ctx.CreateNew<Character>();
        character.Name = TestCharacterName;
        if (config.CharacterClasses.FirstOrDefault() is { } existingClass)
        {
            character.CharacterClass = existingClass;
        }
        else
        {
            var characterClass = ctx.CreateNew<CharacterClass>();
            characterClass.HomeMap = config.Maps.FirstOrDefault();
            character.CharacterClass = characterClass;
        }

        character.CurrentMap = config.Maps.First();
        character.Inventory = ctx.CreateNew<ItemStorage>();
        account.Characters.Add(character);
        await ctx.SaveChangesAsync().ConfigureAwait(false);
    }

    private async ValueTask<OfflinePlayer> CreateOfflinePlayerAsync()
    {
        return await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(this._gameContext).ConfigureAwait(false);
    }

    private sealed class TickCountingOfflinePlayer(IGameContext gameContext, TimeProvider timeProvider)
        : OfflinePlayer(gameContext, timeProvider)
    {
        private int _tickCount;

        public int TickCount => Volatile.Read(ref this._tickCount);

        internal override void OnAiTickSucceeded() => Interlocked.Increment(ref this._tickCount);

        internal override void OnAiTickFailed() => Interlocked.Increment(ref this._tickCount);
    }

    private sealed class TrackingVirtualTimeProvider : TimeProvider
    {
        private readonly ManualVirtualTimeProvider _inner = new();
        private int _activeTimerCount;

        public int ActiveTimerCount => Volatile.Read(ref this._activeTimerCount);

        public override long TimestampFrequency => this._inner.TimestampFrequency;

        public override DateTimeOffset GetUtcNow() => this._inner.GetUtcNow();

        public override long GetTimestamp() => this._inner.GetTimestamp();

        public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
        {
            var innerTimer = this._inner.CreateTimer(callback, state, dueTime, period);
            Interlocked.Increment(ref this._activeTimerCount);
            return new TrackingTimer(this, innerTimer);
        }

        public ValueTask AdvanceSteppedAsync(TimeSpan totalDuration, TimeSpan step)
            => this._inner.AdvanceSteppedAsync(totalDuration, step);

        private void OnTimerDisposed() => Interlocked.Decrement(ref this._activeTimerCount);

        private sealed class TrackingTimer(TrackingVirtualTimeProvider owner, ITimer inner) : ITimer
        {
            private int _disposed;

            public bool Change(TimeSpan dueTime, TimeSpan period) => inner.Change(dueTime, period);

            public void Dispose()
            {
                inner.Dispose();
                if (Interlocked.Exchange(ref this._disposed, 1) == 0)
                {
                    owner.OnTimerDisposed();
                }
            }

            public async ValueTask DisposeAsync()
            {
                await inner.DisposeAsync().ConfigureAwait(false);
                if (Interlocked.Exchange(ref this._disposed, 1) == 0)
                {
                    owner.OnTimerDisposed();
                }
            }
        }
    }

    private sealed class SaveObservationPersistenceProvider : IPersistenceContextProvider
    {
        private readonly InMemoryPersistenceContextProvider _inner = new();

        public Action? OnSave { get; set; }

        public IRepositoryProvider RepositoryProvider => this._inner.RepositoryProvider;

        public IContext CreateNewContext() => this._inner.CreateNewContext();

        public IContext CreateNewContext(GameConfiguration gameConfiguration)
            => this._inner.CreateNewContext(gameConfiguration);

        public IConfigurationContext CreateNewConfigurationContext() => this._inner.CreateNewConfigurationContext();

        public IContext CreateNewTradeContext() => this._inner.CreateNewTradeContext();

        public IPlayerContext CreateNewPlayerContext(GameConfiguration gameConfiguration)
            => new ObservingPlayerContext(this, (InMemoryRepositoryProvider)this._inner.RepositoryProvider);

        public IFriendServerContext CreateNewFriendServerContext() => this._inner.CreateNewFriendServerContext();

        public IGuildServerContext CreateNewGuildContext() => this._inner.CreateNewGuildContext();

        public IContext CreateNewTypedContext(Type editType, bool useCache, GameConfiguration? gameConfiguration = null)
            => this._inner.CreateNewTypedContext(editType, useCache, gameConfiguration);

        private sealed class ObservingPlayerContext(
            SaveObservationPersistenceProvider owner,
            InMemoryRepositoryProvider provider) : PlayerInMemoryContext(provider), IPlayerContext
        {
            async ValueTask<bool> IContext.SaveChangesAsync(CancellationToken cancellationToken)
            {
                owner.OnSave?.Invoke();
                return await this.SaveChangesAsync(cancellationToken).ConfigureAwait(false);
            }
        }
    }
}

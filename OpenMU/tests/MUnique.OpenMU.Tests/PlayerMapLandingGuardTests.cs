// <copyright file="PlayerMapLandingGuardTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Threading.Tasks;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using NUnit.Framework;

/// <summary>
/// Regression and GC-retention tests verifying that map landing, respawn, and origin restoration
/// abort cleanly when a player is disconnected, finished, logged out, or fails to enter the world.
/// </summary>
[TestFixture]
public class PlayerMapLandingGuardTests
{
    /// <summary>
    /// Verifies that calling <see cref="Player.RespawnAtAsync"/> on a disconnected player whose
    /// <see cref="Player.CurrentMap"/> is already <c>null</c> does not re-add a live ghost to the map.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task RespawnAtAsync_WhenDisconnectedWithNullCurrentMap_DoesNotCreateGhostAsync()
    {
        var game = CreateTwoMapContext();
        var respawnCalled = false;
        var player = await CreateTestPlayerAsync(
            game,
            onRespawn: () =>
            {
                respawnCalled = true;
                return ValueTask.CompletedTask;
            }).ConfigureAwait(false);

        var targetMap = (await game.GetMapAsync(0).ConfigureAwait(false))!;
        var spawnGate = game.Configuration.Maps.Single(m => m.Number == 0).ExitGates.First();

        await player.PlayerState.TryAdvanceToAsync(PlayerState.Disconnected).ConfigureAwait(false);
        await targetMap.RemoveAsync(player).ConfigureAwait(false);
        player.CurrentMap = null;
        player.IsAlive = false;

        await player.RespawnAtAsync(spawnGate).ConfigureAwait(false);

        Assert.That(respawnCalled, Is.False);
        Assert.That(player.CurrentMap, Is.Null);
        Assert.That(player.IsAlive, Is.False);
        Assert.That(targetMap.GetObject(player.Id), Is.Null);
        Assert.That(targetMap.GetAttackablesInRange(new Point(spawnGate.X1, spawnGate.Y1), 5), Does.Not.Contain(player));
    }

    /// <summary>
    /// Verifies that a disconnect occurring while awaiting <see cref="IRespawnAfterDeathPlugIn.RespawnAsync"/>
    /// aborts direct respawn without marking the player alive or adding them to the target map.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task RespawnAtAsync_WhenDisconnectedDuringRespawnView_AbortsWithoutAddingToMapAsync()
    {
        var game = CreateTwoMapContext();
        Player? playerRef = null;
        var player = await CreateTestPlayerAsync(
            game,
            onRespawn: async () =>
            {
                await playerRef!.PlayerState.TryAdvanceToAsync(PlayerState.Disconnected).ConfigureAwait(false);
            }).ConfigureAwait(false);
        playerRef = player;

        var targetMap = (await game.GetMapAsync(0).ConfigureAwait(false))!;
        var spawnGate = game.Configuration.Maps.Single(m => m.Number == 0).ExitGates.First();
        var originalId = player.Id;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Dead).ConfigureAwait(false);
        player.IsAlive = false;

        await player.RespawnAtAsync(spawnGate).ConfigureAwait(false);

        Assert.That(player.CurrentMap, Is.Null);
        Assert.That(player.IsAlive, Is.False);
        Assert.That(targetMap.GetObject(originalId), Is.Null);
        Assert.That(targetMap.GetAttackablesInRange(new Point(spawnGate.X1, spawnGate.Y1), 5), Does.Not.Contain(player));
    }

    /// <summary>
    /// Verifies that connected players in <see cref="PlayerState.EnteredWorld"/> or
    /// <see cref="PlayerState.Dead"/> still complete same-map and cross-map respawns normally.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task RespawnAtAsync_ConnectedEnteredWorldAndDead_SucceedsNormallyAsync()
    {
        var game = CreateTwoMapContext();
        var player = await CreateTestPlayerAsync(game, onRespawn: () => ValueTask.CompletedTask)
            .ConfigureAwait(false);
        var map0 = (await game.GetMapAsync(0).ConfigureAwait(false))!;
        var map1 = (await game.GetMapAsync(1).ConfigureAwait(false))!;
        var gate0 = game.Configuration.Maps.Single(m => m.Number == 0).ExitGates.First();
        var gate1 = game.Configuration.Maps.Single(m => m.Number == 1).ExitGates.First();

        // Same-map respawn while already in EnteredWorld.
        await player.RespawnAtAsync(gate0).ConfigureAwait(false);
        Assert.That(player.CurrentMap, Is.SameAs(map0));
        Assert.That(player.IsAlive, Is.True);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(map0.GetObject(player.Id), Is.SameAs(player));

        // Cross-map respawn from Dead.
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Dead).ConfigureAwait(false);
        player.IsAlive = false;
        await player.RespawnAtAsync(gate1).ConfigureAwait(false);
        Assert.That(player.CurrentMap, Is.SameAs(map1));
        Assert.That(player.IsAlive, Is.True);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(map1.GetObject(player.Id), Is.SameAs(player));
        Assert.That(map0.GetObject(player.Id), Is.Not.SameAs(player));
    }

    /// <summary>
    /// Verifies that <see cref="Player.ClientReadyAfterMapChangeAsync"/> racing
    /// <see cref="Player.DisconnectAsync"/> never lands a live ghost onto the destination map.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task ClientReadyAfterMapChangeAsync_RacingDisconnect_DoesNotLandGhostAsync()
    {
        var game = CreateTwoMapContext();
        var player = await CreateTestPlayerAsync(game).ConfigureAwait(false);
        var destinationGate = game.Configuration.Maps.Single(m => m.Number == 1).ExitGates.First();
        var destinationMap = (await game.GetMapAsync(1).ConfigureAwait(false))!;

        Assert.That(await player.TryWarpToAsync(destinationGate).ConfigureAwait(false), Is.True);
        Assert.That(player.CurrentMap, Is.Null);

        await player.DisconnectAndWaitAsync().ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

        Assert.That(player.CurrentMap, Is.Null);
        Assert.That(player.IsAlive, Is.False);
        Assert.That(destinationMap.GetObject(player.Id), Is.Null);
        Assert.That(
            destinationMap.GetAttackablesInRange(new Point(destinationGate.X1, destinationGate.Y1), 5),
            Does.Not.Contain(player));
    }

    /// <summary>
    /// Verifies that <see cref="Player.ClientReadyAfterMapChangeAsync"/> racing
    /// <see cref="LogoutType.BackToCharacterSelection"/> aborts cleanly without throwing or adding to the map.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task ClientReadyAfterMapChangeAsync_RacingBackToCharacterSelection_AbortsCleanlyAsync()
    {
        var game = CreateTwoMapContext();
        var player = await CreateTestPlayerAsync(game).ConfigureAwait(false);
        var destinationGate = game.Configuration.Maps.Single(m => m.Number == 1).ExitGates.First();
        var destinationMap = (await game.GetMapAsync(1).ConfigureAwait(false))!;

        Assert.That(await player.TryWarpToAsync(destinationGate).ConfigureAwait(false), Is.True);

        var logoutAction = new LogoutAction();
        await logoutAction.LogoutAsync(player, LogoutType.BackToCharacterSelection).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Authenticated));
        Assert.That(player.CurrentMap, Is.Null);
        Assert.That(player.IsAlive, Is.False);
        Assert.That(destinationMap.GetObject(player.Id), Is.Null);
    }

    /// <summary>
    /// Verifies that when <see cref="StateMachine.TryAdvanceToAsync"/> rejects the transition to
    /// <see cref="PlayerState.EnteredWorld"/> during map landing, the player is not added to the map.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task LandAsync_WhenTryAdvanceToEnteredWorldFails_DoesNotAddPlayerToMapAsync()
    {
        var game = CreateTwoMapContext();
        var player = await CreateTestPlayerAsync(game).ConfigureAwait(false);
        var destinationGate = game.Configuration.Maps.Single(m => m.Number == 1).ExitGates.First();
        var destinationMap = (await game.GetMapAsync(1).ConfigureAwait(false))!;

        Assert.That(await player.TryWarpToAsync(destinationGate).ConfigureAwait(false), Is.True);
        player.PlayerState.StateChanges += args =>
        {
            if (args.NextState == PlayerState.EnteredWorld)
            {
                args.Cancel = true;
            }

            return ValueTask.CompletedTask;
        };

        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);

        Assert.That(player.CurrentMap, Is.Null);
        Assert.That(player.IsAlive, Is.False);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.ChangingMap));
        Assert.That(destinationMap.GetObject(player.Id), Is.Null);
    }

    /// <summary>
    /// Verifies that origin restoration aborts without re-adding the player to the origin map when
    /// <see cref="StateMachine.TryAdvanceToAsync"/> fails to return to <see cref="PlayerState.EnteredWorld"/>.
    /// </summary>
    /// <returns>The test task.</returns>
    [Test]
    public async Task RestoreOriginAsync_WhenTryAdvanceToEnteredWorldFails_DoesNotReaddToOriginMapAsync()
    {
        var game = CreateTwoMapContext();
        var failMapChange = false;
        var player = await CreateTestPlayerAsync(
            game,
            onMapChange: () =>
            {
                if (failMapChange)
                {
                    throw new IOException("Connection dropped during map change.");
                }

                return ValueTask.CompletedTask;
            }).ConfigureAwait(false);

        var originMap = player.CurrentMap!;
        var originPos = player.Position;
        var destinationGate = game.Configuration.Maps.Single(m => m.Number == 1).ExitGates.First();

        player.PlayerState.StateChanges += args =>
        {
            if (args.NextState == PlayerState.EnteredWorld)
            {
                args.Cancel = true;
            }

            return ValueTask.CompletedTask;
        };

        failMapChange = true;
        Assert.That(await player.TryWarpToAsync(destinationGate).ConfigureAwait(false), Is.False);

        Assert.That(player.CurrentMap, Is.Null);
        Assert.That(player.IsAlive, Is.False);
        Assert.That(originMap.GetObject(player.Id), Is.Null);
        Assert.That(originMap.GetAttackablesInRange(originPos, 3), Does.Not.Contain(player));
    }

    /// <summary>
    /// Verifies via <see cref="WeakReference{T}"/> that a map retains no reference to a player after
    /// an aborted post-disconnect respawn and disposal.
    /// </summary>
    [Test]
    public void AbortedRespawnAfterDisconnect_AndDisposal_AllowsPlayerGarbageCollection()
    {
        var (targetMap, spawnPoint, weakPlayer) = CreateAndDisposeAbortedRespawnPlayer();

        for (var i = 0; i < 4; i++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
        }

        Assert.That(weakPlayer.TryGetTarget(out _), Is.False);
        Assert.That(targetMap.GetAttackablesInRange(spawnPoint, 10), Is.Empty);
        GC.KeepAlive(targetMap);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static (GameMap TargetMap, Point SpawnPoint, WeakReference<Player> WeakPlayer)
        CreateAndDisposeAbortedRespawnPlayer()
        => RunAbortedRespawnAndDisposeAsync().GetAwaiter().GetResult();

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<(GameMap TargetMap, Point SpawnPoint, WeakReference<Player> WeakPlayer)>
        RunAbortedRespawnAndDisposeAsync()
    {
        var game = CreateTwoMapContext();
        var targetMap = (await game.GetMapAsync(0).ConfigureAwait(false))!;
        var spawnGate = game.Configuration.Maps.Single(m => m.Number == 0).ExitGates.First();
        var spawnPoint = new Point(spawnGate.X1, spawnGate.Y1);

        var player = await CreateTestPlayerAsync(game, onRespawn: () => ValueTask.CompletedTask)
            .ConfigureAwait(false);
        var weakRef = new WeakReference<Player>(player);

        await player.DisconnectAndWaitAsync().ConfigureAwait(false);
        await player.RespawnAtAsync(spawnGate).ConfigureAwait(false);
        await player.DisposeAsync().ConfigureAwait(false);
        await game.DisposeAsync().ConfigureAwait(false);

        return (targetMap, spawnPoint, weakRef);
    }

    private static GameContext CreateTwoMapContext()
    {
        var provider = new InMemoryPersistenceContextProvider();
        var ctx = provider.CreateNewContext();
        var config = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        config.MaximumPartySize = 5;
        config.RecoveryInterval = int.MaxValue;
        config.MaximumInventoryMoney = int.MaxValue;
        config.MaximumVaultMoney = int.MaxValue;
        config.ItemDropDuration = TimeSpan.FromSeconds(60);
        config.GlobalBaseAttributeValues.Add(
            ctx.CreateNew<ConstValueAttribute>(1, Stats.MoneyAmountRate, AggregateType.AddRaw));

        for (short mapNumber = 0; mapNumber < 2; mapNumber++)
        {
            var map = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
            map.Number = mapNumber;
            map.Name = $"GuardMap{mapNumber}";
            map.TerrainData = new byte[ushort.MaxValue + 3];
            var gate = ctx.CreateNew<MUnique.OpenMU.Persistence.BasicModel.ExitGate>();
            gate.Map = map;
            gate.X1 = 20;
            gate.Y1 = 20;
            gate.X2 = 20;
            gate.Y2 = 20;
            gate.IsSpawnGate = true;
            map.ExitGates.Add(gate);
            config.Maps.Add(map);
        }

        config.CharacterClasses.Add(TransitionTestData.CreateClass(ctx, config.Maps.First(), false));

        var logs = new NullLoggerFactory();
        var mapInitializer = new MapInitializer(
            config,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var game = new GameContext(
            config,
            provider,
            mapInitializer,
            logs,
            new PlugInManager(null, logs, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = game.PlugInManager;
        mapInitializer.PathFinderPool = game.PathFinderPool;
        return game;
    }

    private static async ValueTask<Player> CreateTestPlayerAsync(
        GameContext game,
        Func<ValueTask>? onMapChange = null,
        Func<ValueTask>? onRespawn = null)
    {
        var player = new GuardStubPlayer(game, onMapChange, onRespawn);
        var account = new MUnique.OpenMU.Persistence.BasicModel.Account
        {
            LoginName = "guarduser",
        };
        var character = new MUnique.OpenMU.Persistence.BasicModel.Character
        {
            Name = "GuardHero",
            CharacterClass = game.Configuration.CharacterClasses.First(),
            CurrentMap = game.Configuration.Maps.First(m => m.Number == 0),
            PositionX = 20,
            PositionY = 20,
            Inventory = new MUnique.OpenMU.Persistence.BasicModel.ItemStorage(),
        };
        foreach (var attr in character.CharacterClass.StatAttributes)
        {
            character.Attributes.Add(
                new MUnique.OpenMU.Persistence.BasicModel.StatAttribute(attr.Attribute!, attr.BaseValue));
        }

        account.Characters.Add(character);
        player.Account = account;
        player.IsAlive = true;

        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await game.AddPlayerAsync(player).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);
        return player;
    }

    private sealed class GuardStubPlayer : Player
    {
        private readonly GuardViewContainer _views;

        public GuardStubPlayer(
            IGameContext gameContext,
            Func<ValueTask>? onMapChange,
            Func<ValueTask>? onRespawn)
            : base(gameContext)
        {
            this._views = new GuardViewContainer(onMapChange, onRespawn);
        }

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => this._views;

        private sealed class GuardViewContainer : ICustomPlugInContainer<IViewPlugIn>
        {
            private readonly IMapChangePlugIn? _mapChange;
            private readonly IRespawnAfterDeathPlugIn? _respawn;

            public GuardViewContainer(Func<ValueTask>? onMapChange, Func<ValueTask>? onRespawn)
            {
                this._mapChange = onMapChange is not null ? new StubMapChangeView(onMapChange) : null;
                this._respawn = onRespawn is not null ? new StubRespawnView(onRespawn) : null;
            }

            public T? GetPlugIn<T>()
                where T : class, IViewPlugIn
            {
                if (typeof(T) == typeof(IMapChangePlugIn) && this._mapChange is not null)
                {
                    return (T)this._mapChange;
                }

                if (typeof(T) == typeof(IRespawnAfterDeathPlugIn) && this._respawn is not null)
                {
                    return (T)this._respawn;
                }

                return null;
            }
        }

        private sealed class StubMapChangeView(Func<ValueTask> onMapChange) : IMapChangePlugIn
        {
            public ValueTask MapChangeAsync() => onMapChange();

            public ValueTask MapChangeFailedAsync() => ValueTask.CompletedTask;
        }

        private sealed class StubRespawnView(Func<ValueTask> onRespawn) : IRespawnAfterDeathPlugIn
        {
            public ValueTask RespawnAsync() => onRespawn();
        }
    }
}

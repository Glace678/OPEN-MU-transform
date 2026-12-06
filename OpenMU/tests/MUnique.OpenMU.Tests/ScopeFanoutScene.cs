// Real Season 6 remote players, game-map entry and wire plugins; the only transport is a memory PipeWriter.
namespace MUnique.OpenMU.Tests;

using System.Buffers;
using System.IO;
using System.IO.Pipelines;
using System.Net;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.Guild;
using MUnique.OpenMU.GameLogic.Views.PlayerShop;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.GameServer.RemoteView.Guild;
using MUnique.OpenMU.GameServer.RemoteView.PlayerShop;
using MUnique.OpenMU.GameServer.RemoteView.World;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

internal sealed class ScopeFanoutScene
{
    internal readonly GameMap Map = new(new GameMapDefinition(), TimeSpan.FromHours(1), 8);
    internal readonly GameServerContext Game;
    private int _nextPlayer;

    internal ScopeFanoutScene()
    {
        var configuration = GameContextTestHelper.CreateGameContext().Configuration;
        configuration.InfoRange = 8;
        var manager = new PlugInManager(null, NullLoggerFactory.Instance, null, null);
        var init = new MapInitializer(
            configuration, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var server = new Basic.GameServerDefinition
        {
            GameConfiguration = configuration,
            ServerConfiguration = new Basic.GameServerConfiguration(),
        };
        this.Game = new GameServerContext(server, Mock.Of<IGuildServer>(), Mock.Of<IEventPublisher>(),
            Mock.Of<ILoginServer>(), Mock.Of<IFriendServer>(), new InMemoryPersistenceContextProvider(), init,
            NullLoggerFactory.Instance, manager, NullDropGenerator.Instance, new ConfigurationChangeMediator());
        init.PlugInManager = manager;
        init.PathFinderPool = this.Game.PathFinderPool;
        manager.RegisterPlugIn<INewPlayersInScopePlugIn, NewPlayersInScopePlugIn>();
        manager.RegisterPlugIn<INewPlayersInScopePlugIn, NewPlayersInScopeExtendedPlugIn>();
        manager.RegisterPlugIn<INewNpcsInScopePlugIn, NewNpcsInScopePlugIn>();
        manager.RegisterPlugIn<IShowDroppedItemsPlugIn, ShowDroppedItemsPlugIn>();
        manager.RegisterPlugIn<IObjectsOutOfScopePlugIn, ObjectsOutOfScopePlugIn>();
        manager.RegisterPlugIn<IDroppedItemsDisappearedPlugIn, DroppedItemsDisappearedPlugIn>();
        manager.RegisterPlugIn<IAssignPlayersToGuildPlugIn, AssignPlayersToGuildPlugIn>();
        manager.RegisterPlugIn<IShowShopsOfPlayersPlugIn, ShowShopsOfPlayersPlugIn>();
        manager.RegisterPlugIn<IAppearanceSerializer, AppearanceSerializer>();
        manager.RegisterPlugIn<IAppearanceSerializer, AppearanceSerializerExtended>();
        manager.RegisterPlugIn<IItemSerializer, ItemSerializer>();
        manager.RegisterPlugIn<IObjectMovedPlugIn, ObjectMovedPlugIn>();
        manager.RegisterPlugIn<IShowHitPlugIn, ShowHitPlugIn>();
        manager.RegisterPlugIn<IObjectGotKilledPlugIn, ObjectGotKilledPlugIn>();
    }

    internal async Task<(RemotePlayer Player, SinkConnection Sink)> PlayerAsync(Point position, bool capture = false,
        byte majorVersion = 6)
    {
        var sink = new SinkConnection(capture);
        var character = new Basic.Character
        {
            Name = $"View{this._nextPlayer++:D3}",
            CurrentMap = this.Game.Configuration.Maps.First(),
            CharacterClass = new Basic.CharacterClass(),
            Inventory = new Basic.ItemStorage(),
        };
        var player = new RemotePlayer(this.Game, sink, new(majorVersion, 3, ClientLanguage.English))
        {
            Account = new Basic.Account(),
            IsAlive = true,
        };
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection);
        await player.SetSelectedCharacterAsync(character);
        if (player.CurrentMap is { } old)
        {
            await old.RemoveAsync(player);
        }

        player.SetCurrentMapSilently(this.Map);
        player.Position = position;
        player.IsAlive = true;
        await this.Map.AddAsync(player);
        return (player, sink);
    }

    internal async Task<Monster> MonsterAsync(Point point)
    {
        var definition = new Basic.MonsterDefinition
        {
            Number = 73, ObjectKind = NpcObjectKind.Monster, RespawnDelay = TimeSpan.FromHours(1),
        };
        var spawn = new MonsterSpawnArea
        {
            X1 = point.X, X2 = point.X, Y1 = point.Y, Y2 = point.Y, MaximumHealthOverride = 100,
            SpawnTrigger = SpawnTrigger.Automatic, MonsterDefinition = definition, GameMap = this.Map.Definition,
        };
        var monster = new Monster(spawn, definition, this.Map, NullDropGenerator.Instance,
            new NullMonsterIntelligence(), this.Game.PlugInManager, this.Game.PathFinderPool);
        monster.Initialize();
        monster.Position = point;
        await this.Map.AddAsync(monster);
        return monster;
    }

    internal sealed class SinkConnection(bool capture) : IConnection
    {
        private readonly MemoryStream? _capture = capture ? new() : null;
        private PipeWriter? _output;

        public event AsyncEventHandler<ReadOnlySequence<byte>>? PacketReceived { add { } remove { } }

        public event AsyncEventHandler? Disconnected { add { } remove { } }

        public Guid Id { get; } = Guid.NewGuid();

        public bool Connected => true;

        public EndPoint? EndPoint => null;

        public EndPoint? LocalEndPoint => null;

        public PipeWriter Output => this._output ??= PipeWriter.Create((Stream?)this._capture ?? Stream.Null);

        public AsyncLock OutputLock { get; } = new();

        public Task BeginReceiveAsync() => Task.CompletedTask;

        public ValueTask DisconnectAsync() => ValueTask.CompletedTask;

        public void AddCaptureSink(IPacketCaptureSink sink) { }

        public void RemoveCaptureSink(IPacketCaptureSink sink) { }

        public void Dispose() => this._output?.Complete();

        internal byte[] Take()
        {
            var bytes = this._capture!.ToArray();
            this._capture.SetLength(0);
            return bytes;
        }
    }
}

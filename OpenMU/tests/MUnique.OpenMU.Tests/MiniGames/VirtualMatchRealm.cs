// <copyright file="VirtualMatchRealm.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests.MiniGames;

using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Statistics;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.Pathfinding;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Real match, roster, views and ranking store with controllable clock and entropy.</summary>
internal sealed class VirtualMatchRealm
{
    internal const int MatchSeconds = 15 * 60;

    private readonly Mock<IMapInitializer> _initializer = new();
    private readonly Mock<IRandomizer> _explosions = new();
    private readonly Basic.GameMapDefinition _map = new() { Id = Guid.NewGuid(),
        Number = 18, TerrainData = new byte[65539] };

    internal VirtualMatchRealm(MiniGameType type)
    {
        this.Realm = (GameContext)GameContextTestHelper.CreateGameContext();
        this.Realm.StopPeriodicTasks();
        this.Realm.Configuration.Maps.Add(this._map);
        var town = this.Realm.Configuration.Maps.First(m => m.Number == 0);
        town.ExitGates.Add(new Basic.ExitGate { Id = Guid.NewGuid(),
            IsSpawnGate = true, Map = town, X1 = 5, X2 = 5, Y1 = 5, Y2 = 5 });
        this._map.SafezoneMap = town;
        this.Definition = new Basic.MiniGameDefinition
        {
            Id = Guid.NewGuid(),
            Type = type,
            GameLevel = 1,
            MapCreationPolicy = MiniGameMapCreationPolicy.Shared,
            Entrance = new Basic.ExitGate { Id = Guid.NewGuid(), Map = this._map },
            MaximumPlayerCount = 10,
            EnterDuration = TimeSpan.FromSeconds(30),
            GameDuration = TimeSpan.FromSeconds(MatchSeconds),
            ExitDuration = TimeSpan.FromMinutes(1),
            SaveRankingStatistics = true,
        };
        this.Definition.Rewards.Add(new Basic.MiniGameReward { Id = Guid.NewGuid(),
            RewardType = MiniGameRewardType.Money,
            RewardAmount = 100, Rank = 1 });
        this._initializer.Setup(i => i.CreateGameMap(this._map)).Returns(new GameMap(this._map, TimeSpan.Zero, 16));
        this._initializer.Setup(i => i.InitializeNpcsOnWaveStartAsync(
                It.IsAny<GameMap>(), It.IsAny<IEventStateProvider>(), It.IsAny<byte>()))
            .Returns((GameMap map, IEventStateProvider state, byte wave) => this.StartWaveAsync(map, state, wave));
        this.ConfigureChaos();
        var key = new MiniGameMapKey(this._map.Number, 1, string.Empty);
        this.Match = type switch
        {
            MiniGameType.ChaosCastle => new ChaosCastleContext(key, this.Definition, this.Realm,
                this._initializer.Object, this.Clock, this._explosions.Object),
            MiniGameType.BloodCastle => new BloodCastleContext(key, this.Definition, this.Realm,
                this._initializer.Object, this.Clock),
            _ => new DevilSquareContext(key, this.Definition, this.Realm, this._initializer.Object, this.Clock),
        };
    }

    internal GameContext Realm { get; }

    internal VirtualEventClock Clock { get; } = new();

    internal MiniGameContext Match { get; }

    internal Basic.MiniGameDefinition Definition { get; }

    internal List<Monster> Monsters { get; } = new();

    internal List<byte> Waves { get; } = new();

    internal Dictionary<byte, Monster> WaveMonsters { get; } = new();

    internal static DeathInformation Death(Player killer) => new(killer.Id, killer.Name, default, 0);

    internal async Task<Player> EnterAsync(string name)
    {
        var player = await this.PlayerAsync(name);
        Assert.That(await this.Match.TryEnterAsync(player), Is.EqualTo(EnterResult.Success));
        player.CurrentMap = this.Match.Map;
        player.Position = new Point(101, 100);
        await this.Match.Map.AddAsync(player);
        return player;
    }

    internal async Task<Player> PlayerAsync(string name)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(this.Realm);
        player.SelectedCharacter!.Name = name;
        player.SelectedCharacter.Id = Guid.NewGuid();
        return player;
    }

    internal async Task StartAsync()
    {
        Assert.That(this.Match.State, Is.EqualTo(MiniGameState.Open));
        await this.StepAsync(30);
        Assert.That(this.Match.State, Is.EqualTo(MiniGameState.Closed));
        await this.StepAsync(30);
        Assert.That(this.Match.State, Is.EqualTo(MiniGameState.Playing));
    }

    internal async Task StepAsync(int seconds)
    {
        this.Clock.Advance(TimeSpan.FromSeconds(seconds));
        await this.Match.TickAsync();
    }

    internal async Task<(string Name, int Rank, int Score, DateTime When)[]> RankingsAsync()
    {
        using var db = this.Realm.PersistenceContextProvider.CreateNewTypedContext(
            typeof(MiniGameRankingEntry), false, this.Realm.Configuration);
        var entries = await db.GetAsync<MiniGameRankingEntry>();
        return entries.OrderBy(e => e.Rank)
            .Select(e => (e.Character!.Name, e.Rank, e.Score, e.Timestamp!.Value)).ToArray();
    }

    internal Monster Monster(short number = 5)
    {
        var area = Spawn(number);
        return new Monster(area, area.MonsterDefinition!, this.Match.Map, this.Realm.DropGenerator,
            Mock.Of<INpcIntelligence>(), this.Realm.PlugInManager, this.Realm.PathFinderPool, this.Match);
    }

    internal Destructible Structure(short number)
    {
        var area = Spawn(number);
        return new Destructible(area, area.MonsterDefinition!, this.Match.Map, this.Match, this.Realm.DropGenerator,
            this.Realm.PlugInManager);
    }

    internal async Task CloseAsync()
    {
        await this.StepAsync(60);
        await this.Match.Completion.WaitAsync(TimeSpan.FromSeconds(5));
        Assert.That(this.Match.State, Is.EqualTo(MiniGameState.Disposed));
        Assert.That(this.Clock.ActiveTimers, Is.Zero);
    }

    internal void ChangeTerrain(int index, short kills, byte point, TerrainAttributeType attribute)
    {
        var change = new Basic.MiniGameChangeEvent { Id = Guid.NewGuid(), Index = index, NumberOfKills = kills };
        change.TerrainChanges.Add(new Basic.MiniGameTerrainChange { Id = Guid.NewGuid(), StartX = point, StartY = point,
            EndX = point, EndY = point, SetTerrainAttribute = index != 0, TerrainAttribute = attribute });
        this.Definition.ChangeEvents.Add(change);
    }

    private static Basic.MonsterSpawnArea Spawn(short number) =>
        new()
        {
            Id = Guid.NewGuid(),
            MonsterDefinition = new Basic.MonsterDefinition { Id = Guid.NewGuid(), Number = number },
            X1 = 100, X2 = 100, Y1 = 100, Y2 = 100, Quantity = 1, MaximumHealthOverride = 10,
            SpawnTrigger = SpawnTrigger.ManuallyForEvent,
        };

    private void ConfigureChaos()
    {
        if (this.Definition.Type != MiniGameType.ChaosCastle)
        {
            return;
        }

        this.Realm.Configuration.Items.Add(new Basic.ItemDefinition { Id = Guid.NewGuid(), Group = 14, Number = 13 });
        this.Realm.Configuration.Items.Add(new Basic.ItemDefinition { Id = Guid.NewGuid(), Group = 14, Number = 14 });
        for (int i = 0; i < 100; i++)
        {
            this._map.MonsterSpawns.Add(Spawn(5));
        }

        this._explosions.Setup(r => r.NextInt(It.IsAny<int>(), It.IsAny<int>()))
            .Returns((int min, int _) => min);
        this._initializer.Setup(i => i.InitializeSpawnAsync(It.IsAny<int>(), It.IsAny<GameMap>(),
                It.IsAny<MonsterSpawnArea>(), It.IsAny<IEventStateProvider>(), It.IsAny<IDropGenerator>()))
            .Returns((int _, GameMap map, MonsterSpawnArea area, IEventStateProvider state, IDropGenerator drops) =>
                this.AddMonsterAsync(map, area, state, drops));
    }

    private async ValueTask StartWaveAsync(GameMap map, IEventStateProvider state, byte wave)
    {
        this.Waves.Add(wave);
        var monster = await this.AddMonsterAsync(map, Spawn(wave), state, this.Realm.DropGenerator);
        this.WaveMonsters.Add(wave, (Monster)monster!);
    }

    private async ValueTask<NonPlayerCharacter?> AddMonsterAsync(
        GameMap map, MonsterSpawnArea area, IEventStateProvider state, IDropGenerator drops)
    {
        var monster = new Monster(area, area.MonsterDefinition!, map, drops, Mock.Of<INpcIntelligence>(),
            this.Realm.PlugInManager, this.Realm.PathFinderPool, state);
        monster.Initialize();
        await map.AddAsync(monster);
        this.Monsters.Add(monster);
        return monster;
    }
}

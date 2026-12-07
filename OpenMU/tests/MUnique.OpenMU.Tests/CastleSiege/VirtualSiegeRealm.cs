// <copyright file="VirtualSiegeRealm.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests.CastleSiege;

using System.Collections.Immutable;
using Microsoft.Extensions.Logging.Abstractions;
using Microsoft.Extensions.Logging;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.CastleSiege.NPC;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using MUnique.OpenMU.Tests.MiniGames;
using Basic = MUnique.OpenMU.Persistence.BasicModel;
using Guild = MUnique.OpenMU.Interfaces.Guild;

internal sealed class VirtualSiegeRealm
{
    internal static readonly (CastleSiegeState State, int Hours)[] Week =
    [
        (CastleSiegeState.Idle1, 0), (CastleSiegeState.RegisterGuild, 24), (CastleSiegeState.Idle2, 48),
        (CastleSiegeState.RegisterMark, 72), (CastleSiegeState.Idle3, 96), (CastleSiegeState.Notify, 120),
        (CastleSiegeState.Ready, 162), (CastleSiegeState.Start, 164), (CastleSiegeState.End, 166),
        (CastleSiegeState.Idle1, 168),
    ];

    private readonly EventTestLog _log = new();
    private readonly InMemoryPersistenceContextProvider _db = new();
    private readonly Dictionary<uint, (Guid Id, string Name)> _guilds = new();

    private VirtualSiegeRealm()
    {
        this.PlugIn = new ReportingPlugIn(this.Clock);
    }

    internal VirtualEventClock Clock { get; } = new();

    internal ReportingPlugIn PlugIn { get; }

    internal Mock<IGuildServer> Guilds { get; } = new();

    internal GameServerContext Server { get; private set; } = null!;

    internal CastleSiegeContext Siege => this.PlugIn.GetContext(this.Server)
        ?? throw new InvalidOperationException(string.Join("\n", this._log.Errors));

    internal Guid GuildId(uint runtime) => this._guilds[runtime].Id;

    internal static async Task<VirtualSiegeRealm> CreateAsync()
    {
        var fixture = new VirtualSiegeRealm();
        var game = await fixture.SeedAsync();
        fixture.ConfigureGuildService();
        var maps = new MapInitializer(game, new NullLogger<MapInitializer>(), NullDropGenerator.Instance, null);
        var server = new Basic.GameServerDefinition { GameConfiguration = game,
            ServerConfiguration = new Basic.GameServerConfiguration() };
        fixture.Server = new GameServerContext(server, fixture.Guilds.Object, Mock.Of<IEventPublisher>(),
            Mock.Of<ILoginServer>(), Mock.Of<IFriendServer>(), fixture._db, maps, fixture._log,
            new PlugInManager([], NullLoggerFactory.Instance, null, null), NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        fixture.Server.StopPeriodicTasks();
        maps.PlugInManager = fixture.Server.PlugInManager;
        maps.PathFinderPool = fixture.Server.PathFinderPool;
        return fixture;
    }

    internal async Task<Player> PlayerAsync(uint guild, string name, byte x, bool officer = false)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(this.Server);
        player.SelectedCharacter!.Name = name;
        player.SelectedCharacter.Id = Guid.NewGuid();
        var role = officer ? GuildPosition.GuildMaster : GuildPosition.NormalMember;
        player.GuildStatus = new GuildMemberStatus(guild, role);
        await this.Server.AddPlayerAsync(player);
        await player.WarpToAsync(new Basic.ExitGate { Id = Guid.NewGuid(),
            Map = this.Siege.Configuration.CastleSiegeMapDefinition,
            X1 = x, X2 = x, Y1 = 60, Y2 = 60, Direction = Direction.South });
        await player.ClientReadyAfterMapChangeAsync();
        this.Siege.TrackPlayer(player, player.CurrentMap!);
        return player;
    }

    internal async Task StepToAsync(DateTimeOffset when)
    {
        this.Clock.Advance(when - this.Clock.GetUtcNow());
        await this.PlugIn.ExecuteTaskAsync(this.Server);
    }

    internal async Task TickAsync(int milliseconds)
    {
        await this.StepToAsync(this.Clock.GetUtcNow().AddMilliseconds(milliseconds));
    }

    private async Task<Basic.GameConfiguration> SeedAsync()
    {
        using var db = this._db.CreateNewContext();
        var game = db.CreateNew<Basic.GameConfiguration>();
        game.MaximumInventoryMoney = int.MaxValue;
        game.RecoveryInterval = int.MaxValue;
        var town = db.CreateNew<Basic.GameMapDefinition>();
        town.TerrainData = new byte[65539];
        game.Maps.Add(town);
        var valley = db.CreateNew<Basic.GameMapDefinition>();
        valley.Number = 30;
        valley.TerrainData = new byte[65539];
        game.Maps.Add(valley);
        var config = db.CreateNew<Basic.CastleSiegeConfiguration>();
        config.Enabled = true;
        config.CastleSiegeMapDefinition = valley;
        config.MaxAttackingGuilds = 1;
        config.CrownHoldTimeSeconds = 3;
        config.ParticipantRewardMinSeconds = 1;
        config.GuildScoreCastleSiege = 2;
        config.GuildScoreCastleSiegeMembers = 1;
        config.GateRepairCostPerHealthPoint = 2;
        config.RepairCostPerUpgradeLevel = 100;
        config.AttackRespawnArea = new Basic.CastleSiegeZoneDefinition { Id = Guid.NewGuid(),
            X1 = 35, X2 = 40, Y1 = 11, Y2 = 16 };
        config.RewardItemDefinition = new Basic.ItemDefinition { Id = Guid.NewGuid(),
            Group = 14, Number = 13, Width = 1, Height = 1 };
        game.Items.Add(config.RewardItemDefinition);
        foreach (var (phase, hour) in Week.SkipLast(1))
        {
            config.StateSchedule.Add(new Basic.CastleSiegeStateScheduleEntry { Id = Guid.NewGuid(), State = phase,
                DayOfWeek = (DayOfWeek)(hour / 24), Hour = (byte)(hour % 24) });
        }

        game.CastleSiegeConfiguration = config;
        AddStructures(game, config);
        var data = db.CreateNew<Basic.CastleSiegeData>();
        foreach (var (runtime, name) in new[] { (1u, "Owner"), (2u, "North"), (3u, "South") })
        {
            var guild = db.CreateNew<Basic.Guild>();
            guild.Name = name;
            this._guilds[runtime] = (guild.Id, name);
        }

        data.OwnerGuildId = this.GuildId(1);
        data.IsOccupied = true;
        await db.SaveChangesAsync();
        return game;
    }

    private static void AddStructures(Basic.GameConfiguration game, CastleSiegeConfiguration config)
    {
        foreach (var (number, kind, x, persisted) in new[]
        {
            (CastleSiegeGate.MonsterNumber, NpcObjectKind.Gate, 45, true),
            (CastleSiegeStatue.MonsterNumber, NpcObjectKind.Statue, 55, true),
            (CastleSiegeCrown.MonsterNumber, NpcObjectKind.PassiveNpc, 60, false),
            (CastleSiegeSwitch.FirstMonsterNumber, NpcObjectKind.PassiveNpc, 70, false),
            (CastleSiegeSwitch.SecondMonsterNumber, NpcObjectKind.PassiveNpc, 80, false),
        })
        {
            var npc = new Basic.MonsterDefinition { Id = Guid.NewGuid(), Number = number, ObjectKind = kind };
            npc.Attributes.Add(new Basic.MonsterAttribute { Id = Guid.NewGuid(),
                AttributeDefinition = Stats.MaximumHealth, Value = 1000 });
            npc.Attributes.Add(new Basic.MonsterAttribute { Id = Guid.NewGuid(),
                AttributeDefinition = Stats.DefenseBase, Value = 1 });
            game.Monsters.Add(npc);
            config.NpcDefinitions.Add(new Basic.CastleSiegeNpcDefinition { Id = Guid.NewGuid(),
                MonsterDefinition = npc, InstanceId = 1,
                SpawnX = (byte)x, SpawnY = 60, DefaultSide = CastleSiegeJoinSide.Defense,
                IsPersistedToDatabase = persisted, Direction = Direction.South });
        }

        foreach (var levels in new[] { config.GateDefenseUpgrades, config.GateLifeUpgrades,
                     config.StatueDefenseUpgrades,
                     config.StatueLifeUpgrades, config.StatueRegenUpgrades })
        {
            levels.Add(new Basic.CastleSiegeUpgradeDefinition { Id = Guid.NewGuid(), Level = 0, Value = 1000 });
        }

        config.GateDefenseUpgrades.Add(new Basic.CastleSiegeUpgradeDefinition
            { Id = Guid.NewGuid(), Level = 1, Value = 1100, RequiredZen = 10 });
    }

    private void ConfigureGuildService()
    {
        var byId = this._guilds.ToDictionary(x => x.Value.Id, x => x.Key);
        this.Guilds.Setup(g => g.GetGuildIdAsync(It.IsAny<Guid>()))
            .Returns<Guid>(id => ValueTask.FromResult(byId.GetValueOrDefault(id)));
        this.Guilds.Setup(g => g.GetPersistentGuildIdAsync(It.IsAny<uint>()))
            .Returns<uint>(id => ValueTask.FromResult<Guid?>(this.GuildId(id)));
        this.Guilds.Setup(g => g.GetGuildAsync(It.IsAny<uint>()))
            .Returns<uint>(id => ValueTask.FromResult<Guild?>(new Guild { Name = this._guilds[id].Name }));
        this.Guilds.Setup(g => g.GetGuildListAsync(It.IsAny<uint>()))
            .Returns<uint>(id => ValueTask.FromResult<IImmutableList<GuildListEntry>>(
                [new() { PlayerName = this._guilds[id].Name + "GM", PlayerPosition = GuildPosition.GuildMaster }]));
        this.Guilds.Setup(g => g.GetAllianceGuildsAsync(It.IsAny<uint>()))
            .Returns<uint>(id => ValueTask.FromResult<IImmutableList<AllianceGuildEntry>>(
                [new(id, this._guilds[id].Name, 1, Memory<byte>.Empty)]));
    }

    internal sealed class ReportingPlugIn(TimeProvider clock) : CastleSiegePlugIn(clock)
    {
        internal List<(CastleSiegeState Phase, DateTime Utc, TimeSpan Remaining)> Transitions { get; } = new();

        protected override ValueTask BroadcastStateUpdateAsync(CastleSiegeContext context)
        {
            this.Transitions.Add((context.CurrentState, context.StateStartTimeUtc, context.RemainingTime));
            return ValueTask.CompletedTask;
        }
    }
}

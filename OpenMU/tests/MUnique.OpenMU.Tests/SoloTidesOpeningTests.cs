// <copyright file="SoloTidesOpeningTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using MUnique.OpenMU.PlugIns;

/// <summary>Exercises the actual Season 6 opening model, including data update order and character creation.</summary>
[TestFixture]
public class SoloTidesOpeningTests
{
    /// <summary>Checks every base class on an account with no prior character or paid unlock.</summary>
    [TestCase(0, 0, 3, 158, 32)]
    [TestCase(4, 0, 3, 158, 32)]
    [TestCase(8, 3, 26, 182, 36)]
    [TestCase(12, 0, 3, 158, 32)]
    [TestCase(16, 0, 3, 158, 32)]
    [TestCase(20, 51, 418, 207, 40)]
    [TestCase(24, 0, 3, 158, 32)]
    public async Task NewAccountCanCreateAndLandOpeningDamageAsync(
        int classNumber, int homeMap, int mobNumber, int originalHealth, int openingHealth)
    {
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var configuration = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        configuration.RecoveryInterval = int.MaxValue;
        using (var write = provider.CreateNewContext(configuration))
        {
            Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.False);
            new SoloBalanceInitializer(write, configuration).Initialize();
            await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, configuration).ConfigureAwait(false);
            Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.True);
            Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.False);
        }

        var pluginTypes = typeof(DataInitialization).Assembly.GetTypes()
            .Where(type => typeof(ICharacterCreatedPlugIn).IsAssignableFrom(type) && !type.IsAbstract)
            .Select(t => t.GUID).ToHashSet();
        var plugIns = new PlugInManager(
            configuration.PlugInConfigurations.Where(v => pluginTypes.Contains(v.TypeId)).ToList(),
            NullLoggerFactory.Instance, null, null);
        var factory = new MapInitializer(configuration, NullLogger<MapInitializer>.Instance, NullDropGenerator.Instance, null);
        var mapInitializer = new Mock<IMapInitializer>();
        mapInitializer.Setup(v => v.CreateGameMap(It.IsAny<ushort>())).Returns((ushort id) => factory.CreateGameMap(id));
        mapInitializer.Setup(v => v.InitializeStateAsync(It.IsAny<GameMap>())).Returns(ValueTask.CompletedTask);
        await using var context = new GameContext(
            configuration, provider, mapInitializer.Object, NullLoggerFactory.Instance,
            plugIns, NullDropGenerator.Instance, new ConfigurationChangeMediator());
        await using var player = new OpeningPlayer(context);
        var account = player.PersistenceContext.CreateNew<Account>();
        account.LoginName = "TidesUser";
        player.Account = account;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);

        Assert.That(SoloTides.GetCreationUnlockFlags(configuration, account), Is.EqualTo(15));
        await new CreateCharacterAction().CreateCharacterAsync(player, "TidesHero", classNumber).ConfigureAwait(false);
        var character = account.Characters.Single();
        Assert.That(character.CharacterClass?.Number, Is.EqualTo(classNumber));
        Assert.That(character.CurrentMap?.Number, Is.EqualTo(homeMap));
        Assert.That(account.UnlockedCharacterClasses, Is.Empty);
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);

        var map = await context.GetMapAsync((ushort)homeMap).ConfigureAwait(false)
            ?? throw new InvalidOperationException("Missing test map.");
        Assert.That(map.Terrain.WalkMap[character.PositionX, character.PositionY], Is.True);
        Assert.That(map.Terrain.SafezoneMap[character.PositionX, character.PositionY], Is.True);
        var spawn = map.Definition.MonsterSpawns.First(s => s.MonsterDefinition?.Number == mobNumber);
        var definition = spawn.MonsterDefinition!;
        await using var monster = new Monster(spawn, definition, map, NullDropGenerator.Instance,
            new Mock<INpcIntelligence>().Object, context.PlugInManager, context.PathFinderPool, balanceConfiguration: configuration);
        monster.Initialize();

        Assert.Multiple(() =>
        {
            Assert.That(definition[Stats.MaximumHealth], Is.EqualTo(originalHealth));
            Assert.That(monster.Health, Is.EqualTo(openingHealth));
            Assert.That(monster.Attributes[Stats.Level], Is.EqualTo(definition[Stats.Level]));
            Assert.That(player.Attributes![Stats.Level], Is.EqualTo(1));
        });

        // This calls the real damage path. It does not simulate animations, distance, mana or ammo.
        var landed = 0;
        for (var attempt = 0; attempt < 60 && monster.Health > 0; attempt++)
        {
            var hit = await player.CalculateDamageAsync(monster, null, false).ConfigureAwait(false);
            if (hit.HealthDamage > 0)
            {
                Assert.That(hit.HealthDamage, Is.InRange(5, 17));
                landed++;
                monster.Health -= (int)hit.HealthDamage;
            }
        }

        Assert.That(monster.Health, Is.Zero);
        Assert.That(landed, Is.InRange(2, 8));

        Assert.That(SoloTidesFinale.IsCompleted(character), Is.False);
        await SoloTidesFinale.RecordAfterKillAsync(player, character, monster).ConfigureAwait(false);
        Assert.That(SoloTidesFinale.IsCompleted(character), Is.False, "A starter kill must never finish the campaign.");

        // A second target exercises the production hit action, resource consumption,
        // death, and actual XP/Zen award, not manually subtracted test HP.
        var dropGenerator = new DefaultDropGenerator(configuration, Rand.GetRandomizer());
        await using var liveTarget = new Monster(spawn, definition, map, dropGenerator,
            new Mock<INpcIntelligence>().Object, context.PlugInManager, context.PathFinderPool, balanceConfiguration: configuration);
        liveTarget.Initialize();
        Assert.That(player.CurrentMap, Is.SameAs(map));
        Assert.That(player.IsAlive, Is.True);
        player.Position = liveTarget.Position;
        await liveTarget.AddObserverAsync(player).ConfigureAwait(false);
        Assert.That(player.IsAtSafezone(), Is.False);
        var startingExperience = character.Experience;
        var startingMoney = player.Money;
        var startingAmmo = player.Inventory?.EquippedAmmunitionItem?.Durability;
        var hitAction = new HitAction();
        var attempts = 0;
        for (; attempts < 60 && liveTarget.IsAlive; attempts++)
        {
            await hitAction.HitAsync(player, liveTarget, 0, player.Rotation).ConfigureAwait(false);
        }

        Assert.That(liveTarget.IsAlive, Is.False, $"Class {classNumber} must win the real opening hit path.");
        Assert.That(player.Money - startingMoney, Is.EqualTo(3));
        Assert.That(character.Experience - startingExperience, Is.GreaterThan(0).And.LessThan(100));
        Assert.That(player.Attributes![Stats.Level], Is.EqualTo(1));
        if (classNumber == 8)
        {
            Assert.That(startingAmmo, Is.GreaterThan(0));
            Assert.That(player.Inventory?.EquippedAmmunitionItem?.Durability, Is.LessThan(startingAmmo));
        }

        TestContext.Progress.WriteLine($"SOLO_TIDES_HEADLESS_FIRST_KILL class={classNumber} mob={mobNumber} attacks={attempts} xp={character.Experience - startingExperience} zen={player.Money - startingMoney}");
        await liveTarget.RemoveObserverAsync(player).ConfigureAwait(false);

        var pointsBeforeLevelUp = character.LevelUpPoints;
        await player.AddExperienceAsync((int)(context.ExperienceTable[2] - character.Experience), null).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.Level], Is.EqualTo(2));
        Assert.That(character.LevelUpPoints - pointsBeforeLevelUp, Is.EqualTo(4));
    }

    /// <summary>A blocked original roll prefers a verified safe tile in the original gate.</summary>
    [Test]
    public void InitialSpawnDoesNotRetryBlockedTerrain()
    {
        var terrain = Enumerable.Repeat((byte)4, 3 + (256 * 256)).ToArray();
        terrain[3 + (22 * 256) + 11] = 1;
        terrain[3 + (23 * 256) + 12] = 1;
        var map = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition { TerrainData = terrain };
        var gate = new MUnique.OpenMU.Persistence.BasicModel.ExitGate { IsSpawnGate = true, X1 = 12, X2 = 9, Y1 = 24, Y2 = 20 };
        map.ExitGates.Add(gate);

        Assert.That(GameMapTerrain.GetStartingCoordinate(map, gate, new(10, 20)), Is.EqualTo(new MUnique.OpenMU.Pathfinding.Point(11, 22)));
        Assert.That(GameMapTerrain.GetStartingCoordinate(map, gate, new(12, 23)), Is.EqualTo(new MUnique.OpenMU.Pathfinding.Point(12, 23)));
    }

    /// <summary>The same definition in an event, shared map, variant or explicit health override stays unchanged.</summary>
    [Test]
    public void ScopeDoesNotChangeSharedOrScriptedEncounters()
    {
        var monster = new MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition { Number = 14 };
        var spawn = new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea { MonsterDefinition = monster };
        var map = new MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition { Number = 0 };
        Assert.That(SoloTidesStarterBudget.Find(map, spawn, monster)?.Health, Is.EqualTo(132));
        map.Number = 1;
        Assert.That(SoloTidesStarterBudget.Find(map, spawn, monster), Is.Null);

        map.Number = 0;
        map.Discriminator = 1;
        Assert.That(SoloTidesStarterBudget.Find(map, spawn, monster), Is.Null);
        map.Discriminator = 0;
        spawn.SpawnTrigger = SpawnTrigger.AutomaticDuringEvent;
        Assert.That(SoloTidesStarterBudget.Find(map, spawn, monster), Is.Null);

        spawn.SpawnTrigger = SpawnTrigger.Automatic;
        spawn.MaximumHealthOverride = 500;
        Assert.That(SoloTidesStarterBudget.Find(map, spawn, monster), Is.Null);
    }

    private sealed class OpeningPlayer(IGameContext context) : Player(context)
    {
        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => new MockViewPlugInContainer();
    }
}

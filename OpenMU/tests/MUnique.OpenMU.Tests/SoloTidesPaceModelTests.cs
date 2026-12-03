// <copyright file="SoloTidesPaceModelTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Text.Json;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using MUnique.OpenMU.PlugIns;

/// <summary>Samples real damage and awards from the installed content; human movement and downtime are a model.</summary>
[TestFixture]
public class SoloTidesPaceModelTests
{
    /// <summary>Estimates a reproducible, ordinary-mob-only solo route without paid events, rare gear, or quest XP.</summary>
    [TestCase(0)]
    [TestCase(4)]
    [TestCase(8)]
    [TestCase(12)]
    [TestCase(16)]
    [TestCase(20)]
    [TestCase(24)]
    public async Task EstimateFromRealExperienceAndSampledCombatAsync(int classNumber)
    {
        const int finishLevel = 240;
        var provider = new InMemoryPersistenceContextProvider();
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false).ConfigureAwait(false);
        using var read = provider.CreateNewConfigurationContext();
        var configuration = (await read.GetAsync<GameConfiguration>().ConfigureAwait(false)).Single();
        configuration.RecoveryInterval = int.MaxValue;
        using (var write = provider.CreateNewContext(configuration))
        {
            new SoloBalanceInitializer(write, configuration).Initialize();
            await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(write, configuration).ConfigureAwait(false);
            Assert.That(SoloTidesInitializer.TryInstall(write, configuration), Is.True);
        }

        var pluginTypes = typeof(DataInitialization).Assembly.GetTypes()
            .Where(type => typeof(ICharacterCreatedPlugIn).IsAssignableFrom(type) && !type.IsAbstract)
            .Select(t => t.GUID).ToHashSet();
        var plugins = new PlugInManager(
            configuration.PlugInConfigurations.Where(v => pluginTypes.Contains(v.TypeId)).ToList(),
            NullLoggerFactory.Instance, null, null);
        var dropGenerator = new DefaultDropGenerator(configuration, Rand.GetRandomizer());
        var factory = new MapInitializer(configuration, NullLogger<MapInitializer>.Instance, dropGenerator, null);
        var mapInitializer = new Mock<IMapInitializer>();
        mapInitializer.Setup(v => v.CreateGameMap(It.IsAny<ushort>())).Returns((ushort id) => factory.CreateGameMap(id));
        mapInitializer.Setup(v => v.InitializeStateAsync(It.IsAny<GameMap>())).Returns(ValueTask.CompletedTask);
        await using var context = new GameContext(configuration, provider, mapInitializer.Object, NullLoggerFactory.Instance,
            plugins, dropGenerator, new ConfigurationChangeMediator());
        await using var player = new RoutePlayer(context);
        var account = player.PersistenceContext.CreateNew<Account>();
        account.LoginName = "TidesModel";
        player.Account = account;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        var characterName = classNumber == 8 ? "TidesArch" : "TidesHeroA";
        await new CreateCharacterAction().CreateCharacterAsync(player, characterName, classNumber).ConfigureAwait(false);
        var character = account.Characters.Single();
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);

        var attributes = player.Attributes!;
        var classDefinition = character.CharacterClass!;
        var home = classDefinition.HomeMap!.Number;
        var catalog = configuration.Maps.Where(m => m.Discriminator == 0 && !m.MapRequirements.Any())
            .SelectMany(m => m.MonsterSpawns.Select(s => (Map: m, Spawn: s)))
            .Where(e => e.Spawn.MonsterDefinition is { ObjectKind: NpcObjectKind.Monster } && e.Spawn.Quantity > 0)
            .GroupBy(e => (e.Map.Number, e.Spawn.MonsterDefinition!.Number))
            .SelectMany(group =>
            {
                var (map, spawn) = group.First();
                var definition = spawn.MonsterDefinition!;
                var opening = SoloTidesStarterBudget.Find(map, spawn, definition);
                var world = SoloTidesWorldBudget.Find(map, spawn, definition);
                var warpLevel = map.Number == home ? 1 : configuration.WarpList
                    .Where(w => w.Gate?.Map is { Discriminator: 0 } target && target.Number == map.Number)
                    .Select(w => character.GetEffectiveMoveLevelRequirement(w.LevelRequirement)).DefaultIfEmpty(int.MaxValue).Min();
                if (opening is { } openingBudget)
                {
                    return new[] { new Camp(map, spawn, (int)definition[Stats.Level], openingBudget.Health, warpLevel, true) };
                }

                return world is { Boss: false, Elite: false } worldBudget
                    ? new[] { new Camp(map, spawn, worldBudget.Rank, worldBudget.Stats.Health, warpLevel, false) }
                    : Array.Empty<Camp>();
            }).Where(c => c.EntryLevel < finishLevel)
            .ToArray();
        Assert.That(catalog.Length, Is.GreaterThan(40));

        var shopSkills = configuration.Monsters.Where(m => m.MerchantStore is not null)
            .SelectMany(m => m.MerchantStore!.Items).Where(i => i.Definition is { Group: 12 or 15, ItemSlot: null, Skill: not null })
            .Where(i => i.Definition!.QualifiedCharacters.Contains(classDefinition))
            .DistinctBy(i => i.Definition!.Skill!.Number)
            .ToArray();
        var priceCalculator = new ItemPriceCalculator();
        var statWeights = BotProgression.GetStatWeights(classDefinition, characterName);
        var checkpoints = new List<object>();
        var totalKills = 0;
        var attempts = 0.0;
        var activeSeconds = 0.0;
        var earnedZen = 0;
        int lastAllocation = 1;
        var usedMapIds = new HashSet<int>();
        int lastMap = -1;
        Monster? liveTarget = null;
        Camp? selected = null;
        try
        {
            for (var iteration = 0; attributes[Stats.Level] < finishLevel && iteration < finishLevel; iteration++)
            {
                var level = (int)attributes[Stats.Level];
                if ((level - lastAllocation >= 5 || level is 2 or 10 or 25) && character.LevelUpPoints > 0)
                {
                    foreach (var (stat, amount) in BotProgression.SplitPoints(character.LevelUpPoints, statWeights))
                    {
                        if (amount > 0)
                        {
                            await new IncreaseStatsAction().IncreaseStatsAsync(player, stat, (ushort)amount).ConfigureAwait(false);
                        }
                    }

                    lastAllocation = level;
                }

                var camp = catalog.Where(c => c.EntryLevel <= level
                                            && (level >= 14 || (c.Opening && c.Map.Number == home)))
                    .MinBy(c => Math.Abs(c.Rank - (level + 3)) + (c.Map.Number == lastMap ? 0 : 4) + (c.Opening && level > 38 ? 8 : 0))
                    ?? throw new InvalidOperationException($"No supported solo camp at level {level}.");
                if (camp != selected)
                {
                    if (liveTarget is not null)
                    {
                        await liveTarget.DisposeAsync().ConfigureAwait(false);
                    }

                    var worldMap = await context.GetMapAsync((ushort)camp.Map.Number).ConfigureAwait(false)
                        ?? throw new InvalidOperationException("Missing authored camp map.");
                    if (player.CurrentMap != worldMap)
                    {
                        if (player.CurrentMap is { } previous)
                        {
                            await previous.RemoveAsync(player).ConfigureAwait(false);
                        }

                        player.CurrentMap = worldMap;
                        await worldMap.AddAsync(player).ConfigureAwait(false);
                    }

                    liveTarget = new Monster(camp.Spawn, camp.Spawn.MonsterDefinition!, worldMap, dropGenerator,
                        new Mock<INpcIntelligence>().Object, context.PlugInManager, context.PathFinderPool, balanceConfiguration: configuration);
                    liveTarget.Initialize();
                    selected = camp;
                    lastMap = camp.Map.Number;
                }

                usedMapIds.Add(lastMap);
                var target = liveTarget ?? throw new InvalidOperationException("Camp did not provide a target.");
                var reward = await player.CalculateExpAfterKillAsync(target).ConfigureAwait(false);
                Assert.That(reward, Is.Positive, $"Level {level} in map {lastMap}");
                long remaining = context.ExperienceTable[level + 1] - character.Experience;
                var kills = Math.Max(1, (int)Math.Ceiling(remaining / (double)reward));

                var learnedBonus = shopSkills.Where(i => priceCalculator.CalculateNpcPurchasePrice(i, configuration) <= earnedZen / 8
                                                        && player.CompliesRequirements(i))
                    .Select(i => i.Definition!.Skill!)
                    .Concat(player.SkillList?.Skills.Select(s => s.Skill).OfType<Skill>() ?? [])
                    .Where(s => s.QualifiedCharacters.Contains(classDefinition) && s.SkillType == SkillType.DirectHit
                                && s.Target == SkillTarget.Explicit && s.CooldownSeconds == 0 && s.AttackDamage > 0
                                && !BotProgression.IsCastleSiegeOnly(s)
                                && (s.DamageType == DamageType.Physical || statWeights[0].Stat == Stats.BaseEnergy)
                                && BotProgression.MeetsRequirements(s, attribute => attributes[attribute]))
                    .OrderByDescending(s => s.AttackDamage).FirstOrDefault();
                const int samples = 40;
                double ordinaryDamage = 0;
                double skillDamage = 0;
                var entry = learnedBonus is null ? null : new SkillEntry { Skill = learnedBonus };
                for (var attack = 0; attack < samples; attack++)
                {
                    ordinaryDamage += (await player.CalculateDamageAsync(target, null, false).ConfigureAwait(false)).HealthDamage;
                    if (entry is not null)
                    {
                        skillDamage += (await player.CalculateDamageAsync(target, entry, false).ConfigureAwait(false)).HealthDamage;
                    }
                }

                var mana = (learnedBonus?.ConsumeRequirements.FirstOrDefault(r => r.Attribute == Stats.CurrentMana)?.MinimumValue ?? 0);
                var ability = (learnedBonus?.ConsumeRequirements.FirstOrDefault(r => r.Attribute == Stats.CurrentAbility)?.MinimumValue ?? 0);
                var resourceRatio = 0.34 + (attributes[Stats.MaximumMana] / (95.0 * (mana + 1)))
                                   + (attributes[Stats.MaximumAbility] / (230.0 * (ability + 1)));
                var skillUse = entry is not null ? Math.Clamp(resourceRatio, 0.32, 0.89) : 0;
                var damage = ((ordinaryDamage * (1 - skillUse)) + (Math.Max(skillDamage, ordinaryDamage) * skillUse)) / samples;
                var hits = Math.Max(1, camp.Health / Math.Max(1, damage) + 0.5);
                var cadence = Math.Clamp(1.02 - (attributes[Stats.AttackSpeed] / 240.0), 0.48, 1.02);
                totalKills += kills;
                attempts += hits * kills;
                activeSeconds += hits * cadence * kills;
                earnedZen += (int)target.CampaignZen * kills;

                if (level is 1 or 15 or 45 or 80 or 120 or 160 or 200 or 239)
                {
                    checkpoints.Add(new { level, map = lastMap, mob = camp.Spawn.MonsterDefinition!.Number,
                        health = camp.Health, xp = reward, kills, perKill = Math.Round(hits, 2), skill = learnedBonus?.Number });
                }

                // Use the actual level/point award path and carry excess XP to the next level.
                await player.AddExperienceAsync(checked(reward * kills), null).ConfigureAwait(false);
            }
        }
        finally
        {
            if (liveTarget is not null)
            {
                await liveTarget.DisposeAsync().ConfigureAwait(false);
            }
        }

        Assert.That(attributes[Stats.Level], Is.GreaterThanOrEqualTo(finishLevel));
        Assert.That(usedMapIds.Count, Is.GreaterThanOrEqualTo(4));
        var report = new
        {
            classNumber, totalKills, attacks = Math.Round(attempts), combatHours = Math.Round(activeSeconds / 3600, 2),
            fastHours = Math.Round(1 + (((activeSeconds * 0.95) + (totalKills * 6)) / 3600), 2),
            standardHours = Math.Round(2.15 + ((activeSeconds + (totalKills * 11)) / 3600), 2),
            cautiousHours = Math.Round(3.3 + (((activeSeconds * 1.16) + (totalKills * 17)) / 3600), 2),
            earnedZen, maps = usedMapIds.Order().ToArray(), checkpoints,
        };
        TestContext.Progress.WriteLine("SOLO_TIDES_PACE " + JsonSerializer.Serialize(report));
    }

    private sealed record Camp(GameMapDefinition Map, MonsterSpawnArea Spawn, int Rank, int Health, int EntryLevel, bool Opening);

    private sealed class RoutePlayer(IGameContext context) : Player(context)
    {
        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => new MockViewPlugInContainer();
    }
}

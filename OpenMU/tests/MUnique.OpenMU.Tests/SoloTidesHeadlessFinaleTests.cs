// <copyright file="SoloTidesHeadlessFinaleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic.PlayerActions.ItemConsumeActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using MUnique.OpenMU.PlugIns;

/// <summary>Exercised actions use the real campaign data; travel setup and time are driven by the test.</summary>
[TestFixture]
public class SoloTidesHeadlessFinaleTests
{
    /// <summary>Each ordinary character reaches the real gate and first-clear persistence without cash or item drops.</summary>
    [TestCase(0)]
    [TestCase(4)]
    [TestCase(8)]
    [TestCase(12)]
    [TestCase(16)]
    [TestCase(20)]
    [TestCase(24)]
    public async Task CanonicalBossHasARegularRouteAndFirstClearForEachClassAsync(int classNumber)
    {
        const int endLevel = 240;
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
        account.LoginName = "TidesFinal";
        player.Account = account;
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        var characterName = classNumber == 8 ? "TidesArch" : "TidesHeroA";
        await new CreateCharacterAction().CreateCharacterAsync(player, characterName, classNumber).ConfigureAwait(false);
        var character = account.Characters.Single();
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);

        // This is a late-stage encounter fixture, not a fake elapsed-time measurement. Feed the
        // cumulative thresholds through the production XP/level award code, then legally allocate.
        if (classNumber == 0)
        {
            await player.AddExperienceAsync((int)(context.ExperienceTable[239] - character.Experience), null).ConfigureAwait(false);
            Assert.That(player.TryAddMoney(300), Is.True);
            var at239 = player.CurrentMap;
            var walletAt239 = player.Money;
            await new MoveChatCommandPlugIn().HandleCommandAsync(player, "/move 57").ConfigureAwait(false);
            Assert.That(player.CurrentMap, Is.SameAs(at239));
            Assert.That(player.Money, Is.EqualTo(walletAt239), "An early warp must not charge this eligible wallet.");
        }

        var missingExperience = context.ExperienceTable[endLevel] - character.Experience;
        while (missingExperience > 0)
        {
            var chunk = (int)Math.Min(int.MaxValue, missingExperience);
            await player.AddExperienceAsync(chunk, null).ConfigureAwait(false);
            missingExperience -= chunk;
        }

        Assert.That(player.Attributes![Stats.Level], Is.EqualTo(endLevel));
        Assert.That(character.LevelUpPoints, Is.EqualTo(SoloTides.PointsFromLevels(1, endLevel)));
        foreach (var (attribute, amount) in BotProgression.SplitPoints(character.LevelUpPoints,
                     BotProgression.GetStatWeights(character.CharacterClass!, characterName)))
        {
            if (amount > 0)
            {
                await new IncreaseStatsAction().IncreaseStatsAsync(player, attribute, (ushort)amount).ConfigureAwait(false);
            }
        }

        player.SetReclaimableAttributesToMaximum();
        Assert.That(character.LevelUpPoints, Is.Zero);
        if (classNumber != 0)
        {
            Assert.That(player.TryAddMoney(300), Is.True, "Fixture allowance, approximately 100 opening kills.");
        }

        // Learn an ordinary starter/merchant scroll via its actual payment and consumption path,
        // or stay with the starter weapon if the class has no appropriate targeted store skill.
        var scrolls = configuration.Maps.SelectMany(m => m.MonsterSpawns.Select(s => (Map: m, Spawn: s)))
            .Where(x => x.Spawn.MonsterDefinition?.MerchantStore is not null)
            .SelectMany(x => x.Spawn.MonsterDefinition!.MerchantStore!.Items.Select(i => (x.Map, x.Spawn, Item: i)))
            .Where(x => x.Item.Definition is { ItemSlot: null, Group: 12 or 15, Skill: { } s }
                       && s.SkillType == SkillType.DirectHit && s.Target == SkillTarget.Explicit
                       && s.AttackDamage > 0 && s.CooldownSeconds == 0 && s.QualifiedCharacters.Contains(character.CharacterClass!)
                       && !BotProgression.IsCastleSiegeOnly(s)
                       && x.Item.Definition.QualifiedCharacters.Contains(character.CharacterClass!)
                       && player.CompliesRequirements(x.Item)
                       && !(player.SkillList?.ContainsSkill((ushort)s.Number) ?? true))
            .OrderByDescending(x => x.Item.Definition!.Skill!.AttackDamage).ToArray();
        if (scrolls.FirstOrDefault() is { Item: not null } stock)
        {
            var merchantMap = await context.GetMapAsync((ushort)stock.Map.Number).ConfigureAwait(false)
                ?? throw new InvalidOperationException("No merchant map.");
            await using var merchant = new NonPlayerCharacter(stock.Spawn, stock.Spawn.MonsterDefinition!, merchantMap);
            player.OpenedNpc = merchant;
            await new BuyNpcItemAction().BuyItemAsync(player, stock.Item.ItemSlot).ConfigureAwait(false);
            player.OpenedNpc = null;
            var bought = player.Inventory!.Items.First(i => ReferenceEquals(i.Definition, stock.Item.Definition));
            Assert.That(await new LearnablesConsumeHandlerPlugIn().ConsumeItemAsync(player, bought, null, default).ConfigureAwait(false), Is.True);
        }

        // Only the actual energy builds try to cast. The Magic Gladiator here uses the
        // ordinary strength build and starter sword, not a caster resource or siege skill.
        var skillEntry = classNumber is 0 or 20
            ? player.SkillList?.Skills.Where(x => x.Skill is { SkillType: SkillType.DirectHit, Target: SkillTarget.Explicit,
                    CooldownSeconds: 0, AttackDamage: > 0 } && (x.Skill.DamageType is DamageType.Wizardry or DamageType.Curse)
                    && !BotProgression.IsCastleSiegeOnly(x.Skill)
                    && BotProgression.MeetsRequirements(x.Skill, attribute => player.Attributes![attribute]))
                .OrderByDescending(x => x.Skill!.AttackDamage).FirstOrDefault()
            : null;

        var potionStock = configuration.Maps.SelectMany(m => m.MonsterSpawns.Select(s => (Map: m, Spawn: s)))
            .Where(x => x.Spawn.MonsterDefinition?.MerchantStore is not null)
            .SelectMany(x => x.Spawn.MonsterDefinition!.MerchantStore!.Items.Select(i => (x.Map, x.Spawn, Item: i)))
            .Where(x => x.Item.Definition is { Group: 14, Number: 1 or 2, IsQuestItem: false })
            .OrderByDescending(x => x.Item.Definition!.Number).First();
        var potionMerchantMap = await context.GetMapAsync((ushort)potionStock.Map.Number).ConfigureAwait(false)
            ?? throw new InvalidOperationException("Missing potion merchant map.");
        await using (var merchant = new NonPlayerCharacter(potionStock.Spawn, potionStock.Spawn.MonsterDefinition!, potionMerchantMap))
        {
            player.OpenedNpc = merchant;
            for (var i = 0; i < 10; i++)
            {
                await new BuyNpcItemAction().BuyItemAsync(player, potionStock.Item.ItemSlot).ConfigureAwait(false);
            }

            player.OpenedNpc = null;
        }

        var initialSupplies = player.Inventory!.Items.Where(i => i.Definition is { Group: 14, Number: 1 or 2 }).Sum(i => i.Durability);
        Assert.That(initialSupplies, Is.GreaterThanOrEqualTo(8));
        var beforeTravel = player.Money;
        var warp = configuration.WarpList.First(w => w.Gate?.Map?.Number == 57);
        // Regular player command, with the same WarpAction conditions and fee as the menu's packet.
        await new MoveChatCommandPlugIn().HandleCommandAsync(player, "/move 57").ConfigureAwait(false);
        Assert.That(beforeTravel - player.Money, Is.EqualTo(warp.Costs));
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(57));
        var gate = player.CurrentMap!.Definition.EnterGates.Single(g => g.Number == 290);
        player.Position = new(gate.X1, gate.Y1);
        await new WarpGateAction().EnterGateAsync(player, gate).ConfigureAwait(false);
        await player.ClientReadyAfterMapChangeAsync().ConfigureAwait(false);
        Assert.That(player.CurrentMap?.Definition.Number, Is.EqualTo(SoloTidesFinale.ChamberMapNumber));

        var chamber = player.CurrentMap!;
        var spawn = chamber.Definition.MonsterSpawns.Single(s => s.MonsterDefinition?.Number == SoloTidesFinale.BossNumber);
        await using var boss = new Monster(spawn, spawn.MonsterDefinition!, chamber, dropGenerator,
            new Mock<INpcIntelligence>().Object, context.PlugInManager, context.PathFinderPool, balanceConfiguration: configuration);
        boss.Initialize();
        Assert.That(boss.Health, Is.EqualTo(245000));
        player.Position = boss.Position;
        Assert.That(player.IsAtSafezone(), Is.False);
        await boss.AddObserverAsync(player).ConfigureAwait(false);

        // The harness positions the player and supplies a deterministic attack cadence; both
        // sides still execute their real actions, with the regular mana/ammunition rules.
        var healerSmall = new SmallHealthPotionConsumeHandlerPlugIn();
        var healerMedium = new MediumHealthPotionConsumeHandlerPlugIn();
        var attacks = 0;
        var healingUses = 0;
        var hit = new HitAction();
        var spell = new TargetedSkillDefaultPlugin();
        for (; attacks < 360 && boss.IsAlive && player.IsAlive; attacks++)
        {
            if (skillEntry?.Skill is { } skill && skill.ConsumeRequirements.All(
                    r => r.Attribute is { } attribute && player.Attributes![attribute] >= r.MinimumValue))
            {
                await spell.PerformSkillAsync(player, boss, (ushort)skill.Number).ConfigureAwait(false);
            }
            else
            {
                await hit.HitAsync(player, boss, 0, player.Rotation).ConfigureAwait(false);
            }

            if (boss.IsAlive && attacks % 3 == 2)
            {
                await boss.AttackAsync(player).ConfigureAwait(false);
            }

            if (boss.IsAlive && player.IsAlive && player.Attributes![Stats.CurrentHealth] < player.Attributes[Stats.MaximumHealth] * 0.50
                && player.Inventory.Items.Where(i => i.Durability > 0 && i.Definition is { Group: 14, Number: 1 or 2 })
                    .OrderByDescending(i => i.Definition!.Number).FirstOrDefault() is { } healing)
            {
                var healer = healing.Definition!.Number == 2 ? (HealthPotionConsumeHandlerPlugIn)healerMedium : healerSmall;
                if (await healer.ConsumeItemAsync(player, healing, null, default).ConfigureAwait(false))
                {
                    healingUses++;
                    var after = healing.Durability;
                    Assert.That(await healer.ConsumeItemAsync(player, healing, null, default).ConfigureAwait(false), Is.False);
                    Assert.That(healing.Durability, Is.EqualTo(after));
                    // The harness advances rotations immediately, so allow the real wall-clock
                    // potion lock to expire between bursts. This delay is not a player-time claim.
                    await Task.Delay(1530).ConfigureAwait(false);
                }
            }
        }

        await boss.RemoveObserverAsync(player).ConfigureAwait(false);
        TestContext.Progress.WriteLine($"SOLO_TIDES_HEADLESS_FINALE class={classNumber} attempts={attacks} skill={skillEntry?.Skill?.Number} hp={player.Attributes![Stats.CurrentHealth]}/{player.Attributes[Stats.MaximumHealth]} bossHp={boss.Health} heals={healingUses}/{initialSupplies} marked={SoloTidesFinale.IsCompleted(character)}");
        Assert.That(player.IsAlive, Is.True);
        Assert.That(boss.Health, Is.Zero);
        Assert.That(SoloTidesFinale.IsCompleted(character), Is.True);
        Assert.That(await SoloTidesFinale.TryRecordAsync(player, character).ConfigureAwait(false), Is.False);
    }

    private sealed class RoutePlayer(IGameContext context) : Player(context)
    {
        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => new MockViewPlugInContainer();
    }
}

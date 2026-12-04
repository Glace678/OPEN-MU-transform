// <copyright file="SoloTidesFieldRulesTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>Rules players actually encounter in the field, between zones and while restocking.</summary>
[TestFixture]
public class SoloTidesFieldRulesTests
{
    /// <summary>Full and partial quiver transfers conserve arrows, reject bolts and exclude both repair modes.</summary>
    [TestCase(10, 12, false, 22)]
    [TestCase(250, 19, false, 255)]
    [TestCase(255, 4, false, 255)]
    [TestCase(21, 13, true, 21)]
    public async Task EquippedQuiverIsLimitedByRealInventoryAsync(int worn, int reserve, bool useBolt, int expected)
    {
        await using var game = await SoloTidesRealmPersistenceTests.CreateGameAsync(new InMemoryPersistenceContextProvider());
        await using var p = await CreateAsync(game, "LakeArcher", 8);
        var ammo = p.Inventory!.EquippedAmmunitionItem!;
        var type = ammo.Definition!;
        p.Attributes![Stats.AmmunitionAmount] = worn;
        var extra = p.PersistenceContext.CreateNew<Item>();
        extra.Definition = useBolt ? game.Configuration.Items.Single(i => i.Group == 4 && i.IsAmmunition && i.Number != type.Number) : type;
        extra.Durability = reserve;
        extra.Level = ammo.Level;
        Assert.That(await p.Inventory.AddItemAsync(extra), Is.True);
        await new MoveItemAction().MoveItemAsync(p, extra.ItemSlot, Storages.Inventory, ammo.ItemSlot, Storages.Inventory);
        Assert.That(ammo.Durability, Is.EqualTo(expected));
        Assert.That(p.Attributes[Stats.AmmunitionAmount], Is.EqualTo(expected));
        Assert.That(ammo.Durability + (p.Inventory.Items.Contains(extra) ? extra.Durability : 0), Is.EqualTo(worn + reserve));

        Assert.That(p.TryAddMoney(500), Is.True);
        var funds = p.Money;
        var repair = new ItemRepairAction();
        await repair.RepairItemAsync(p, ammo.ItemSlot);
        Assert.That(p.Money, Is.EqualTo(funds));
        Assert.That(ammo.Durability, Is.EqualTo(expected));
        var map = p.CurrentMap!;
        var shop = map.Definition.MonsterSpawns.First(a => a.MonsterDefinition?.MerchantStore is not null);
        await using var merchant = new NonPlayerCharacter(shop, shop.MonsterDefinition!, map);
        merchant.Initialize();
        p.Position = merchant.Position;
        await new TalkNpcAction().TalkToNpcAsync(p, merchant);
        await repair.RepairAllItemsAsync(p);
        await new CloseNpcDialogAction().CloseNpcDialogAsync(p);
        Assert.That(ammo.Durability, Is.EqualTo(expected));
        Assert.That(p.Attributes[Stats.AmmunitionAmount], Is.EqualTo(expected));
    }

    /// <summary>Test a public destination whose entire nominal rectangle is blocked. Its first client ready must finish on that map.</summary>
    [Test]
    public async Task PublicTownTravelNeverReloadsForABlockedLandingAsync()
    {
        await using var game = await SoloTidesRealmPersistenceTests.CreateGameAsync(new InMemoryPersistenceContextProvider());
        await using var p = await CreateAsync(game, "LakeMove", 8);
        var dest = await game.GetMapAsync(0) ?? throw new InvalidOperationException();
        var gate = game.Configuration.WarpList.First(w => w.Gate?.Map == dest.Definition).Gate!;
        var blocked = Enumerable.Range(0, 65536).First(i => !dest.Terrain.WalkMap[i % 256, i / 256]);
        gate.X1 = gate.X2 = (byte)(blocked % 256);
        gate.Y1 = gate.Y2 = (byte)(blocked / 256);
        Assert.That(await p.TryWarpToAsync(gate), Is.True);
        await p.ClientReadyAfterMapChangeAsync();
        Assert.That(p.CurrentMap, Is.SameAs(dest));
        Assert.That(dest.Terrain.WalkMap[p.Position.X, p.Position.Y], Is.True);
        Assert.That(p.IsAlive, Is.True);
    }

    /// <summary>A real field kill pays one solo pool when all other party members are in town, another zone or down.</summary>
    [Test]
    public async Task FieldPartyRewardsOnlyLivingPeopleAtTheEncounterAsync()
    {
        await using var game = await SoloTidesRealmPersistenceTests.CreateGameAsync(new InMemoryPersistenceContextProvider());
        await using var hero = await CreateAsync(game, "LakeField", 4);
        await using var town = await CreateAsync(game, "LakeTown", 4);
        await using var down = await CreateAsync(game, "LakeDown", 4);
        await using var away = await CreateAsync(game, "LakeAway", 8);
        var map = hero.CurrentMap!;
        var spawn = map.Definition.MonsterSpawns.First(s => s.MonsterDefinition!.Number == 3 && s.Quantity > 0);
        await using var enemy = new Monster(spawn, spawn.MonsterDefinition!, map, game.DropGenerator, new Mock<INpcIntelligence>().Object,
            game.PlugInManager, game.PathFinderPool, balanceConfiguration: game.Configuration);
        enemy.Initialize();
        hero.Position = enemy.Position;
        down.Position = enemy.Position;
        down.IsAlive = false;
        Assert.That(town.IsAtSafezone(), Is.True);
        Assert.That(away.CurrentMap, Is.Not.SameAs(map));
        await using var party = new Party(new PartyManager(5, NullLogger<Party>.Instance), 5, NullLogger<Party>.Instance);
        foreach (var p in new[] { hero, town, down, away })
        {
            Assert.That(await party.AddAsync(p), Is.True);
            if (p != hero) await hero.AddObserverAsync(p); // retain previous visual membership during ordinary transitions
        }

        var before = hero.SelectedCharacter!.Experience;
        var cash = hero.Money;
        var expected = await hero.CalculateExpAfterKillAsync(enemy);
        await enemy.AddObserverAsync(hero);
        var hit = new HitAction();
        for (int n = 0; n < 70 && enemy.IsAlive; n++)
            await hit.HitAsync(hero, enemy, 0, hero.Rotation);
        Assert.That(enemy.IsAlive, Is.False);
        Assert.That(hero.SelectedCharacter.Experience - before, Is.EqualTo(expected));
        Assert.That(hero.Money - cash, Is.EqualTo(enemy.CampaignZen));
        Assert.That(new[] { town, down, away }.Select(p => p.SelectedCharacter!.Experience), Is.All.Zero);
        Assert.That(new[] { town, down, away }.Select(p => p.Money), Is.All.Zero);
        await enemy.RemoveObserverAsync(hero);
    }

    private static async Task<Player> CreateAsync(GameContext game, string name, int classNumber)
    {
        var p = await SoloTidesRealmPersistenceTests.OpenSessionAsync(game, name);
        await new CreateCharacterAction().CreateCharacterAsync(p, name, classNumber);
        await p.SetSelectedCharacterAsync(p.Account!.Characters.Single());
        return p;
    }
}

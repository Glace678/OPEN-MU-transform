// <copyright file="SoloTidesEarnedRouteTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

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
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>Independent itinerary: no level grants, conjured equipment, seeded wallet or imagined shop unlocks.</summary>
[TestFixture]
public class SoloTidesEarnedRouteTests
{
    private sealed record Camp(MonsterSpawnArea Area, int Rank);
    private sealed class Stage
    {
        internal int MinHp = int.MaxValue, MaxHp, MinHit = int.MaxValue, MaxHit, Landed, Attempts, Fought, Earned, Spent;
        internal void ObserveHp(int hp) { this.MinHp = Math.Min(this.MinHp, hp); this.MaxHp = Math.Max(this.MaxHp, hp); }
        internal void ObserveSwing(int start, int end)
        {
            this.Attempts++;
            if (start <= end) return;
            this.Landed++;
            // Exclude the truncated killing blow; ranges are actual HP removed by a nonlethal action.
            if (end == 0) return;
            this.MinHit = Math.Min(this.MinHit, start - end);
            this.MaxHit = Math.Max(this.MaxHit, start - end);
        }
    }

    private sealed record Offer(GameMapDefinition Map, MonsterSpawnArea Area, Item Item);

    /// <summary>Normal grant per defeated enemy with actual world transitions. Explicit extended option fights every regular enemy from full health.</summary>
    [TestCase(0)]
    [TestCase(4)]
    [TestCase(8)]
    [TestCase(12)]
    [TestCase(16)]
    [TestCase(20)]
    [TestCase(24)]
    [TestCase(8, true)]
    [TestCase(12, true)]
    public async Task EarnCampaignTravelAndShopBudgetAsync(int classNumber, bool alternative = false)
    {
        bool fightEveryMonster = Environment.GetEnvironmentVariable("OPENMU_TEST_FULL_SOLO_ROUTE") == "1";
        await using var game = await SoloTidesRealmPersistenceTests.CreateGameAsync(new InMemoryPersistenceContextProvider());
        await using var p = await SoloTidesRealmPersistenceTests.OpenSessionAsync(game, "LakeSolo");
        var name = (classNumber == 8 ? "LakeArch" : "LakeHero") + (alternative ? string.Empty : "A");
        await new CreateCharacterAction().CreateCharacterAsync(p, name, classNumber);
        var hero = p.Account!.Characters.Single();
        await p.SetSelectedCharacterAsync(hero);
        var characterClass = hero.CharacterClass!;
        var home = characterClass.HomeMap!.Number;
        var primary = BotProgression.GetStatWeights(characterClass, name)[0].Stat;
        var caster = classNumber is 0 or 20 || (classNumber == 12 && primary == Stats.BaseEnergy);
        var scenic = Environment.GetEnvironmentVariable("OPENMU_TEST_SCENIC_SOLO_ROUTE") == "1";
        var originalMoney = p.Money;
        var itemPrice = new ItemPriceCalculator();
        var stats = p.Attributes!;
        var inventory = p.Inventory!;
        var ammoDefinition = inventory.EquippedAmmunitionItem?.Definition;
        var ammoSlot = inventory.EquippedAmmunitionItem?.ItemSlot;
        var legalShops = game.Configuration.Maps.Where(m => m.Discriminator == 0)
            .SelectMany(m => m.MonsterSpawns.Where(a => a.MonsterDefinition?.MerchantStore is not null)
                .SelectMany(a => a.MonsterDefinition!.MerchantStore!.Items.Select(i => new Offer(m, a, i)))).ToArray();
        var camps = game.Configuration.Maps.Where(m => m.Discriminator == 0 && !m.MapRequirements.Any())
            .ToDictionary(m => m.Number, m => m.MonsterSpawns.Where(s => s.Quantity > 0 && s.MonsterDefinition is { ObjectKind: NpcObjectKind.Monster })
                .GroupBy(s => s.MonsterDefinition!.Number).Select(g => g.First()).Select(s =>
                {
                    var d = s.MonsterDefinition!;
                    var start = SoloTidesStarterBudget.Find(m, s, d);
                    var world = SoloTidesWorldBudget.Find(m, s, d);
                    return start is not null ? new Camp(s, (int)d[Stats.Level])
                        : world is { Elite: false, Boss: false } budget ? new Camp(s, budget.Rank) : null;
                }).OfType<Camp>().ToArray());
        int fights = 0, settled = 0, shots = 0, casts = 0, purchasedAmmo = 0, purchasedSkills = 0, travel = 0, spent = 0, earned = 0;
        var bands = new int[6];
        var stages = Enumerable.Range(0, 7).Select(_ => new Stage()).ToArray();
        var reached = new HashSet<int>();
        var met = new HashSet<(int, short)>();
        var triedSkills = new HashSet<int>();
        var triedGear = new HashSet<int>();
        string boughtGear = string.Empty;
        var bandProbes = new HashSet<int>();
        var move = new WarpAction();
        var hit = new HitAction();
        var targeted = new TargetedSkillDefaultPlugin();
        var battleAi = new Mock<INpcIntelligence>().Object;
        for (var step = 0; p.Level < 240 && step < 7000; step++)
        {
            int level = p.Level;
            var band = level < 30 ? 0 : level < 80 ? 1 : level < 105 ? 2 : level < 150 ? 3 : level < 200 ? 4 : 5;
            bands[band]++;
            var stage = stages[band];
            var spentBefore = spent;
            if (hero.LevelUpPoints > 0 && (level <= 6 || level % 5 == 0))
            {
                foreach (var (stat, amount) in BotProgression.SplitPoints(hero.LevelUpPoints, BotProgression.GetStatWeights(characterClass, name)))
                {
                    if (amount > 0)
                        await new IncreaseStatsAction().IncreaseStatsAsync(p, stat, (ushort)amount);
                }
            }

            // An archer must buy and physically equip replacements, not merely have a model subtract their estimated cost.
            await RefillQuiverAsync(32);

            if (level is 40 or 75 or 110 or 160 && string.IsNullOrEmpty(boughtGear) && triedGear.Add(level))
            {
                // A normal armor purchase (or staff for an energy gladiator) goes from a
                // real shelf, through the wallet and bag, into a legal equipment slot.
                var staff = caster && classNumber == 12;
                var offer = Shop(o => o.Item.Definition is { ItemSlot: { } slot } d
                    && (staff ? d.Group == 5 : d.Group is >= 7 and <= 11)
                    && d.QualifiedCharacters.Contains(characterClass) && p.CompliesRequirements(o.Item)
                    && (staff || slot.ItemSlots.Any(n => n > 1 && inventory.GetItem((byte)n) is null)));
                if (offer is not null)
                {
                    await VisitAsync(offer, () => BuyAsync(offer, 1));
                    var purchased = inventory.Items.First(i => i.ItemSlot > InventoryConstants.LastEquippableItemSlotIndex && i.Definition == offer.Item.Definition);
                    var slot = (byte)purchased.Definition!.ItemSlot!.ItemSlots.First(n => staff ? n < 2 : inventory.GetItem((byte)n) is null);
                    if (staff)
                    {
                        foreach (var hand in new[] { InventoryConstants.LeftHandSlot, InventoryConstants.RightHandSlot })
                        {
                            if (inventory.GetItem(hand) is { } worn && inventory.CheckInvSpace(worn) is { } bagSlot)
                                await new MoveItemAction().MoveItemAsync(p, hand, Storages.Inventory, bagSlot, Storages.Inventory);
                        }
                    }

                    await new MoveItemAction().MoveItemAsync(p, purchased.ItemSlot, Storages.Inventory, slot, Storages.Inventory);
                    Assert.That(inventory.GetItem(slot), Is.SameAs(purchased));
                    boughtGear = $"{offer.Map.Number}/{offer.Area.MonsterDefinition!.Number}:{purchased.Definition.Group}/{purchased.Definition.Number}";
                }
            }

            if (level >= 12 && (level is 12 or 25 or 50 or 90 or 150) && triedSkills.Add(level))
            {
                var stock = Shop(o => o.Item.Definition is { ItemSlot: null, Group: 12 or 15, Skill: { } s }
                                    && s is { SkillType: SkillType.DirectHit, Target: SkillTarget.Explicit, CooldownSeconds: 0, AttackDamage: > 0 }
                                    && s.QualifiedCharacters.Contains(characterClass) && o.Item.Definition.QualifiedCharacters.Contains(characterClass)
                                    && !BotProgression.IsCastleSiegeOnly(s) && p.CompliesRequirements(o.Item)
                                    && !p.SkillList!.ContainsSkill((ushort)s.Number));
                if (stock is not null)
                {
                    await VisitAsync(stock, () => BuyAsync(stock, 1));
                    var bought = inventory.Items.First(i => i.Definition == stock.Item.Definition);
                    await new ItemConsumeAction().HandleConsumeRequestAsync(p, bought.ItemSlot, byte.MaxValue, default);
                    Assert.That(p.SkillList!.ContainsSkill((ushort)bought.Definition!.Skill!.Number), Is.True);
                    purchasedSkills++;
                }
            }

            // Deliberately use a separately authored itinerary, not the earlier optimizer's global most-efficient camp.
            short[] zoneOptions = level >= 200 ? [80, 33, 7, home] : level >= 150 ? [33, 7, home]
                : !scenic && level >= 125 ? [8, 7, 4, 1, home] : level >= 105 ? [7, 4, 1, home]
                : level >= 80 ? [4, 1, home] : level >= (scenic ? 30 : 20) ? [1, home] : [home];
            var chosenMap = zoneOptions.First(n => camps.TryGetValue(n, out var spots) && spots.Length != 0 && Reachable(n));
            await TravelAsync(chosenMap);
            var map = p.CurrentMap!;
            reached.Add(chosenMap);
            var nearby = camps[chosenMap].OrderBy(c => Math.Abs(c.Rank - level)).ThenBy(c => c.Area.MonsterDefinition!.Number).Take(level < 4 ? 1 : 3).ToArray();
            var selected = nearby[(level / 3) % nearby.Length];
            var definition = selected.Area.MonsterDefinition!;
            if (classNumber == 4 && level is 20 or 25 or 105 or 110 or 120 or 130 or 140 or 149 or 220 or 239 && bandProbes.Add(level))
            {
                TestContext.Progress.WriteLine($"SOLO_TIDES_CAMP level={level} zone={chosenMap} rank={selected.Rank} mob={definition.Number} highestRank={camps[chosenMap].Max(c => c.Rank)}");
            }
            var encounter = (chosenMap, definition.Number);
            var physicallyFight = fightEveryMonster || level < 4 || met.Add(encounter) || step == 0 || level % 5 == 0;
            met.Add(encounter);
            // Instance-only copy: use the real automatic camp for budget selection, then have this tested
            // encounter end once instead of leaving thousands of asynchronous respawn timers behind.
            var src = selected.Area;
            var a = new MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea
            {
                MonsterDefinition = definition, GameMap = map.Definition, Quantity = src.Quantity, SpawnTrigger = src.SpawnTrigger,
                X1 = src.X1, X2 = src.X2, Y1 = src.Y1, Y2 = src.Y2, Direction = src.Direction, MaximumHealthOverride = src.MaximumHealthOverride,
            };
            await using var enemy = new Monster(a, definition, map, game.DropGenerator, battleAi, game.PlugInManager, game.PathFinderPool, balanceConfiguration: game.Configuration);
            Assert.That(enemy.StarterBudget.HasValue || enemy.WorldBudget.HasValue, Is.True);
            a.SpawnTrigger = SpawnTrigger.ManuallyForEvent;
            enemy.Initialize();
            long before = hero.Experience;
            if (physicallyFight)
            {
                await map.AddAsync(enemy);
                p.Position = enemy.Position; // Compress walking and travel animations, not the gate, money, skill or damage rules.
                Assert.That(p.IsAtSafezone(), Is.False, $"Unexpected safezone on {chosenMap}/{definition.Number}.");
                await enemy.AddObserverAsync(p);
                var skill = caster
                    ? p.SkillList?.Skills.Where(x => x.Skill is { SkillType: SkillType.DirectHit, Target: SkillTarget.Explicit, AttackDamage: > 0, CooldownSeconds: 0 }
                        && x.Skill.DamageType is DamageType.Wizardry or DamageType.Curse && !BotProgression.IsCastleSiegeOnly(x.Skill)
                        && BotProgression.MeetsRequirements(x.Skill, attr => stats[attr])).OrderByDescending(x => x.Skill!.AttackDamage).FirstOrDefault()?.Skill
                    : null;
                var wallet = p.Money;
                stage.ObserveHp(enemy.Health);
                stage.Fought++;
                int swings = 0;
                while (enemy.IsAlive && swings++ < 210)
                {
                    var startHp = enemy.Health;
                    if (skill is not null && skill.ConsumeRequirements.All(r => r.Attribute is { } att && stats[att] >= r.MinimumValue))
                    {
                        await targeted.PerformSkillAsync(p, enemy, (ushort)skill.Number);
                        casts++;
                    }
                    else
                    {
                        await hit.HitAsync(p, enemy, 0, p.Rotation);
                    }

                    stage.ObserveSwing(startHp, enemy.Health);
                }

                Assert.That(enemy.IsAlive, Is.False, $"Class {classNumber} Lv.{level} vs {chosenMap}/{definition.Number}, ammo={inventory.EquippedAmmunitionItem?.Durability}");
                fights++;
                shots += swings;
                Assert.That(p.Money - wallet, Is.EqualTo(enemy.CampaignZen));
                earned += p.Money - wallet;
                stage.Earned += p.Money - wallet;
            }
            else
            {
                // Repeated kills between combat samples: settle *one* genuine kill reward at the current
                // rank. No threshold grant, guessed XP, currency or loot. These are not claimed as full battles.
                Assert.That(await p.AddExpAfterKillAsync(enemy), Is.Positive);
                settled++;
            }

            stage.Spent += spent - spentBefore;
            Assert.That(hero.Experience, Is.GreaterThan(before));
        }

        Assert.That(p.Level, Is.EqualTo(240));
        Assert.That(reached.Count, Is.GreaterThanOrEqualTo(5));
        Assert.That(met.Count, Is.GreaterThanOrEqualTo(12));
        Assert.That(p.Money, Is.EqualTo(originalMoney + earned - spent));
        if (classNumber == 8)
            Assert.That(purchasedAmmo, Is.Positive);
        Assert.That(boughtGear, Is.Not.Empty, "No normally obtainable equipment upgrade was found.");
        Assert.That(SoloTidesFinale.IsCompleted(hero), Is.False);
        var spentBeforeFinale = spent;
        await RefillQuiverAsync(125);
        var hearts = Shop(o => o.Item.Definition is { Group: 14, Number: 2 });
        Assert.That(hearts, Is.Not.Null);
        await VisitAsync(hearts!, () => BuyAsync(hearts!, 16));
        await TravelAsync(57);
        var gate = p.CurrentMap!.Definition.EnterGates.Single(g => g.Number == 290);
        p.Position = new(gate.X1, gate.Y1);
        await new WarpGateAction().EnterGateAsync(p, gate);
        await p.ClientReadyAfterMapChangeAsync();
        Assert.That(p.CurrentMap?.Definition.Number, Is.EqualTo(58));
        // Same hero, wallet, learned skills and equipment. The test moves to the boss and
        // supplies attack cadence, but pays for every potion and keeps real incoming damage.
        var room = p.CurrentMap!;
        var homeBoss = room.Definition.MonsterSpawns.Single(a => a.MonsterDefinition?.Number == SoloTidesFinale.BossNumber);
        await using var boss = new Monster(homeBoss, homeBoss.MonsterDefinition!, room, game.DropGenerator, battleAi, game.PlugInManager, game.PathFinderPool, balanceConfiguration: game.Configuration);
        boss.Initialize();
        p.Position = boss.Position;
        await boss.AddObserverAsync(p);
        int finaleAttempts = 0, potions = 0;
        var spell = caster ? p.SkillList?.Skills.Where(x => x.Skill is { SkillType: SkillType.DirectHit, Target: SkillTarget.Explicit, AttackDamage: > 0, CooldownSeconds: 0 }
            && x.Skill.DamageType is DamageType.Wizardry or DamageType.Curse && !BotProgression.IsCastleSiegeOnly(x.Skill)
            && BotProgression.MeetsRequirements(x.Skill, att => stats[att])).OrderByDescending(x => x.Skill!.AttackDamage).FirstOrDefault()?.Skill : null;
        stages[6].Fought++;
        stages[6].ObserveHp(boss.Health);
        for (; finaleAttempts < 420 && boss.IsAlive && p.IsAlive; finaleAttempts++)
        {
            var startHp = boss.Health;
            if (spell is not null && spell.ConsumeRequirements.All(r => r.Attribute is { } att && stats[att] >= r.MinimumValue))
                await targeted.PerformSkillAsync(p, boss, (ushort)spell.Number);
            else
                await hit.HitAsync(p, boss, 0, p.Rotation);
            stages[6].ObserveSwing(startHp, boss.Health);
            if (boss.IsAlive && finaleAttempts % 3 == 2) await boss.AttackAsync(p);
            if (p.IsAlive && boss.IsAlive && stats[Stats.CurrentHealth] < stats[Stats.MaximumHealth] / 2
                && inventory.Items.FirstOrDefault(i => i.Definition is { Group: 14, Number: 2 } && i.Durability > 0) is { } stock)
            {
                var before = stock.Durability;
                await new ItemConsumeAction().HandleConsumeRequestAsync(p, stock.ItemSlot, byte.MaxValue, default);
                if (stock.Durability < before)
                {
                    potions++;
                    await Task.Delay(1530);
                }
            }
        }

        await boss.RemoveObserverAsync(p);
        Assert.That(p.IsAlive && !boss.IsAlive && SoloTidesFinale.IsCompleted(hero), Is.True, $"Uncleared finale: player HP={stats[Stats.CurrentHealth]}, boss HP={boss.Health}");
        Assert.That(p.Money, Is.EqualTo(originalMoney + earned - spent)); // no assumed finale currency
        stages[6].Spent = spent - spentBeforeFinale;
        foreach (var (stage, index) in stages.Select((s, i) => (s, i)))
        {
            TestContext.Progress.WriteLine($"SOLO_TIDES_STAGE class={classNumber} alternative={alternative} band={index} kills={stage.Fought} hpMin={stage.MinHp} hpMax={stage.MaxHp} dmgMin={stage.MinHit} dmgMax={stage.MaxHit} landed={stage.Landed} attempts={stage.Attempts} earned={stage.Earned} spent={stage.Spent}");
        }

        var mediumHours = 2.15 + (11 * fights + 0.85 * (shots + finaleAttempts)) / 3600;
        if (fightEveryMonster && !scenic)
            Assert.That(mediumHours, Is.InRange(14d, 16d), "Medium pacing estimate uses actual fights and attempts, not a level grant or reward replay.");
        TestContext.Progress.WriteLine($"SOLO_TIDES_EARNED_ROUTE class={classNumber} alternative={alternative} scenic={scenic} mediumHours={mediumHours:F4} gear={boughtGear} caster={caster} full={fightEveryMonster} finalTurns={finaleAttempts} finalHeals={potions} actualFights={fights} replayedRewards={settled} attempts={shots} casts={casts} zones={reached.Count} enemies={met.Count} realWarps={travel} ammoPurchases={purchasedAmmo} skillPurchases={purchasedSkills} earned={earned} spent={spent} wallet={p.Money} bands={string.Join(",", bands)}");

        async Task RefillQuiverAsync(int minimum)
        {
            if (ammoDefinition is null) return;
            // A partial transfer can leave a small remainder in the pack. Finish that
            // transfer and continue instead of treating a small (but legal) refill as failure.
            for (int batch = 0; inventory.EquippedAmmunitionItem is not { } equipped || equipped.Durability < minimum; batch++)
            {
                Assert.That(batch, Is.LessThan(12), $"Unable to refill at Lv.{p.Level}, quiver={inventory.EquippedAmmunitionItem?.Durability}");
                Item? Spare() => inventory.Items.Where(i => i.ItemSlot > InventoryConstants.LastEquippableItemSlotIndex
                    && i.Definition == ammoDefinition && i.Durability > 0).OrderByDescending(i => i.Durability).FirstOrDefault();
                var spare = Spare();
                if (spare is null)
                {
                    var stock = Shop(o => o.Item.Definition == ammoDefinition);
                    Assert.That(stock, Is.Not.Null, $"No legal ammo shop at {p.Level}, Zen={p.Money}");
                    await VisitAsync(stock!, () => BuyAsync(stock!, 3));
                    purchasedAmmo++;
                    spare = Spare();
                }

                Assert.That(spare, Is.Not.Null);
                await new MoveItemAction().MoveItemAsync(p, spare!.ItemSlot, Storages.Inventory, ammoSlot!.Value, Storages.Inventory);
            }

            Assert.That(stats[Stats.AmmunitionAmount], Is.EqualTo(inventory.EquippedAmmunitionItem!.Durability));
        }

        bool Reachable(int n) => p.CurrentMap?.Definition.Number == n || EligibleWarp(n) is not null;

        WarpInfo? EligibleWarp(int n) => game.Configuration.WarpList.Where(w => w.Gate?.Map is { Discriminator: 0 } m && m.Number == n
                && !m.TryGetRequirementError(p, out _) && hero.GetEffectiveMoveLevelRequirement(w.LevelRequirement) <= p.Level && w.Costs <= p.Money)
            .OrderBy(w => w.Costs).FirstOrDefault();

        async Task TravelAsync(int n)
        {
            if (p.CurrentMap?.Definition.Number == n) return;
            var info = EligibleWarp(n) ?? throw new InvalidOperationException($"No payable route to {n} for Lv.{p.Level}, Zen={p.Money}.");
            int balance = p.Money;
            await move.WarpToAsync(p, info);
            await p.ClientReadyAfterMapChangeAsync();
            Assert.That(p.CurrentMap?.Definition.Number, Is.EqualTo(n));
            Assert.That(balance - p.Money, Is.EqualTo(info.Costs));
            spent += balance - p.Money;
            travel++;
        }

        Offer? Shop(Func<Offer, bool> stockFilter) => legalShops.Where(stockFilter).Where(o => Reachable(o.Map.Number)
                && itemPrice.CalculateNpcPurchasePrice(o.Item, game.Configuration) + (p.CurrentMap?.Definition == o.Map ? 0 : EligibleWarp(o.Map.Number)!.Costs) <= p.Money)
            .OrderBy(o => p.CurrentMap?.Definition == o.Map ? 0 : 1)
            .ThenBy(o => itemPrice.CalculateNpcPurchasePrice(o.Item, game.Configuration)).FirstOrDefault();

        async Task VisitAsync(Offer offer, Func<Task> transact)
        {
            await TravelAsync(offer.Map.Number);
            await using var merchant = new NonPlayerCharacter(offer.Area, offer.Area.MonsterDefinition!, p.CurrentMap!);
            merchant.Initialize();
            p.Position = merchant.Position;
            await new TalkNpcAction().TalkToNpcAsync(p, merchant);
            Assert.That(p.OpenedNpc, Is.SameAs(merchant));
            await transact();
            await new CloseNpcDialogAction().CloseNpcDialogAsync(p);
        }

        async Task BuyAsync(Offer offer, int copies)
        {
            var price = itemPrice.CalculateNpcPurchasePrice(offer.Item, game.Configuration);
            for (int i = 0; i < copies && price <= p.Money; i++)
            {
                var balance = p.Money;
                await new BuyNpcItemAction().BuyItemAsync(p, offer.Item.ItemSlot);
                Assert.That(balance - p.Money, Is.EqualTo(price));
                spent += balance - p.Money;
            }
        }
    }
}

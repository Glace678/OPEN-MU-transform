// <copyright file="MultiAccountSettlementAndLockOrderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Economy;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;
using MUnique.OpenMU.GameLogic.PlayerActions.Trade;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.PlayerShop;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Verifies recoverable rejection on reverse-order nested persistence scopes, post-release deferred trade teardown,
/// and dynamic attribute relationship support on <see cref="MonsterAttributeHolder"/>.
/// </summary>
[TestFixture]
public sealed class MultiAccountSettlementAndLockOrderTests
{
    private readonly List<Player> _players = [];
    private InMemoryPersistenceContextProvider _provider = null!;
    private GameConfiguration _configuration = null!;
    private GameContext _gameContext = null!;

    /// <summary>Creates an isolated in-memory economy fixture.</summary>
    [SetUp]
    public void SetUp()
    {
        this._provider = new InMemoryPersistenceContextProvider();
        using var configContext = this._provider.CreateNewContext();
        this._configuration = configContext.CreateNew<GameConfiguration>();
        this._configuration.MaximumInventoryMoney = 2_000_000_000;
        this._configuration.RecoveryInterval = int.MaxValue;
        var homeMap = configContext.CreateNew<GameMapDefinition>();
        homeMap.Number = 0;
        homeMap.ExpMultiplier = 1;
        this._configuration.Maps.Add(homeMap);

        var characterClass = configContext.CreateNew<CharacterClass>();
        characterClass.Number = 1;
        characterClass.HomeMap = homeMap;
        this._configuration.CharacterClasses.Add(characterClass);
        configContext.SaveChanges();

        var mapFactory = new MapInitializer(
            this._configuration,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        this._gameContext = new GameContext(
            this._configuration,
            this._provider,
            mapFactory,
            NullLoggerFactory.Instance,
            new PlugInManager([], NullLoggerFactory.Instance, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
    }

    /// <summary>Disposes created players and the game context.</summary>
    [TearDown]
    public async Task TearDownAsync()
    {
        foreach (var player in this._players)
        {
            await player.DisposeAsync().ConfigureAwait(false);
        }

        this._players.Clear();
        await this._gameContext.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that attempting a reverse-order two-player operation from inside a higher-order single-player
    /// persistence scope rejects recoverably without throwing <see cref="InvalidOperationException"/> or mutating state.
    /// </summary>
    [Test]
    public async Task NestedReverseOrderPurchaseRejectsRecoverablyWithoutThrowingAsync()
    {
        var first = await this.CreateEnteredPlayerAsync("SellerLow", 10_000).ConfigureAwait(false);
        var second = await this.CreateEnteredPlayerAsync("BuyerHigh", 50_000).ConfigureAwait(false);
        var (lowPlayer, highPlayer) = first.PlayerState.InstanceId < second.PlayerState.InstanceId
            ? (first, second)
            : (second, first);

        var saleSlot = InventoryConstants.FirstStoreItemSlotIndex;
        var item = lowPlayer.PersistenceContext.CreateNew<Item>();
        var definition = lowPlayer.PersistenceContext.CreateNew<ItemDefinition>();
        definition.Width = 1;
        definition.Height = 1;
        definition.Durability = 10;
        item.Definition = definition;
        item.Durability = 10;
        item.StorePrice = 5_000;
        Assert.That(await lowPlayer.ShopStorage!.AddItemAsync(saleSlot, item).ConfigureAwait(false), Is.True);
        await new OpenStoreAction().OpenStoreAsync(lowPlayer, "TestShop").ConfigureAwait(false);
        Assert.That(lowPlayer.ShopStorage.StoreOpen, Is.True);

        var buyerMoneyBefore = highPlayer.Money;
        var sellerMoneyBefore = lowPlayer.Money;
        var directTryResult = true;

        await highPlayer.RunPersistenceExclusiveAsync(async () =>
        {
            directTryResult = await highPlayer.TryRunWithParticipantAsync(
                lowPlayer,
                () => ValueTask.CompletedTask).ConfigureAwait(false);
            await new BuyRequestAction().BuyItemAsync(highPlayer, lowPlayer, saleSlot).ConfigureAwait(false);
        }).ConfigureAwait(false);

        Assert.Multiple(() =>
        {
            Assert.That(directTryResult, Is.False);
            Assert.That(lowPlayer.ShopStorage.GetItem(saleSlot), Is.SameAs(item));
            Assert.That(highPlayer.Money, Is.EqualTo(buyerMoneyBefore));
            Assert.That(lowPlayer.Money, Is.EqualTo(sellerMoneyBefore));
        });

        // Once the outer scope has released, the exact same purchase succeeds cleanly in canonical lock order.
        await new BuyRequestAction().BuyItemAsync(highPlayer, lowPlayer, saleSlot).ConfigureAwait(false);
        Assert.Multiple(() =>
        {
            Assert.That(lowPlayer.ShopStorage.GetItem(saleSlot), Is.Null);
            Assert.That(highPlayer.Money, Is.EqualTo(buyerMoneyBefore - 5_000));
            Assert.That(lowPlayer.Money, Is.EqualTo(sellerMoneyBefore + 5_000));
        });
    }

    /// <summary>
    /// Verifies that cancelling a trade from inside an out-of-order single-player persistence scope defers execution
    /// until the outer lock releases and completes trade teardown before returning to the caller.
    /// </summary>
    [Test]
    public async Task CancelTradeInsideHigherOrderScopeDefersUntilReleaseAndCompletesCleanlyAsync()
    {
        var first = await this.CreateEnteredPlayerAsync("TraderLow", 20_000).ConfigureAwait(false);
        var second = await this.CreateEnteredPlayerAsync("TraderHigh", 20_000).ConfigureAwait(false);
        var (lowPlayer, highPlayer) = first.PlayerState.InstanceId < second.PlayerState.InstanceId
            ? (first, second)
            : (second, first);

        Assert.That(await lowPlayer.PlayerState.TryAdvanceToAsync(PlayerState.TradeRequested).ConfigureAwait(false), Is.True);
        Assert.That(await highPlayer.PlayerState.TryAdvanceToAsync(PlayerState.TradeRequested).ConfigureAwait(false), Is.True);
        lowPlayer.TradingPartner = highPlayer;
        highPlayer.TradingPartner = lowPlayer;
        await new TradeAcceptAction().HandleTradeAcceptAsync(highPlayer, true).ConfigureAwait(false);
        Assert.That(highPlayer.PlayerState.CurrentState, Is.EqualTo(PlayerState.TradeOpened));

        await highPlayer.RunPersistenceExclusiveAsync(async () =>
        {
            await new TradeCancelAction().CancelTradeAsync(highPlayer).ConfigureAwait(false);
        }).ConfigureAwait(false);

        Assert.Multiple(() =>
        {
            Assert.That(lowPlayer.TradingPartner, Is.Null);
            Assert.That(highPlayer.TradingPartner, Is.Null);
            Assert.That(lowPlayer.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
            Assert.That(highPlayer.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        });
    }

    /// <summary>
    /// Verifies that <see cref="MonsterAttributeHolder"/> supports <see cref="IAttributeSystem.GetOrCreateAttribute"/>
    /// and <see cref="IAttributeSystem.AddAttributeRelationship"/> with live recalculation.
    /// </summary>
    [Test]
    public async Task MonsterAttributeHolderSupportsDynamicAttributeRelationshipsAsync()
    {
        var map = await this._gameContext.GetMapAsync(0).ConfigureAwait(false);
        Assert.That(map, Is.Not.Null);

        using var context = this._provider.CreateNewContext(this._configuration);
        var monsterDef = context.CreateNew<Persistence.BasicModel.MonsterDefinition>();
        monsterDef.ObjectKind = NpcObjectKind.Monster;
        var baseDefenseStat = context.CreateNew<MonsterAttribute>();
        baseDefenseStat.AttributeDefinition = Stats.DefenseBase;
        baseDefenseStat.Value = 100f;
        monsterDef.Attributes.Add(baseDefenseStat);

        var spawnArea = context.CreateNew<MonsterSpawnArea>();
        spawnArea.MonsterDefinition = monsterDef;
        spawnArea.GameMap = map!.Definition;

        await using var monster = new Monster(
            spawnArea,
            monsterDef,
            map,
            NullDropGenerator.Instance,
            new Mock<INpcIntelligence>().Object,
            this._gameContext.PlugInManager,
            this._gameContext.PathFinderPool);

        var bonusInput = new AttributeDefinition(Guid.NewGuid(), "DynamicAuraInput", string.Empty);
        var boost = new SimpleElement(40f, AggregateType.AddRaw);
        monster.Attributes.AddElement(boost, bonusInput);
        var relationship = new AttributeRelationship(Stats.DefenseBase, 0.5f, bonusInput);
        monster.Attributes.AddAttributeRelationship(relationship, monster.Attributes, AggregateType.AddRaw);

        Assert.That(monster.Attributes[Stats.DefenseBase], Is.EqualTo(120f));
        boost.Value = 80f;
        Assert.That(monster.Attributes[Stats.DefenseBase], Is.EqualTo(140f));
    }

    private async Task<Player> CreateEnteredPlayerAsync(string name, int money)
    {
        var playerContext = this._provider.CreateNewPlayerContext(this._configuration);
        var account = playerContext.CreateNew<Account>();
        account.LoginName = name;
        var character = playerContext.CreateNew<Character>();
        character.Name = name;
        character.CharacterClass = this._configuration.CharacterClasses.First();
        character.CurrentMap = character.CharacterClass.HomeMap;
        character.Inventory = playerContext.CreateNew<ItemStorage>();
        character.Inventory.Money = money;
        account.Characters.Add(character);
        await playerContext.SaveChangesAsync().ConfigureAwait(false);

        var player = new TestEconomyPlayer(this._gameContext, playerContext)
        {
            Account = account,
        };
        this._players.Add(player);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);
        return player;
    }

    private sealed class TestEconomyPlayer : Player
    {
        public TestEconomyPlayer(IGameContext gameContext, Persistence.IPlayerContext persistenceContext)
            : base(gameContext)
        {
            this.PersistenceContext.Dispose();
            typeof(Player)
                .GetProperty(nameof(this.PersistenceContext))!
                .SetValue(this, persistenceContext);
        }

        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer()
            => new MockViewPlugInContainer();
    }
}

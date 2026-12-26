// <copyright file="ItemBoxDroppedPlugInTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using NUnit.Framework;
using BasicModel = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// Regression tests for <see cref="ItemBoxDroppedPlugIn"/>.
/// </summary>
[TestFixture]
public class ItemBoxDroppedPlugInTest
{
    /// <summary>
    /// Verifies that a box-dropped item grants owner protection to the opener,
    /// blocking strangers during the ownership window while allowing the opener to pick it up.
    /// </summary>
    [Test]
    public async Task BoxDroppedItemAssignsOwnerProtectionToOpenerAsync()
    {
        var rewardItem = new TemporaryItem
        {
            Definition = new BasicModel.ItemDefinition { Name = "Reward Sword", Width = 1, Height = 1 },
            Durability = 1,
        };
        var dropGenerator = new Mock<IDropGenerator>();
        dropGenerator
            .Setup(g => g.GenerateItemDrop(It.IsAny<IEnumerable<DropItemGroup>>()))
            .Returns((rewardItem, null, ItemDropEffect.Undefined));

        var gameContext = CreateGameContext(dropGenerator.Object);
        var opener = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        var stranger = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);

        var plugIn = new ItemBoxDroppedPlugIn();
        var cancelArgs = new IItemDropPlugIn.ItemDropArguments();
        var boxItem = CreateItemBox();

        await plugIn.HandleItemDropAsync(opener, boxItem, opener.Position, cancelArgs).ConfigureAwait(false);

        Assert.That(cancelArgs.WasHandled, Is.True);
        Assert.That(cancelArgs.Success, Is.True);

        var drops = opener.CurrentMap!.GetDropsInRange(opener.Position, 1).OfType<DroppedItem>().ToList();
        Assert.That(drops, Has.Count.EqualTo(1));

        var droppedItem = drops[0];
        Assert.That(droppedItem.IsOwnerPickupPriorityActive, Is.True);
        Assert.That(droppedItem.IsPlayerAnOwner(opener), Is.True);
        Assert.That(droppedItem.IsPlayerAnOwner(stranger), Is.False);

        var (strangerSuccess, _) = await droppedItem.TryPickUpByAsync(stranger).ConfigureAwait(false);
        Assert.That(strangerSuccess, Is.False);

        var (openerSuccess, _) = await droppedItem.TryPickUpByAsync(opener).ConfigureAwait(false);
        Assert.That(openerSuccess, Is.True);
    }

    /// <summary>
    /// Verifies that a 0-Zen box roll does not spawn a <see cref="DroppedMoney"/> entity on the map.
    /// </summary>
    [Test]
    public async Task ZeroZenBoxRollDoesNotSpawnDroppedMoneyAsync()
    {
        var dropGenerator = new Mock<IDropGenerator>();
        dropGenerator
            .Setup(g => g.GenerateItemDrop(It.IsAny<IEnumerable<DropItemGroup>>()))
            .Returns((null, 0u, ItemDropEffect.Undefined));

        var gameContext = CreateGameContext(dropGenerator.Object);
        var opener = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);

        var plugIn = new ItemBoxDroppedPlugIn();
        var cancelArgs = new IItemDropPlugIn.ItemDropArguments();
        var boxItem = CreateItemBox();

        await plugIn.HandleItemDropAsync(opener, boxItem, opener.Position, cancelArgs).ConfigureAwait(false);

        Assert.That(cancelArgs.WasHandled, Is.True);
        Assert.That(cancelArgs.Success, Is.True);

        var moneyDrops = opener.CurrentMap!.GetDropsInRange(opener.Position, 1).OfType<DroppedMoney>().ToList();
        Assert.That(moneyDrops, Is.Empty);
    }

    /// <summary>
    /// Verifies that a positive-Zen box roll still spawns a <see cref="DroppedMoney"/> entity on the map.
    /// </summary>
    [Test]
    public async Task PositiveZenBoxRollSpawnsDroppedMoneyAsync()
    {
        const uint expectedZen = 5000;
        var dropGenerator = new Mock<IDropGenerator>();
        dropGenerator
            .Setup(g => g.GenerateItemDrop(It.IsAny<IEnumerable<DropItemGroup>>()))
            .Returns((null, expectedZen, ItemDropEffect.Undefined));

        var gameContext = CreateGameContext(dropGenerator.Object);
        var opener = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);

        var plugIn = new ItemBoxDroppedPlugIn();
        var cancelArgs = new IItemDropPlugIn.ItemDropArguments();
        var boxItem = CreateItemBox();

        await plugIn.HandleItemDropAsync(opener, boxItem, opener.Position, cancelArgs).ConfigureAwait(false);

        var moneyDrops = opener.CurrentMap!.GetDropsInRange(opener.Position, 1).OfType<DroppedMoney>().ToList();
        Assert.That(moneyDrops, Has.Count.EqualTo(1));
        Assert.That(moneyDrops[0].Amount, Is.EqualTo(expectedZen));
        await moneyDrops[0].DisposeAsync().ConfigureAwait(false);
    }

    private static IGameContext CreateGameContext(IDropGenerator dropGenerator)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var context = contextProvider.CreateNewContext();
        var gameConfig = context.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        var mapDef = context.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        mapDef.Number = 0;
        mapDef.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(mapDef);
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);

        var logs = new NullLoggerFactory();
        var mapInitializer = new MapInitializer(gameConfig, new NullLogger<MapInitializer>(), dropGenerator, null);
        var plugInManager = new PlugInManager(null, logs, null, null);
        var gameContext = new GameContext(
            gameConfig,
            contextProvider,
            mapInitializer,
            logs,
            plugInManager,
            dropGenerator,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = gameContext.PlugInManager;
        mapInitializer.PathFinderPool = gameContext.PathFinderPool;
        return gameContext;
    }

    private static Item CreateItemBox()
    {
        var dropGroup = new BasicModel.ItemDropItemGroup
        {
            SourceItemLevel = 0,
            RequiredCharacterLevel = 0,
        };
        var boxDef = new BasicModel.ItemDefinition
        {
            Name = "Box of Kundun",
            Width = 1,
            Height = 1,
        };
        boxDef.DropItems.Add(dropGroup);
        return new BasicModel.Item
        {
            Definition = boxDef,
            Level = 0,
        };
    }
}

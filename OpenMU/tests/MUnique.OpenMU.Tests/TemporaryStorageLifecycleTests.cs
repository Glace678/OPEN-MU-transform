// <copyright file="TemporaryStorageLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.ItemCrafting;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.NPC;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using MUnique.OpenMU.Tests.Economy;
using BasicModel = MUnique.OpenMU.Persistence.BasicModel;
using RuntimeGuild = MUnique.OpenMU.Interfaces.Guild;

/// <summary>
/// Regression tests for OMU-06: NPC dialog close serialization and TemporaryStorage lifecycle guards.
/// </summary>
[TestFixture]
public class TemporaryStorageLifecycleTests
{
    private const short ChaosCardMasterNumber = 375;

    /// <summary>Closing Chaos Card Master returns TemporaryStorage items to Inventory.</summary>
    [Test]
    public async Task CloseNpcDialog_ChaosCardMaster_ReturnsTemporaryStorageItemsToInventoryAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        OpenChaosCardMaster(player);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);

        var item = CreateOneByOneItem();
        Assert.That(await player.TemporaryStorage!.AddItemAsync(item), Is.True);

        await new CloseNpcDialogAction().CloseNpcDialogAsync(player).ConfigureAwait(false);

        Assert.That(player.TemporaryStorage.Items, Is.Empty);
        Assert.That(player.Inventory!.Items, Contains.Item(item));
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        Assert.That(player.OpenedNpc, Is.Null);
    }

    /// <summary>Closing Chaos Card Master with a full inventory keeps the dialog open and items in TemporaryStorage.</summary>
    [Test]
    public async Task CloseNpcDialog_ChaosCardMaster_WhenInventoryFull_KeepsDialogOpenAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var openWindowPlugIn = Mock.Get(player.ViewPlugIns.GetPlugIn<IOpenNpcWindowPlugIn>()!);
        var messagePlugIn = Mock.Get(player.ViewPlugIns.GetPlugIn<IShowMessagePlugIn>()!);

        FillInventory(player);
        var npc = OpenChaosCardMaster(player);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);

        var strandedItem = CreateOneByOneItem();
        Assert.That(await player.TemporaryStorage!.AddItemAsync(strandedItem), Is.True);

        await new CloseNpcDialogAction().CloseNpcDialogAsync(player).ConfigureAwait(false);

        Assert.That(player.TemporaryStorage.Items, Contains.Item(strandedItem));
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.NpcDialogOpened));
        Assert.That(player.OpenedNpc, Is.SameAs(npc));
        openWindowPlugIn.Verify(p => p.OpenNpcWindowAsync(NpcWindow.ChaosCardCombination), Times.Once);
        messagePlugIn.Verify(
            p => p.ShowMessageAsync(It.IsAny<string>(), MessageType.BlueNormal),
            Times.Once);
    }

    /// <summary>Periodic save skips EnteredWorld players with TemporaryStorage items and saves once empty.</summary>
    [Test]
    public async Task PeriodicSave_SkipsEnteredWorldPlayerWithTemporaryStorageItems_AndSavesWhenEmptyAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        var context = (GameContext)player.GameContext;
        await context.AddPlayerAsync(player).ConfigureAwait(false);

        var strandedItem = EconomyFixture.NewItem(player);
        Assert.That(await player.TemporaryStorage!.AddItemAsync(strandedItem), Is.True);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));

        var plugin = new PeriodicSaveProgressPlugIn();
        var callsBefore = fixture.Players[0].Calls;
        await plugin.ExecuteTaskAsync(context).ConfigureAwait(false);
        Assert.That(fixture.Players[0].Calls, Is.EqualTo(callsBefore));

        await player.TemporaryStorage.RemoveItemAsync(strandedItem).ConfigureAwait(false);
        plugin.ForceStart();
        await plugin.ExecuteTaskAsync(context).ConfigureAwait(false);
        Assert.That(fixture.Players[0].Calls, Is.EqualTo(callsBefore + 1));
    }

    /// <summary>Concurrent CloseNpcDialogAsync and DoMixAsync serialize under RunPersistenceExclusiveAsync.</summary>
    [Test]
    public async Task CloseNpcDialog_ConcurrentWithDoMix_SerializesUnderPersistenceLockAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        player.Money = 10_000;
        OpenChaosCardMaster(player);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);

        var inputItem = EconomyFixture.NewItem(player);
        Assert.That(await player.TemporaryStorage!.AddItemAsync(inputItem), Is.True);

        var handler = new PausingCraftingHandler();
        var mixTask = handler.DoMixAsync(player, 0).AsTask();
        await handler.Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Task closeTask;
        using (ExecutionContext.SuppressFlow())
        {
            closeTask = Task.Run(() => new CloseNpcDialogAction().CloseNpcDialogAsync(player).AsTask());
        }

        await Task.Delay(50).ConfigureAwait(false);
        Assert.That(closeTask.IsCompleted, Is.False);
        Assert.That(player.TemporaryStorage.Items, Contains.Item(inputItem));

        handler.Release.SetResult();
        var (result, output) = await mixTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await closeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.Not.Null);
        Assert.That(player.TemporaryStorage.Items, Is.Empty);
        Assert.That(player.Inventory!.Items, Contains.Item(output!));
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
    }

    /// <summary>Concurrent RemoveFromGameAsync and DoMixAsync serialize TemporaryStorage restore.</summary>
    [Test]
    public async Task RemoveFromGame_ConcurrentWithDoMix_SerializesTemporaryStorageRestoreAsync()
    {
        var fixture = new EconomyFixture();
        var player = (await fixture.CreateAsync(1).ConfigureAwait(false))[0];
        player.Money = 10_000;
        OpenChaosCardMaster(player);
        Assert.That(await player.PlayerState.TryAdvanceToAsync(PlayerState.NpcDialogOpened), Is.True);

        var inputItem = EconomyFixture.NewItem(player);
        Assert.That(await player.TemporaryStorage!.AddItemAsync(inputItem), Is.True);

        var handler = new PausingCraftingHandler();
        var mixTask = handler.DoMixAsync(player, 0).AsTask();
        await handler.Entered.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Task removeTask;
        using (ExecutionContext.SuppressFlow())
        {
            removeTask = Task.Run(() => player.RemoveFromGameAsync().AsTask());
        }

        await Task.Delay(50).ConfigureAwait(false);
        Assert.That(removeTask.IsCompleted, Is.False);
        Assert.That(player.TemporaryStorage, Is.Not.Null);

        handler.Release.SetResult();
        var (result, output) = await mixTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await removeTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(result, Is.EqualTo(CraftingResult.Success));
        Assert.That(output, Is.Not.Null);
        Assert.That(player.Inventory!.Items, Contains.Item(output!));
        Assert.That(player.OpenedNpc, Is.Null);
    }

    /// <summary>CraftRollback does not throw when TemporaryStorage is null and completes Zen and tax refunds.</summary>
    [Test]
    public async Task CraftRollback_WhenTemporaryStorageIsNull_CompletesZenAndTaxRefundsAsync()
    {
        var (player, siegeContext) = await CreateCastleSiegePlayerAsync().ConfigureAwait(false);
        siegeContext.SiegeData.TaxChaos = 3;
        player.Money = 2_000;
        player.OpenedNpc = new NonPlayerCharacter(
            null!,
            new MonsterDefinition { NpcWindow = NpcWindow.ChaosMachine },
            null!);

        var inputItem = player.PersistenceContext.CreateNew<Item>();
        inputItem.Definition = new ItemDefinition { Width = 1, Height = 1 };
        inputItem.Durability = 1;
        Assert.That(await player.TemporaryStorage!.AddItemAsync(0, inputItem), Is.True);

        var rollback = new CraftRollback(player, [inputItem]);
        var taxProvider = new CastleSiegeTaxProvider();
        Assert.That(await taxProvider.TryPayChaosCostAsync(player, 1_000).ConfigureAwait(false), Is.True);
        rollback.RecordFee(1_000);
        Assert.That(player.Money, Is.EqualTo(970));
        Assert.That(siegeContext.SiegeData.TributeMoney, Is.EqualTo(30));

        using (rollback.ObserveAllocations())
        {
            var output = CraftRollback.Create<Item>(player);
            output.Definition = new ItemDefinition { Width = 1, Height = 1 };
            rollback.RecordOutputs([output]);
        }

        var storagesField = typeof(Player).GetField("_storages", BindingFlags.Instance | BindingFlags.NonPublic)!;
        ((PlayerStorages)storagesField.GetValue(player)!).TemporaryStorage = null;
        Assert.That(player.TemporaryStorage, Is.Null);

        await rollback.RestoreAsync(taxProvider).ConfigureAwait(false);
        Assert.That(player.Money, Is.EqualTo(2_000));
        Assert.That(siegeContext.SiegeData.TributeMoney, Is.Zero);
    }

    private static NonPlayerCharacter OpenChaosCardMaster(Player player)
    {
        var npc = new NonPlayerCharacter(
            null!,
            new MonsterDefinition
            {
                Number = ChaosCardMasterNumber,
                NpcWindow = NpcWindow.ChaosCardCombination,
            },
            null!);
        player.OpenedNpc = npc;
        return npc;
    }

    private static Item CreateOneByOneItem()
    {
        return new Item
        {
            Definition = new ItemDefinition { Width = 1, Height = 1 },
            Durability = 1,
        };
    }

    private static void FillInventory(Player player)
    {
        var inventory = player.Inventory!;
        while (inventory.AddItemAsync(CreateOneByOneItem()).AsTask().GetAwaiter().GetResult())
        {
        }
    }

    private static async Task<(Player Player, CastleSiegeContext Context)> CreateCastleSiegePlayerAsync()
    {
        var persistenceContextProvider = new InMemoryPersistenceContextProvider();
        BasicModel.GameConfiguration gameConfiguration;
        using (var setupContext = persistenceContextProvider.CreateNewContext())
        {
            gameConfiguration = setupContext.CreateNew<BasicModel.GameConfiguration>();
            gameConfiguration.MaximumInventoryMoney = int.MaxValue;
            var normalMap = setupContext.CreateNew<BasicModel.GameMapDefinition>();
            normalMap.Number = 0;
            normalMap.TerrainData = new byte[65_539];
            gameConfiguration.Maps.Add(normalMap);
            var siegeMap = setupContext.CreateNew<BasicModel.GameMapDefinition>();
            siegeMap.Number = 30;
            siegeMap.TerrainData = new byte[65_539];
            gameConfiguration.Maps.Add(siegeMap);
            var castleSiegeConfiguration = setupContext.CreateNew<BasicModel.CastleSiegeConfiguration>();
            castleSiegeConfiguration.Enabled = true;
            castleSiegeConfiguration.CastleSiegeMapDefinition = siegeMap;
            castleSiegeConfiguration.StateSchedule.Add(new BasicModel.CastleSiegeStateScheduleEntry
            {
                State = CastleSiegeState.Ready,
                DayOfWeek = DayOfWeek.Monday,
            });
            castleSiegeConfiguration.StateSchedule.Add(new BasicModel.CastleSiegeStateScheduleEntry
            {
                State = CastleSiegeState.Start,
                DayOfWeek = DayOfWeek.Tuesday,
            });
            gameConfiguration.CastleSiegeConfiguration = castleSiegeConfiguration;

            var ownerGuild = setupContext.CreateNew<BasicModel.Guild>();
            ownerGuild.Name = "CastleOwners";
            var siegeData = setupContext.CreateNew<BasicModel.CastleSiegeData>();
            siegeData.OwnerGuildId = ownerGuild.Id;
            siegeData.IsOccupied = true;
            await setupContext.SaveChangesAsync().ConfigureAwait(false);
        }

        var guildServer = new Mock<IGuildServer>();
        guildServer
            .Setup(server => server.GetPersistentAllianceMasterGuildIdAsync(20))
            .Returns(new ValueTask<Guid?>(Guid.NewGuid()));
        guildServer
            .Setup(server => server.GetGuildAsync(20))
            .Returns(new ValueTask<RuntimeGuild?>(new RuntimeGuild { Name = "Visitors" }));

        var plugInManager = new PlugInManager([], NullLoggerFactory.Instance, null, null);
        var mapInitializer = new MapInitializer(
            gameConfiguration,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        var gameServerContext = new GameServerContext(
            new BasicModel.GameServerDefinition
            {
                GameConfiguration = gameConfiguration,
                ServerConfiguration = new BasicModel.GameServerConfiguration(),
            },
            guildServer.Object,
            new Mock<IEventPublisher>().Object,
            new Mock<ILoginServer>().Object,
            new Mock<IFriendServer>().Object,
            persistenceContextProvider,
            mapInitializer,
            NullLoggerFactory.Instance,
            plugInManager,
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator());
        mapInitializer.PlugInManager = plugInManager;
        mapInitializer.PathFinderPool = gameServerContext.PathFinderPool;

        var plugIn = plugInManager.GetActivePlugInsOf<IPeriodicTaskPlugIn>().OfType<CastleSiegePlugIn>().Single();
        await plugIn.ExecuteTaskAsync(gameServerContext).ConfigureAwait(false);
        var siegeContext = plugIn.GetContext(gameServerContext)!;

        var player = await PlayerTestHelper.CreatePlayerAsync(gameServerContext).ConfigureAwait(false);
        player.GuildStatus = new GuildMemberStatus(20, GuildPosition.NormalMember);
        return (player, siegeContext);
    }

    private sealed class PausingCraftingHandler : BaseItemCraftingHandler
    {
        public TaskCompletionSource Entered { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public TaskCompletionSource Release { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        public override CraftingResult? TryGetRequiredItems(
            Player player,
            out IList<CraftingRequiredItemLink> items,
            out byte successRateByItems)
        {
            successRateByItems = 100;
            var item = player.TemporaryStorage!.Items.First();
            var requirement = new ItemCraftingRequiredItem
            {
                Reference = 1,
                MinimumAmount = 1,
                MaximumAmount = 1,
                SuccessResult = MixResult.Disappear,
                FailResult = MixResult.StaysAsIs,
            };
            items = new List<CraftingRequiredItemLink> { new([item], requirement) };
            return null;
        }

        protected override int GetPrice(byte successRate, IList<CraftingRequiredItemLink> requiredItems) => 1_000;

        protected override async ValueTask<List<Item>> CreateOrModifyResultItemsAsync(
            IList<CraftingRequiredItemLink> requiredItems,
            Player player,
            byte socketSlot,
            byte successRate)
        {
            this.Entered.TrySetResult();
            await this.Release.Task.ConfigureAwait(false);
            var output = CreateMixEntity<Item>(player);
            output.Definition = new ItemDefinition { Width = 1, Height = 1 };
            output.Durability = 1;
            return [output];
        }
    }
}

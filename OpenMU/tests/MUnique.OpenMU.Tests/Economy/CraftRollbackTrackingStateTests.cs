// 职责：用真实 EntityDataContext 与 PlayerContext 回归 CraftRollback 的跟踪状态与选项去重删除。
// 入口：NUnit；协作者：CraftRollback、EntityDataContext、PlayerContext。
// 不变量：回滚保持输入及选项链接的预合成 EntityState，且不产生幽灵 Deleted 链接。
namespace MUnique.OpenMU.Tests.Economy;

using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.InMemory;
using EfItem = MUnique.OpenMU.Persistence.EntityFramework.Model.Item;
using EfItemOptionLink = MUnique.OpenMU.Persistence.EntityFramework.Model.ItemOptionLink;

/// <summary>Verifies <see cref="CraftRollback"/> against the real EF Core model and change tracker.</summary>
[TestFixture]
internal class CraftRollbackTrackingStateTests
{
    [TestCase(EntityState.Added)]
    [TestCase(EntityState.Unchanged)]
    [TestCase(EntityState.Modified)]
    public async Task ConsumedInputRetainsPreCraftTrackingStateAsync(EntityState initialState)
    {
        using var harness = await EfCraftHarness.CreateAsync().ConfigureAwait(false);
        var (input, link) = CreateTrackedInput(harness, initialState, slot: 0);

        var rollback = new CraftRollback(harness.Player, [input]);
        input.Level = 9;
        input.Durability = 3;
        link.Level = 6;
        await harness.Player.TemporaryStorage!.RemoveItemAsync(input).ConfigureAwait(false);
        rollback.RecordDeletion(input);
        Assert.That(await harness.Context.DeleteAsync(input).ConfigureAwait(false), Is.True);

        await rollback.RestoreAsync(new CastleSiegeTaxProvider()).ConfigureAwait(false);
        harness.Database.ChangeTracker.DetectChanges();

        Assert.That(harness.Database.Entry(input).State, Is.EqualTo(initialState));
        Assert.That(harness.Database.Entry(link).State, Is.EqualTo(initialState));
        Assert.That(harness.Player.TemporaryStorage.GetItem(0), Is.SameAs(input));
        Assert.That((input.Level, input.Durability, link.Level), Is.EqualTo(((byte)5, 17d, 2)));
        AssertModifiedProperties(harness.Database, input, link, initialState);
    }

    [TestCase(EntityState.Added)]
    [TestCase(EntityState.Unchanged)]
    [TestCase(EntityState.Modified)]
    public async Task RetainedInputDeletedOptionLinkRetainsPreCraftTrackingStateAsync(EntityState initialState)
    {
        using var harness = await EfCraftHarness.CreateAsync().ConfigureAwait(false);
        var (input, originalLink) = CreateTrackedInput(harness, initialState, slot: 0);

        var rollback = new CraftRollback(harness.Player, [input]);
        ItemOptionLink extraLink;
        using (rollback.ObserveAllocations())
        {
            input.Level = 11;
            input.Durability = 4;
            originalLink.Level = 7;
            originalLink.Index = 3;
            input.ItemOptions.Remove(originalLink);
            Assert.That(await harness.Context.DeleteAsync(originalLink).ConfigureAwait(false), Is.True);

            extraLink = CraftRollback.Create<ItemOptionLink>(harness.Player);
            extraLink.Level = 1;
            input.ItemOptions.Add(extraLink);
        }

        await rollback.RestoreAsync(new CastleSiegeTaxProvider()).ConfigureAwait(false);
        harness.Database.ChangeTracker.DetectChanges();

        Assert.That(harness.Database.Entry(input).State, Is.EqualTo(initialState));
        Assert.That(harness.Database.Entry(originalLink).State, Is.EqualTo(initialState));
        Assert.That(harness.Database.Entry(extraLink).State, Is.EqualTo(EntityState.Detached));
        Assert.That(input.ItemOptions.Single(), Is.SameAs(originalLink));
        Assert.That((originalLink.Level, originalLink.Index), Is.EqualTo((2, 1)));
        Assert.That(harness.Database.ChangeTracker.Entries().Where(e => e.State == EntityState.Deleted), Is.Empty);
        AssertModifiedProperties(harness.Database, input, originalLink, initialState);
    }

    [Test]
    public async Task OutputItemWithNewOptionLinksAndOrphanLinksLeavesNoDeletedEntriesAsync()
    {
        using var harness = await EfCraftHarness.CreateAsync().ConfigureAwait(false);
        var (input, _) = CreateTrackedInput(harness, EntityState.Unchanged, slot: 0);

        var rollback = new CraftRollback(harness.Player, [input]);
        Item output;
        ItemOptionLink outputLink;
        ItemOptionLink orphanLink;
        using (rollback.ObserveAllocations())
        {
            output = CraftRollback.Create<Item>(harness.Player);
            output.Definition = new ItemDefinition { Width = 1, Height = 1 };
            output.Durability = 1;
            outputLink = CraftRollback.Create<ItemOptionLink>(harness.Player);
            outputLink.Level = 3;
            output.ItemOptions.Add(outputLink);
            rollback.RecordOutputs([output]);
            await rollback.PlaceOutputsAsync().ConfigureAwait(false);

            // Simulate a link allocated before a recipe throws, never attached to any item.
            orphanLink = CraftRollback.Create<ItemOptionLink>(harness.Player);
            orphanLink.Level = 4;
        }

        Assert.That(((EfItem)output).Id, Is.Not.EqualTo(Guid.Empty));
        Assert.That(((EfItemOptionLink)outputLink).Id, Is.Not.EqualTo(Guid.Empty));
        Assert.That(((EfItemOptionLink)orphanLink).Id, Is.Not.EqualTo(Guid.Empty));

        await rollback.RestoreAsync(new CastleSiegeTaxProvider()).ConfigureAwait(false);
        harness.Database.ChangeTracker.DetectChanges();

        Assert.That(harness.Database.Entry(output).State, Is.EqualTo(EntityState.Detached));
        Assert.That(harness.Database.Entry(outputLink).State, Is.EqualTo(EntityState.Detached));
        Assert.That(harness.Database.Entry(orphanLink).State, Is.EqualTo(EntityState.Detached));
        Assert.That(harness.Database.ChangeTracker.Entries().Where(e => e.State == EntityState.Deleted), Is.Empty);
        Assert.That(harness.Player.TemporaryStorage!.Items.Single(), Is.SameAs(input));
    }

    private static (Item Input, ItemOptionLink Link) CreateTrackedInput(
        EfCraftHarness harness, EntityState initialState, byte slot)
    {
        var input = harness.Context.CreateNew<Item>();
        input.Definition = new ItemDefinition { Width = 1, Height = 1 };
        input.Level = 5;
        input.Durability = 12;
        var link = harness.Context.CreateNew<ItemOptionLink>();
        link.Level = 1;
        link.Index = 1;
        input.ItemOptions.Add(link);
        Assert.That(((EfItem)input).Id, Is.Not.EqualTo(Guid.Empty));
        Assert.That(((EfItemOptionLink)link).Id, Is.Not.EqualTo(Guid.Empty));

        if (initialState != EntityState.Added)
        {
            // Tracker-only existing-row precondition; no SQL execution is claimed.
            harness.Database.ChangeTracker.DetectChanges();
            harness.Database.ChangeTracker.AcceptAllChanges();
        }

        if (initialState == EntityState.Modified)
        {
            input.Durability = 17;
            harness.Database.Entry(input).Property(nameof(input.Durability)).IsModified = true;
            link.Level = 2;
            harness.Database.Entry(link).Property(nameof(link.Level)).IsModified = true;
        }
        else
        {
            input.Durability = 17;
            link.Level = 2;
            if (initialState == EntityState.Unchanged)
            {
                harness.Database.ChangeTracker.DetectChanges();
                harness.Database.ChangeTracker.AcceptAllChanges();
            }
        }

        Assert.That(harness.Player.TemporaryStorage!.AddItemAsync(slot, input).AsTask().GetAwaiter().GetResult(),
            Is.True);
        if (initialState == EntityState.Unchanged)
        {
            harness.Database.ChangeTracker.DetectChanges();
            harness.Database.ChangeTracker.AcceptAllChanges();
        }

        Assert.That(harness.Database.Entry(input).State, Is.EqualTo(initialState));
        Assert.That(harness.Database.Entry(link).State, Is.EqualTo(initialState));
        return (input, link);
    }

    private static void AssertModifiedProperties(
        EntityDataContext database, Item input, ItemOptionLink link, EntityState initialState)
    {
        if (initialState != EntityState.Modified)
        {
            return;
        }

        Assert.That(
            database.Entry(input).Properties.Where(p => p.IsModified).Select(p => p.Metadata.Name),
            Is.EquivalentTo(new[] { nameof(input.Durability) }));
        Assert.That(
            database.Entry(link).Properties.Where(p => p.IsModified).Select(p => p.Metadata.Name),
            Is.EquivalentTo(new[] { nameof(link.Level) }));
    }

    private sealed class EfCraftHarness : IDisposable
    {
        private EfCraftHarness(EntityDataContext database, PlayerContext context, Player player)
        {
            this.Database = database;
            this.Context = context;
            this.Player = player;
        }

        internal EntityDataContext Database { get; }

        internal PlayerContext Context { get; }

        internal Player Player { get; }

        internal static async Task<EfCraftHarness> CreateAsync()
        {
            if (!ConnectionConfigurator.IsInitialized)
            {
                ConnectionConfigurator.Initialize(new TrackerOnlyConnectionProvider());
            }

            var database = new EntityDataContext();
            var context = new PlayerContext(
                database,
                new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null),
                NullLogger<PlayerContext>.Instance);
            var fallback = new InMemoryPersistenceContextProvider();
            var provider = new Mock<IPersistenceContextProvider>();
            provider.Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>())).Returns(context);
            provider.Setup(p => p.CreateNewContext(It.IsAny<GameConfiguration>()))
                .Returns<GameConfiguration>(fallback.CreateNewContext);
            provider.Setup(p => p.CreateNewContext()).Returns(fallback.CreateNewContext);
            provider.Setup(p => p.CreateNewTradeContext()).Returns(fallback.CreateNewTradeContext);
            provider.Setup(p => p.CreateNewFriendServerContext()).Returns(fallback.CreateNewFriendServerContext);
            provider.Setup(p => p.CreateNewGuildContext()).Returns(fallback.CreateNewGuildContext);
            provider.Setup(p => p.CreateNewConfigurationContext()).Returns(fallback.CreateNewConfigurationContext);
            provider.Setup(p => p.CreateNewTypedContext(It.IsAny<Type>(), It.IsAny<bool>(), It.IsAny<GameConfiguration?>()))
                .Returns<Type, bool, GameConfiguration?>(fallback.CreateNewTypedContext);

            var player = await PlayerTestHelper.CreatePlayerWithProviderAsync(provider.Object).ConfigureAwait(false);
            return new EfCraftHarness(database, context, player);
        }

        public void Dispose()
        {
            this.Context.Dispose();
            this.Database.Dispose();
        }
    }

    private sealed class TrackerOnlyConnectionProvider : IDatabaseConnectionSettingProvider
    {
        public Task? Initialization => null;

        public Task InitializeAsync(CancellationToken cancellationToken) => Task.CompletedTask;

        public ConnectionSetting GetConnectionSetting<TContextType>()
            where TContextType : DbContext => this.GetConnectionSetting(typeof(TContextType));

        public ConnectionSetting GetConnectionSetting(Type contextType) => new()
        {
            ContextTypeName = contextType.Name,
            ConnectionString = "Host=localhost;Database=openmu_tracker_only;Username=tracker;Password=tracker",
            DatabaseEngine = DatabaseEngine.Npgsql,
        };
    }
}

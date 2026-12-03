// <copyright file="SoloTidesRealmPersistenceTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Character;
using MUnique.OpenMU.GameLogic.PlayerActions.ItemConsumeActions;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.Persistence.Initialization;
using MUnique.OpenMU.Persistence.Initialization.Updates;
using MUnique.OpenMU.Persistence.Initialization.VersionSeasonSix;
using MUnique.OpenMU.PlugIns;

/// <summary>Ordinary distinct accounts, normal character selection and shared demo storage.</summary>
[TestFixture]
public class SoloTidesRealmPersistenceTests
{
    /// <summary>Both forms of the repository API return a stable point-in-time membership, not a lazy collection.</summary>
    [Test]
    public async Task CharacterListingsAreSnapshotsAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        using var c1 = provider.CreateNewContext();
        using var c2 = provider.CreateNewContext();
        var first = c1.CreateNew<Account>();
        first.LoginName = "LakeA";
        Assert.That(await c1.SaveChangesAsync(), Is.True);
        var typed = await c1.GetAsync<Account>();
        var untyped = await c1.GetAsync(typeof(Account), default);
        c2.CreateNew<Account>().LoginName = "LakeB";
        Assert.That(await c2.SaveChangesAsync(), Is.True);
        Assert.That(typed.Select(a => a.LoginName), Is.EquivalentTo(new[] { "LakeA" }));
        Assert.That(untyped.Cast<Account>().Select(a => a.LoginName), Is.EquivalentTo(new[] { "LakeA" }));
        Assert.That((await c1.GetAsync<Account>()).Select(a => a.LoginName), Is.EquivalentTo(new[] { "LakeA", "LakeB" }));
    }

    /// <summary>Open eight independent character-selection sessions; check persisted character, class, slot, inventory and owner after ordinary saves.</summary>
    [Test]
    public async Task EightIndependentAccountsCreateDistinctSavedCharactersAsync()
    {
        await using var game = await CreateGameAsync(new InMemoryPersistenceContextProvider());
        var players = new List<Player>();
        try
        {
            for (int i = 0; i < 8; i++)
            {
                players.Add(await OpenSessionAsync(game, $"Lake{i}"));
            }

            await Task.WhenAll(players.Select((p, i) => Task.Run(async () =>
            {
                await new CreateCharacterAction().CreateCharacterAsync(p, $"LakeHero{i}", (i % 7) * 4);
            })));

            using var read = game.PersistenceContextProvider.CreateNewContext();
            var characters = (await read.GetAsync<Character>()).Where(c => c.Name.StartsWith("LakeHero", StringComparison.Ordinal)).ToArray();
            Assert.That(characters.Select(c => c.Name).Distinct().Count(), Is.EqualTo(8));
            for (int i = 0; i < 8; i++)
            {
                var owned = players[i].Account!.Characters.Single();
                Assert.That(characters, Does.Contain(owned));
                Assert.That(owned.CharacterClass?.Number, Is.EqualTo((i % 7) * 4));
                Assert.That(owned.CharacterSlot, Is.Zero);
                Assert.That(owned.Inventory?.Items, Is.Not.Empty);
            }
        }
        finally
        {
            foreach (var p in players)
            {
                await p.DisposeAsync();
            }
        }
    }

    /// <summary>A normal storage failure must not leave the character visible or occupy the slot; ordinary retry can succeed.</summary>
    [Test]
    public async Task DeclinedSaveDoesNotPublishCharacterAsync()
    {
        await using var game = await CreateGameAsync(new ControlledProvider());
        await using var p = await OpenSessionAsync(game, "LakeRetry");
        var context = (ControlledContext)p.PersistenceContext;
        var action = new CreateCharacterAction();
        context.Decline = true;
        await action.CreateCharacterAsync(p, "LakeRetryA", 4);
        Assert.That(p.Account!.Characters, Is.Empty);
        Assert.That((await context.GetAsync<Character>(default)).Any(c => c.Name == "LakeRetryA"), Is.False);
        context.Decline = false;
        await action.CreateCharacterAsync(p, "LakeRetryA", 4);
        Assert.That(p.Account.Characters.Single().CharacterSlot, Is.Zero);
        Assert.That((await context.GetAsync<Character>(default)).Count(c => c.Name == "LakeRetryA"), Is.EqualTo(1));
    }

    internal static async Task<GameContext> CreateGameAsync(InMemoryPersistenceContextProvider provider)
    {
        await new DataInitialization(provider, NullLoggerFactory.Instance).CreateInitialDataAsync(1, false);
        using var read = provider.CreateNewConfigurationContext();
        var config = (await read.GetAsync<GameConfiguration>()).Single();
        config.RecoveryInterval = int.MaxValue;
        using var w = provider.CreateNewContext(config);
        new SoloBalanceInitializer(w, config).Initialize();
        await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(w, config);
        Assert.That(SoloTidesInitializer.TryInstall(w, config), Is.True);
        var created = typeof(DataInitialization).Assembly.GetTypes().Where(t => typeof(ICharacterCreatedPlugIn).IsAssignableFrom(t))
            .Concat(typeof(ItemConsumeAction).Assembly.GetTypes().Where(t => typeof(IItemConsumeHandlerPlugIn).IsAssignableFrom(t)))
            .Where(t => !t.IsAbstract).Select(t => t.GUID).ToHashSet();
        var data = new GameConfigurationDataSource(NullLogger<GameConfigurationDataSource>.Instance, provider);
        var configId = (await read.GetDefaultGameConfigurationIdAsync(default)).GetValueOrDefault();
        _ = await data.GetOwnerAsync(configId);
        var plugins = new PlugInManager(config.PlugInConfigurations.Where(p => created.Contains(p.TypeId)).ToList(),
            NullLoggerFactory.Instance, null, new ByDataSourceReferenceHandler(data));
        var drops = new DefaultDropGenerator(config, Rand.GetRandomizer());
        var factory = new MapInitializer(config, NullLogger<MapInitializer>.Instance, drops, null);
        var maps = new Mock<IMapInitializer>();
        maps.Setup(m => m.CreateGameMap(It.IsAny<ushort>())).Returns((ushort id) => factory.CreateGameMap(id));
        maps.Setup(m => m.InitializeStateAsync(It.IsAny<GameMap>())).Returns(ValueTask.CompletedTask);
        return new GameContext(config, provider, maps.Object, NullLoggerFactory.Instance, plugins, drops, new ConfigurationChangeMediator());
    }

    internal static async Task<Player> OpenSessionAsync(GameContext context, string name)
    {
        var p = new RealmPlayer(context);
        p.Account = p.PersistenceContext.CreateNew<Account>();
        p.Account.LoginName = name;
        await p.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen);
        await p.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated);
        await p.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection);
        return p;
    }

    private sealed class RealmPlayer(IGameContext game) : Player(game)
    {
        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer() => new MockViewPlugInContainer();
    }

    private sealed class ControlledProvider : InMemoryPersistenceContextProvider, IPersistenceContextProvider
    {
        IPlayerContext IPersistenceContextProvider.CreateNewPlayerContext(GameConfiguration config) =>
            new ControlledContext((InMemoryRepositoryProvider)this.RepositoryProvider);
    }

    private sealed class ControlledContext(InMemoryRepositoryProvider provider) : PlayerInMemoryContext(provider), IPlayerContext
    {
        public bool Decline { get; set; }

        ValueTask<bool> IContext.SaveChangesAsync(CancellationToken cancellationToken) =>
            this.Decline ? ValueTask.FromResult(false) : this.SaveChangesAsync(cancellationToken);
    }
}

// <copyright file="MiniGameAdmissionContracts.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.MiniGames;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.GuildWar;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.GameLogic.Views.World;

/// <summary>Exercises admission through the player action, the actual room, and the player disconnect path.</summary>
[TestFixture]
[NonParallelizable]
public sealed class MiniGameAdmissionContracts
{
    /// <summary>A nonterminal duel prevents every mutation, not just the map change.</summary>
    /// <param name="state">The active phase.</param>
    [TestCase(DuelState.DuelRequested)]
    [TestCase(DuelState.DuelAccepted)]
    [TestCase(DuelState.DuelStarted)]
    public async Task DuelRetainsTicketFeePartyAndRoomAsync(DuelState state)
    {
        var realm = CreateRealm();
        var player = await realm.PlayerAsync("entrant").ConfigureAwait(false);
        var opponent = await realm.PlayerAsync("opponent").ConfigureAwait(false);
        var ticket = await GiveTicketAsync(realm, player).ConfigureAwait(false);
        var money = player.Money;
        await using var party = new GameLogic.Party(
            new PartyManager(5, NullLogger<GameLogic.Party>.Instance),
            5,
            NullLogger<GameLogic.Party>.Instance);
        await party.AddAsync(player).ConfigureAwait(false);
        await party.AddAsync(opponent).ConfigureAwait(false);
        await using var duel = new DuelRoom(new DuelArea(), player, opponent, realm.Clock) { State = state };
        player.DuelRoom = duel;
        await EnterAsync(realm, player).ConfigureAwait(false);
        Assert.That(player.CurrentMiniGame, Is.Null);
        Assert.That(player.Money, Is.EqualTo(money));
        Assert.That(player.Inventory!.Items, Does.Contain(ticket));
        Assert.That(ticket.Durability, Is.EqualTo(2));
        Assert.That(player.Party, Is.SameAs(party));
        Assert.That(player.DuelRoom, Is.SameAs(duel));
        Assert.That(duel.State, Is.EqualTo(state));
        Mock.Get(player.ViewPlugIns.GetPlugIn<IShowMiniGameEnterResultPlugIn>()!)
            .Verify(p => p.ShowResultAsync(realm.Definition.Type, EnterResult.Failed), Times.Once);
        await realm.Match.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>One player wins the last place; disconnect releases it before map acknowledgement.</summary>
    [Test]
    public async Task DisconnectFreesTheLastSeatAsync()
    {
        var realm = CreateRealm();
        realm.Definition.MaximumPlayerCount = 1;
        var players = await Task.WhenAll(realm.PlayerAsync("A"), realm.PlayerAsync("B")).ConfigureAwait(false);
        var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var attempts = players.Select(async p =>
        {
            await start.Task.ConfigureAwait(false);
            return await realm.Match.ReserveEntryAsync(p).ConfigureAwait(false);
        }).ToArray();
        start.SetResult();
        var results = await Task.WhenAll(attempts).ConfigureAwait(false);
        Assert.That(results, Is.EquivalentTo(new[] { EnterResult.Success, EnterResult.Full }));
        var winner = Array.IndexOf(results, EnterResult.Success);
        var disconnect = players[winner].DisconnectAndWaitAsync().AsTask();
        await disconnect.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(players[winner].CurrentMiniGame, Is.Null);
        var next = players[1 - winner];
        Assert.That(await realm.Match.TryEnterAsync(next).ConfigureAwait(false), Is.EqualTo(EnterResult.Success));
        await realm.Match.DisposeAsync().ConfigureAwait(false);
        Assert.That(next.CurrentMiniGame, Is.Null);
        Assert.That(await realm.Match.TryEnterAsync(next).ConfigureAwait(false), Is.EqualTo(EnterResult.NotOpen));
    }

    /// <summary>The player really warps before the resumed action observes that the reservation was closed.</summary>
    /// <param name="disposeWhileLoading">Whether shutdown wins before the debit.</param>
    /// <param name="disconnectWhileLoading">Whether the player disconnects before acknowledging the map.</param>
    [TestCase(false, false)]
    [TestCase(true, false)]
    [TestCase(false, true)]
    public async Task WarpCommitOrRollbackAsync(bool disposeWhileLoading, bool disconnectWhileLoading)
    {
        var realm = CreateRealm();
        var player = await realm.PlayerAsync("loading").ConfigureAwait(false);
        var ticket = await GiveTicketAsync(realm, player).ConfigureAwait(false);
        var character = player.SelectedCharacter!;
        var inventory = character.Inventory!;
        var money = player.Money;
        var room = await realm.Realm.GetMiniGameAsync(realm.Definition, player).ConfigureAwait(false);
        var reached = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var resume = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var calls = 0;
        Mock.Get(player.ViewPlugIns.GetPlugIn<IMapChangePlugIn>()!).Setup(v => v.MapChangeAsync())
            .Returns(() =>
            {
                if (Interlocked.Increment(ref calls) != 1)
                {
                    return ValueTask.CompletedTask;
                }

                reached.SetResult();
                return new ValueTask(resume.Task);
            });
        var entry = EnterAsync(realm, player).AsTask();
        try
        {
            await reached.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(player.Money, Is.EqualTo(money));
            Assert.That(ticket.Durability, Is.EqualTo(2));
            if (disposeWhileLoading)
            {
                await room.DisposeAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
            }
            else if (disconnectWhileLoading)
            {
                var disconnect = player.DisconnectAndWaitAsync().AsTask();
                await disconnect.WaitAsync(TimeSpan.FromSeconds(10)).ConfigureAwait(false);
            }
        }
        finally
        {
            resume.TrySetResult();
        }

        await entry.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var rolledBack = disposeWhileLoading || disconnectWhileLoading;
        Assert.That(inventory.Money, Is.EqualTo(rolledBack ? money : money - realm.Definition.EntranceFee));
        Assert.That(ticket.Durability, Is.EqualTo(rolledBack ? 2 : 1));
        Assert.That(player.CurrentMiniGame, Is.SameAs(rolledBack ? null : room));
        Assert.That(character.CurrentMap!.Number, Is.EqualTo(rolledBack ? 0 : 18));
        await room.DisposeAsync().ConfigureAwait(false);
        await realm.Match.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>Starting a guild war while the map change is in flight cancels commit without charging.</summary>
    [Test]
    public async Task GuildWarStartedWhileLoadingRollsBackCommitAsync()
    {
        var realm = CreateRealm();
        var player = await realm.PlayerAsync("war-entrant").ConfigureAwait(false);
        var ticket = await GiveTicketAsync(realm, player).ConfigureAwait(false);
        var money = player.Money;
        var room = await realm.Realm.GetMiniGameAsync(realm.Definition, player).ConfigureAwait(false);
        var reached = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var resume = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var calls = 0;
        Mock.Get(player.ViewPlugIns.GetPlugIn<IMapChangePlugIn>()!).Setup(v => v.MapChangeAsync())
            .Returns(() =>
            {
                if (Interlocked.Increment(ref calls) != 1)
                {
                    return ValueTask.CompletedTask;
                }

                reached.SetResult();
                return new ValueTask(resume.Task);
            });
        var entry = EnterAsync(realm, player).AsTask();
        try
        {
            await reached.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            player.GuildWarContext = new GuildWarContext(
                GuildWarType.Normal,
                new GuildWarScore(),
                GuildWarTeam.First,
                player)
            {
                State = GuildWarState.Started,
            };
        }
        finally
        {
            resume.TrySetResult();
        }

        await entry.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(player.Money, Is.EqualTo(money));
        Assert.That(ticket.Durability, Is.EqualTo(2));
        Assert.That(player.CurrentMiniGame, Is.Null);
        Assert.That(player.SelectedCharacter!.CurrentMap!.Number, Is.EqualTo(0));
        await room.DisposeAsync().ConfigureAwait(false);
        await realm.Match.DisposeAsync().ConfigureAwait(false);
    }

    /// <summary>Queue-originated shutdown releases the queue, but external disposal must join its drain.</summary>
    [Test]
    public async Task ReentrantShutdownAndExternalJoinsAsync()
    {
        var realm = CreateRealm();
        var map = realm.Match.Map.Definition;
        var initializer = new Mock<IMapInitializer>();
        initializer.Setup(i => i.CreateGameMap(map)).Returns(new GameMap(map, TimeSpan.Zero, 16));
        var probe = new QueueProbe(realm, initializer.Object);
        var inside = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var callback = probe.InvokeAsync(async () =>
        {
            await probe.DisposeAsync().ConfigureAwait(false);
            inside.SetResult();
            await release.Task.ConfigureAwait(false);
        }).AsTask();
        var timeout = TimeSpan.FromSeconds(10);
        try
        {
            await inside.Task.WaitAsync(timeout).ConfigureAwait(false);
            var asyncJoin = ((IAsyncDisposable)probe).DisposeAsync().AsTask();
            var syncJoin = Task.Run(((IDisposable)probe).Dispose);
            Assert.That(asyncJoin.IsCompleted, Is.False);
            release.TrySetResult();
            await Task.WhenAll(callback, asyncJoin, syncJoin).WaitAsync(timeout).ConfigureAwait(false);
            Assert.That(probe.State, Is.EqualTo(MiniGameState.Disposed));
        }
        finally
        {
            release.TrySetResult();
            await realm.Match.DisposeAsync().ConfigureAwait(false);
        }
    }

    private static VirtualMatchRealm CreateRealm()
    {
        var realm = new VirtualMatchRealm(MiniGameType.DevilSquare);
        realm.Definition.MapCreationPolicy = MiniGameMapCreationPolicy.OnePerPlayer;
        realm.Definition.MaximumCharacterLevel = 999;
        realm.Definition.MaximumSpecialCharacterLevel = 999;
        realm.Definition.ArePlayerKillersAllowedToEnter = true;
        realm.Definition.AllowParty = false;
        realm.Definition.EntranceFee = 10;
        realm.Realm.Configuration.MiniGameDefinitions.Add(realm.Definition);
        return realm;
    }

    private static ValueTask EnterAsync(VirtualMatchRealm realm, Player player)
        => new EnterMiniGameAction().TryEnterMiniGameAsync(
            player, realm.Definition.Type, realm.Definition.GameLevel, 12);

    private static async Task<Item> GiveTicketAsync(VirtualMatchRealm realm, Player player)
    {
        var definition = new ItemDefinition { Width = 1, Height = 1, Name = "Event ticket" };
        realm.Definition.TicketItem = definition;
        var ticket = new Item { Definition = definition, ItemSlot = 12, Durability = 2 };
        await player.Inventory!.AddItemAsync(12, ticket).ConfigureAwait(false);
        Assert.That(player.TryAddMoney(50), Is.True);
        return ticket;
    }

    private sealed class QueueProbe(VirtualMatchRealm realm, IMapInitializer initializer)
        : MiniGameContext(realm.Match.Key, realm.Definition, realm.Realm, initializer, realm.Clock)
    {
        internal ValueTask InvokeAsync(Func<ValueTask> operation) => this.RunOnEventLoopAsync(operation);
    }
}

// <copyright file="SocialIndexConsistencyTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.SocialGuildAndPlugIns;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.FriendServer;
using MUnique.OpenMU.GuildServer;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence.InMemory;
using FriendService = MUnique.OpenMU.FriendServer.FriendServer;
using GuildEntity = MUnique.OpenMU.DataModel.Entities.Guild;
using GuildService = MUnique.OpenMU.GuildServer.GuildServer;

/// <summary>Verifies indexed queries, ordered hostility teardown and saved/online friend agreement.</summary>
[TestFixture]
public sealed class SocialIndexConsistencyTests
{
    /// <summary>Exercises the public guild APIs across a thousand cached and indexed records.</summary>
    [Test]
    public async Task GuildIndexesFollowCommittedMembershipAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        var observer = new Mock<IGuildChangePublisher>();
        var guildServer = new GuildService(observer.Object, provider, NullLogger<GuildService>.Instance);
        var persistentIds = new Guid[1_000];
        using (var context = provider.CreateNewGuildContext())
        {
            for (var i = 0; i < persistentIds.Length; i++)
            {
                var guild = context.CreateNew<GuildEntity>();
                guild.Name = $"IndexGuild{i:D4}";
                guild.Logo = new byte[16];
                persistentIds[i] = guild.Id;
            }

            Assert.That(await context.SaveChangesAsync().ConfigureAwait(false), Is.True);
        }

        var runtime = new uint[persistentIds.Length];
        for (var i = 0; i < persistentIds.Length; i++)
        {
            runtime[i] = await guildServer.GetGuildIdAsync(persistentIds[i]).ConfigureAwait(false);
            Assert.That(await guildServer.GetGuildIdByNameAsync($"INDEXGUILD{i:D4}").ConfigureAwait(false),
                Is.EqualTo(runtime[i]).And.Not.Zero);
        }

        var master = runtime[50];
        var first = runtime[700];
        var second = runtime[999];
        Assert.That(await guildServer.CreateAllianceAsync(master, first).ConfigureAwait(false),
            Is.EqualTo(AllianceCreationResult.Success));
        Assert.That(await guildServer.CreateAllianceAsync(master, second).ConfigureAwait(false),
            Is.EqualTo(AllianceCreationResult.Success));
        Assert.That((await guildServer.GetAllianceGuildsAsync(first).ConfigureAwait(false)).Select(x => x.Id),
            Is.EquivalentTo(new[] { master, first, second }));
        Assert.That(await guildServer.RemoveAllianceAsync(second).ConfigureAwait(false), Is.True);
        Assert.That((await guildServer.GetAllianceGuildsAsync(first).ConfigureAwait(false)).Select(x => x.Id),
            Is.EquivalentTo(new[] { master, first }));
        Assert.That(await guildServer.DisbandAllianceAsync(master).ConfigureAwait(false), Is.True);
        Assert.That(await guildServer.GetAllianceGuildsAsync(first).ConfigureAwait(false), Is.Empty);
        Assert.That(await guildServer.GetPersistentAllianceMasterGuildIdAsync(first).ConfigureAwait(false),
            Is.EqualTo(persistentIds[700]));
    }

    /// <summary>Deletes a guild while independent typed queries read its hostile relationship.</summary>
    [Test]
    public async Task IncomingHostilityDoesNotOutliveGuildDeletionAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        var observer = new Mock<IGuildChangePublisher>();
        var guilds = new GuildService(observer.Object, provider, NullLogger<GuildService>.Instance);
        using var context = provider.CreateNewContext();
        var red = context.CreateNew<Character>();
        red.Name = "ChiefRed";
        var blue = context.CreateNew<Character>();
        blue.Name = "ChiefBlue";

        Assert.That(await guilds.CreateGuildAsync("Red", red.Name, red.Id, new byte[16], 0).ConfigureAwait(false),
            Is.True);
        Assert.That(await guilds.CreateGuildAsync("Blue", blue.Name, blue.Id, new byte[16], 0).ConfigureAwait(false),
            Is.True);
        var redId = await guilds.GetGuildIdByNameAsync("RED").ConfigureAwait(false);
        var blueId = await guilds.GetGuildIdByNameAsync("BLUE").ConfigureAwait(false);
        Assert.That(await guilds.SetHostilityAsync(redId, blueId, true).ConfigureAwait(false), Is.True);

        var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var queries = Enumerable.Range(0, 8).Select(_ => Task.Run(async () =>
        {
            await start.Task.ConfigureAwait(false);
            for (var i = 0; i < 200; i++)
            {
                var relationship = await guilds.GetGuildRelationshipAsync(blueId, redId).ConfigureAwait(false);
                Assert.That(relationship, Is.EqualTo(GuildRelationship.None).Or.EqualTo(GuildRelationship.Rival));
            }
        })).ToArray();
        var deletion = Task.Run(async () =>
        {
            await start.Task.ConfigureAwait(false);
            await guilds.KickMemberAsync(redId, red.Name).ConfigureAwait(false);
        });
        start.SetResult();
        await Task.WhenAll(queries.Append(deletion)).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(await guilds.GetGuildIdByNameAsync("red").ConfigureAwait(false), Is.Zero);
        Assert.That(await guilds.GetGuildRelationshipAsync(blueId, redId).ConfigureAwait(false),
            Is.EqualTo(GuildRelationship.None));
        observer.Verify(p => p.GuildDeletedAsync(redId), Times.Once);
        var remaining = await guilds.GetGuildAsync(blueId).ConfigureAwait(false);
        Assert.That(remaining?.Hostility, Is.Null);
    }

    /// <summary>Exercises 2,400 mixed calls on overlapping pairs with synthetic memory persistence.</summary>
    [Test]
    public async Task ConcurrentFriendPairsConvergeAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        var server = new InspectableFriends(provider);
        var players = new Character[8];
        using (var context = provider.CreateNewContext())
        {
            for (var i = 0; i < players.Length; i++)
            {
                players[i] = context.CreateNew<Character>();
                players[i].Name = $"FriendProbe{i}";
            }
        }

        var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var workers = Enumerable.Range(0, 8).Select(worker =>
            RunFriendWorkAsync(server, players, start.Task, worker)).ToArray();
        var startTime = System.Diagnostics.Stopwatch.StartNew();
        start.SetResult();
        await Task.WhenAll(workers).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        foreach (var player in players)
        {
            await server.PlayerEnteredGameAsync(0, player.Id, player.Name).ConfigureAwait(false);
        }

        using var db = provider.CreateNewFriendServerContext();
        foreach (var player in players)
        {
            var saved = (await db.GetFriendsAsync(player.Id).ConfigureAwait(false))
                .Where(edge => edge.Accepted && !edge.RequestOpen).Select(edge => edge.FriendName);
            Assert.That(server.Subscribers(player.Name), Is.EquivalentTo(saved), player.Name);
        }

        Assert.That(startTime.Elapsed, Is.LessThan(TimeSpan.FromSeconds(5)));
        TestContext.WriteLine(
            $"2,400 friend operations with 8 participants, {startTime.Elapsed.TotalMilliseconds:F1} ms.");
    }

    private static async Task RunFriendWorkAsync(
        FriendService server, Character[] players, Task start, int seed)
    {
        await start.ConfigureAwait(false);
        var random = new Random(seed);
        for (var i = 0; i < 300; i++)
        {
            var firstIndex = random.Next(players.Length);
            var a = players[firstIndex];
            var b = players[(firstIndex + 1 + random.Next(players.Length - 1)) % players.Length];
            switch (i % 5)
            {
                case 0:
                    await server.FriendRequestAsync(a.Name, b.Name).ConfigureAwait(false);
                    break;
                case 1:
                    await server.FriendResponseAsync(b.Name, a.Name, accepted: true).ConfigureAwait(false);
                    break;
                case 2:
                    await server.DeleteFriendAsync(a.Name, b.Name).ConfigureAwait(false);
                    break;
                case 3:
                    await server.PlayerEnteredGameAsync(0, a.Id, a.Name).ConfigureAwait(false);
                    break;
                default:
                    await server.PlayerLeftGameAsync(a.Id, a.Name).ConfigureAwait(false);
                    break;
            }
        }
    }

    private sealed class InspectableFriends(InMemoryPersistenceContextProvider provider)
        : FriendService(new Mock<IFriendNotifier>().Object, new Mock<IChatServer>().Object, provider,
            NullLogger<FriendService>.Instance)
    {
        public IEnumerable<string> Subscribers(string player)
            => this.OnlineFriends[player].Subscribers.OfType<OnlineFriend>().Select(s => s.PlayerName).ToArray();
    }
}

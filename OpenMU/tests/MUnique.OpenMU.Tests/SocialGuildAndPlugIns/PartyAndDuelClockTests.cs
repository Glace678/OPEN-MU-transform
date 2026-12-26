// <copyright file="PartyAndDuelClockTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.SocialGuildAndPlugIns;

using System.Collections.Concurrent;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Duel;
using MUnique.OpenMU.GameLogic.Views.Party;
using MUnique.OpenMU.PlugIns;

/// <summary>Exercises synthetic party removals and a real duel lifecycle under virtual time.</summary>
[TestFixture]
public sealed class PartyAndDuelClockTests
{
    /// <summary>Uses the exact index at write time even with interleaved offline replacement and removals.</summary>
    [Test]
    public async Task RemovalIndexMatchesAuthoritativeSequenceAsync()
    {
        var removed = new ConcurrentDictionary<string, byte>();
        var expected = new Dictionary<string, byte>();
        var liveOrder = Enumerable.Range(0, 5).Select(i => $"member{i}").ToList();
        var manager = new MemberTracker(name =>
        {
            if (name is "member1" or "member2")
            {
                expected.TryAdd(name, (byte)liveOrder.IndexOf(name));
                liveOrder.Remove(name);
            }
        });
        var clock = new ManualTime();
        await using var party = new Party(manager, 5, NullLogger<Party>.Instance, clock);
        var members = liveOrder.Select(name => CreateMember(name, removed)).ToArray();
        foreach (var member in members)
        {
            Assert.That(await party.AddAsync(member).ConfigureAwait(false), Is.True);
        }

        var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        async Task RemoveAsync(int originalIndex, bool bySlot)
        {
            await start.Task.ConfigureAwait(false);
            if (bySlot)
            {
                await party.KickPlayerAsync((byte)originalIndex).ConfigureAwait(false);
            }
            else
            {
                await party.KickMySelfAsync(members[originalIndex]).ConfigureAwait(false);
            }
        }

        var tasks = new[]
        {
            RemoveAsync(1, bySlot: true),
            RemoveAsync(2, bySlot: false),
            Task.Run(async () =>
            {
                await start.Task.ConfigureAwait(false);
                await party.LeaveTemporarilyAsync(members[4]).ConfigureAwait(false);
            }),
        };
        start.SetResult();
        await Task.WhenAll(tasks).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(removed.ToArray(), Is.EquivalentTo(expected.ToArray()));
        Assert.That(removed.Keys, Is.EquivalentTo(new[] { "member1", "member2" }));
        Assert.That(party.PartyList.Select(item => item.Name), Is.EqualTo(new[] { "member0", "member3", "member4" }));
    }

    /// <summary>Ticks the party health timer without sleeping; removing a party stops it.</summary>
    [Test]
    public async Task PartyHealthFollowsInjectedClockAsync()
    {
        var clock = new ManualTime();
        var health = new Mock<IPartyHealthViewPlugIn>();
        var updated = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        health.Setup(view => view.IsHealthUpdateNeeded()).Returns(true);
        health.Setup(view => view.UpdatePartyHealthAsync()).Callback(() => updated.TrySetResult());
        var party = new PartyManager(5, NullLogger<Party>.Instance, clock).CreateParty();
        var member = CreateMember("ClockMember", new ConcurrentDictionary<string, byte>(), health.Object);
        await party.AddAsync(member).ConfigureAwait(false);
        await clock.WaitForTimerAsync().ConfigureAwait(false);
        clock.Advance(TimeSpan.FromMilliseconds(499));
        Assert.That(updated.Task.IsCompleted, Is.False);
        clock.Advance(TimeSpan.FromMilliseconds(1));
        await updated.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await party.DisposeAsync().ConfigureAwait(false);
        clock.Advance(TimeSpan.FromMinutes(1));
        health.Verify(view => view.UpdatePartyHealthAsync(), Times.Once);
    }

    /// <summary>Keeps an all-offline party rejoinable before TTL expiry, then disbands and untracks it once elapsed.</summary>
    [Test]
    public async Task AllOfflinePartyRejoinsBeforeTtlAndDisbandsAfterTtlAsync()
    {
        var clock = new ManualTime();
        var manager = new PartyManager(5, NullLogger<Party>.Instance, clock);
        var party = manager.CreateParty();
        var first = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var second = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);
        first.SelectedCharacter!.Name = "OfflineOne";
        second.SelectedCharacter!.Name = "OfflineTwo";
        await party.AddAsync(first).ConfigureAwait(false);
        await party.AddAsync(second).ConfigureAwait(false);
        await clock.WaitForTimerAsync().ConfigureAwait(false);

        await party.LeaveTemporarilyAsync(first).ConfigureAwait(false);
        await party.LeaveTemporarilyAsync(second).ConfigureAwait(false);

        // Just before TTL expiry, the party stays alive and members can still reconnect.
        clock.Advance(Party.DefaultOfflineMemberTimeout - TimeSpan.FromSeconds(1));
        await Task.Delay(25).ConfigureAwait(false);
        Assert.That(party.IsDisposed, Is.False);
        Assert.That(party.PartyList, Has.Count.EqualTo(2));

        await manager.OnMemberReconnectedAsync(first).ConfigureAwait(false);
        Assert.That(first.Party, Is.SameAs(party));
        Assert.That(party.PartyList[0], Is.SameAs(first));

        // Disconnect again so both slots are offline, then advance past the offline TTL.
        await party.LeaveTemporarilyAsync(first).ConfigureAwait(false);
        var snapshots = party.PartyList.OfType<OfflinePartyMember>().ToArray();
        Assert.That(snapshots, Has.Length.EqualTo(2));

        clock.Advance(Party.DefaultOfflineMemberTimeout);
        await WaitUntilAsync(() => party.IsDisposed).ConfigureAwait(false);

        Assert.That(party.IsDisposed, Is.True);
        Assert.That(party.PartyList, Is.Empty);
        Assert.That(snapshots.All(s => s.CurrentMap is null), Is.True);

        // Members are untracked from PartyManager so later reconnects do not restore the disposed party.
        await manager.OnMemberReconnectedAsync(first).ConfigureAwait(false);
        await manager.OnMemberReconnectedAsync(second).ConfigureAwait(false);
        Assert.That(first.Party, Is.Null);
        Assert.That(second.Party, Is.Null);
    }

    /// <summary>Evicts only the expired offline member when at least two valid members remain.</summary>
    [Test]
    public async Task ExpiredOfflineMemberIsEvictedWhileRemainingPartyStaysAliveAsync()
    {
        var clock = new ManualTime();
        var manager = new PartyManager(5, NullLogger<Party>.Instance, clock);
        await using var party = manager.CreateParty();
        var removed = new ConcurrentDictionary<string, byte>();
        var first = CreateMember("LiveOne", removed);
        var second = CreateMember("LiveTwo", removed);
        var third = CreateMember("GoneThree", removed);
        await party.AddAsync(first).ConfigureAwait(false);
        await party.AddAsync(second).ConfigureAwait(false);
        await party.AddAsync(third).ConfigureAwait(false);
        await clock.WaitForTimerAsync().ConfigureAwait(false);

        await party.LeaveTemporarilyAsync(third).ConfigureAwait(false);
        clock.Advance(Party.DefaultOfflineMemberTimeout);
        await WaitUntilAsync(() => party.PartyList.Count == 2).ConfigureAwait(false);

        Assert.That(party.IsDisposed, Is.False);
        Assert.That(party.PartyList, Is.EqualTo(new[] { first, second }));
    }

    private static async Task WaitUntilAsync(Func<bool> condition)
    {
        var deadline = DateTime.UtcNow + TimeSpan.FromSeconds(5);
        while (!condition() && DateTime.UtcNow < deadline)
        {
            await Task.Delay(10).ConfigureAwait(false);
        }
    }

    /// <summary>Drives a countdown and races ordinary match-point domain calls against cancellation.</summary>
    [Test]
    public async Task DuelTerminalWinnerAndDisposalAreSingleAsync()
    {
        var clock = new ManualTime();
        var first = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var second = await PlayerTestHelper.CreatePlayerAsync(first.GameContext).ConfigureAwait(false);
        first.Id = 1;
        second.Id = 2;
        var config = new Mock<DuelConfiguration>();
        config.SetupAllProperties();
        config.Object.MaximumScore = 1;
        var arena = new DuelArea
        {
            FirstPlayerGate = new ExitGate { Map = first.CurrentMap?.Definition },
            SecondPlayerGate = new ExitGate { Map = second.CurrentMap?.Definition },
        };
        config.SetupGet(value => value.DuelAreas).Returns(new List<DuelArea> { arena });
        first.GameContext.Configuration.DuelConfiguration = config.Object;
        var manager = new DuelRoomManager(config.Object, clock);
        ((GameContext)first.GameContext).DuelRoomManager = manager;
        await using var room = (await manager.GetFreeDuelRoomAsync(first, second).ConfigureAwait(false))!;
        Assert.That(manager.GetRoomByIndex(0), Is.SameAs(room));
        first.DuelRoom = room;
        second.DuelRoom = room;
        room.State = DuelState.DuelRequested;
        var run = room.RunDuelAsync();
        for (var i = 0; i < 5; i++)
        {
            await clock.WaitForTimerAsync().ConfigureAwait(false);
            clock.Advance(TimeSpan.FromSeconds(1));
        }

        await clock.WaitForTimerAsync().ConfigureAwait(false);
        Assert.That(room.State, Is.EqualTo(DuelState.DuelStarted));

        var winner = Task.Run(() => room.RecordWin(first));
        var loser = Task.Run(() => room.RecordWin(second));
        var leave = Task.Run(async () => await room.CancelDuelAsync().ConfigureAwait(false));
        await Task.WhenAll(winner, loser, leave).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        var terminal = room.State;
        Assert.That(terminal, Is.EqualTo(DuelState.DuelFinished).Or.EqualTo(DuelState.DuelCancelled));
        if (terminal == DuelState.DuelFinished)
        {
            clock.Advance(TimeSpan.FromSeconds(1));
            await clock.WaitForTimerAsync().ConfigureAwait(false);
            clock.Advance(TimeSpan.FromSeconds(10));
        }

        await run.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await Task.WhenAll(room.RunDuelAsync(), room.CancelDuelAsync().AsTask()).ConfigureAwait(false);
        Assert.That(room.State, Is.EqualTo(terminal));
        Assert.That(room.ScoreRequester + room.ScoreOpponent, Is.EqualTo(terminal == DuelState.DuelFinished ? 1 : 0));
        Assert.That(first.DuelRoom, Is.Null);
        Assert.That(second.DuelRoom, Is.Null);
        Assert.That(manager.GetRoomByIndex(0), Is.Null);
        foreach (var participant in new[] { first, second })
        {
            var finish = Mock.Get(participant.ViewPlugIns.GetPlugIn<IDuelFinishedPlugIn>()!);
            var cancel = Mock.Get(participant.ViewPlugIns.GetPlugIn<IDuelEndedPlugIn>()!);
            finish.Verify(view => view.DuelFinishedAsync(It.IsAny<Player>(), It.IsAny<Player>()),
                terminal == DuelState.DuelFinished ? Times.Once() : Times.Never());
            cancel.Verify(view => view.DuelEndedAsync(),
                terminal == DuelState.DuelCancelled ? Times.Once() : Times.Never());
        }
    }

    private static IPartyMember CreateMember(
        string name, ConcurrentDictionary<string, byte> removed, IPartyHealthViewPlugIn? health = null)
    {
        var player = new Mock<IPartyMember>();
        player.SetupAllProperties();
        player.SetupGet(m => m.Name).Returns(name);
        player.SetupGet(m => m.IsConnected).Returns(true);
        var plugins = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
        var exit = new Mock<IPartyMemberRemovedPlugIn>();
        exit.Setup(view => view.PartyMemberRemovedAsync(It.IsAny<byte>()))
            .Callback<byte>(index => removed.TryAdd(name, index));
        plugins.Setup(container => container.GetPlugIn<IPartyMemberRemovedPlugIn>()).Returns(exit.Object);
        plugins.Setup(container => container.GetPlugIn<IPartyHealthViewPlugIn>()).Returns(health);
        player.SetupGet(m => m.ViewPlugIns).Returns(plugins.Object);
        return player.Object;
    }

    private sealed class MemberTracker(Action<string> onRemove) : IPartyManager
    {
        public Party CreateParty() => throw new NotSupportedException();

        public ValueTask OnMemberReconnectedAsync(IPartyMember member) => ValueTask.CompletedTask;

        void IPartyManager.TrackMembership(string characterName, Party party)
        {
        }

        void IPartyManager.UntrackMembership(string characterName, Party party) => onRemove(characterName);
    }

    private sealed class ManualTime : TimeProvider
    {
        private readonly object _sync = new();
        private readonly List<ManualTimer> _timers = new();
        private readonly SemaphoreSlim _created = new(0);
        private long _ticks = new DateTimeOffset(2030, 1, 1, 0, 0, 0, TimeSpan.Zero).UtcTicks;

        public override DateTimeOffset GetUtcNow()
        {
            lock (this._sync)
            {
                return new(this._ticks, TimeSpan.Zero);
            }
        }

        public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
        {
            var timer = new ManualTimer(this, callback, state);
            lock (this._sync)
            {
                this._timers.Add(timer);
                timer.Change(dueTime, period);
            }

            this._created.Release();
            return timer;
        }

        public async Task WaitForTimerAsync()
        {
            Assert.That(await this._created.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false), Is.True);
        }

        public void Advance(TimeSpan by)
        {
            List<ManualTimer> due = [];
            lock (this._sync)
            {
                this._ticks += by.Ticks;
                foreach (var timer in this._timers)
                {
                    if (timer.Deadline > this._ticks)
                    {
                        continue;
                    }

                    due.Add(timer);
                    timer.Deadline = timer.Period > TimeSpan.Zero
                        ? this._ticks + timer.Period.Ticks
                        : long.MaxValue;
                }
            }

            foreach (var timer in due)
            {
                timer.Fire();
            }
        }

        private sealed class ManualTimer(ManualTime owner, TimerCallback callback, object? state) : ITimer
        {
            public long Deadline { get; set; } = long.MaxValue;

            public TimeSpan Period { get; private set; }

            public bool Change(TimeSpan dueTime, TimeSpan period)
            {
                lock (owner._sync)
                {
                    this.Deadline = dueTime < TimeSpan.Zero ? long.MaxValue : owner._ticks + dueTime.Ticks;
                    this.Period = period;
                }

                return true;
            }

            public void Fire() => callback(state);

            public void Dispose()
            {
                lock (owner._sync)
                {
                    owner._timers.Remove(this);
                }
            }

            public ValueTask DisposeAsync()
            {
                this.Dispose();
                return ValueTask.CompletedTask;
            }
        }
    }
}

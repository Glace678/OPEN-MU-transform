// <copyright file="ChatRoomClockTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.ChatServer.Tests;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.Interfaces;

/// <summary>Validates room clock boundaries and synthetic index occupancy.</summary>
[TestFixture]
public sealed class ChatRoomClockTests
{
    /// <summary>Only the injected clock decides the local registration deadline.</summary>
    [Test]
    public async Task RegistrationExpiresOnVirtualClockAsync()
    {
        var clock = new ManualClock();
        await using var room = new ChatRoom(1, NullLogger<ChatRoom>.Instance, clock);
        var expired = room.RegisterClient("Expired", "127.0.0.1", index => $"expires_{index}");
        clock.Advance(TimeSpan.FromSeconds(30));
        Assert.That(await room.TryJoinAsync(CreateClient(expired).Object).ConfigureAwait(false), Is.False);

        var live = room.RegisterClient("Live", "127.0.0.1", index => $"live_{index}");
        clock.Advance(TimeSpan.FromSeconds(29));
        var client = CreateClient(live);
        Assert.That(await room.TryJoinAsync(client.Object).ConfigureAwait(false), Is.True);
        clock.Advance(TimeSpan.FromSeconds(1));
        await room.CloseIfInactiveAsync().ConfigureAwait(false);
        Assert.That(room.ConnectedClients, Is.Empty);
        client.Verify(item => item.LogOffAsync(), Times.Once);
    }

    /// <summary>Byte wrap keeps an active index reserved while short-lived users enter and exit.</summary>
    [Test]
    public async Task WrapNeverReusesLiveClientIndexAsync()
    {
        var clock = new ManualClock();
        await using var room = new ChatRoom(2, NullLogger<ChatRoom>.Instance, clock);
        var anchor = room.RegisterClient("Anchor", "127.0.0.1", index => $"anchor_{index}");
        Assert.That(await room.TryJoinAsync(CreateClient(anchor).Object).ConfigureAwait(false), Is.True);

        var seen = new HashSet<byte>();
        for (var i = 0; i < 512; i++)
        {
            var registration = room.RegisterClient($"Transient{i}", "127.0.0.1", index => $"transient_{i}_{index}");
            var client = CreateClient(registration).Object;
            Assert.That(registration.Index, Is.Not.EqualTo(anchor.Index));
            seen.Add(registration.Index);
            Assert.That(await room.TryJoinAsync(client).ConfigureAwait(false), Is.True);
            await room.LeaveAsync(client).ConfigureAwait(false);
        }

        Assert.That(seen.Count, Is.EqualTo(byte.MaxValue));
        Assert.That(room.ConnectedClients.Select(item => item.Index), Is.EqualTo(new[] { anchor.Index }));
    }

    private static Mock<IChatClient> CreateClient(ChatServerAuthenticationInfo registration)
    {
        var result = new Mock<IChatClient>();
        result.SetupAllProperties();
        result.SetupGet(client => client.AuthenticationToken).Returns(registration.AuthenticationToken);
        return result;
    }

    private sealed class ManualClock : TimeProvider
    {
        private long _ticks = new DateTimeOffset(2030, 1, 1, 0, 0, 0, TimeSpan.Zero).UtcTicks;

        public override DateTimeOffset GetUtcNow() => new(Interlocked.Read(ref this._ticks), TimeSpan.Zero);

        public void Advance(TimeSpan by) => Interlocked.Add(ref this._ticks, by.Ticks);
    }
}

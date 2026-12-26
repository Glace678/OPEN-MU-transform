// <copyright file="GateNpcTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;
using ExitGate = MUnique.OpenMU.Persistence.BasicModel.ExitGate;
using MonsterDefinition = MUnique.OpenMU.Persistence.BasicModel.MonsterDefinition;
using MonsterSpawnArea = MUnique.OpenMU.Persistence.BasicModel.MonsterSpawnArea;

/// <summary>
/// Tests for <see cref="GateNpc"/> scheduling on <see cref="MapAiScheduler"/> and idempotent disposal.
/// </summary>
[TestFixture]
public sealed class GateNpcTests
{
    /// <summary>
    /// Verifies that a <see cref="GateNpc"/> expires via <see cref="MapAiScheduler"/> and removes itself from the map.
    /// </summary>
    [Test]
    public async Task LifespanExpiryDisposesGateAndRemovesFromMapAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        try
        {
            var map = player.CurrentMap!;
            var gate = CreateGate(player, map, TimeSpan.FromMilliseconds(50));
            gate.Initialize();
            await map.AddAsync(gate).ConfigureAwait(false);

            Assert.That(map.GetObject(gate.Id), Is.SameAs(gate));

            await WaitUntilAsync(() => gate.IsDisposed && map.GetObject(gate.Id) is null, TimeSpan.FromSeconds(5))
                .ConfigureAwait(false);

            Assert.That(gate.IsDisposed, Is.True);
            Assert.That(map.GetObject(gate.Id), Is.Null);
        }
        finally
        {
            await DisposePlayerAndContextAsync(player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies that concurrent and repeated <see cref="Disposable.Dispose()"/> and
    /// <see cref="AsyncDisposable.DisposeAsync()"/> calls are idempotent and never throw
    /// <see cref="ObjectDisposedException"/>.
    /// </summary>
    [Test]
    public async Task ConcurrentDisposeAndDisposeAsyncNeverThrowsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        try
        {
            var map = player.CurrentMap!;

            for (var iteration = 0; iteration < 30; iteration++)
            {
                var gate = CreateGate(player, map, TimeSpan.FromMinutes(1));
                gate.Initialize();
                await map.AddAsync(gate).ConfigureAwait(false);

                var start = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
                var tasks = new Task[6];
                for (var worker = 0; worker < tasks.Length; worker++)
                {
                    var useAsync = (worker & 1) == 0;
                    tasks[worker] = Task.Run(async () =>
                    {
                        await start.Task.ConfigureAwait(false);
                        if (useAsync)
                        {
                            await gate.DisposeAsync().ConfigureAwait(false);
                        }
                        else
                        {
                            gate.Dispose();
                        }
                    });
                }

                start.TrySetResult();
                Assert.DoesNotThrowAsync(async () =>
                    await Task.WhenAll(tasks).WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));

                // Sequential calls after concurrent disposal must also remain idempotent.
                Assert.DoesNotThrow(() => gate.Dispose());
                await gate.DisposeAsync().ConfigureAwait(false);
                Assert.That(gate.IsDisposed, Is.True);
            }
        }
        finally
        {
            await DisposePlayerAndContextAsync(player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies that <see cref="MapAiScheduler.StopAsync"/> stops <see cref="GateNpc"/> ticks and allows clean disposal.
    /// </summary>
    [Test]
    public async Task MapAiSchedulerStopAsyncStopsGateTicksAndAllowsCleanDisposeAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        try
        {
            var map = player.CurrentMap!;
            var gate = CreateGate(player, map, TimeSpan.FromMilliseconds(50));
            gate.Initialize();
            await map.AddAsync(gate).ConfigureAwait(false);

            await map.AiScheduler.StopAsync().ConfigureAwait(false);

            // Wait past the 1-second check interval to prove no rogue Task.Run loop is ticking the gate.
            await Task.Delay(1300).ConfigureAwait(false);
            Assert.That(gate.IsDisposed, Is.False);
            Assert.That(map.GetObject(gate.Id), Is.SameAs(gate));

            await gate.DisposeAsync().ConfigureAwait(false);
            gate.Dispose();

            Assert.That(gate.IsDisposed, Is.True);
            Assert.That(map.GetObject(gate.Id), Is.Null);
        }
        finally
        {
            await DisposePlayerAndContextAsync(player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies that a dead summoner closes the gate on the next scheduler tick.
    /// </summary>
    [Test]
    public async Task DeadSummonerClosesGateOnNextTickAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        try
        {
            var map = player.CurrentMap!;
            var gate = CreateGate(player, map, TimeSpan.FromMinutes(1));
            gate.Initialize();
            await map.AddAsync(gate).ConfigureAwait(false);

            player.IsAlive = false;

            await WaitUntilAsync(() => gate.IsDisposed && map.GetObject(gate.Id) is null, TimeSpan.FromSeconds(5))
                .ConfigureAwait(false);

            Assert.That(gate.IsDisposed, Is.True);
            Assert.That(map.GetObject(gate.Id), Is.Null);
        }
        finally
        {
            await DisposePlayerAndContextAsync(player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Verifies that a party member within range warps through the gate and closes it once
    /// <see cref="GameConfiguration.MaximumPartySize"/> entrances are reached.
    /// </summary>
    [Test]
    public async Task PartyMemberInRangeWarpsAndClosesAtMaximumPartySizeAsync()
    {
        var summoner = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var member = await PlayerTestHelper.CreatePlayerAsync(summoner.GameContext).ConfigureAwait(false);
        await using var party = new Party(new PartyManager(5, NullLogger<Party>.Instance), 5, NullLogger<Party>.Instance);
        try
        {
            summoner.GameContext.Configuration.MaximumPartySize = 1;
            await party.AddAsync(summoner).ConfigureAwait(false);
            await party.AddAsync(member).ConfigureAwait(false);

            var map = summoner.CurrentMap!;
            var gate = CreateGate(summoner, map, TimeSpan.FromMinutes(1));
            gate.Initialize();
            await map.AddAsync(gate).ConfigureAwait(false);

            // Place summoner out of range (> 2) and party member within range (<= 2).
            summoner.Position = new Point(50, 50);
            member.Position = new Point(101, 100);

            await WaitUntilAsync(
                    () => member.Position == new Point(10, 10) && gate.IsDisposed && map.GetObject(gate.Id) is null,
                    TimeSpan.FromSeconds(5))
                .ConfigureAwait(false);

            Assert.That(member.Position, Is.EqualTo(new Point(10, 10)));
            Assert.That(summoner.Position, Is.EqualTo(new Point(50, 50)));
            Assert.That(gate.IsDisposed, Is.True);
            Assert.That(map.GetObject(gate.Id), Is.Null);
        }
        finally
        {
            await member.DisposeAsync().ConfigureAwait(false);
            await DisposePlayerAndContextAsync(summoner).ConfigureAwait(false);
        }
    }

    private static GateNpc CreateGate(Player summoner, GameMap map, TimeSpan lifespan)
    {
        var gateDefinition = new MonsterDefinition
        {
            ObjectKind = NpcObjectKind.PassiveNpc,
            Designation = "Kalima Gate",
        };
        var spawnArea = new MonsterSpawnArea
        {
            Direction = Direction.West,
            Quantity = 1,
            MonsterDefinition = gateDefinition,
            SpawnTrigger = SpawnTrigger.ManuallyForEvent,
            X1 = 100,
            X2 = 100,
            Y1 = 100,
            Y2 = 100,
        };
        var targetGate = new ExitGate
        {
            Map = map.Definition,
            X1 = 10,
            X2 = 10,
            Y1 = 10,
            Y2 = 10,
        };

        summoner.Position = new Point(50, 50);
        return new GateNpc(spawnArea, gateDefinition, map, summoner, targetGate, lifespan);
    }

    private static async Task WaitUntilAsync(Func<bool> condition, TimeSpan timeout)
    {
        var deadlineTick = Environment.TickCount64 + (long)timeout.TotalMilliseconds;
        while (!condition() && Environment.TickCount64 < deadlineTick)
        {
            await Task.Delay(25).ConfigureAwait(false);
        }
    }

    private static async ValueTask DisposePlayerAndContextAsync(Player player)
    {
        if (player.CurrentMap is { } map)
        {
            await map.AiScheduler.StopAsync().ConfigureAwait(false);
        }

        await player.DisposeAsync().ConfigureAwait(false);
        (player.GameContext as IDisposable)?.Dispose();
    }
}

// <copyright file="SameBucketAoiTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

/// <summary>
/// Regression tests verifying observer bucket subscriptions stay synchronized on same-bucket moves.
/// </summary>
[TestFixture]
public sealed class SameBucketAoiTests
{
    private const int ChunkSize = 8;
    private const int DefaultInfoRange = 12;

    /// <summary>
    /// Moving from (8,8) to (15,8) stays in bucket (1,1) with ChunkSize 8, but expands InfoRange 12 into column 3.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task SameBucketMoveExpandsObservedColumnWithoutDuplicatePeerEventsAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), ChunkSize);
        var mover = new RecordingObserver(map, new(8, 8), DefaultInfoRange);
        var nearPeer = new RecordingObserver(map, new(9, 8), DefaultInfoRange);
        var edgeTarget = new RecordingObserver(map, new(25, 8), DefaultInfoRange);

        await map.AddAsync(mover).ConfigureAwait(false);
        await map.AddAsync(nearPeer).ConfigureAwait(false);
        await map.AddAsync(edgeTarget).ConfigureAwait(false);

        Assert.That(mover.Visible, Does.Not.Contain(edgeTarget));
        nearPeer.ResetCounters();
        mover.ResetCounters();

        await map.MoveAsync(mover, new(15, 8), mover.MoveLock, MoveType.Teleport).ConfigureAwait(false);

        Assert.That(mover.Visible, Does.Contain(edgeTarget));
        Assert.That(mover.ObservingBuckets.Count, Is.EqualTo(12));
        Assert.That(nearPeer.AddedCalls, Is.Zero, "same-bucket move must not emit redundant peer add");
        Assert.That(nearPeer.RemovedCalls, Is.Zero, "same-bucket move must not emit redundant peer remove");
    }

    /// <summary>
    /// Moving from (16,8) to (23,8) keeps bucket count 12, but shifts columns from 0..3 to 1..4 in leave-before-enter order.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task SameBucketShiftLeavesOldColumnBeforeEnteringNewColumnAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), ChunkSize);
        var mover = new RecordingObserver(map, new(16, 8), DefaultInfoRange);
        var westTarget = new RecordingObserver(map, new(2, 8), DefaultInfoRange);
        var eastTarget = new RecordingObserver(map, new(33, 8), DefaultInfoRange);

        await map.AddAsync(mover).ConfigureAwait(false);
        await map.AddAsync(westTarget).ConfigureAwait(false);
        await map.AddAsync(eastTarget).ConfigureAwait(false);

        Assert.That(mover.Visible, Does.Contain(westTarget));
        Assert.That(mover.Visible, Does.Not.Contain(eastTarget));
        mover.ResetCounters();

        await map.MoveAsync(mover, new(23, 8), mover.MoveLock, MoveType.Teleport).ConfigureAwait(false);

        Assert.That(mover.Visible, Does.Not.Contain(westTarget));
        Assert.That(mover.Visible, Does.Contain(eastTarget));
        Assert.That(mover.EventOrder, Is.EqualTo(new[] { "left", "entered" }));
    }

    /// <summary>
    /// Same-bucket moves whose bucket bounds do not change produce no AoiDelivery batch and no callbacks.
    /// </summary>
    /// <param name="infoRange">The observer info range.</param>
    /// <param name="targetX">The destination X coordinate inside bucket (1,1).</param>
    /// <returns>A task representing the asynchronous test.</returns>
    [TestCase(16, (byte)15)]
    [TestCase(12, (byte)11)]
    public async Task SameBucketMoveWithUnchangedBoundsEmitsNoDeliveryBatchAsync(int infoRange, byte targetX)
    {
        var manager = new BucketAreaOfInterestManager(ChunkSize);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), ChunkSize);
        var mover = new RecordingObserver(map, new(8, 8), infoRange);
        var peer = new RecordingObserver(map, new(25, 8), infoRange);

        await manager.AddObjectAsync(mover).ConfigureAwait(false);
        await manager.AddObjectAsync(peer).ConfigureAwait(false);
        mover.ResetCounters();

        BucketAreaOfInterestManager.Change change;
        lock (manager.Gate)
        {
            change = manager.Commit(mover, new(targetX, 8), MoveType.Teleport, remove: false);
        }

        Assert.That(change.Batch, Is.Null, "unchanged bucket bounds must not allocate an AoiDelivery batch");
        Assert.That(change.Present, Is.True);
        await change.PublishAsync(mover).ConfigureAwait(false);
        Assert.That(mover.EventOrder, Is.Empty);
    }

    /// <summary>
    /// Non-observer entities still take the zero-cost early exit on same-bucket moves.
    /// </summary>
    /// <returns>A task representing the asynchronous test.</returns>
    [Test]
    public async Task NonObserverSameBucketMoveProducesNoBatchAsync()
    {
        var manager = new BucketAreaOfInterestManager(ChunkSize);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), ChunkSize);
        var npc = new NonPlayerCharacter(new(), new(), map) { Position = new(8, 8) };

        await manager.AddObjectAsync(npc).ConfigureAwait(false);

        BucketAreaOfInterestManager.Change change;
        lock (manager.Gate)
        {
            change = manager.Commit(npc, new(15, 8), MoveType.Teleport, remove: false);
        }

        Assert.That(change.Batch, Is.Null);
        Assert.That(change.Present, Is.True);
    }

    /// <summary>
    /// Fixed-seed oracle replay (seed 20261226, 100 players, 500 moves) verifies 0 visibility mismatches.
    /// </summary>
    /// <param name="infoRange">The observer info range to replay.</param>
    /// <returns>A task representing the asynchronous test.</returns>
    [TestCase(12)]
    [TestCase(16)]
    public async Task FixedSeedOracleReplayHasZeroVisibilityMismatchesAsync(int infoRange)
    {
        var random = new Random(20261226);
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), ChunkSize);
        var players = new RecordingObserver[100];

        for (int i = 0; i < players.Length; i++)
        {
            var start = new Point((byte)random.Next(0, 128), (byte)random.Next(0, 128));
            players[i] = new RecordingObserver(map, start, infoRange);
            await map.AddAsync(players[i]).ConfigureAwait(false);
        }

        int mismatches = 0;
        for (int step = 0; step < 500; step++)
        {
            var mover = players[random.Next(players.Length)];
            var target = PickTargetPoint(random, mover.Position, step);
            await map.MoveAsync(mover, target, mover.MoveLock, MoveType.Teleport).ConfigureAwait(false);

            if (!MatchesOracle(mover, players, infoRange))
            {
                mismatches++;
            }
        }

        Assert.That(mismatches, Is.Zero, $"Expected 0 visibility mismatches at InfoRange={infoRange}.");
    }

    private static Point PickTargetPoint(Random random, Point current, int step)
    {
        if (step % 2 == 0)
        {
            int bucketOriginX = (current.X / ChunkSize) * ChunkSize;
            int bucketOriginY = (current.Y / ChunkSize) * ChunkSize;
            byte x = (byte)(bucketOriginX + random.Next(0, ChunkSize));
            byte y = (byte)(bucketOriginY + random.Next(0, ChunkSize));
            return new Point(x, y);
        }

        return new Point((byte)random.Next(0, 128), (byte)random.Next(0, 128));
    }

    private static bool MatchesOracle(RecordingObserver viewer, RecordingObserver[] players, int infoRange)
    {
        const int maxCoord = (0x100 / ChunkSize - 1) * ChunkSize;
        int minX = Math.Max(viewer.Position.X - infoRange, 0) / ChunkSize;
        int maxX = Math.Min(viewer.Position.X + infoRange, maxCoord) / ChunkSize;
        int minY = Math.Max(viewer.Position.Y - infoRange, 0) / ChunkSize;
        int maxY = Math.Min(viewer.Position.Y + infoRange, maxCoord) / ChunkSize;

        int expectedBuckets = (maxX - minX + 1) * (maxY - minY + 1);
        if (viewer.ObservingBuckets.Count != expectedBuckets)
        {
            return false;
        }

        var expectedVisible = new HashSet<ILocateable>(ReferenceEqualityComparer.Instance);
        foreach (var candidate in players)
        {
            if (ReferenceEquals(candidate, viewer))
            {
                continue;
            }

            int bx = candidate.Position.X / ChunkSize;
            int by = candidate.Position.Y / ChunkSize;
            if (bx >= minX && bx <= maxX && by >= minY && by <= maxY)
            {
                expectedVisible.Add(candidate);
            }
        }

        return viewer.Visible.SetEquals(expectedVisible);
    }

    private sealed class RecordingObserver : NonPlayerCharacter, IBucketMapObserver
    {
        public RecordingObserver(GameMap map, Point position, int infoRange)
            : base(new(), new(), map)
        {
            this.Position = position;
            this.InfoRange = infoRange;
        }

        public int InfoRange { get; }

        public IList<Bucket<ILocateable>> ObservingBuckets { get; } = new List<Bucket<ILocateable>>();

        public AsyncLock MoveLock { get; } = new();

        public HashSet<ILocateable> Visible { get; } = new(ReferenceEqualityComparer.Instance);

        public List<string> EventOrder { get; } = new();

        public int AddedCalls { get; private set; }

        public int RemovedCalls { get; private set; }

        public void ResetCounters()
        {
            this.AddedCalls = 0;
            this.RemovedCalls = 0;
            this.EventOrder.Clear();
        }

        public ValueTask LocateableAddedAsync(ILocateable item)
        {
            this.AddedCalls++;
            if (!ReferenceEquals(item, this))
            {
                this.Visible.Add(item);
            }

            this.EventOrder.Add("added");
            return ValueTask.CompletedTask;
        }

        public ValueTask LocateableRemovedAsync(ILocateable item)
        {
            this.RemovedCalls++;
            if (!ReferenceEquals(item, this))
            {
                this.Visible.Remove(item);
            }

            this.EventOrder.Add("removed");
            return ValueTask.CompletedTask;
        }

        public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> oldObjects)
        {
            foreach (var item in oldObjects)
            {
                if (!ReferenceEquals(item, this))
                {
                    this.Visible.Remove(item);
                }
            }

            this.EventOrder.Add("left");
            return ValueTask.CompletedTask;
        }

        public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> newObjects)
        {
            foreach (var item in newObjects)
            {
                if (!ReferenceEquals(item, this))
                {
                    this.Visible.Add(item);
                }
            }

            this.EventOrder.Add("entered");
            return ValueTask.CompletedTask;
        }
    }
}

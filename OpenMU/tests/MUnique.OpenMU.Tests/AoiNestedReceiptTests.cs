// <copyright file="AoiNestedReceiptTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

/// <summary>Verifies that nested adapter callbacks have completed before a map movement returns.</summary>
[TestFixture]
public sealed class AoiNestedReceiptTests
{
    /// <summary>A partially committed nested notice must release its parent even if a later observer throws.</summary>
    /// <returns>The in-process ordered callback and recovery checks.</returns>
    [Test]
    public async Task FailedNestedCommitDrainsAlreadyQueuedRecipientsAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var near = new SpatialLoadBenchmark.Fighter(map, new(8, 8), 8);
        var far = new SpatialLoadBenchmark.Fighter(map, new(96, 96), 8);
        var owner = new ThrowingRange(map) { Position = new(40, 40) };
        var marker = new NonPlayerCharacter(new(), new(), map) { Position = new(8, 8) };
        var received = 0;
        await map.AddAsync(near).ConfigureAwait(false);
        await map.AddAsync(far).ConfigureAwait(false);
        await map.AddAsync(owner).ConfigureAwait(false);
        far.BeforeAdd = item =>
        {
            if (ReferenceEquals(item, owner))
            {
                Interlocked.Increment(ref received);
            }

            return ValueTask.CompletedTask;
        };
        near.BeforeAdd = item => ReferenceEquals(marker, item)
            ? map.MoveAsync(owner, new(96, 96), new(), MoveType.Teleport)
            : ValueTask.CompletedTask;
        owner.FailRange = true;
        var error = Assert.ThrowsAsync<InvalidOperationException>(async () =>
            await map.AddAsync(marker).AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false));
        Assert.That(error!.Message, Is.EqualTo("synthetic range unavailable"));
        Assert.That(received, Is.EqualTo(1));
        owner.FailRange = false;
        await map.MoveAsync(owner, new(40, 40), new(), MoveType.Teleport).AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await map.MoveAsync(owner, new(96, 96), new(), MoveType.Teleport).AsTask().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(received, Is.EqualTo(2), "later notices on the same recipient must drain");
    }

    /// <summary>A real reserved NPC observer lock makes the unpublished reverse edge deterministic.</summary>
    /// <returns>The completion of both ordinary map operations.</returns>
    [Test]
    public async Task MovementWaitsForNestedObserverMutationAsync()
    {
        var map = new GameMap(new GameMapDefinition(), TimeSpan.FromSeconds(5), 8);
        var viewer = new SpatialLoadBenchmark.Fighter(map, new(8, 8), 8);
        var npc = new NonPlayerCharacter(new(), new(), map) { Position = new(96, 96) };
        await map.AddAsync(viewer).ConfigureAwait(false);
        await map.AddAsync(npc).ConfigureAwait(false);
        foreach (var (target, expected) in new[] { (new Point(96, 96), true), (new Point(8, 8), false) })
        {
            Task moved;
            using (await npc.ObserverLock.WriterLockAsync().ConfigureAwait(false))
            {
                moved = map.MoveAsync(viewer, target, viewer.MoveLock, MoveType.Teleport).AsTask();
                Assert.That(moved.IsCompleted, Is.False, "external move did not await the nested adapter");
            }

            await moved.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            Assert.That(npc.Observers.Contains(viewer), Is.EqualTo(expected));
        }
    }

    private sealed class ThrowingRange(GameMap map) : NonPlayerCharacter(new(), new(), map), IBucketMapObserver
    {
        public int InfoRange => this.FailRange ? throw new InvalidOperationException("synthetic range unavailable") : 8;

        public IList<Bucket<ILocateable>> ObservingBuckets { get; } = new List<Bucket<ILocateable>>();

        internal bool FailRange { get; set; }

        public ValueTask LocateableAddedAsync(ILocateable item) => ValueTask.CompletedTask;

        public ValueTask LocateableRemovedAsync(ILocateable item) => ValueTask.CompletedTask;

        public ValueTask NewLocateablesInScopeAsync(IEnumerable<ILocateable> items) => ValueTask.CompletedTask;

        public ValueTask LocateablesOutOfScopeAsync(IEnumerable<ILocateable> items) => ValueTask.CompletedTask;
    }
}

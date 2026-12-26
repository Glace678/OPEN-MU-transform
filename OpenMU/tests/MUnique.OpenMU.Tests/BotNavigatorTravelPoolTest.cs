// <copyright file="BotNavigatorTravelPoolTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.Pathfinding;
using NUnit.Framework;

/// <summary>
/// Tests for <see cref="BotNavigator.FindTravelPathAsync"/> pooling cleanup and cancellation propagation.
/// </summary>
[TestFixture]
public class BotNavigatorTravelPoolTest
{
    /// <summary>
    /// Verifies that returning a travel <see cref="PathFinder"/> to the static pool clears its reference
    /// to the last searched terrain <c>AIgrid</c> so closed maps can be garbage-collected.
    /// </summary>
    [Test]
    public void FindTravelPathAsyncReleasesTerrainGridAfterReturn()
    {
        var permitsBefore = BotNavigator.AvailableTravelPathFinderPermits;
        var gridRef = RunTravelSearchWithTemporaryGrid();

        ForceFullGarbageCollection(gridRef);

        Assert.That(gridRef.IsAlive, Is.False, "Pooled travel pathfinder must release AIgrid on return.");
        Assert.That(BotNavigator.AvailableTravelPathFinderPermits, Is.EqualTo(permitsBefore));
        Assert.That(BotNavigator.PooledTravelPathFinderCount, Is.GreaterThanOrEqualTo(1));
    }

    /// <summary>
    /// Verifies that passing an already-cancelled token throws <see cref="OperationCanceledException"/>
    /// without leaking semaphore permits or pool instances.
    /// </summary>
    [Test]
    public void FindTravelPathAsyncWithPreCancelledTokenThrowsAndPreservesPermits()
    {
        var permitsBefore = BotNavigator.AvailableTravelPathFinderPermits;
        var pooledBefore = BotNavigator.PooledTravelPathFinderCount;
        var aiGrid = CreateWalkableGrid();
        using var cts = new CancellationTokenSource();
        cts.Cancel();

        Assert.CatchAsync<OperationCanceledException>(async () =>
            await BotNavigator.FindTravelPathAsync(
                new Point(1, 1),
                new Point(200, 200),
                aiGrid,
                cts.Token).ConfigureAwait(false));

        Assert.That(BotNavigator.AvailableTravelPathFinderPermits, Is.EqualTo(permitsBefore));
        Assert.That(BotNavigator.PooledTravelPathFinderCount, Is.EqualTo(pooledBefore));
    }

    /// <summary>
    /// Verifies that cancelling a token mid-search terminates the travel search via
    /// <see cref="OperationCanceledException"/>, restores the semaphore permit, and resets the pooled
    /// pathfinder so the temporary terrain grid is released.
    /// </summary>
    [Test]
    public void FindTravelPathAsyncWithMidSearchCancellationThrowsReleasesPermitAndResetsGrid()
    {
        var permitsBefore = BotNavigator.AvailableTravelPathFinderPermits;
        var gridRef = RunMidSearchCancelledTravelWithTemporaryGrid();

        ForceFullGarbageCollection(gridRef);

        Assert.That(gridRef.IsAlive, Is.False, "Cancelled travel search must still reset pooled AIgrid.");
        Assert.That(BotNavigator.AvailableTravelPathFinderPermits, Is.EqualTo(permitsBefore));
        Assert.That(BotNavigator.PooledTravelPathFinderCount, Is.GreaterThanOrEqualTo(1));
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference RunTravelSearchWithTemporaryGrid()
    {
        var aiGrid = CreateWalkableGrid();
        var path = BotNavigator.FindTravelPathAsync(
            new Point(1, 1),
            new Point(200, 200),
            aiGrid,
            CancellationToken.None).AsTask().GetAwaiter().GetResult();

        Assert.That(path, Is.Not.Null.And.Not.Empty);
        return new WeakReference(aiGrid);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference RunMidSearchCancelledTravelWithTemporaryGrid()
    {
        var aiGrid = CreateUnreachableMazeGrid();
        var observedCancellation = false;

        // Repeat with a tight cancel window until cancellation lands during FindPath (not after it returns).
        for (var attempt = 0; attempt < 20 && !observedCancellation; attempt++)
        {
            using var cts = new CancellationTokenSource();
            using var started = new ManualResetEventSlim(false);
            var cancelTask = Task.Run(() =>
            {
                started.Wait();
                Thread.SpinWait(200);
                cts.Cancel();
            });

            try
            {
                started.Set();
                var path = BotNavigator.FindTravelPathAsync(
                    new Point(1, 1),
                    new Point(250, 250),
                    aiGrid,
                    cts.Token).AsTask().GetAwaiter().GetResult();

                // If FindPath finished before Cancel() fired, retry on the next attempt.
                Assert.That(path, Is.Null);
            }
            catch (OperationCanceledException)
            {
                observedCancellation = true;
            }
            finally
            {
                cancelTask.GetAwaiter().GetResult();
            }
        }

        Assert.That(observedCancellation, Is.True, "Expected mid-search cancellation to throw OperationCanceledException.");
        return new WeakReference(aiGrid);
    }

    private static byte[,] CreateWalkableGrid()
    {
        var grid = new byte[256, 256];
        for (var x = 0; x < 256; x++)
        {
            for (var y = 0; y < 256; y++)
            {
                grid[x, y] = 1;
            }
        }

        return grid;
    }

    private static byte[,] CreateUnreachableMazeGrid()
    {
        var grid = CreateWalkableGrid();

        // Seal off the destination behind a solid wall so A* explores toward SearchLimit unless cancelled.
        for (var x = 245; x <= 255; x++)
        {
            grid[x, 245] = 0;
        }

        for (var y = 245; y <= 255; y++)
        {
            grid[245, y] = 0;
        }

        return grid;
    }

    private static void ForceFullGarbageCollection(WeakReference weakRef)
    {
        for (var i = 0; i < 6 && weakRef.IsAlive; i++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
        }
    }
}

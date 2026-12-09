// <copyright file="PathFinderPoolRetentionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.CompilerServices;
using Microsoft.Extensions.ObjectPool;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Pathfinding;

/// <summary>Verifies pooled pathfinders release retained terrain grid references on return.</summary>
[TestFixture]
public sealed class PathFinderPoolRetentionTests
{
    /// <summary>Returning a pathfinder to its pool drops the reference to the closed map terrain grid.</summary>
    [Test]
    public void ReturningPathFinderToPoolReleasesTerrainGridReference()
    {
        var pool = new DefaultObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var weakTerrain = RunSearchAndReturn(pool);

        for (var attempt = 0; attempt < 5 && weakTerrain.TryGetTarget(out _); attempt++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
        }

        Assert.That(weakTerrain.TryGetTarget(out _), Is.False);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference<byte[,]> RunSearchAndReturn(ObjectPool<PathFinder> pool)
    {
        var terrain = new byte[256, 256];
        for (var x = 0; x < 256; x++)
        {
            for (var y = 0; y < 256; y++)
            {
                terrain[x, y] = 1;
            }
        }

        var pathFinder = pool.Get();
        try
        {
            var path = pathFinder.FindPath(new Point(10, 10), new Point(18, 18), terrain, includeSafezone: true);
            Assert.That(path, Is.Not.Null);
            Assert.That(path!.Count, Is.GreaterThan(0));
        }
        finally
        {
            pool.Return(pathFinder);
        }

        return new WeakReference<byte[,]>(terrain);
    }
}

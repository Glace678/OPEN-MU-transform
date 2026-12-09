// <copyright file="PathFinderPoolRetentionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using Microsoft.Extensions.ObjectPool;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Pathfinding;

/// <summary>Verifies pooled pathfinders release retained terrain grid references on return.</summary>
[TestFixture]
public sealed class PathFinderPoolRetentionTests
{
    private static readonly FieldInfo NetworkField =
        typeof(PathFinder).GetField("_network", BindingFlags.Instance | BindingFlags.NonPublic)!;

    private static readonly FieldInfo GridField =
        typeof(BaseGridNetwork).GetField("_grid", BindingFlags.Instance | BindingFlags.NonPublic)!;

    private static readonly FieldInfo GridWidthField =
        typeof(BaseGridNetwork).GetField("_gridWidth", BindingFlags.Instance | BindingFlags.NonPublic)!;

    private static readonly FieldInfo GridHeightField =
        typeof(BaseGridNetwork).GetField("_gridHeight", BindingFlags.Instance | BindingFlags.NonPublic)!;

    /// <summary>Returning a pathfinder to its pool drops the reference to the closed map terrain grid.</summary>
    [Test]
    public void ReturningPathFinderToPoolReleasesTerrainGridReference()
    {
        var pool = new DefaultObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var firstTerrain = CreateOpenTerrain();
        var pathFinder = pool.Get();
        var network = (BaseGridNetwork)NetworkField.GetValue(pathFinder)!;

        var firstPath = pathFinder.FindPath(new Point(10, 10), new Point(18, 18), firstTerrain, includeSafezone: true);
        Assert.That(firstPath, Is.Not.Null);
        Assert.That(firstPath!.Count, Is.GreaterThan(0));
        Assert.That(GridField.GetValue(network), Is.SameAs(firstTerrain));

        pool.Return(pathFinder);
        Assert.That(GridField.GetValue(network), Is.Null);
        Assert.That(GridWidthField.GetValue(network), Is.EqualTo((ushort)0));
        Assert.That(GridHeightField.GetValue(network), Is.EqualTo((ushort)0));

        var reused = pool.Get();
        Assert.That(reused, Is.SameAs(pathFinder));
        var secondTerrain = CreateOpenTerrain();
        var secondPath = reused.FindPath(new Point(4, 4), new Point(12, 12), secondTerrain, includeSafezone: true);
        Assert.That(secondPath, Is.Not.Null);
        Assert.That(secondPath!.Count, Is.GreaterThan(0));
        pool.Return(reused);
        Assert.That(GridField.GetValue(network), Is.Null);
    }

    private static byte[,] CreateOpenTerrain()
    {
        var terrain = new byte[256, 256];
        for (var x = 0; x < 256; x++)
        {
            for (var y = 0; y < 256; y++)
            {
                terrain[x, y] = 1;
            }
        }

        return terrain;
    }
}

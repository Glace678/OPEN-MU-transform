// <copyright file="NodeComparerTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Pathfinding.Tests;

using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Tests the <see cref="NodeComparer"/>.
/// </summary>
[TestFixture]
internal class NodeComparerTest
{
    /// <summary>
    /// Tests if <see cref="NodeComparer.Compare(Node, Node)"/> does return the
    /// correct value when comparing two different nodes with different costs.
    /// </summary>
    [Test]
    public void Compare()
    {
        var node1 = new Node { PredictedTotalCost = 1 };
        var node2 = new Node { PredictedTotalCost = 2 };
        var comparer = new NodeComparer();
        Assert.That(comparer.Compare(node1, node2), Is.Negative);
    }

    /// <summary>
    /// Tests that <see cref="NodeComparer.Compare(Node, Node)"/> does not overflow on wide signed cost differences.
    /// </summary>
    [Test]
    public void Compare_DoesNotOverflowOnSignedExtremes()
    {
        var comparer = new NodeComparer();
        var negativeNode = new Node { PredictedTotalCost = -10 };
        var nearMaxNode = new Node { PredictedTotalCost = 2_147_483_642 };
        var minNode = new Node { PredictedTotalCost = int.MinValue };
        var maxNode = new Node { PredictedTotalCost = int.MaxValue };
        var equalNode = new Node { PredictedTotalCost = -10 };

        Assert.That(comparer.Compare(negativeNode, nearMaxNode), Is.Negative);
        Assert.That(comparer.Compare(nearMaxNode, negativeNode), Is.Positive);
        Assert.That(comparer.Compare(minNode, maxNode), Is.Negative);
        Assert.That(comparer.Compare(maxNode, minNode), Is.Positive);
        Assert.That(comparer.Compare(negativeNode, equalNode), Is.Zero);
    }

    /// <summary>
    /// Tests that <see cref="BinaryMinHeap{T}"/> with <see cref="NodeComparer"/> pops smaller signed costs first.
    /// </summary>
    [Test]
    public void BinaryMinHeap_WithNodeComparer_PopsNegativeCostBeforeNearMaxInt()
    {
        var heap = new BinaryMinHeap<Node>(new NodeComparer());
        heap.Push(new Node { PredictedTotalCost = 2_147_483_642 });
        heap.Push(new Node { PredictedTotalCost = -10 });
        heap.Push(new Node { PredictedTotalCost = int.MaxValue });
        heap.Push(new Node { PredictedTotalCost = int.MinValue });

        Assert.That(heap.Pop().PredictedTotalCost, Is.EqualTo(int.MinValue));
        Assert.That(heap.Pop().PredictedTotalCost, Is.EqualTo(-10));
        Assert.That(heap.Pop().PredictedTotalCost, Is.EqualTo(2_147_483_642));
        Assert.That(heap.Pop().PredictedTotalCost, Is.EqualTo(int.MaxValue));
    }
}
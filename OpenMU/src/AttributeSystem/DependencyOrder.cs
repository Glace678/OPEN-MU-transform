// <copyright file="DependencyOrder.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 提交前按最终边做逆后序，再从上游到下游失效。只在受影响节点同时改边时重试；不持用户锁。
namespace MUnique.OpenMU.AttributeSystem;

internal sealed class DependencyOrder
{
    private readonly Dictionary<ChangeNode, ChangeNode[]?> _edges = new();
    private readonly List<ChangeNode> _reverse = [];

    internal void Invalidate(List<ChangeNode> affected, Action<ChangeNode> discover)
    {
        do
        {
            this._edges.Clear();
            this._reverse.Clear();
            for (var i = 0; i < affected.Count; i++)
            {
                this.Visit(affected[i], discover);
            }

            // A reader may fill caches during this loop. Its result cannot survive the last predecessor's change:
            // every dependent gets a fresh generation only after all of its affected predecessors did.
            for (var i = this._reverse.Count - 1; i >= 0; i--)
            {
                this._reverse[i].Invalidate();
            }
        }
        while (!this.StillCurrent());
    }

    private void Visit(ChangeNode node, Action<ChangeNode> discover)
    {
        if (this._edges.TryGetValue(node, out var known))
        {
            if (known is null)
            {
                throw new InvalidOperationException("Attribute dependencies must form an acyclic graph.");
            }

            return;
        }

        this._edges.Add(node, null);
        discover(node);
        var snapshot = node.Dependents;
        foreach (var child in snapshot)
        {
            this.Visit(child, discover);
        }

        this._edges[node] = snapshot;
        this._reverse.Add(node);
    }

    private bool StillCurrent()
    {
        foreach (var (node, snapshot) in this._edges)
        {
            if (!ReferenceEquals(snapshot, node.Dependents))
            {
                return false;
            }
        }

        return true;
    }
}

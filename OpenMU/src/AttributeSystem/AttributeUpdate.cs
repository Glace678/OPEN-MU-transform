// <copyright file="AttributeUpdate.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 同步批次的三步提交：使所有缓存失效、按真实依赖拉取稳定值、最后通知。观察者不处于锁内。
namespace MUnique.OpenMU.AttributeSystem;

internal sealed class AttributeUpdate : IDisposable
{
    [ThreadStatic]
    private static AttributeUpdate? _current;

    private readonly AttributeUpdate? _parent;
    private readonly PendingGraph _graph;
    private bool _disposed;

    private AttributeUpdate()
    {
        this._parent = _current;
        this._graph = this._parent?._graph ?? new PendingGraph();
        _current = this;
    }

    internal static AttributeUpdate? Current => _current;

    internal static IDisposable Open() => new AttributeUpdate();

    public void Dispose()
    {
        if (this._disposed)
        {
            return;
        }

        if (!ReferenceEquals(this, _current))
        {
            throw new InvalidOperationException("Dispose update scopes on their owning thread, in reverse order.");
        }

        _current = this._parent;
        this._disposed = true;
        if (this._parent is null)
        {
            this._graph.Commit();
        }
    }

    internal void Capture(ChangeNode node) => this._graph.Capture(node);

    private sealed class PendingGraph
    {
        private readonly HashSet<ChangeNode> _seen = new();
        private readonly List<ChangeNode> _affected = [];
        private readonly List<(ChangeNode Node, float Previous)> _observed = [];

        internal void Capture(ChangeNode node)
        {
            if (!this._seen.Add(node))
            {
                return;
            }

            this.Remember(node);
            foreach (var dependent in node.Dependents)
            {
                this.Capture(dependent);
            }
        }

        internal void Commit()
        {
            if (this._affected.Count == 0)
            {
                return;
            }

            new DependencyOrder().Invalidate(this._affected, this.Discover);
            if (this._observed.Count == 0)
            {
                return;
            }

            // Value pulls dirty predecessors before its own aggregate; shared predecessors are cached once.
            // Freeze every decision before a reentrant observer can start a new mutation.
            var changed = new List<ChangeNode>(this._observed.Count);
            foreach (var (node, previous) in this._observed)
            {
                if (!previous.Equals(node.Value))
                {
                    changed.Add(node);
                }
            }

            foreach (var node in changed)
            {
                node.Publish();
            }
        }

        private void Discover(ChangeNode node)
        {
            // A relationship can be attached after an upstream input was first captured.
            if (this._seen.Add(node))
            {
                this.Remember(node);
            }
        }

        private void Remember(ChangeNode node)
        {
            this._affected.Add(node);
            if (node.IsObserved)
            {
                this._observed.Add((node, node.Value));
            }
        }
    }
}

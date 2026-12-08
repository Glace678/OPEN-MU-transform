// <copyright file="AttributeUpdate.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 异步安全批次提交：捕获批次前原像、批内变更即时失效、退出最外层时统一计算与通知观察者。
namespace MUnique.OpenMU.AttributeSystem;

using System.Threading;

internal sealed class AttributeUpdate : IDisposable
{
    private static readonly AsyncLocal<AttributeUpdate?> CurrentScope = new();

    private readonly AttributeUpdate? _parent;
    private readonly PendingGraph _graph;
    private bool _disposed;

    private AttributeUpdate()
    {
        this._parent = CurrentScope.Value;
        this._graph = this._parent?._graph ?? new PendingGraph();
        CurrentScope.Value = this;
    }

    internal static AttributeUpdate? Current => CurrentScope.Value;

    internal static IDisposable Open() => new AttributeUpdate();

    public void Dispose()
    {
        if (this._disposed)
        {
            return;
        }

        if (!ReferenceEquals(this, CurrentScope.Value))
        {
            throw new InvalidOperationException("Dispose update scopes in reverse order.");
        }

        CurrentScope.Value = this._parent;
        this._disposed = true;
        if (this._parent is null)
        {
            this._graph.Commit();
        }
    }

    internal void Capture(ChangeNode node) => this._graph.Capture(node);

    internal void NotifyChanged(ChangeNode node) => this._graph.NotifyChanged(node);

    private sealed class PendingGraph
    {
        private readonly object _sync = new();
        private readonly HashSet<ChangeNode> _seen = new();
        private readonly HashSet<ChangeNode> _scratch = new();
        private readonly List<ChangeNode> _affected = [];
        private readonly List<(ChangeNode Node, float Previous)> _observed = [];

        internal void Capture(ChangeNode node)
        {
            lock (this._sync)
            {
                this.CaptureCore(node);
            }
        }

        internal void NotifyChanged(ChangeNode node)
        {
            lock (this._sync)
            {
                this.CaptureCore(node);
                this._scratch.Clear();
                this.InvalidateCore(node);
            }
        }

        internal void Commit()
        {
            List<ChangeNode>? changed = null;
            lock (this._sync)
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
                changed = new List<ChangeNode>(this._observed.Count);
                foreach (var (node, previous) in this._observed)
                {
                    if (!previous.Equals(node.Value))
                    {
                        changed.Add(node);
                    }
                }
            }

            foreach (var node in changed)
            {
                node.Publish();
            }
        }

        private void CaptureCore(ChangeNode node)
        {
            if (!this._seen.Add(node))
            {
                return;
            }

            this.Remember(node);
            foreach (var dependent in node.Dependents)
            {
                this.CaptureCore(dependent);
            }
        }

        private void InvalidateCore(ChangeNode node)
        {
            if (!this._scratch.Add(node))
            {
                return;
            }

            node.Invalidate();
            foreach (var dependent in node.Dependents)
            {
                this.InvalidateCore(dependent);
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

// <copyright file="ChangeNode.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 内建依赖边与对外事件分开。只在改边时复制；遍历、求值及观察者回调不持有边锁。
namespace MUnique.OpenMU.AttributeSystem;

using System.Runtime.ExceptionServices;
using System.Threading;

internal sealed class ChangeNode(IElement owner, Action? invalidate = null, IElement? forwardedInput = null)
{
    private ChangeNode[] _dependents = [];

    private event EventHandler? Observers;

    internal ChangeNode[] Dependents => Volatile.Read(ref this._dependents);

    internal float Value => owner.Value;

    internal bool IsObserved => this.Observers is not null;

    // A batch synthesizes one event; nested power-up wrappers still identify the underlying producer.
    private IElement StableSender => forwardedInput is IGraphElement source
        ? source.Changes.StableSender
        : forwardedInput ?? owner;

    internal void Observe(EventHandler? handler)
    {
        if (handler is not null)
        {
            // Third-party elements only send an after-change signal. Keep an observed preimage available.
            _ = this.Value;
            this.Observers += handler;
        }
    }

    internal void Ignore(EventHandler? handler) => this.Observers -= handler;

    internal void ClearObservers() => this.Observers = null;

    internal void Connect(IElement input)
    {
        if (input is IGraphElement node)
        {
            node.Changes.AddDependent(this);
            return;
        }

        input.ValueChanged += this.InputChanged;
    }

    internal void Disconnect(IElement input)
    {
        if (input is IGraphElement node)
        {
            node.Changes.RemoveDependent(this);
            return;
        }

        input.ValueChanged -= this.InputChanged;
    }

    internal void Prepare() => AttributeUpdate.Current?.Capture(this);

    internal void Changed() => this.Propagate(owner, EventArgs.Empty);

    internal void Invalidate() => invalidate?.Invoke();

    internal void Publish() => this.Observers?.Invoke(this.StableSender, EventArgs.Empty);

    private void InputChanged(object? sender, EventArgs args) => this.Propagate(sender, args);

    private void Propagate(object? sender, EventArgs args)
    {
        if (AttributeUpdate.Current is { } update)
        {
            update.Capture(this);
            return;
        }

        this.Invalidate();
        if (forwardedInput is null)
        {
            sender = owner;
            args = EventArgs.Empty;
        }

        ExceptionDispatchInfo? observerFailure = null;
        foreach (var dependent in this.Dependents)
        {
            try
            {
                dependent.Propagate(sender, args);
            }
            catch (Exception exception)
            {
                // A callback cannot prevent the remaining cached branches from receiving this change.
                observerFailure ??= ExceptionDispatchInfo.Capture(exception);
            }
        }

        if (this.IsObserved)
        {
            try
            {
                _ = this.Value;
                this.Observers?.Invoke(sender, args);
            }
            catch (Exception exception)
            {
                observerFailure ??= ExceptionDispatchInfo.Capture(exception);
            }
        }

        // Preserve the existing failure signal and its original stack, after graph consistency is restored.
        observerFailure?.Throw();
    }

    private void AddDependent(ChangeNode dependent)
    {
        lock (this)
        {
            Volatile.Write(ref this._dependents, [.. this._dependents, dependent]);
        }
    }

    private void RemoveDependent(ChangeNode dependent)
    {
        lock (this)
        {
            var edges = this._dependents;
            var index = Array.LastIndexOf(edges, dependent);
            if (index >= 0)
            {
                Volatile.Write(ref this._dependents, SnapshotArray.Without(edges, index));
            }
        }
    }
}

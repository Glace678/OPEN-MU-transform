// <copyright file="SimpleElement.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 保留单元素的原始浮点阈值；先记录批次前值，再发布变更。
namespace MUnique.OpenMU.AttributeSystem;

/// <summary>
/// A simple element with a variable value.
/// </summary>
public class SimpleElement : IElement, IGraphElement
{
    private volatile float _value;
    private volatile AggregateType _aggregateType;

    /// <summary>
    /// Initializes a new instance of the <see cref="SimpleElement"/> class.
    /// </summary>
    public SimpleElement()
    {
        this.Changes = new ChangeNode(this, this.InvalidateCache);
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="SimpleElement"/> class.
    /// </summary>
    /// <param name="value">The value.</param>
    /// <param name="aggregateType">Type of the aggregate.</param>
    public SimpleElement(float value, AggregateType aggregateType)
        : this()
    {
        this._value = value;
        this._aggregateType = aggregateType;
    }

    /// <inheritdoc/>
    public event EventHandler? ValueChanged
    {
        add => this.Changes.Observe(value);
        remove => this.Changes.Ignore(value);
    }

    ChangeNode IGraphElement.Changes => this.Changes;

    internal ChangeNode Changes { get; }

    internal virtual void InvalidateCache()
    {
        // Only relationships cache a calculation.
    }

    /// <inheritdoc/>
    public virtual float Value
    {
        get => this._value;

        set
        {
            if (Math.Abs(this._value - value) > 0.00001f)
            {
                this.Changes.Prepare();
                this._value = value;
                this.RaiseValueChanged();
            }
        }
    }

    /// <inheritdoc/>
    public AggregateType AggregateType
    {
        get => this._aggregateType;

        set
        {
            if (this._aggregateType != value)
            {
                this.Changes.Prepare();
                this._aggregateType = value;
                this.RaiseValueChanged();
            }
        }
    }

    /// <inheritdoc/>
    public override string ToString()
    {
        return $"{this.Value} ({this.AggregateType})";
    }

    /// <summary>
    /// Raises the value changed event.
    /// </summary>
    protected void RaiseValueChanged()
    {
        this.Changes.Changed();
    }
}
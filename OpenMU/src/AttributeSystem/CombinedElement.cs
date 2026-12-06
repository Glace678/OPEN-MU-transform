// <copyright file="CombinedElement.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 两个加数共享同一条对外通知路径，便于批量装备变化穿过此组合节点。
namespace MUnique.OpenMU.AttributeSystem;

/// <summary>
/// An element which combines two elements into one.
/// </summary>
public class CombinedElement : IElement, IGraphElement
{
    private readonly IElement _element1;
    private readonly IElement _element2;

    /// <summary>
    /// Initializes a new instance of the <see cref="CombinedElement"/> class.
    /// </summary>
    /// <param name="element1">The first element.</param>
    /// <param name="element2">The second element.</param>
    /// <exception cref="ArgumentException">The aggregate type of both elements need to match.</exception>
    public CombinedElement(IElement element1, IElement element2)
    {
        if (element1.AggregateType != element2.AggregateType)
        {
            throw new ArgumentException(
                $"The aggregate types must match: {element1.AggregateType} vs {element2.AggregateType}.");
        }

        this._element1 = element1;
        this._element2 = element2;
        this.Changes = new ChangeNode(this);
        this.Changes.Connect(element1);
        this.Changes.Connect(element2);
    }

    /// <inheritdoc />
    public event EventHandler? ValueChanged
    {
        add => this.Changes.Observe(value);
        remove => this.Changes.Ignore(value);
    }

    ChangeNode IGraphElement.Changes => this.Changes;

    private ChangeNode Changes { get; }

    /// <inheritdoc />
    public float Value => this._element1.Value + this._element2.Value;

    /// <inheritdoc />
    public AggregateType AggregateType => this._element1.AggregateType;

    /// <inheritdoc/>
    public override string ToString()
    {
        return $"{this.Value} ({this.AggregateType})";
    }
}
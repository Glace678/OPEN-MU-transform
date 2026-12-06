// <copyright file="ComposableAttribute.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 元素排列通过写时复制发布，订阅和用户回调不持结构锁。缓存只接受未被并发失效的计算。
namespace MUnique.OpenMU.AttributeSystem;

using System.Threading;

/// <summary>An attribute composed of ordered base, multiplier, final and maximum contributions.</summary>
public class ComposableAttribute : BaseAttribute, IComposableAttribute, IAttributeCalculation
{
    private readonly object _elementLock = new();
    private readonly FloatCache _cache = new();
    private readonly float? _maximumValue;
    private ElementSnapshot _elements = ElementSnapshot.Initial;

    /// <summary>Initializes a composed attribute with an optional inner cap.</summary>
    /// <param name="definition">The identity and outer cap.</param>
    /// <param name="aggregateType">How this value contributes when nested in a parent.</param>
    /// <param name="maximumValue">The optional cap applied before the definition cap.</param>
    public ComposableAttribute(
        AttributeDefinition definition,
        AggregateType aggregateType = AggregateType.AddRaw,
        float? maximumValue = null)
        : base(definition, aggregateType)
    {
        this._maximumValue = maximumValue;
    }

    /// <inheritdoc/>
    public IEnumerable<IElement> Elements => Volatile.Read(ref this._elements);

    /// <inheritdoc/>
    public override float Value => this._cache.Read(this);

    /// <inheritdoc/>
    public IComposableAttribute AddElement(IElement element)
    {
        ArgumentNullException.ThrowIfNull(element);
        this.Changes.Prepare();
        this.Changes.Connect(element);
        lock (this._elementLock)
        {
            var updated = new ElementSnapshot([.. this._elements.Values, element]);
            Volatile.Write(ref this._elements, updated);
        }

        this.RaiseValueChanged();
        return this;
    }

    /// <inheritdoc/>
    public void RemoveElement(IElement element)
    {
        this.Changes.Prepare();
        IElement removed;
        while (true)
        {
            var snapshot = Volatile.Read(ref this._elements);
            var index = Array.IndexOf(snapshot.Values, element);
            if (index < 0)
            {
                return;
            }

            if (this.TryRemove(snapshot, index))
            {
                removed = snapshot.Values[index];
                break;
            }
        }

        this.Changes.Disconnect(removed);
        this.RaiseValueChanged();
    }

    float IAttributeCalculation.Calculate()
    {
        var elements = Volatile.Read(ref this._elements).Values;
        if (elements.Length == 0)
        {
            return 0;
        }

        var sum = new AttributeAggregate();
        foreach (var element in elements)
        {
            sum.Include(element.AggregateType, element.Value);
        }

        return sum.Finish(this._maximumValue, this.Definition.MaximumValue);
    }

    internal override void InvalidateCache() => this._cache.Invalidate();

    private bool TryRemove(ElementSnapshot expected, int index)
    {
        // Array.IndexOf may dispatch a third-party Equals; run it outside the lock and revalidate the snapshot.
        lock (this._elementLock)
        {
            if (!ReferenceEquals(expected, this._elements))
            {
                return false;
            }

            var updated = new ElementSnapshot(SnapshotArray.Without(expected.Values, index));
            Volatile.Write(ref this._elements, updated);
            return true;
        }
    }
}

// <copyright file="PowerUpWrapper.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 装备包装器把真实依赖接到统一变化图；释放时先从角色卸载，再断开输入。
namespace MUnique.OpenMU.GameLogic.Attributes;

using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;

/// <summary>
/// A wrapper class which adapts power ups to <see cref="IElement"/> instances.
/// </summary>
public sealed class PowerUpWrapper : IElement, IDisposable, IGraphElement
{
    private readonly IElement _element;

    private readonly AggregateType? _aggregateType;

    private readonly bool _ownsElement;

    private ComposableAttribute? _parentAttribute;

    /// <summary>
    /// Initializes a new instance of the <see cref="PowerUpWrapper"/> class.
    /// </summary>
    /// <param name="element">The element.</param>
    /// <param name="targetAttribute">The target attribute.</param>
    /// <param name="attributeHolder">The attribute holder.</param>
    /// <param name="aggregateType">The aggregate type that should override the <paramref name="element"/>'s.</param>
    public PowerUpWrapper(IElement element, AttributeDefinition targetAttribute, AttributeSystem attributeHolder,
        AggregateType? aggregateType = null)
        : this(element, targetAttribute, attributeHolder, aggregateType, ownsElement: false)
    {
    }

    private PowerUpWrapper(IElement element, AttributeDefinition targetAttribute, AttributeSystem attributeHolder,
        AggregateType? aggregateType, bool ownsElement)
    {
        this._parentAttribute = attributeHolder.GetComposableAttribute(targetAttribute);
        if (this._parentAttribute is null)
        {
            throw new ArgumentException(
                $"Target attribute [{targetAttribute}] is not composable", nameof(targetAttribute));
        }

        this._element = element;
        this._aggregateType = aggregateType;
        this._ownsElement = ownsElement;
        this.Changes = new ChangeNode(this, forwardedInput: element);
        this.Changes.Connect(element);
        this._parentAttribute.AddElement(this);
    }

    /// <inheritdoc/>
    public event EventHandler? ValueChanged
    {
        add => this.Changes.Observe(value);
        remove => this.Changes.Ignore(value);
    }

    ChangeNode IGraphElement.Changes => this.Changes;

    private ChangeNode Changes { get; }

    /// <inheritdoc/>
    public float Value => this._element.Value;

    /// <inheritdoc/>
    public AggregateType AggregateType => this._aggregateType ?? this._element.AggregateType;

    /// <summary>
    /// Creates elements by a <see cref="PowerUpDefinition"/>.
    /// </summary>
    /// <param name="powerUpDef">The power up definition.</param>
    /// <param name="attributeHolder">The attribute holder.</param>
    /// <param name="aggregateType">Optional override of the power-up definition's aggregate type.</param>
    /// <returns>The elements which represent the power-up.</returns>
    public static IEnumerable<PowerUpWrapper> CreateByPowerUpDefinition(PowerUpDefinition powerUpDef,
        AttributeSystem attributeHolder, AggregateType? aggregateType = null)
    {
        if (powerUpDef.Boost?.ConstantValue != null)
        {
            yield return new PowerUpWrapper(
                powerUpDef.Boost.ConstantValue,
                GetTarget(powerUpDef),
                attributeHolder,
                aggregateType);
        }

        if (powerUpDef.Boost?.RelatedValues != null)
        {
            foreach (var relationship in powerUpDef.Boost.RelatedValues)
            {
                var aggregType = powerUpDef.Boost?.ConstantValue?.AggregateType ?? AggregateType.AddRaw;
                var target = GetTarget(powerUpDef);
                var relatedElement = attributeHolder.CreateRelatedAttribute(relationship, attributeHolder, aggregType);
                PowerUpWrapper wrapper;
                try
                {
                    wrapper = new PowerUpWrapper(
                        relatedElement,
                        target,
                        attributeHolder,
                        aggregateType,
                        ownsElement: true);
                }
                catch
                {
                    (relatedElement as IDisposable)?.Dispose();
                    throw;
                }

                yield return wrapper;
            }
        }
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        var parent = Interlocked.Exchange(ref this._parentAttribute, null);
        if (parent is null)
        {
            return;
        }

        parent.RemoveElement(this);
        this.Changes.ClearObservers();
        this.Changes.Disconnect(this._element);
        if (this._ownsElement && this._element is IDisposable disposable)
        {
            disposable.Dispose();
        }
    }

    /// <inheritdoc/>
    public override string? ToString()
    {
        var suffix = this._aggregateType is { } aggregate ? $"->({aggregate})" : string.Empty;
        return $"{this._parentAttribute?.Definition.Designation}: {this._element}{suffix}";
    }

    private static AttributeDefinition GetTarget(PowerUpDefinition definition)
        => definition.TargetAttribute ?? throw Error.NotInitializedProperty(
            definition, nameof(definition.TargetAttribute));
}

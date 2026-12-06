// <copyright file="AttributeSystem.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 战斗读路径只读取槽位与已发布值。结构写与回调分开；批量装配先收集变化，再向观察者派发。
namespace MUnique.OpenMU.AttributeSystem;

using System.Collections;
using System.Runtime.CompilerServices;

/// <summary>
/// The attribute system which holds all attributes of a character.
/// </summary>
public class AttributeSystem : IAttributeSystem, IEnumerable<IAttribute>
{
    private readonly AttributeTable _table = new();

    /// <summary>
    /// Initializes a new instance of the <see cref="AttributeSystem" /> class.
    /// </summary>
    /// <param name="statAttributes">Writable stats stored without wrapping.</param>
    /// <param name="baseAttributes">Starting values for composable attributes.</param>
    /// <param name="attributeRelationships">Directed relationships between attributes.</param>
    public AttributeSystem(IEnumerable<IAttribute> statAttributes, IEnumerable<IAttribute> baseAttributes,
        IEnumerable<AttributeRelationship> attributeRelationships)
    {
        foreach (var statAttribute in statAttributes)
        {
            this._table.Add(statAttribute);
        }

        using var update = this.BeginUpdate();
        foreach (var baseAttribute in baseAttributes)
        {
            this.AddElement(baseAttribute, baseAttribute.Definition);
        }

        foreach (var combination in attributeRelationships)
        {
            this.AddAttributeRelationship(combination);
        }
    }

    /// <inheritdoc/>
    public float this[AttributeDefinition? attributeDefinition]
    {
        get => this.GetValueOfAttribute(attributeDefinition);

        set => this.SetStatAttribute(attributeDefinition, value);
    }

    /// <inheritdoc/>
    public IDisposable BeginUpdate() => AttributeUpdate.Open();

    /// <inheritdoc/>
    public void AddAttributeRelationship(AttributeRelationship relationship, IAttributeSystem sourceAttributeHolder,
        AggregateType aggregateType)
    {
        if (this.GetOrCreateAttribute(relationship.GetTargetAttribute()) is IComposableAttribute targetAttribute)
        {
            var relatedElement = this.CreateRelatedAttribute(relationship, sourceAttributeHolder, aggregateType);
            targetAttribute.AddElement(relatedElement);
        }
    }

    /// <summary>
    /// Creates the related attribute.
    /// </summary>
    /// <param name="relationship">The relationship.</param>
    /// <param name="sourceAttributeHolder">The source system, possibly another character.</param>
    /// <param name="aggregateType">Type of the aggregate.</param>
    /// <returns>
    /// The newly created relationship element.
    /// </returns>
    public IElement CreateRelatedAttribute(AttributeRelationship relationship, IAttributeSystem sourceAttributeHolder,
        AggregateType aggregateType)
    {
        var input = sourceAttributeHolder.GetOrCreateAttribute(relationship.GetInputAttribute());
        var operand = relationship.GetOperandElement(sourceAttributeHolder);
        return AttributeRelationshipElement.FromSingleInput(input, operand, relationship.InputOperator, aggregateType);
    }

    /// <summary>
    /// Sets the stat attribute, if the <paramref name="attributeDefinition"/> is a stat attribute.
    /// </summary>
    /// <param name="attributeDefinition">The attribute definition.</param>
    /// <param name="newValue">The new value.</param>
    /// <returns>The success.</returns>
    public bool SetStatAttribute(AttributeDefinition? attributeDefinition, float newValue)
    {
        if (this._table.Find(attributeDefinition) is StatAttribute statAttribute)
        {
            statAttribute.Value = newValue;

            return true;
        }

        return false;
    }

    /// <summary>
    /// Gets the composable attribute.
    /// </summary>
    /// <param name="attributeDefinition">The attribute definition.</param>
    /// <returns>The composable attribute.</returns>
    public ComposableAttribute? GetComposableAttribute(AttributeDefinition attributeDefinition)
    {
        return this.GetOrCreateAttribute(attributeDefinition) as ComposableAttribute;
    }

    /// <inheritdoc/>
    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    public float GetValueOfAttribute(AttributeDefinition? attributeDefinition)
    {
        var attribute = this._table.Find(attributeDefinition);
        if (attribute is null)
        {
            return 0;
        }

        var value = attribute.Value;
        var definition = (attribute as BaseAttribute)?.Definition ?? attributeDefinition;
        return definition!.LimitLookup(value);
    }

    /// <inheritdoc/>
    public void AddElement(IElement element, AttributeDefinition targetAttribute)
    {
        var target = this.GetOrCreateAttribute(targetAttribute);
        AsComposable(target, targetAttribute).AddElement(element);
    }

    /// <inheritdoc/>
    public void RemoveElement(IElement element, AttributeDefinition targetAttribute)
    {
        ArgumentNullException.ThrowIfNull(targetAttribute);
        if (this._table.Find(targetAttribute) is { } target)
        {
            AsComposable(target, targetAttribute).RemoveElement(element);
        }
    }

    /// <inheritdoc/>
    public override string ToString()
    {
        var snapshot = this._table.Snapshot();
        var stringBuilder = new StringBuilder();
        stringBuilder.AppendLine("Stat Attributes:");
        foreach (var statAttribute in snapshot.OfType<StatAttribute>())
        {
            stringBuilder.AppendLine($"  {statAttribute.Definition}: {statAttribute.Value}");
        }

        stringBuilder.AppendLine("Others:");
        foreach (var attribute in snapshot.OfType<IComposableAttribute>())
        {
            stringBuilder.AppendLine($"  {attribute.Definition}: {attribute.Value}");
        }

        return stringBuilder.ToString();
    }

    /// <inheritdoc />
    public IEnumerator<IAttribute> GetEnumerator()
    {
        return ((IEnumerable<IAttribute>)this._table.Snapshot()).GetEnumerator();
    }

    /// <inheritdoc />
    IEnumerator IEnumerable.GetEnumerator()
    {
        return this.GetEnumerator();
    }

    /// <summary>
    /// Gets or creates the element with the specified attribute.
    /// </summary>
    /// <param name="attributeDefinition">The attribute definition.</param>
    /// <returns>The element of the attribute.</returns>
    public IElement GetOrCreateAttribute(AttributeDefinition attributeDefinition)
    {
        var target = this._table.GetOrCreate(attributeDefinition, out var created);
        if (created)
        {
            this.OnAttributeAdded(target);
        }

        return target;
    }

    /// <summary>
    /// Called when an attribute was added to the system after the initial construction.
    /// </summary>
    /// <param name="attribute">The attribute.</param>
    protected virtual void OnAttributeAdded(IAttribute attribute)
    {
        // can be overwritten.
    }

    /// <summary>
    /// Called when an attribute was removed from the system.
    /// </summary>
    /// <param name="attribute">The attribute.</param>
    protected virtual void OnAttributeRemoved(IAttribute attribute)
    {
        // can be overwritten.
    }

    /// <summary>
    /// Adds the attribute relationship.
    /// </summary>
    /// <param name="combination">The combination.</param>
    private void AddAttributeRelationship(AttributeRelationship combination)
    {
        this.AddAttributeRelationship(combination, this, combination.AggregateType);
    }

    private static IComposableAttribute AsComposable(IElement target, AttributeDefinition definition)
    {
        return target as IComposableAttribute
            ?? throw new ArgumentException($"Attribute {definition} is not a composable attribute.");
    }
}

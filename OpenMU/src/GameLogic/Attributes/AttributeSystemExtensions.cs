// <copyright file="AttributeSystemExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 道具与光环按原顺序装配关系；整个多关系挂载共享一个同步批次。
namespace MUnique.OpenMU.GameLogic.Attributes;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Extensions for <see cref="IAttributeSystem"/>s.
/// </summary>
public static class AttributeSystemExtensions
{
    /// <summary>
    /// Gets the attribute for a dummy attribute to be used internally for durations.
    /// </summary>
    private static AttributeDefinition DurationDummy { get; } = new(new Guid("23D069C3-24D8-4277-8FDC-D82F0AF64037"),
        "Duration Dummy", "A dummy attribute to be used internally for durations.");

    /// <summary>
    /// Gets the attribute for a dummy attribute to be used internally for chances.
    /// </summary>
    private static AttributeDefinition ChanceDummy { get; } = new(new Guid("E6B9E6A5-5800-40EA-80B7-14C2C06392A6"),
        "Chance Dummy", "A dummy attribute to be used internally for chances.");

    /// <summary>
    /// Creates a new element on this attribute system with the specified power up value.
    /// </summary>
    /// <param name="attributeSystem">The attribute system.</param>
    /// <param name="powerUpDefinition">The power up definition.</param>
    /// <returns>The added element.</returns>
    public static IElement CreateDurationElement(
        this IAttributeSystem attributeSystem, PowerUpDefinitionValue powerUpDefinition)
    {
        return attributeSystem.CreateElement(powerUpDefinition, DurationDummy);
    }

    /// <summary>
    /// Creates a new element on this attribute system with the specified power up value.
    /// </summary>
    /// <param name="attributeSystem">The attribute system.</param>
    /// <param name="powerUpDefinition">The power up definition.</param>
    /// <returns>The added element.</returns>
    public static IElement CreateChanceElement(
        this IAttributeSystem attributeSystem, PowerUpDefinitionValue powerUpDefinition)
    {
        return attributeSystem.CreateElement(powerUpDefinition, ChanceDummy);
    }

    /// <summary>
    /// Creates a new element on this attribute system with the specified power up value.
    /// </summary>
    /// <param name="attributeSystem">The attribute system.</param>
    /// <param name="powerUpDefinition">The power up definition.</param>
    /// <returns>The added element.</returns>
    public static IElement CreateElement(this IAttributeSystem attributeSystem, PowerUpDefinition powerUpDefinition)
    {
        var value = powerUpDefinition.Boost
            ?? throw Error.NotInitializedProperty(powerUpDefinition, nameof(powerUpDefinition.Boost));
        var targetDefinition = powerUpDefinition.TargetAttribute ?? throw Error.NotInitializedProperty(
            powerUpDefinition, nameof(powerUpDefinition.TargetAttribute));
        return attributeSystem.CreateElement(value, targetDefinition);
    }

    /// <summary>
    /// Creates a new element on this attribute system with the specified power up value.
    /// </summary>
    /// <param name="attributeSystem">The attribute system.</param>
    /// <param name="value">The value.</param>
    /// <param name="targetDefinition">The attribute.</param>
    /// <returns>The added element.</returns>
    public static IElement CreateElement(this IAttributeSystem attributeSystem, PowerUpDefinitionValue value,
        AttributeDefinition targetDefinition)
    {
        var relations = value.RelatedValues;
        var result = value.ConstantValue;
        if (relations?.Any() ?? false)
        {
            var aggregateType = result?.AggregateType ?? AggregateType.AddRaw;
            var composed = new ComposableAttribute(targetDefinition, aggregateType, value.MaximumValue);
            using var update = attributeSystem.BeginUpdate();
            foreach (var relation in relations)
            {
                var definition = relation.InputAttribute ?? throw new InvalidOperationException(
                    $"InputAttribute value not set for AttributeRelationship {relation.GetId()}.");
                var input = attributeSystem.GetOrCreateAttribute(definition);
                var operand = relation.GetOperandElement(attributeSystem);
                var related = AttributeRelationshipElement.FromSingleInput(
                    input, operand, relation.InputOperator, aggregateType);
                composed.AddElement(related);
            }

            if (result is not null)
            {
                composed.AddElement(result);
            }

            return composed;
        }

        if (result is null)
        {
            throw new ArgumentException(
                $"The passed {nameof(PowerUpDefinitionValue)} doesn't have a constant value or related values.",
                nameof(value));
        }

        return result;
    }

    /// <summary>
    /// Evaluates the aggregated value of a <see cref="PowerUpDefinition"/> without subscribing to the attribute graph.
    /// </summary>
    /// <param name="attributeSystem">The attribute system.</param>
    /// <param name="powerUpDefinition">The power up definition.</param>
    /// <returns>The evaluated value.</returns>
    public static float EvaluateValue(this IAttributeSystem attributeSystem, PowerUpDefinition powerUpDefinition)
    {
        var value = powerUpDefinition.Boost
            ?? throw Error.NotInitializedProperty(powerUpDefinition, nameof(powerUpDefinition.Boost));
        var targetDefinition = powerUpDefinition.TargetAttribute ?? throw Error.NotInitializedProperty(
            powerUpDefinition, nameof(powerUpDefinition.TargetAttribute));
        return attributeSystem.EvaluateValue(value, targetDefinition);
    }

    /// <summary>
    /// Evaluates the aggregated value of a <see cref="PowerUpDefinitionValue"/> without subscribing to the attribute graph.
    /// </summary>
    /// <param name="attributeSystem">The attribute system.</param>
    /// <param name="value">The power up definition value.</param>
    /// <param name="targetDefinition">The optional target attribute definition whose maximum cap is applied.</param>
    /// <returns>The evaluated value.</returns>
    public static float EvaluateValue(
        this IAttributeSystem attributeSystem,
        PowerUpDefinitionValue value,
        AttributeDefinition? targetDefinition = null)
    {
        var relations = value.RelatedValues;
        var result = value.ConstantValue;
        if (relations is { Count: > 0 })
        {
            var aggregateType = result?.AggregateType ?? AggregateType.AddRaw;
            var sum = new AttributeAggregate();
            if (relations is IList<AttributeRelationship> list)
            {
                for (var i = 0; i < list.Count; i++)
                {
                    IncludeRelation(attributeSystem, list[i], aggregateType, ref sum);
                }
            }
            else
            {
                foreach (var relation in relations)
                {
                    IncludeRelation(attributeSystem, relation, aggregateType, ref sum);
                }
            }

            if (result is not null)
            {
                sum.Include(result.AggregateType, result.Value);
            }

            return sum.Finish(value.MaximumValue, targetDefinition?.MaximumValue);
        }

        if (result is null)
        {
            throw new ArgumentException(
                $"The passed {nameof(PowerUpDefinitionValue)} doesn't have a constant value or related values.",
                nameof(value));
        }

        return result.Value;
    }

    private static void IncludeRelation(
        IAttributeSystem attributeSystem,
        AttributeRelationship relation,
        AggregateType aggregateType,
        ref AttributeAggregate sum)
    {
        var definition = relation.InputAttribute ?? throw new InvalidOperationException(
            $"InputAttribute value not set for AttributeRelationship {relation.GetId()}.");
        var inputSum = (float)(0d + attributeSystem.GetValueOfAttribute(definition));
        var operand = relation.OperandAttribute is { } operandAttribute
            ? attributeSystem.GetValueOfAttribute(operandAttribute)
            : relation.InputOperand;
        var relatedValue = AttributeRelationshipElement.ApplyOperator(inputSum, operand, relation.InputOperator);
        sum.Include(aggregateType, relatedValue);
    }
}
// <copyright file="IAttributeSystem.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 默认实现只扩展同步批次入口；现有自定义属性系统无需新增方法就可继续使用。
namespace MUnique.OpenMU.AttributeSystem;

/// <summary>
/// An attribute system which holds all attributes of a game object.
/// </summary>
public interface IAttributeSystem
{
    /// <summary>
    /// Gets or sets the value with the specified attribute definition.
    /// </summary>
    /// <param name="attributeDefinition">The attribute definition.</param>
    /// <returns>The value of the specified attribute.</returns>
    float this[AttributeDefinition attributeDefinition] { get; set; }

    /// <summary>
    /// Coalesces built-in dependency and observer updates on this thread, including cross-character edges.
    /// Dispose nested scopes in reverse order, before awaiting. This is not isolation from other writers.
    /// Read derived values after disposal; raw stat assignments take effect immediately.
    /// </summary>
    /// <returns>The synchronous, thread-affine update scope.</returns>
    IDisposable BeginUpdate() => AttributeUpdate.Open();

    /// <summary>
    /// Gets the value of the attribute.
    /// </summary>
    /// <param name="attributeDefinition">The attribute definition.</param>
    /// <returns>The value of the attribute.</returns>
    float GetValueOfAttribute(AttributeDefinition attributeDefinition);

    /// <summary>
    /// Adds the element.
    /// </summary>
    /// <param name="element">The element.</param>
    /// <param name="targetAttribute">The target attribute.</param>
    void AddElement(IElement element, AttributeDefinition targetAttribute);

    /// <summary>
    /// Removes the element.
    /// </summary>
    /// <param name="element">The element.</param>
    /// <param name="targetAttribute">The target attribute.</param>
    void RemoveElement(IElement element, AttributeDefinition targetAttribute);

    /// <summary>
    /// Adds the attribute relationship.
    /// </summary>
    /// <param name="relationship">The relationship.</param>
    /// <param name="sourceAttributeHolder">The source system, possibly another character.</param>
    /// <param name="aggregateType">Type of the aggregate.</param>
    void AddAttributeRelationship(
        AttributeRelationship relationship,
        IAttributeSystem sourceAttributeHolder,
        AggregateType aggregateType);

    /// <summary>
    /// Gets or creates the element with the specified attribute.
    /// </summary>
    /// <param name="attributeDefinition">The attribute definition.</param>
    /// <returns>The element of the attribute.</returns>
    IElement GetOrCreateAttribute(AttributeDefinition attributeDefinition);
}
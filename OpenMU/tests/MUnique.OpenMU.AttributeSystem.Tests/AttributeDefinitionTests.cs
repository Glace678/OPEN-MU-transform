// <copyright file="AttributeDefinitionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.AttributeSystem.Tests;

/// <summary>
/// Tests for the <see cref="AttributeDefinition"/>.
/// </summary>
[TestFixture]
public class AttributeDefinitionTests
{
    /// <summary>Checks concurrent readers across the dense boundary using separate definitions of each GUID.</summary>
    [Test]
    public void SparseRegisteredValuesRemainVisibleThroughEquivalentDefinitions()
    {
        var values = Enumerable.Range(0, 1700)
            .Select(i => new AttributeDefinition(new Guid(i, 17, 991, new byte[8]), $"large{i}", string.Empty))
            .ToArray();
        var table = new AttributeSystem([], [], []);
        foreach (var (definition, index) in values.Select((definition, index) => (definition, index)))
        {
            table.AddElement(new SimpleElement(index + 1, AggregateType.AddRaw), definition);
        }

        var actual = new float[values.Length];
        Parallel.For(0, values.Length, i =>
        {
            var alias = new AttributeDefinition(values[i].Id, string.Empty, string.Empty);
            actual[i] = table[alias];
        });
        Assert.That(actual, Is.EqualTo(Enumerable.Range(1, values.Length).Select(i => (float)i)));
    }

    /// <summary>Tests if different instances with the same id are treated as being equal.</summary>
    [Test]
    public void Equality()
    {
        var attributeId = new Guid("86A31E67-8696-43C5-A9FE-CA85E1E07017");
        var definition1 = new AttributeDefinition(attributeId, "foo", "bar");
        var definition2 = new AttributeDefinition(attributeId, "test", "123");
        Assert.That(definition1 == definition2, Is.True);
        Assert.That(definition1, Is.EqualTo(definition2));
        Assert.That(definition1.GetHashCode(), Is.EqualTo(definition2.GetHashCode()));
    }
}
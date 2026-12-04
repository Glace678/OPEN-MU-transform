// <copyright file="PowerUpDefinitionDisplayTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;

/// <summary>
/// Covers the diagnostic text for configured power ups.
/// </summary>
[TestFixture]
internal class PowerUpDefinitionDisplayTests
{
    /// <summary>
    /// A constant debuff keeps its sign when there is no attribute formula.
    /// </summary>
    /// <param name="constant">The configured constant.</param>
    /// <param name="expected">The expected display string.</param>
    [TestCase(-50f, "-50 Defense rate")]
    [TestCase(-20f, "-20 Defense rate")]
    [TestCase(0f, "0 Defense rate")]
    [TestCase(12.5f, "12.5 Defense rate")]
    public void ShowsSignedConstantValue(float constant, string expected)
    {
        var definition = new PowerUpDefinition
        {
            TargetAttribute = new AttributeDefinition { Designation = "Defense rate" },
            Boost = new TestBoost(constant),
        };

        Assert.That(definition.ToString(), Is.EqualTo(expected));
    }

    /// <summary>
    /// An existing formula remains the displayed summary when a negative constant is also configured.
    /// </summary>
    [Test]
    public void PreservesRelatedAttributeSummary()
    {
        var target = new AttributeDefinition { Designation = "Defense rate" };
        var source = new AttributeDefinition { Designation = "Energy" };
        var boost = new TestBoost(-20);
        boost.RelatedValues.Add(new AttributeRelationship(target, 2, source));
        var definition = new PowerUpDefinition { TargetAttribute = target, Boost = boost };

        Assert.That(definition.ToString(), Is.EqualTo("Energy*2 Defense rate"));
    }

    private sealed class TestBoost : PowerUpDefinitionValue
    {
        public TestBoost(float constant)
        {
            this.ConstantValue = new SimpleElement(constant, AggregateType.AddFinal);
            this.RelatedValues = [];
        }
    }
}

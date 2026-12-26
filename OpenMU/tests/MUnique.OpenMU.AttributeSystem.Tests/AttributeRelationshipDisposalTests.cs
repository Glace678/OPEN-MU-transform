// <copyright file="AttributeRelationshipDisposalTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.AttributeSystem.Tests;

/// <summary>
/// Regression tests verifying <see cref="AttributeRelationshipElement.Dispose"/> detaches all graph edges cleanly.
/// </summary>
[TestFixture]
public class AttributeRelationshipDisposalTests
{
    /// <summary>
    /// Verifies that disposing a single-input relationship disconnects its input, operand, and observers idempotently.
    /// </summary>
    [Test]
    public void SingleInputDisposeIsIdempotentAndClearsEdgesAndObservers()
    {
        var input = new SimpleElement(10f, AggregateType.AddRaw);
        var operand = new SimpleElement(2f, AggregateType.AddRaw);
        var relationship = AttributeRelationshipElement.FromSingleInput(input, operand, InputOperator.Multiply);

        var observerCalls = 0;
        relationship.ValueChanged += (_, _) => observerCalls++;

        Assert.That(input.Changes.Dependents.Length, Is.EqualTo(1));
        Assert.That(operand.Changes.Dependents.Length, Is.EqualTo(1));
        Assert.That(relationship.Changes.IsObserved, Is.True);
        Assert.That(relationship.Value, Is.EqualTo(20f));

        relationship.Dispose();
        relationship.Dispose();

        Assert.That(input.Changes.Dependents.Length, Is.EqualTo(0));
        Assert.That(operand.Changes.Dependents.Length, Is.EqualTo(0));
        Assert.That(relationship.Changes.IsObserved, Is.False);

        input.Value = 50f;
        operand.Value = 5f;
        Assert.That(observerCalls, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that disposing a multi-input relationship disconnects every input and the operand.
    /// </summary>
    [Test]
    public void ManyInputsDisposeDisconnectsAllInputsAndOperand()
    {
        var inputA = new SimpleElement(3f, AggregateType.AddRaw);
        var inputB = new SimpleElement(4f, AggregateType.AddRaw);
        var operand = new SimpleElement(5f, AggregateType.AddRaw);
        var relationship = new AttributeRelationshipElement([inputA, inputB, inputA], operand, InputOperator.Add);

        Assert.That(inputA.Changes.Dependents.Length, Is.EqualTo(2));
        Assert.That(inputB.Changes.Dependents.Length, Is.EqualTo(1));
        Assert.That(operand.Changes.Dependents.Length, Is.EqualTo(1));

        relationship.Dispose();
        relationship.Dispose();

        Assert.That(inputA.Changes.Dependents.Length, Is.EqualTo(0));
        Assert.That(inputB.Changes.Dependents.Length, Is.EqualTo(0));
        Assert.That(operand.Changes.Dependents.Length, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that replacing <see cref="AttributeRelationshipElement.InputOperand"/> before disposal disconnects the
    /// latest operand, and setting it after disposal does not re-attach to the graph.
    /// </summary>
    [Test]
    public void InputOperandReplacementBeforeAndAfterDisposeLeavesNoDependents()
    {
        var input = new SimpleElement(10f, AggregateType.AddRaw);
        var operandA = new SimpleElement(2f, AggregateType.AddRaw);
        var operandB = new SimpleElement(3f, AggregateType.AddRaw);
        var operandC = new SimpleElement(4f, AggregateType.AddRaw);

        var relationship = AttributeRelationshipElement.FromSingleInput(input, operandA, InputOperator.Multiply);
        relationship.InputOperand = operandB;

        Assert.That(operandA.Changes.Dependents.Length, Is.EqualTo(0));
        Assert.That(operandB.Changes.Dependents.Length, Is.EqualTo(1));

        relationship.Dispose();
        Assert.That(input.Changes.Dependents.Length, Is.EqualTo(0));
        Assert.That(operandB.Changes.Dependents.Length, Is.EqualTo(0));

        relationship.InputOperand = operandC;
        Assert.That(operandC.Changes.Dependents.Length, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies zero dependent growth across 1,000 deterministic create/dispose cycles while preserving live siblings.
    /// </summary>
    [Test]
    public void ThousandCreateDisposeCyclesKeepDependentCountAtBaseline()
    {
        var rng = new Random(20260404);
        var input = new SimpleElement(100f, AggregateType.AddRaw);
        var operand = new SimpleElement(0.5f, AggregateType.AddRaw);
        using var liveSibling = AttributeRelationshipElement.FromSingleInput(input, operand, InputOperator.Multiply);

        var baselineInputDependents = input.Changes.Dependents.Length;
        var baselineOperandDependents = operand.Changes.Dependents.Length;

        for (var cycle = 0; cycle < 1000; cycle++)
        {
            var op = (InputOperator)(rng.Next(0, 6));
            var transient = AttributeRelationshipElement.FromSingleInput(input, operand, op);
            _ = transient.Value;
            transient.Dispose();
        }

        Assert.That(input.Changes.Dependents.Length, Is.EqualTo(baselineInputDependents));
        Assert.That(operand.Changes.Dependents.Length, Is.EqualTo(baselineOperandDependents));

        input.Value = 200f;
        Assert.That(liveSibling.Value, Is.EqualTo(100f));
    }
}

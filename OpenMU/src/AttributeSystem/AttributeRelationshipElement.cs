// <copyright file="AttributeRelationshipElement.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 关系只保存必要的输入。单输入不建数组，多输入按旧版 LINQ 规则用 double 顺序累加后回转 float。
namespace MUnique.OpenMU.AttributeSystem;

using System.Threading;

/// <summary>Applies an operator to an ordered input sum and one operand.</summary>
public class AttributeRelationshipElement : SimpleElement, IAttributeCalculation
{
    private readonly FloatCache _cache = new();
    private readonly IElement? _singleInput;
    private readonly IElement[]? _manyInputs;
    private IElement _inputOperand;
    private volatile InputOperator _inputOperator;

    /// <summary>Copies the caller's sequence once and subscribes to each input.</summary>
    /// <param name="inputElements">Inputs in the order used by the original floating-point sum.</param>
    /// <param name="inputOperand">The right operand, or the base for reversed exponentiation.</param>
    /// <param name="inputOperator">The relation operation.</param>
    public AttributeRelationshipElement(
        IEnumerable<IElement> inputElements,
        IElement inputOperand,
        InputOperator inputOperator)
    {
        ArgumentNullException.ThrowIfNull(inputOperand);
        this._manyInputs = inputElements.ToArray();
        this._inputOperand = inputOperand;
        this._inputOperator = inputOperator;
        foreach (var input in this._manyInputs)
        {
            this.Changes.Connect(input);
        }

        this.Changes.Connect(inputOperand);
    }

    private AttributeRelationshipElement(
        IElement input, IElement operand, InputOperator operation, AggregateType aggregate)
        : base(0, aggregate)
    {
        ArgumentNullException.ThrowIfNull(input);
        ArgumentNullException.ThrowIfNull(operand);
        this._singleInput = input;
        this._inputOperand = operand;
        this._inputOperator = operation;
        this.Changes.Connect(input);
        this.Changes.Connect(operand);
    }

    /// <summary>Gets the inputs in their original order.</summary>
    public IEnumerable<IElement> InputElements
    {
        get
        {
            if (this._singleInput is { } input)
            {
                yield return input;
                yield break;
            }

            foreach (var element in this._manyInputs!)
            {
                yield return element;
            }
        }
    }

    /// <summary>Gets or replaces the operand, detaching the previous dependency.</summary>
    public IElement InputOperand
    {
        get => Volatile.Read(ref this._inputOperand);
        set
        {
            ArgumentNullException.ThrowIfNull(value);
            if (ReferenceEquals(this.InputOperand, value))
            {
                return;
            }

            this.Changes.Prepare();
            this.Changes.Connect(value);
            var previous = Interlocked.Exchange(ref this._inputOperand, value);
            this.Changes.Disconnect(previous);
            this.RaiseValueChanged();
        }
    }

    /// <summary>Gets or sets the combination operator.</summary>
    public InputOperator InputOperator
    {
        get => this._inputOperator;
        set
        {
            if (this._inputOperator != value)
            {
                this.Changes.Prepare();
                this._inputOperator = value;
                this.RaiseValueChanged();
            }
        }
    }

    /// <inheritdoc/>
    public override float Value => this._cache.Read(this);

    /// <summary>Creates the common one-input relationship without allocating a temporary collection.</summary>
    /// <param name="input">The source value.</param>
    /// <param name="operand">The constant or another live attribute.</param>
    /// <param name="operation">The operator between input and operand.</param>
    /// <param name="aggregateType">How the result contributes to its target.</param>
    /// <returns>The connected edge.</returns>
    public static AttributeRelationshipElement FromSingleInput(
        IElement input,
        IElement operand,
        InputOperator operation,
        AggregateType aggregateType = AggregateType.AddRaw)
        => new(input, operand, operation, aggregateType);

    float IAttributeCalculation.Calculate()
    {
        var operation = this.InputOperator;
        if (operation == InputOperator.ExponentiateByAttribute)
        {
            return (float)Math.Pow(this.InputOperand.Value, this.SumInputs());
        }

        var sum = this.SumInputs();
        var operand = this.InputOperand.Value;
        return operation switch
        {
            InputOperator.Multiply => sum * operand,
            InputOperator.Add => sum + operand,
            InputOperator.Exponentiate => (float)Math.Pow(sum, operand),
            InputOperator.Maximum => Math.Max(sum, operand),
            InputOperator.Minimum => Math.Min(sum, operand),
            _ => throw new InvalidOperationException($"Input operator {operation} unknown"),
        };
    }

    internal override void InvalidateCache() => this._cache.Invalidate();

    private float SumInputs()
    {
        if (this._singleInput is { } single)
        {
            return (float)(0d + single.Value);
        }

        double sum = 0;
        foreach (var input in this._manyInputs!)
        {
            sum += input.Value;
        }

        return (float)sum;
    }
}

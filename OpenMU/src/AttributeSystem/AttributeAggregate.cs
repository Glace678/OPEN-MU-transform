// <copyright file="AttributeAggregate.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 保持 IEEE-754 的原插入顺序。每个元素取值一次；非有限项按其类别的原中性规则处理。
namespace MUnique.OpenMU.AttributeSystem;

internal struct AttributeAggregate()
{
    private float _raw;
    private float _multiplier = 1;
    private float _final;
    private float _maximum;
    private bool _hasMaximum;
    private bool _hasNonMultiplier;

    internal void Include(AggregateType type, float value)
    {
        if (!float.IsFinite(value))
        {
            this._hasNonMultiplier |= type is AggregateType.AddRaw or AggregateType.AddFinal or AggregateType.Maximum;
            return;
        }

        this._hasNonMultiplier |= type != AggregateType.Multiplicate;
        switch (type)
        {
            case AggregateType.AddRaw:
                this._raw += value;
                break;
            case AggregateType.Multiplicate:
                this._multiplier *= value;
                break;
            case AggregateType.AddFinal:
                this._final += value;
                break;
            case AggregateType.Maximum:
                this.IncludeMaximum(value);
                break;
        }
    }

    internal readonly float Finish(float? innerCap, float? definitionCap)
    {
        var raw = this._raw;
        if (this._hasMaximum)
        {
            raw += this._maximum;
        }

        if (!this._hasNonMultiplier)
        {
            raw = 1;
        }

        var result = (raw * this._multiplier) + this._final;
        if (innerCap is { } inner)
        {
            result = Math.Min(inner, result);
        }

        return definitionCap is { } outer ? Math.Min(outer, result) : result;
    }

    private void IncludeMaximum(float value)
    {
        if (!this._hasMaximum || value > this._maximum)
        {
            this._maximum = value;
            this._hasMaximum = true;
        }
    }
}

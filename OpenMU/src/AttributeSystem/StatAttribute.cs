// <copyright file="StatAttribute.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 可加点属性的每次读写发布一个完整 float；精度阈值及配置上限仍沿用原规则。
namespace MUnique.OpenMU.AttributeSystem;

/// <summary>
/// An attribute which represents an increasable stat attribute (e.g. by level-up points).
/// </summary>
public class StatAttribute : BaseStatAttribute
{
    private volatile float _statValue;

    /// <summary>
    /// Initializes a new instance of the <see cref="StatAttribute"/> class.
    /// </summary>
    public StatAttribute()
        : base(null!, AggregateType.AddRaw)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="StatAttribute"/> class.
    /// </summary>
    /// <param name="definition">The definition.</param>
    /// <param name="baseValue">The base value.</param>
    public StatAttribute(AttributeDefinition definition, float baseValue)
        : base(definition, AggregateType.AddRaw)
    {
        this._statValue = baseValue;
    }

    /// <summary>
    /// Gets or sets the value.
    /// </summary>
    /// <value>
    /// The value.
    /// </value>
    public new virtual float Value
    {
        get => this.ValueGetter;

        set
        {
            if (Math.Abs(this._statValue - value) > 1e-6f)
            {
                this.Changes.Prepare();
                this._statValue = value;
                this.RaiseValueChanged();
            }
        }
    }

    /// <inheritdoc/>
    protected override float ValueGetter
    {
        get
        {
            var value = this._statValue;
            var definition = this.Definition;
            return definition is null ? value : definition.LimitStat(value);
        }
    }
}
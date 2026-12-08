// <copyright file="MonsterAttributeHolder.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 先查实例增益及玩法限额，再读同模板共享的数值快照。无实例增益的普通怪物不碰写锁。
namespace MUnique.OpenMU.GameLogic.Attributes;

using System.Collections.Concurrent;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.NPC;

/// <summary>
/// The attribute system for monsters, which is considering monster definitions.
/// </summary>
public class MonsterAttributeHolder : IAttributeSystem
{
    private static readonly IDictionary<AttributeDefinition, Func<AttackableNpcBase, float>> StatMapping =
        new Dictionary<AttributeDefinition, Func<AttackableNpcBase, float>>
        {
            { Stats.CurrentHealth, m => m.Health },
            {
                Stats.DefensePvm,
                m => m.Attributes.GetValueOfAttribute(Stats.DefenseBase)
                    * (1 + ((m as Monster)?.SummonedBy?.Attributes?[Stats.SummonedMonsterDefenseIncrease] ?? 0))
            },
            {
                Stats.DefensePvp,
                m => m.Attributes.GetValueOfAttribute(Stats.DefenseBase)
                    * (1 + ((m as Monster)?.SummonedBy?.Attributes?[Stats.SummonedMonsterDefenseIncrease] ?? 0))
            },
            { Stats.DamageReceiveDecrement, _ => 1.0f },
            { Stats.AttackDamageIncrease, _ => 1.0f },
            { Stats.MovementSpeedFactor, _ => 1.0f },
            { Stats.ShieldBypassChance, _ => 1.0f },
            { Stats.DefenseDecrement, m => 1.0f - m.Attributes.GetValueOfAttribute(Stats.InnovationDefDecrement) },
        };

    private static readonly IDictionary<AttributeDefinition, Action<AttackableNpcBase, float>> SetterMapping =
        new Dictionary<AttributeDefinition, Action<AttackableNpcBase, float>>
        {
            { Stats.CurrentHealth, (m, v) => m.Health = (int)v },
        };

    private static readonly ConcurrentDictionary<MonsterDefinition, MonsterStatValues> MonsterStatAttributesCache =
        new();

    private readonly AttackableNpcBase _monster;

    private readonly object _attributesLock = new();

    private volatile MonsterStatValues _statAttributes;

    /// <summary>
    /// Attribute dictionary of a monster instance.
    /// Most monster instances don't have additional attributes, so we just instantiate one if needed.
    /// </summary>
    private volatile IDictionary<AttributeDefinition, IComposableAttribute>? _attributes;

    private HashSet<AttributeDefinition>? _pinnedAttributes;

    /// <summary>
    /// Initializes a new instance of the <see cref="MonsterAttributeHolder"/> class.
    /// </summary>
    /// <param name="monster">The monster.</param>
    public MonsterAttributeHolder(AttackableNpcBase monster)
    {
        this._monster = monster;
        this._statAttributes = MonsterStatAttributesCache.GetOrAdd(monster.Definition, static def => new(def));
    }

    /// <inheritdoc/>
    public float this[AttributeDefinition attributeDefinition]
    {
        get => this.GetValueOfAttribute(attributeDefinition);

        set
        {
            if (SetterMapping.TryGetValue(attributeDefinition, out var setAction))
            {
                setAction(this._monster, value);
            }
        }
    }

    /// <inheritdoc/>
    public float GetValueOfAttribute(AttributeDefinition attributeDefinition)
    {
        if (this._attributes is not null && this.FindOverride(attributeDefinition) is { } attribute)
        {
            return attribute.Value;
        }

        return this.GetBaseValue(attributeDefinition);
    }

    /// <inheritdoc/>
    public void AddElement(IElement element, AttributeDefinition targetAttribute)
    {
        ArgumentNullException.ThrowIfNull(element);
        ArgumentNullException.ThrowIfNull(targetAttribute);
        IComposableAttribute attribute;
        lock (this._attributesLock)
        {
            var attributeDictionary = this.GetAttributeDictionary();
            if (!attributeDictionary.TryGetValue(targetAttribute, out var existing))
            {
                existing = this.CreateOverrideAttribute(targetAttribute, element.AggregateType);
                attributeDictionary.Add(targetAttribute, existing);
            }

            attribute = existing;
        }

        attribute.AddElement(element);
    }

    /// <inheritdoc/>
    public void RemoveElement(IElement element, AttributeDefinition targetAttribute)
    {
        IComposableAttribute? target = null;
        lock (this._attributesLock)
        {
            if (this._attributes is { } attributes && attributes.TryGetValue(targetAttribute, out var attribute))
            {
                target = attribute;
            }
        }

        if (target is null)
        {
            return;
        }

        target.RemoveElement(element);
        lock (this._attributesLock)
        {
            if (this._attributes is not { } attributes || !attributes.TryGetValue(targetAttribute, out var current))
            {
                return;
            }

            var isPinned = this._pinnedAttributes?.Contains(targetAttribute) == true;
            if (!isPinned && !current.Elements.Skip(1).Any())
            {
                attributes.Remove(targetAttribute);
            }

            if (attributes.Count == 0)
            {
                this._attributes = null;
            }
        }
    }

    /// <inheritdoc/>
    public void AddAttributeRelationship(
        AttributeRelationship combination,
        IAttributeSystem sourceAttributeHolder,
        AggregateType aggregateType)
    {
        ArgumentNullException.ThrowIfNull(combination);
        ArgumentNullException.ThrowIfNull(sourceAttributeHolder);
        var targetAttribute = combination.TargetAttribute
            ?? throw Error.NotInitializedProperty(combination, nameof(combination.TargetAttribute));
        var inputAttribute = combination.InputAttribute
            ?? throw Error.NotInitializedProperty(combination, nameof(combination.InputAttribute));
        var inputElement = sourceAttributeHolder.GetOrCreateAttribute(inputAttribute);
        IElement operandElement = combination.OperandAttribute is { } operandAttribute
            ? sourceAttributeHolder.GetOrCreateAttribute(operandAttribute)
            : new SimpleElement { Value = combination.InputOperand };
        var relationship = AttributeRelationshipElement.FromSingleInput(
            inputElement,
            operandElement,
            combination.InputOperator,
            aggregateType);
        this.AddElement(relationship, targetAttribute);
    }

    /// <inheritdoc />
    public IElement GetOrCreateAttribute(AttributeDefinition attributeDefinition)
    {
        ArgumentNullException.ThrowIfNull(attributeDefinition);
        lock (this._attributesLock)
        {
            var attributeDictionary = this.GetAttributeDictionary();
            if (!attributeDictionary.TryGetValue(attributeDefinition, out var attribute))
            {
                attribute = this.CreateOverrideAttribute(attributeDefinition, AggregateType.AddRaw);
                attributeDictionary.Add(attributeDefinition, attribute);
            }

            (this._pinnedAttributes ??= new()).Add(attributeDefinition);
            return attribute;
        }
    }

    /// <summary>
    /// Reloads the stat attributes from the (possibly changed) <see cref="MonsterDefinition"/>,
    /// so that configuration changes take effect on the running game server.
    /// </summary>
    public void ApplyChanges()
    {
        // When many instances of the same monster are spawned, all of them get notified about the
        // same change. The first one rebuilds the shared cache; the others just adopt the new one.
        if (MonsterStatAttributesCache.TryGetValue(this._monster.Definition, out var cached)
            && !ReferenceEquals(cached, this._statAttributes))
        {
            this._statAttributes = cached;
            return;
        }

        var statAttributes = new MonsterStatValues(this._monster.Definition);
        MonsterStatAttributesCache[this._monster.Definition] = statAttributes;
        this._statAttributes = statAttributes;
    }

    private float GetBaseValue(AttributeDefinition attributeDefinition)
    {
        if (this._monster is Monster monster)
        {
            if (monster.StarterBudget is { } starter
                && starter.TryGetAttribute(attributeDefinition, out var starterValue))
            {
                return starterValue;
            }

            if (monster.FinaleBudget is { } finale
                && finale.TryGetAttribute(attributeDefinition, out var finaleValue))
            {
                return finaleValue;
            }

            if (monster.WorldBudget is { } world
                && world.TryGetAttribute(attributeDefinition, out var worldValue))
            {
                return worldValue;
            }

            if (monster.EventBudget is { } eventBudget
                && eventBudget.TryGetAttribute(attributeDefinition, out var eventValue))
            {
                return eventValue;
            }
        }

        if (this._statAttributes.TryGet(attributeDefinition, out var value))
        {
            return value;
        }

        if (StatMapping.TryGetValue(attributeDefinition, out var mappingFunction))
        {
            return mappingFunction(this._monster);
        }

        return 0;
    }

    private ComposableAttribute CreateOverrideAttribute(
        AttributeDefinition targetAttribute,
        AggregateType initialAggregateType)
    {
        var attribute = new ComposableAttribute(targetAttribute);
        var baseValue = this.GetBaseValue(targetAttribute);
        var defaultValue = initialAggregateType == AggregateType.Multiplicate ? 1f : 0f;
        var effectiveBase = Math.Abs(baseValue) < 0.01f ? defaultValue : baseValue;
        attribute.AddElement(new SimpleElement { Value = effectiveBase });
        return attribute;
    }

    private IComposableAttribute? FindOverride(AttributeDefinition definition)
    {
        lock (this._attributesLock)
        {
            return this._attributes is { } attributes && attributes.TryGetValue(definition, out var attribute)
                ? attribute
                : null;
        }
    }

    private IDictionary<AttributeDefinition, IComposableAttribute> GetAttributeDictionary()
    {
        // Only called by a writer holding _attributesLock.
        return this._attributes ??= new Dictionary<AttributeDefinition, IComposableAttribute>();
    }
}

// <copyright file="MonsterAttributeHolder.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 先查实例增益及玩法限额，再读同模板共享的数值快照。无实例增益的普通怪物不碰写锁。
namespace MUnique.OpenMU.GameLogic.Attributes;

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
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
            { Stats.DefensePvm, ReadDefense },
            { Stats.DefensePvp, ReadDefense },
            { Stats.DamageReceiveDecrement, m => 1.0f },
            { Stats.AttackDamageIncrease, m => 1.0f },
            { Stats.MovementSpeedFactor, m => 1.0f },
            { Stats.ShieldBypassChance, m => 1.0f },
            { Stats.DefenseDecrement, m => 1.0f - m.Attributes.GetValueOfAttribute(Stats.InnovationDefDecrement) },
        };

    private static readonly IDictionary<AttributeDefinition, Action<AttackableNpcBase, float>> SetterMapping =
        new Dictionary<AttributeDefinition, Action<AttackableNpcBase, float>>
        {
            { Stats.CurrentHealth, (m, v) => m.Health = (int)v },
        };

    private static readonly ConditionalWeakTable<MonsterDefinition, SharedTemplate> MonsterStatAttributesCache = new();

    private readonly AttackableNpcBase _monster;

    private readonly SharedTemplate _sharedTemplate;

    private readonly object _attributesLock = new();

    private volatile MonsterStatValues _statAttributes;

    /// <summary>
    /// Attribute dictionary of a monster instance.
    /// Most monster instances don't have additional attributes, so we just instantiate one if needed.
    /// </summary>
    private volatile ConcurrentDictionary<AttributeDefinition, IComposableAttribute>? _attributes;

    /// <summary>
    /// Initializes a new instance of the <see cref="MonsterAttributeHolder"/> class.
    /// </summary>
    /// <param name="monster">The monster.</param>
    public MonsterAttributeHolder(AttackableNpcBase monster)
    {
        this._monster = monster;
        this._sharedTemplate = MonsterStatAttributesCache.GetValue(monster.Definition, static def => new(def));
        this._statAttributes = this._sharedTemplate.Current;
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
        // Even buffed monsters normally read a template value. Only an actual override needs
        // the writer lock; evaluate its mutable composable value before releasing that lock.
        if (this._attributes is { } overrides && overrides.ContainsKey(attributeDefinition)
            && this.TryReadOverride(attributeDefinition, out var overrideValue))
        {
            return overrideValue;
        }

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

    /// <inheritdoc/>
    public void AddElement(IElement element, AttributeDefinition targetAttribute)
    {
        lock (this._attributesLock)
        {
            var attributeDictionary = this.GetAttributeDictionary();
            if (!attributeDictionary.TryGetValue(targetAttribute, out var attribute))
            {
                attribute = new ComposableAttribute(targetAttribute);
                var attrValue = this.GetValueOfAttribute(targetAttribute);
                var nullValue = element.AggregateType == AggregateType.Multiplicate ? 1 : 0;
                attrValue = Math.Abs(attrValue) < 0.01f ? nullValue : attrValue;
                attribute.AddElement(new SimpleElement { Value = attrValue });
                attributeDictionary[targetAttribute] = attribute;
            }

            attribute.AddElement(element);
        }
    }

    /// <inheritdoc/>
    public void RemoveElement(IElement element, AttributeDefinition targetAttribute)
    {
        lock (this._attributesLock)
        {
            if (this._attributes is not { } attributes)
            {
                return;
            }

            if (attributes.TryGetValue(targetAttribute, out var attribute))
            {
                attribute.RemoveElement(element);
                if (!attribute.Elements.Skip(1).Any())
                {
                    attributes.TryRemove(targetAttribute, out _);
                }
            }

            if (attributes.IsEmpty)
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
        throw new NotImplementedException();
    }

    /// <inheritdoc />
    public IElement GetOrCreateAttribute(AttributeDefinition attributeDefinition)
    {
        throw new NotImplementedException();
    }

    /// <summary>
    /// Reloads the stat attributes from the (possibly changed) <see cref="MonsterDefinition"/>,
    /// so that configuration changes take effect on the running game server.
    /// </summary>
    public void ApplyChanges()
    {
        // When many instances of the same monster are spawned, all of them get notified about the
        // same change. The first one rebuilds the shared cache; the others just adopt the new one.
        this._statAttributes = this._sharedTemplate.Refresh(this._monster.Definition, this._statAttributes);
    }

    private static float ReadDefense(AttackableNpcBase monster)
    {
        var defense = monster.Attributes.GetValueOfAttribute(Stats.DefenseBase);
        var increase = (monster as Monster)?.SummonedBy?.Attributes?[Stats.SummonedMonsterDefenseIncrease] ?? 0;
        return defense * (1 + increase);
    }

    private bool TryReadOverride(AttributeDefinition definition, out float value)
    {
        lock (this._attributesLock)
        {
            if (this._attributes is { } attributes && attributes.TryGetValue(definition, out var attribute))
            {
                value = attribute.Value;
                return true;
            }

            value = 0;
            return false;
        }
    }

    private ConcurrentDictionary<AttributeDefinition, IComposableAttribute> GetAttributeDictionary()
        => this._attributes ??= new();

    private sealed class SharedTemplate(MonsterDefinition definition)
    {
        private volatile MonsterStatValues _current = new(definition);

        internal MonsterStatValues Current => this._current;

        internal MonsterStatValues Refresh(MonsterDefinition source, MonsterStatValues previous)
        {
            lock (this)
            {
                if (ReferenceEquals(previous, this._current))
                {
                    this._current = new MonsterStatValues(source);
                }

                return this._current;
            }
        }
    }
}

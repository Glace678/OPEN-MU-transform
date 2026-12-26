// <copyright file="PowerUpLifecycleAndRegenerationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;

/// <summary>
/// Regression tests verifying bounded attribute graph dependents across repeated equip/unequip and Heal cycles.
/// </summary>
[TestFixture]
public class PowerUpLifecycleAndRegenerationTests
{
    /// <summary>
    /// Verifies zero dependent growth across 1,000 deterministic equip/unequip cycles using
    /// <see cref="PowerUpWrapper.CreateByPowerUpDefinition"/>.
    /// </summary>
    [Test]
    public async ValueTask ThousandEquipUnequipCyclesHaveZeroDependentGrowthAsync()
    {
        var rng = new Random(20260404);
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var attributes = player.Attributes!;
        var energyElement = attributes.GetOrCreateAttribute(Stats.TotalEnergy);
        var levelElement = attributes.GetOrCreateAttribute(Stats.Level);
        var baselineEnergyDependents = GetDependentCount(energyElement);
        var baselineLevelDependents = GetDependentCount(levelElement);
        var baselineDamage = attributes[Stats.MaximumPhysBaseDmg];

        for (var cycle = 0; cycle < 1000; cycle++)
        {
            var factor = 0.05f + (rng.Next(1, 5) * 0.025f);
            var constant = rng.Next(1, 20);
            var powerUpDef = CreateRelatedPowerUp(
                Stats.MaximumPhysBaseDmg,
                constant,
                new AttributeRelationship(Stats.MaximumPhysBaseDmg, factor, Stats.TotalEnergy),
                new AttributeRelationship(Stats.MaximumPhysBaseDmg, 0.5f, Stats.Level));

            var wrappers = PowerUpWrapper.CreateByPowerUpDefinition(powerUpDef, attributes).ToList();
            Assert.That(GetDependentCount(energyElement), Is.EqualTo(baselineEnergyDependents + 1));
            Assert.That(GetDependentCount(levelElement), Is.EqualTo(baselineLevelDependents + 1));
            Assert.That(attributes[Stats.MaximumPhysBaseDmg], Is.GreaterThan(baselineDamage));

            foreach (var wrapper in wrappers)
            {
                wrapper.Dispose();
            }
        }

        Assert.That(GetDependentCount(energyElement), Is.EqualTo(baselineEnergyDependents));
        Assert.That(GetDependentCount(levelElement), Is.EqualTo(baselineLevelDependents));
        Assert.That(attributes[Stats.MaximumPhysBaseDmg], Is.EqualTo(baselineDamage));
    }

    /// <summary>
    /// Verifies that <see cref="PowerUpWrapper.Dispose"/> does not dispose externally owned elements or shared
    /// constant elements.
    /// </summary>
    [Test]
    public async ValueTask PowerUpWrapperDoesNotDisposeExternallyOwnedOrSharedElementsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var attributes = player.Attributes!;
        var externalElement = new TrackingDisposableElement(15f, AggregateType.AddRaw);

        var wrapper = new PowerUpWrapper(externalElement, Stats.MaximumPhysBaseDmg, attributes);
        Assert.That(wrapper.Value, Is.EqualTo(15f));
        wrapper.Dispose();

        Assert.That(externalElement.DisposeCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies zero dependent growth on <see cref="Stats.TotalEnergy"/> across 1,000 Heal casts via
    /// <see cref="AttackableExtensions.ApplyRegenerationAsync"/>, with exact heal amount parity.
    /// </summary>
    [Test]
    public async ValueTask ThousandHealCastsHaveZeroDependentGrowthAndExactHealAmountAsync()
    {
        var rng = new Random(20260404);
        var caster = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var target = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);

        caster.Attributes![Stats.BaseEnergy] = 300f;
        target.Attributes![Stats.MaximumHealth] = 10000f;
        var energyElement = caster.Attributes.GetOrCreateAttribute(Stats.TotalEnergy);
        var baselineEnergyDependents = GetDependentCount(energyElement);

        var healPowerUp = CreateRelatedPowerUp(
            Stats.CurrentHealth,
            5f,
            new AttributeRelationship(Stats.CurrentHealth, 0.2f, Stats.TotalEnergy));
        var skillEntry = CreateRegenerationSkillEntry(healPowerUp);
        var expectedHeal = caster.Attributes.EvaluateValue(healPowerUp);

        for (var cast = 0; cast < 1000; cast++)
        {
            var startHp = 100f + rng.Next(0, 500);
            target.Attributes[Stats.CurrentHealth] = startHp;
            await target.ApplyRegenerationAsync(caster, skillEntry).ConfigureAwait(false);

            var expectedHp = Math.Min(startHp + expectedHeal, target.Attributes[Stats.MaximumHealth]);
            Assert.That(target.Attributes[Stats.CurrentHealth], Is.EqualTo(expectedHp));
        }

        Assert.That(GetDependentCount(energyElement), Is.EqualTo(baselineEnergyDependents));
    }

    /// <summary>
    /// Verifies <see cref="AttributeSystemExtensions.EvaluateValue(IAttributeSystem, PowerUpDefinition)"/> matches
    /// <see cref="AttributeSystemExtensions.CreateElement(IAttributeSystem, PowerUpDefinition)"/> across operators,
    /// aggregate types, operand attributes, and caps without mutating dependents.
    /// </summary>
    [Test]
    public void EvaluateValueMatchesCreateElementAcrossOperatorsAndCaps()
    {
        var inputDef = new AttributeDefinition(Guid.NewGuid(), "Input", string.Empty);
        var operandDef = new AttributeDefinition(Guid.NewGuid(), "Operand", string.Empty);
        var targetDef = new AttributeDefinition(Guid.NewGuid(), "Target", string.Empty) { MaximumValue = 500f };
        var system = new AttributeSystem(
            [new StatAttribute(inputDef, 25f), new StatAttribute(operandDef, 3f)],
            [],
            []);

        var inputElement = system.GetOrCreateAttribute(inputDef);
        var operandElement = system.GetOrCreateAttribute(operandDef);

        foreach (var op in Enum.GetValues<InputOperator>())
        {
            foreach (var aggregate in Enum.GetValues<AggregateType>())
            {
                var def = CreateRelatedPowerUp(
                    targetDef,
                    12.5f,
                    aggregate,
                    maximumValue: 400f,
                    new AttributeRelationship(targetDef, 2.5f, inputDef, op),
                    new AttributeRelationship(targetDef, 1f, inputDef, op, operandDef));

                var beforeInputDeps = GetDependentCount(inputElement);
                var beforeOperandDeps = GetDependentCount(operandElement);
                var stateless = system.EvaluateValue(def);
                Assert.That(GetDependentCount(inputElement), Is.EqualTo(beforeInputDeps));
                Assert.That(GetDependentCount(operandElement), Is.EqualTo(beforeOperandDeps));

                var legacy = system.CreateElement(def).Value;
                Assert.That(
                    BitConverter.SingleToUInt32Bits(stateless),
                    Is.EqualTo(BitConverter.SingleToUInt32Bits(legacy)),
                    $"Mismatch for operator={op}, aggregate={aggregate}");
            }
        }
    }

    private static int GetDependentCount(IElement element)
    {
        var changesProp = element.GetType().GetProperty(
            "Changes",
            BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public);
        if (changesProp is null)
        {
            var graphInterface = typeof(IElement).Assembly.GetType("MUnique.OpenMU.AttributeSystem.IGraphElement")!;
            changesProp = graphInterface.GetProperty("Changes")!;
        }

        var changeNode = changesProp.GetValue(element)!;
        var dependentsField = changeNode.GetType().GetField(
            "_dependents",
            BindingFlags.Instance | BindingFlags.NonPublic)!;
        var dependents = (Array)dependentsField.GetValue(changeNode)!;
        return dependents.Length;
    }

    private static PowerUpDefinition CreateRelatedPowerUp(
        AttributeDefinition target,
        float constantValue,
        params AttributeRelationship[] relationships)
        => CreateRelatedPowerUp(target, constantValue, AggregateType.AddRaw, null, relationships);

    private static PowerUpDefinition CreateRelatedPowerUp(
        AttributeDefinition target,
        float constantValue,
        AggregateType aggregateType,
        float? maximumValue,
        params AttributeRelationship[] relationships)
    {
        var boost = new TestPowerUpDefinitionValue(
            new SimpleElement(constantValue, aggregateType),
            relationships,
            maximumValue);
        return new PowerUpDefinition
        {
            TargetAttribute = target,
            Boost = boost,
        };
    }

    private static SkillEntry CreateRegenerationSkillEntry(PowerUpDefinition healPowerUp)
    {
        var effectMock = new Mock<MagicEffectDefinition>();
        effectMock.SetupAllProperties();
        effectMock.Setup(e => e.PowerUpDefinitions).Returns(new List<PowerUpDefinition> { healPowerUp });

        var skill = new Skill
        {
            Number = 26,
            Name = "Heal",
            MagicEffectDef = effectMock.Object,
        };

        return new SkillEntry
        {
            Skill = skill,
            Level = 0,
        };
    }

    private sealed class TestPowerUpDefinitionValue : PowerUpDefinitionValue
    {
        public TestPowerUpDefinitionValue(
            SimpleElement constantValue,
            IEnumerable<AttributeRelationship> relatedValues,
            float? maximumValue)
        {
            this.ConstantValue = constantValue;
            this.RelatedValues = relatedValues.ToList();
            this.MaximumValue = maximumValue;
        }
    }

    private sealed class TrackingDisposableElement(float value, AggregateType aggregateType)
        : SimpleElement(value, aggregateType), IDisposable
    {
        public int DisposeCount { get; private set; }

        public void Dispose() => this.DisposeCount++;
    }
}

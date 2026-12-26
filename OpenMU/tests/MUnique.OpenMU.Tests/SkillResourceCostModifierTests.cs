// <copyright file="SkillResourceCostModifierTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Regression tests for standard skill resource cost modifier clamping and non-finite guards.
/// </summary>
[TestFixture]
public class SkillResourceCostModifierTests
{
    /// <summary>
    /// Verifies that <see cref="AttackableExtensions.GetRequiredValue"/> and
    /// <see cref="Player.TryConsumeForSkillAsync"/> clamp stacked <see cref="Stats.AbilityUsageReduction"/>
    /// values so standard skill costs never go negative or restore AG.
    /// </summary>
    /// <param name="reduction">The ability usage reduction attribute value.</param>
    /// <param name="expectedCost">The expected integer AG cost.</param>
    [TestCase(0.0f, 20)]
    [TestCase(0.5f, 10)]
    [TestCase(1.0f, 0)]
    [TestCase(1.25f, 0)]
    public async Task StandardAbilityReductionClampsCostAndNeverRestoresAbilityAsync(
        float reduction,
        int expectedCost)
    {
        const float initialAbility = 100f;
        var player = await CreatePlayerWithResourcesAsync(initialAbility, 100f).ConfigureAwait(false);
        player.Attributes!.AddElement(
            new SimpleElement(reduction, AggregateType.AddRaw),
            Stats.AbilityUsageReduction);

        var (requirement, skillEntry) = CreateSkillWithConsumeRequirement(Stats.CurrentAbility, 20);

        Assert.That(player.GetRequiredValue(requirement, skillEntry), Is.EqualTo(expectedCost));
        Assert.That(await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.CurrentAbility], Is.EqualTo(initialAbility - expectedCost));
        Assert.That(player.Attributes[Stats.CurrentAbility], Is.LessThanOrEqualTo(initialAbility));
    }

    /// <summary>
    /// Verifies that stacking three Fire Seed Spheres (<c>AddRaw</c> <see cref="Stats.AbilityUsageReduction"/>
    /// exceeding <c>1.0</c>) produces a <c>0</c> standard AG cost and never restores AG.
    /// </summary>
    [Test]
    public async Task ThreeStackedFireSeedSpheresProduceZeroCostWithoutRestoringAbilityAsync()
    {
        const float initialAbility = 100f;
        var player = await CreatePlayerWithResourcesAsync(initialAbility, 100f).ConfigureAwait(false);
        player.Attributes!.AddElement(new SimpleElement(0.40f, AggregateType.AddRaw), Stats.AbilityUsageReduction);
        player.Attributes.AddElement(new SimpleElement(0.42f, AggregateType.AddRaw), Stats.AbilityUsageReduction);
        player.Attributes.AddElement(new SimpleElement(0.43f, AggregateType.AddRaw), Stats.AbilityUsageReduction);

        var (requirement, skillEntry) = CreateSkillWithConsumeRequirement(Stats.CurrentAbility, 20);

        Assert.That(player.Attributes[Stats.AbilityUsageReduction], Is.EqualTo(1.25f).Within(0.0001f));
        Assert.That(player.GetRequiredValue(requirement, skillEntry), Is.EqualTo(0));
        Assert.That(await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.CurrentAbility], Is.EqualTo(initialAbility));
    }

    /// <summary>
    /// Verifies that non-finite <see cref="Stats.AbilityUsageReduction"/> values deterministically
    /// fall back to <c>modifier = 1.0f</c> on the standard path.
    /// </summary>
    /// <param name="reduction">The non-finite reduction value.</param>
    [TestCase(float.NaN)]
    [TestCase(float.PositiveInfinity)]
    [TestCase(float.NegativeInfinity)]
    public async Task NonFiniteAbilityReductionFallsBackToFullCostAsync(float reduction)
    {
        const float initialAbility = 100f;
        const int baseCost = 20;
        var player = await CreatePlayerWithResourcesAsync(initialAbility, 100f).ConfigureAwait(false);
        player.Attributes!.AddElement(
            new SimpleElement(reduction, AggregateType.AddRaw),
            Stats.AbilityUsageReduction);

        var (requirement, skillEntry) = CreateSkillWithConsumeRequirement(Stats.CurrentAbility, baseCost);

        Assert.That(player.GetRequiredValue(requirement, skillEntry), Is.EqualTo(baseCost));
        Assert.That(await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.CurrentAbility], Is.EqualTo(initialAbility - baseCost));
    }

    /// <summary>
    /// Verifies that stacked and non-finite <see cref="Stats.ManaUsageReduction"/> values are also
    /// clamped and guarded consistently on the standard path.
    /// </summary>
    /// <param name="reduction">The mana usage reduction attribute value.</param>
    /// <param name="expectedCost">The expected integer mana cost.</param>
    [TestCase(0.0f, 40)]
    [TestCase(0.5f, 20)]
    [TestCase(1.0f, 0)]
    [TestCase(1.25f, 0)]
    [TestCase(float.NaN, 40)]
    [TestCase(float.PositiveInfinity, 40)]
    [TestCase(float.NegativeInfinity, 40)]
    public async Task StandardManaReductionClampsAndGuardsNonFiniteAsync(float reduction, int expectedCost)
    {
        const float initialMana = 100f;
        var player = await CreatePlayerWithResourcesAsync(100f, initialMana).ConfigureAwait(false);
        player.Attributes!.AddElement(
            new SimpleElement(reduction, AggregateType.AddRaw),
            Stats.ManaUsageReduction);

        var (requirement, skillEntry) = CreateSkillWithConsumeRequirement(Stats.CurrentMana, 40);

        Assert.That(player.GetRequiredValue(requirement, skillEntry), Is.EqualTo(expectedCost));
        Assert.That(await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.CurrentMana], Is.EqualTo(initialMana - expectedCost));
        Assert.That(player.Attributes[Stats.CurrentMana], Is.LessThanOrEqualTo(initialMana));
    }

    private static async ValueTask<Player> CreatePlayerWithResourcesAsync(float initialAbility, float initialMana)
    {
        var template = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var character = template.SelectedCharacter!;
        character.Attributes.Add(new StatAttribute(Stats.CurrentAbility, initialAbility));

        var player = new TestPlayer(template.GameContext) { Account = template.Account, IsAlive = true };
        await player.PlayerState.TryAdvanceToAsync(PlayerState.LoginScreen).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Authenticated).ConfigureAwait(false);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.CharacterSelection).ConfigureAwait(false);
        await player.SetSelectedCharacterAsync(character).ConfigureAwait(false);
        player.Attributes![Stats.CurrentAbility] = initialAbility;
        player.Attributes[Stats.CurrentMana] = initialMana;
        return player;
    }

    private sealed class TestPlayer(IGameContext gameContext) : Player(gameContext)
    {
        protected override ICustomPlugInContainer<IViewPlugIn> CreateViewPlugInContainer()
        {
            return new MockViewPlugInContainer();
        }
    }

    private static (AttributeRequirement Requirement, SkillEntry Entry) CreateSkillWithConsumeRequirement(
        AttributeDefinition attribute,
        int minimumValue)
    {
        var requirement = new AttributeRequirement
        {
            Attribute = attribute,
            MinimumValue = minimumValue,
        };

        var skillMock = new Mock<Skill>();
        skillMock.SetupAllProperties();
        skillMock.Setup(s => s.Requirements).Returns(new List<AttributeRequirement>());
        skillMock.Setup(s => s.ConsumeRequirements).Returns(new List<AttributeRequirement> { requirement });
        skillMock.Setup(s => s.AttributeRelationships).Returns(new List<AttributeRelationship>());

        var skillEntry = new SkillEntry
        {
            Skill = skillMock.Object,
        };

        return (requirement, skillEntry);
    }
}

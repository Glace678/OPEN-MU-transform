// <copyright file="AttributeSlotScalingAndBatchTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.AttributeSystem.Tests;

/// <summary>
/// Verifies two-level paged attribute slot scaling beyond 1,024 definitions, intra-batch cache invalidation,
/// and async-safe <see cref="AttributeSystem.BeginUpdate"/> scopes across <see langword="await"/> continuations.
/// </summary>
[TestFixture]
public sealed class AttributeSlotScalingAndBatchTests
{
    /// <summary>
    /// Verifies registering thousands of distinct attribute definitions beyond the legacy 1,024 slot cap
    /// preserves exact lookup, mutation, and maximum-value capping without per-character flat-array bloat.
    /// </summary>
    [Test]
    public void ExceedingLegacyThousandSlotLimitKeepsFastLookupAndAccuracy()
    {
        const int definitionCount = 2_500;
        var definitions = new AttributeDefinition[definitionCount];
        for (var i = 0; i < definitionCount; i++)
        {
            definitions[i] = new AttributeDefinition(Guid.NewGuid(), $"Attr_{i}", string.Empty);
        }

        definitions[^1].MaximumValue = 9_999f;
        var statAttributes = definitions
            .Where((_, index) => index % 50 == 0)
            .Select((def, idx) => (IAttribute)new StatAttribute(def, idx * 10f))
            .ToArray();
        var system = new AttributeSystem(statAttributes, [], []);
        system.AddElement(new SimpleElement(12_345f, AggregateType.AddRaw), definitions[^1]);

        Assert.Multiple(() =>
        {
            Assert.That(system[definitions[0]], Is.EqualTo(0f));
            Assert.That(system[definitions[50]], Is.EqualTo(10f));
            Assert.That(system[definitions[2_450]], Is.EqualTo(490f));
            Assert.That(system[definitions[^1]], Is.EqualTo(9_999f));
            Assert.That(system[definitions[1]], Is.EqualTo(0f));
        });

        system[definitions[2_450]] = 777f;
        Assert.That(system[definitions[2_450]], Is.EqualTo(777f));
    }

    /// <summary>
    /// Verifies that mutating upstream attributes inside <see cref="AttributeSystem.BeginUpdate"/> immediately
    /// invalidates downstream cached nodes for intra-batch reads while coalescing observer notifications to commit.
    /// </summary>
    [Test]
    public void BeginUpdateInvalidatesDirtyCachesForIntraBatchReads()
    {
        var strength = new AttributeDefinition(Guid.NewGuid(), "Strength", string.Empty);
        var minAttack = new AttributeDefinition(Guid.NewGuid(), "MinAttack", string.Empty);
        var maxAttack = new AttributeDefinition(Guid.NewGuid(), "MaxAttack", string.Empty);
        var combatPower = new AttributeDefinition(Guid.NewGuid(), "CombatPower", string.Empty);

        var relationships = new[]
        {
            new AttributeRelationship(minAttack, 2f, strength),
            new AttributeRelationship(maxAttack, 3f, strength),
            new AttributeRelationship(combatPower, 1f, minAttack),
            new AttributeRelationship(combatPower, 1f, maxAttack),
        };

        var system = new AttributeSystem([new StatAttribute(strength, 100f)], [], relationships);
        var notifications = 0;
        system.GetOrCreateAttribute(combatPower).ValueChanged += (_, _) => notifications++;

        // Warm all intermediate caches before opening the batch.
        Assert.That(system[combatPower], Is.EqualTo(500f));

        using (system.BeginUpdate())
        {
            system[strength] = 150f;
            Assert.That(system[combatPower], Is.EqualTo(750f));
            Assert.That(notifications, Is.Zero);

            system[strength] = 220f;
            Assert.That(system[combatPower], Is.EqualTo(1_100f));
            Assert.That(notifications, Is.Zero);
        }

        Assert.Multiple(() =>
        {
            Assert.That(notifications, Is.EqualTo(1));
            Assert.That(system[combatPower], Is.EqualTo(1_100f));
        });
    }

    /// <summary>
    /// Verifies that <see cref="AttributeSystem.BeginUpdate"/> flows across <see langword="await"/> boundaries via
    /// <see cref="System.Threading.AsyncLocal{T}"/> without thread-affinity exceptions or leaked thread-static state.
    /// </summary>
    [Test]
    public async Task BeginUpdateFlowsAcrossAsyncAwaitContinuationsAsync()
    {
        var agility = new AttributeDefinition(Guid.NewGuid(), "Agility", string.Empty);
        var defense = new AttributeDefinition(Guid.NewGuid(), "Defense", string.Empty);
        var system = new AttributeSystem(
            [new StatAttribute(agility, 40f)],
            [],
            [new AttributeRelationship(defense, 0.5f, agility)]);

        var notifications = 0;
        system.GetOrCreateAttribute(defense).ValueChanged += (_, _) => notifications++;
        Assert.That(system[defense], Is.EqualTo(20f));

        using (system.BeginUpdate())
        {
            system[agility] = 80f;
            await Task.Yield();
            await Task.Delay(10).ConfigureAwait(false);
            Assert.That(system[defense], Is.EqualTo(40f));
            system[agility] = 120f;
            Assert.That(notifications, Is.Zero);
        }

        Assert.Multiple(() =>
        {
            Assert.That(notifications, Is.EqualTo(1));
            Assert.That(system[defense], Is.EqualTo(60f));
        });
    }
}

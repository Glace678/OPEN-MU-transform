// <copyright file="TargetedSkillLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Tests the real player hit and death lifecycle of a normal targeted multi-hit cast.</summary>
[TestFixture]
[NonParallelizable]
public class TargetedSkillLifecycleTests
{
    private const int SkillNumber = 900;
    private const short PlannedHits = 4;
    private const uint DamagePerHit = 40;
    private const int ManaBefore = 40;
    private const int ManaCost = 3;

    /// <summary>Damage stops on the killing hit or runs all four segments if the target survives.</summary>
    /// <param name="initialHealth">The defender's starting health.</param>
    /// <param name="appliedHits">How many damage segments should be committed.</param>
    /// <param name="alive">Whether the defender should survive the cast.</param>
    [TestCase(1, 1, false)]
    [TestCase(45, 2, false)]
    [TestCase(200, 4, true)]
    public async Task CastStopsAtDeathAndPreservesLiveHitWeightsAsync(int initialHealth, int appliedHits, bool alive)
    {
        await using var game = (GameContext)GameContextTestHelper.CreateGameContext();
        await using var caster = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        await using var target = await PlayerTestHelper.CreatePlayerAsync(game).ConfigureAwait(false);
        await ConfigureCastAsync(caster, target, initialHealth).ConfigureAwait(false);
        var hits = new List<HitInfo>();
        var deaths = new List<DeathInformation>();
        target.Died += (_, death) => deaths.Add(death);
        var view = Mock.Get(target.ViewPlugIns.GetPlugIn<IShowHitPlugIn>()!);
        view.Setup(p => p.ShowHitAsync(target, It.IsAny<HitInfo>()))
            .Callback<IAttackable, HitInfo>((_, hit) => hits.Add(hit)).Returns(ValueTask.CompletedTask);

        await CastWithDeterministicRollsAsync(caster, target).ConfigureAwait(false);

        Assert.That(hits.Select(hit => hit.HealthDamage), Is.EqualTo(Enumerable.Repeat(DamagePerHit, appliedHits)));
        var finalFlags = hits.Select(hit => hit.Attributes.HasFlag(DamageAttributes.RageFighterStreakFinalHit));
        Assert.That(finalFlags, Is.EqualTo(Enumerable.Repeat(false, appliedHits - 1).Append(true)));
        Assert.That(target.Attributes![Stats.CurrentHealth], Is.EqualTo(initialHealth - (appliedHits * DamagePerHit)));
        Assert.That(caster.Attributes![Stats.CurrentMana], Is.EqualTo(ManaBefore - ManaCost));
        Assert.That(target.IsAlive, Is.EqualTo(alive));
        Assert.That(deaths, Has.Count.EqualTo(alive ? 0 : 1));
        if (!alive)
        {
            Assert.That(target.LastDeath, Is.SameAs(deaths.Single()));
            Assert.That(target.LastDeath!.FinalHit, Is.EqualTo(hits[^1]));
        }
    }

    private static async ValueTask ConfigureCastAsync(Player caster, Player target, int initialHealth)
    {
        caster.CurrentMap!.Definition.BattleZone = new Basic.BattleZoneDefinition();
        caster.Position = new Point(10, 10);
        target.Position = new Point(11, 10);
        if (target.PlayerState.CurrentState != PlayerState.EnteredWorld)
        {
            Assert.That(await target.PlayerState.TryAdvanceToAsync(PlayerState.EnteredWorld).ConfigureAwait(false),
                Is.True);
        }

        var skill = new Basic.Skill
        {
            Number = SkillNumber,
            Range = 4,
            SkillType = SkillType.DirectHit,
            Target = SkillTarget.Explicit,
            DamageType = DamageType.Physical,
            NumberOfHitsPerAttack = PlannedHits,
        };
        skill.ConsumeRequirements.Add(new Basic.AttributeRequirement
        {
            Attribute = Stats.CurrentMana,
            MinimumValue = ManaCost,
        });
        await caster.SkillList!.AddLearnedSkillAsync(skill).ConfigureAwait(false);
        var attack = caster.Attributes!;
        attack.AddElement(new ConstantElement(1000), Stats.AttackRatePvp);
        attack.AddElement(new ConstantElement(80), Stats.MinimumPhysBaseDmg);
        attack.AddElement(new ConstantElement(80), Stats.MaximumPhysBaseDmg);
        attack[Stats.CurrentMana] = ManaBefore;
        var defense = target.Attributes!;
        defense[Stats.CurrentShield] = 0;
        defense[Stats.CurrentHealth] = initialHealth;
    }

    private static async ValueTask CastWithDeterministicRollsAsync(Player caster, Player target)
    {
        // Match the existing seeded-combat fixture's thread-local RNG scope; no damage result is mocked.
        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previous = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new FixedHitRandom());
            var cast = new TargetedSkillDefaultPlugin().PerformSkillAsync(caster, target, SkillNumber);
            Assert.That(cast.IsCompleted, Is.True, "The in-process cast must stay on the test's seeded thread.");
            await cast.ConfigureAwait(false);
        }
        finally
        {
            randomField.SetValue(null, previous);
        }
    }

    private sealed class FixedHitRandom : Random
    {
        public override double NextDouble() => 0.5;
    }
}

// <copyright file="SummonerSkillDamageTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Verify Summoner skill bonuses apply only to non-Fenrir skills and not melee or Fenrir attacks.
// Entry: NUnit fixed-seed combat regression tests for AttackableExtensions.CalculateDamageAsync.
// Collaborators: Rand, AttackableExtensions, SkillEntry, and AttributeSystem.
// Invariant: Scope the fixed random seed to this test's thread and restore its previous value.

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Regression tests for Summoner skill flag resolution in damage calculations.</summary>
[TestFixture]
[NonParallelizable]
public class SummonerSkillDamageTests
{
    private const int FixedSeed = 13_365;

    /// <summary>Verifies Summoner basic melee attacks exclude skill, Wizardry, Curse, and Berserker bonuses.</summary>
    [Test]
    public void SummonerBasicMeleeExcludesSummonerSkillBonuses()
    {
        var (attacker, defender) = CreateCombatants();
        var hit = CalculateSeededHit(attacker, defender, null);

        // Physical base min/max is 100; SkillDamageBonus (50) and Summoner spell bonuses must not leak.
        Assert.That(hit.HealthDamage, Is.EqualTo(100u));
    }

    /// <summary>Verifies Summoner Fenrir skills exclude SkillDamageBonus, Wizardry/Curse, and Berserker bonuses.</summary>
    [Test]
    public void SummonerFenrirSkillExcludesSummonerAndSkillDamageBonuses()
    {
        var (attacker, defender) = CreateCombatants();
        var fenrirSkill = CreateSkillEntry(DamageType.Fenrir, attackDamage: 40);
        var hit = CalculateSeededHit(attacker, defender, fenrirSkill);

        // Fenrir base (200) + skill min (40) = 240, max = 260; fixed seed rolls within [240, 260).
        Assert.That(hit.HealthDamage, Is.InRange(240u, 259u));
    }

    /// <summary>Verifies Summoner Wizardry skills retain Wizardry/Curse, Berserker Wiz, and SkillDamageBonus.</summary>
    [Test]
    public void SummonerWizardrySkillRetainsSummonerBonuses()
    {
        var (attacker, defender) = CreateCombatants();
        var wizardrySkill = CreateSkillEntry(DamageType.Wizardry, attackDamage: 40);
        var hit = CalculateSeededHit(attacker, defender, wizardrySkill);

        // Min: (120 + 40 + 15 + 5 + 30) * 1.5 + 50 = 210 * 1.5 + 50 = 365.
        // Max: (120 + 60 + 15 + 30) * 1.5 + 50 = 225 * 1.5 + 50 = 387.
        Assert.That(hit.HealthDamage, Is.InRange(365u, 386u));
    }

    /// <summary>Verifies Summoner Curse skills retain Wizardry/Curse, Berserker Curse, and SkillDamageBonus.</summary>
    [Test]
    public void SummonerCurseSkillRetainsSummonerBonuses()
    {
        var (attacker, defender) = CreateCombatants();
        var curseSkill = CreateSkillEntry(DamageType.Curse, attackDamage: 40);
        var hit = CalculateSeededHit(attacker, defender, curseSkill);

        // Min: (110 + 40 + 15 + 5 + 25) * 1.5 + 50 = 195 * 1.5 + 50 = 342.
        // Max: (110 + 60 + 15 + 25) * 1.5 + 50 = 210 * 1.5 + 50 = 365.
        Assert.That(hit.HealthDamage, Is.InRange(342u, 364u));
    }

    private static HitInfo CalculateSeededHit(IAttacker attacker, IAttackable defender, SkillEntry? skillEntry)
    {
        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previous = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new Random(FixedSeed));
            var draw = attacker.CalculateDamageAsync(defender, skillEntry, false);
            return draw.GetAwaiter().GetResult();
        }
        finally
        {
            randomField.SetValue(null, previous);
        }
    }

    private static (IAttacker Attacker, IAttackable Defender) CreateCombatants()
    {
        var attackerStats = new AttributeSystem(
            [
                new StatAttribute(Stats.Level, 100),
                new StatAttribute(Stats.TotalLevel, 100),
                new StatAttribute(Stats.AttackRatePvm, 1000),
                new StatAttribute(Stats.AttackDamageIncrease, 1.0f),
                new StatAttribute(Stats.SkillMultiplier, 1.0f),
                new StatAttribute(Stats.CriticalDamageChance, 0.0f),
                new StatAttribute(Stats.ExcellentDamageChance, 0.0f),
                new StatAttribute(Stats.DefenseIgnoreChance, 0.0f),
                new StatAttribute(Stats.DoubleDamageChance, 0.0f),
                new StatAttribute(Stats.MinimumPhysBaseDmg, 100),
                new StatAttribute(Stats.MaximumPhysBaseDmg, 100),
                new StatAttribute(Stats.FenrirBaseDmg, 200),
                new StatAttribute(Stats.MinimumWizBaseDmg, 120),
                new StatAttribute(Stats.MaximumWizBaseDmg, 120),
                new StatAttribute(Stats.MinimumCurseBaseDmg, 110),
                new StatAttribute(Stats.MaximumCurseBaseDmg, 110),
                new StatAttribute(Stats.WizardryAttackDamageIncrease, 1.5f),
                new StatAttribute(Stats.CurseAttackDamageIncrease, 1.5f),
                new StatAttribute(Stats.SkillDamageBonus, 50),
                new StatAttribute(Stats.WizardryAndCurseBaseDmgBonus, 15),
                new StatAttribute(Stats.MinWizardryAndCurseDmgBonus, 5),
                new StatAttribute(Stats.BerserkerMinWizDmgBonus, 30),
                new StatAttribute(Stats.BerserkerMaxWizDmgBonus, 30),
                new StatAttribute(Stats.BerserkerMinCurseDmgBonus, 25),
                new StatAttribute(Stats.BerserkerMaxCurseDmgBonus, 25),
            ],
            [],
            []);

        var defenderStats = new AttributeSystem(
            [
                new StatAttribute(Stats.MaximumShield, 0),
                new StatAttribute(Stats.CurrentShield, 0),
                new StatAttribute(Stats.DefensePvm, 0),
                new StatAttribute(Stats.DefenseRatePvm, 0),
                new StatAttribute(Stats.DefenseDecrement, 1.0f),
                new StatAttribute(Stats.DamageReceiveDecrement, 1.0f),
            ],
            [],
            []);

        var attacker = new Mock<IAttacker>();
        attacker.SetupGet(a => a.Attributes).Returns(attackerStats);

        var defender = new Mock<IAttackable>();
        defender.SetupGet(d => d.Attributes).Returns(defenderStats);
        return (attacker.Object, defender.Object);
    }

    private static SkillEntry CreateSkillEntry(DamageType damageType, short attackDamage)
    {
        return new SkillEntry
        {
            Skill = new Basic.Skill
            {
                Number = 214,
                DamageType = damageType,
                AttackDamage = attackDamage,
            },
        };
    }
}

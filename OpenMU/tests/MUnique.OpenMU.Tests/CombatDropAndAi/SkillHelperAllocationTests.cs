// <copyright file="SkillHelperAllocationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Verify EnsureSkillAttributes and GetDamage parity, zero hot-path allocations, and benchmark metrics.
// Entry: NUnit unit/parity tests and opt-in OPENMU_SKILL_HELPER_BENCH=1 benchmark.
// Collaborators: PlayerTestHelper, AttackableExtensions, MasterSkillExtensions, Rand.
// Invariant: Fixed-seed tests restore Rand._randomInstance in a finally block.

namespace MUnique.OpenMU.Tests;

using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// Regression tests for zero-allocation skill attribute and master skill damage helpers.
/// </summary>
[TestFixture]
[NonParallelizable]
public class SkillHelperAllocationTests
{
    /// <summary>
    /// Verifies that null skills and skill chains without attribute relationships return null without allocating.
    /// </summary>
    [Test]
    public void EnsureSkillAttributesWithoutRelationshipsReturnsNullWithZeroAllocations()
    {
        var attackerSystem = new AttributeSystem([], [], []);
        var nullSkillEntry = new SkillEntry();
        var baseSkillEntry = new SkillEntry { Skill = CreateBaseSkill(10, 40) };
        var (chainTop, _, _) = CreateMasterChain(includeRelationships: false);
        var masterEntry = new SkillEntry { Skill = chainTop, Level = 10 };

        // Warm up JIT before measuring per-thread allocations.
        Assert.That(nullSkillEntry.EnsureSkillAttributes(attackerSystem), Is.Null);
        Assert.That(baseSkillEntry.EnsureSkillAttributes(attackerSystem), Is.Null);
        Assert.That(masterEntry.EnsureSkillAttributes(attackerSystem), Is.Null);

        var allocatedBefore = GC.GetAllocatedBytesForCurrentThread();
        IAttributeSystem? lastResult = null;
        for (var i = 0; i < 1000; i++)
        {
            lastResult = nullSkillEntry.EnsureSkillAttributes(attackerSystem);
            lastResult ??= baseSkillEntry.EnsureSkillAttributes(attackerSystem);
            lastResult ??= masterEntry.EnsureSkillAttributes(attackerSystem);
        }

        var allocatedBytes = GC.GetAllocatedBytesForCurrentThread() - allocatedBefore;
        Assert.That(lastResult, Is.Null);
        Assert.That(allocatedBytes, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that a chain where only an ancestor skill defines attribute relationships still initializes
    /// attributes and tracks skill level changes.
    /// </summary>
    [Test]
    public void EnsureSkillAttributesInitializesFromAncestorRelationships()
    {
        var attackerSystem = new AttributeSystem([new StatAttribute(Stats.TotalEnergy, 200)], [], []);

        var baseSkill = CreateBaseSkill(20, 50);
        baseSkill.AttributeRelationships.Add(new Basic.AttributeRelationship
        {
            InputAttribute = Stats.TotalEnergy,
            TargetAttribute = Stats.SkillBaseDamageBonus,
            InputOperand = 0.5f,
            InputOperator = InputOperator.Multiply,
            AggregateType = AggregateType.AddRaw,
        });

        var masterLevel1 = CreateMasterSkill(21, 50, baseSkill, "level * 2", null);
        var masterLevel2 = CreateMasterSkill(22, 50, masterLevel1, "level * 3", null);
        var skillEntry = new SkillEntry { Skill = masterLevel2, Level = 5 };

        var skillAttributes = skillEntry.EnsureSkillAttributes(attackerSystem);
        Assert.That(skillAttributes, Is.Not.Null);
        Assert.That(skillAttributes![Stats.SkillBaseDamageBonus], Is.EqualTo(100f));
        Assert.That(skillAttributes[Stats.SkillLevel], Is.EqualTo(5f));

        skillEntry.Level = 12;
        Assert.That(skillAttributes[Stats.SkillLevel], Is.EqualTo(12f));

        var allocatedBefore = GC.GetAllocatedBytesForCurrentThread();
        IAttributeSystem? cached = null;
        for (var i = 0; i < 1000; i++)
        {
            cached = skillEntry.EnsureSkillAttributes(attackerSystem);
        }

        var allocatedBytes = GC.GetAllocatedBytesForCurrentThread() - allocatedBefore;
        Assert.That(cached, Is.SameAs(skillAttributes));
        Assert.That(allocatedBytes, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that relationships defined across multiple skills in a chain are registered in exact chain order.
    /// </summary>
    [Test]
    public void EnsureSkillAttributesRegistersMultiSkillRelationshipsInChainOrder()
    {
        var attackerSystem = new AttributeSystem(
            [new StatAttribute(Stats.TotalEnergy, 100), new StatAttribute(Stats.TotalStrength, 40)],
            [],
            []);

        var baseSkill = CreateBaseSkill(30, 60);
        baseSkill.AttributeRelationships.Add(new Basic.AttributeRelationship
        {
            InputAttribute = Stats.TotalEnergy,
            TargetAttribute = Stats.SkillBaseDamageBonus,
            InputOperand = 0.25f,
            InputOperator = InputOperator.Multiply,
            AggregateType = AggregateType.AddRaw,
        });

        var middleMaster = CreateMasterSkill(31, 60, baseSkill, "level * 2", null);
        var topMaster = CreateMasterSkill(32, 60, middleMaster, "level * 3", null);
        topMaster.AttributeRelationships.Add(new Basic.AttributeRelationship
        {
            InputAttribute = Stats.TotalStrength,
            TargetAttribute = Stats.SkillExtraManaCost,
            InputOperand = 0.5f,
            InputOperator = InputOperator.Multiply,
            AggregateType = AggregateType.AddRaw,
        });
        topMaster.AttributeRelationships.Add(new Basic.AttributeRelationship
        {
            InputAttribute = Stats.TotalStrength,
            TargetAttribute = Stats.SkillBaseDamageBonus,
            InputOperand = 1.0f,
            InputOperator = InputOperator.Multiply,
            AggregateType = AggregateType.AddRaw,
        });

        var skillEntry = new SkillEntry { Skill = topMaster, Level = 7 };
        var skillAttributes = skillEntry.EnsureSkillAttributes(attackerSystem);

        Assert.That(skillAttributes, Is.Not.Null);
        Assert.That(skillAttributes![Stats.SkillBaseDamageBonus], Is.EqualTo(65f));
        Assert.That(skillAttributes[Stats.SkillExtraManaCost], Is.EqualTo(20f));
    }

    /// <summary>
    /// Verifies GetDamage and GetRequiredValue parity and zero transient allocations for master skill chains.
    /// </summary>
    [Test]
    public async Task MasterSkillDamageAndManaCostMatchExactValuesWithZeroAllocationsAsync()
    {
        await using var attacker = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await using var defender = await PlayerTestHelper.CreatePlayerAsync(attacker.GameContext).ConfigureAwait(false);
        ConfigureDeterministicCombatStats(attacker.Attributes!, defender.Attributes!);

        var (topSkill, middleSkill, baseSkill) = CreateMasterChain(includeRelationships: false);
        var middleEntry = await AddSkillEntryAsync(attacker, middleSkill, 10).ConfigureAwait(false);
        var topEntry = await AddSkillEntryAsync(attacker, topSkill, 10).ConfigureAwait(false);
        Assert.That(middleEntry.Level, Is.EqualTo(10));

        var manaRequirement = new Basic.AttributeRequirement
        {
            Attribute = Stats.CurrentMana,
            MinimumValue = 30,
        };

        // Warm up formula cache and JIT.
        var getDamage = CreateGetDamageDelegate();
        var initialManaCost = attacker.GetRequiredValue(manaRequirement, topEntry);
        var initialDamage = getDamage(topEntry, attacker);
        Assert.That(initialManaCost, Is.GreaterThan(30));
        Assert.That(initialDamage, Is.EqualTo(90));

        // Verify exact damage accumulation across master chains:
        // - baseSkill (40) + middleSkill (10 * 2 = 20) + topSkill (10 * 3 = 30) => skillDamage = 90
        // - passiveTargetSkill has TargetAttribute != null so its value is skipped => skillDamage = 70
        // - unlearnedMiddleSkill is not in attacker.SkillList so its value is skipped => skillDamage = 70
        var passiveTargetSkill = CreateMasterSkill(
            41,
            40,
            baseSkill,
            "level * 5",
            Stats.SkillDamageBonus);
        var chainedOverPassive = CreateMasterSkill(42, 40, passiveTargetSkill, "level * 3", null);
        var passiveEntry = await AddSkillEntryAsync(attacker, passiveTargetSkill, 10).ConfigureAwait(false);
        var overPassiveEntry = await AddSkillEntryAsync(attacker, chainedOverPassive, 10).ConfigureAwait(false);
        Assert.That(passiveEntry.Level, Is.EqualTo(10));

        var unlearnedMiddle = CreateMasterSkill(43, 40, baseSkill, "level * 5", null);
        var chainedOverUnlearned = CreateMasterSkill(44, 40, unlearnedMiddle, "level * 3", null);
        var overUnlearnedEntry = await AddSkillEntryAsync(attacker, chainedOverUnlearned, 10).ConfigureAwait(false);

        Assert.That(getDamage(overPassiveEntry, attacker), Is.EqualTo(70));
        Assert.That(getDamage(overUnlearnedEntry, attacker), Is.EqualTo(70));

        // Warm up the exact hot loop so tiered JIT and lazy runtime caches settle.
        _ = RunEnsureAndGetDamageLoop(getDamage, topEntry, attacker, 256);

        // Measure zero allocations on hot-path repeated EnsureSkillAttributes and GetDamage calls.
        var allocatedBefore = GC.GetAllocatedBytesForCurrentThread();
        var accumulator = RunEnsureAndGetDamageLoop(getDamage, topEntry, attacker, 500);
        var allocatedBytes = GC.GetAllocatedBytesForCurrentThread() - allocatedBefore;
        Assert.That(accumulator, Is.EqualTo(500 * 90));
        Assert.That(allocatedBytes, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies fixed-seed combat outcomes across base skills, master skill chains, and attribute-relationship skills.
    /// </summary>
    [Test]
    public async Task SeededSkillCombatFingerprintMatchesBaselineAsync()
    {
        await using var attacker = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await using var defender = await PlayerTestHelper.CreatePlayerAsync(attacker.GameContext).ConfigureAwait(false);
        ConfigureDeterministicCombatStats(attacker.Attributes!, defender.Attributes!);

        var baseSkill = CreateBaseSkill(100, 35);
        var baseEntry = new SkillEntry { Skill = baseSkill, Level = 0 };

        var (masterTop, masterMid, _) = CreateMasterChain(includeRelationships: false);
        _ = await AddSkillEntryAsync(attacker, masterMid, 10).ConfigureAwait(false);
        var masterTopEntry = await AddSkillEntryAsync(attacker, masterTop, 10).ConfigureAwait(false);

        var (relTop, relMid, _) = CreateMasterChain(includeRelationships: true);
        _ = await AddSkillEntryAsync(attacker, relMid, 10).ConfigureAwait(false);
        var relTopEntry = await AddSkillEntryAsync(attacker, relTop, 10).ConfigureAwait(false);

        var entries = new[] { baseEntry, masterTopEntry, relTopEntry };
        var manaRequirement = new Basic.AttributeRequirement
        {
            Attribute = Stats.CurrentMana,
            MinimumValue = 25,
        };

        var fingerprint = RecordSkillCombatFingerprint(attacker, defender, entries, manaRequirement);
        // Captured from the unchanged combat calculation at the pinned base commit.
        Assert.That(
            fingerprint,
            Is.EqualTo("8D6C365531576F7D162A8E3DF2BD3D2E10331A6E2769D9B6820828E794436B0D"));
    }

    /// <summary>
    /// Opt-in same-host microbenchmark comparing latency percentiles and allocations for skill helpers.
    /// </summary>
    [Test]
    public async Task BenchmarkSkillHelpersAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_SKILL_HELPER_BENCH") != "1")
        {
            Assert.Ignore("Run in an idle testhost with OPENMU_SKILL_HELPER_BENCH=1.");
        }

        const int warmupCalls = 10_000;
        const int callsPerIteration = 100_000;
        const int iterations = 9;

        await using var attacker = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await using var defender = await PlayerTestHelper.CreatePlayerAsync(attacker.GameContext).ConfigureAwait(false);
        ConfigureDeterministicCombatStats(attacker.Attributes!, defender.Attributes!);

        var (topSkill, middleSkill, _) = CreateMasterChain(includeRelationships: false);
        _ = await AddSkillEntryAsync(attacker, middleSkill, 10).ConfigureAwait(false);
        var topEntry = await AddSkillEntryAsync(attacker, topSkill, 10).ConfigureAwait(false);

        var getDamage = CreateGetDamageDelegate();

        // Warmup all paths.
        RunEnsureSkillAttributesLoop(topEntry, attacker.Attributes!, warmupCalls);
        RunGetDamageLoop(getDamage, topEntry, attacker, warmupCalls);
        RunMasterSkillHitLoop(attacker, defender, topEntry, warmupCalls);

        ReportBenchmark("EnsureSkillAttributes", iterations, callsPerIteration, () =>
            RunEnsureSkillAttributesLoop(topEntry, attacker.Attributes!, callsPerIteration));
        ReportBenchmark("GetDamageMasterSkill", iterations, callsPerIteration, () =>
            RunGetDamageLoop(getDamage, topEntry, attacker, callsPerIteration));
        ReportBenchmark("CalculateDamageMasterSkill", iterations, callsPerIteration, () =>
            RunMasterSkillHitLoop(attacker, defender, topEntry, callsPerIteration));
    }

    private static Func<SkillEntry, IAttacker, int> CreateGetDamageDelegate()
    {
        var method = typeof(AttackableExtensions).GetMethod(
            "GetDamage",
            BindingFlags.Static | BindingFlags.NonPublic)!;
        return method.CreateDelegate<Func<SkillEntry, IAttacker, int>>();
    }

    private static async ValueTask<SkillEntry> AddSkillEntryAsync(Player player, Skill skill, int level)
    {
        await player.SkillList!.AddLearnedSkillAsync(skill).ConfigureAwait(false);
        var entry = player.SkillList.GetSkill((ushort)skill.Number)!;
        entry.Level = level;
        return entry;
    }

    private static int RunEnsureAndGetDamageLoop(
        Func<SkillEntry, IAttacker, int> getDamage,
        SkillEntry entry,
        Player attacker,
        int count)
    {
        var total = 0;
        var stats = attacker.Attributes!;
        for (var i = 0; i < count; i++)
        {
            if (entry.EnsureSkillAttributes(stats) is not null)
            {
                total++;
            }

            total += getDamage(entry, attacker);
        }

        return total;
    }

    private static void RunEnsureSkillAttributesLoop(SkillEntry entry, IAttributeSystem stats, int count)
    {
        for (var i = 0; i < count; i++)
        {
            _ = entry.EnsureSkillAttributes(stats);
        }
    }

    private static void RunGetDamageLoop(
        Func<SkillEntry, IAttacker, int> getDamage,
        SkillEntry entry,
        IAttacker attacker,
        int count)
    {
        for (var i = 0; i < count; i++)
        {
            _ = getDamage(entry, attacker);
        }
    }

    private static void RunMasterSkillHitLoop(Player attacker, Player defender, SkillEntry entry, int count)
    {
        for (var i = 0; i < count; i++)
        {
            var hitTask = attacker.CalculateDamageAsync(defender, entry, false);
            _ = hitTask.Result;
        }
    }

    private static void ReportBenchmark(string name, int iterations, int callsPerIteration, Action workload)
    {
        var latenciesMs = new double[iterations];
        long totalAllocatedBytes = 0;

        for (var i = 0; i < iterations; i++)
        {
            var allocBefore = GC.GetAllocatedBytesForCurrentThread();
            var start = Stopwatch.GetTimestamp();
            workload();
            var elapsed = Stopwatch.GetElapsedTime(start);
            var allocAfter = GC.GetAllocatedBytesForCurrentThread();

            latenciesMs[i] = elapsed.TotalMilliseconds;
            totalAllocatedBytes += allocAfter - allocBefore;
        }

        Array.Sort(latenciesMs);
        var p50 = Percentile(latenciesMs, 0.50);
        var p95 = Percentile(latenciesMs, 0.95);
        var p99 = Percentile(latenciesMs, 0.99);
        var avgAllocPerIter = totalAllocatedBytes / iterations;
        var bytesPerCall = (double)totalAllocatedBytes / (iterations * callsPerIteration);

        TestContext.Progress.WriteLine(
            $"BENCH name={name} iterations={iterations} callsPerIter={callsPerIteration} " +
            $"p50Ms={p50:F3} p95Ms={p95:F3} p99Ms={p99:F3} " +
            $"allocPerIterBytes={avgAllocPerIter} bytesPerCall={bytesPerCall:F2}");
    }

    private static double Percentile(double[] sortedValues, double percentile)
    {
        var index = (int)Math.Ceiling(percentile * sortedValues.Length) - 1;
        return sortedValues[Math.Clamp(index, 0, sortedValues.Length - 1)];
    }

    private static string RecordSkillCombatFingerprint(
        Player attacker,
        Player defender,
        SkillEntry[] entries,
        AttributeRequirement manaRequirement)
    {
        var randomField = typeof(Rand).GetField("_randomInstance", BindingFlags.Static | BindingFlags.NonPublic)!;
        var previous = randomField.GetValue(null);
        try
        {
            randomField.SetValue(null, new Random(42_004));
            using var bytes = new MemoryStream();
            using var writer = new BinaryWriter(bytes);
            foreach (var entry in entries)
            {
                writer.Write(attacker.GetRequiredValue(manaRequirement, entry));
                for (var i = 0; i < 64; i++)
                {
                    var hit = attacker.CalculateDamageAsync(defender, entry, i % 3 == 0).Result;
                    writer.Write(hit.HealthDamage);
                    writer.Write(hit.ShieldDamage);
                    writer.Write(hit.ManaToll);
                    writer.Write((int)hit.Attributes);
                }
            }

            writer.Flush();
            return Convert.ToHexString(SHA256.HashData(bytes.ToArray()));
        }
        finally
        {
            randomField.SetValue(null, previous);
        }
    }

    private static Skill CreateBaseSkill(short number, short attackDamage)
    {
        return new Basic.Skill
        {
            Number = number,
            AttackDamage = attackDamage,
            DamageType = DamageType.Physical,
        };
    }

    private static Skill CreateMasterSkill(
        short number,
        short attackDamage,
        Skill replacedSkill,
        string valueFormula,
        AttributeDefinition? targetAttribute)
    {
        return new Basic.Skill
        {
            Number = number,
            AttackDamage = attackDamage,
            DamageType = DamageType.Physical,
            MasterDefinition = new Basic.MasterSkillDefinition
            {
                ReplacedSkill = replacedSkill,
                ValueFormula = valueFormula,
                MaximumLevel = 20,
                TargetAttribute = targetAttribute,
            },
        };
    }

    private static (Skill Top, Skill Middle, Skill Base) CreateMasterChain(bool includeRelationships)
    {
        var idOffset = includeRelationships ? (short)200 : (short)100;
        var baseSkill = CreateBaseSkill((short)(idOffset + 1), 40);
        if (includeRelationships)
        {
            baseSkill.AttributeRelationships.Add(new Basic.AttributeRelationship
            {
                InputAttribute = Stats.TotalEnergy,
                TargetAttribute = Stats.SkillBaseDamageBonus,
                InputOperand = 0.25f,
                InputOperator = InputOperator.Multiply,
                AggregateType = AggregateType.AddRaw,
            });
        }

        var middleSkill = CreateMasterSkill((short)(idOffset + 2), 40, baseSkill, "level * 2", null);
        var topSkill = CreateMasterSkill((short)(idOffset + 3), 40, middleSkill, "level * 3", null);
        return (topSkill, middleSkill, baseSkill);
    }

    private static void ConfigureDeterministicCombatStats(IAttributeSystem attacker, IAttributeSystem defender)
    {
        attacker[Stats.Level] = 200;
        attacker[Stats.TotalLevel] = 200;
        attacker[Stats.TotalEnergy] = 160;
        attacker[Stats.AttackRatePvp] = 1000;
        attacker[Stats.AttackRatePvm] = 1000;
        attacker[Stats.MinimumPhysBaseDmg] = 120;
        attacker[Stats.MaximumPhysBaseDmg] = 180;
        attacker[Stats.AttackDamageIncrease] = 1.0f;
        attacker[Stats.SkillMultiplier] = 2.0f;
        attacker[Stats.CriticalDamageChance] = 0.25f;
        attacker[Stats.ExcellentDamageChance] = 0.15f;
        attacker[Stats.DefenseIgnoreChance] = 0.10f;
        attacker[Stats.DoubleDamageChance] = 0.20f;
        attacker[Stats.ComboBonus] = 30;

        defender[Stats.DefensePvp] = 50;
        defender[Stats.DefensePvm] = 50;
        defender[Stats.DefenseRatePvp] = 10;
        defender[Stats.DefenseRatePvm] = 10;
        defender[Stats.DefenseDecrement] = 1.0f;
        defender[Stats.DamageReceiveDecrement] = 1.0f;
        defender[Stats.MaximumShield] = 0;
        defender[Stats.CurrentShield] = 0;
    }
}

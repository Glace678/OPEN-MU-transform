// <copyright file="MagicEffectLifecycleRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlayerActions.ItemConsumeActions;
using MUnique.OpenMU.GameLogic.Views.World;
using BasicModel = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Drives real effect/list lifetime transitions with the existing deterministic clock.</summary>
[TestFixture]
public class MagicEffectLifecycleRegressionTests
{
    /// <summary>Elapsed time before registration cannot create a permanently registered expired effect.</summary>
    [Test]
    public async Task ZeroDurationIsArmedOnlyAfterRegistrationAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var effect = new MagicEffect(clock, TimeSpan.Zero, new MagicEffectDefinition { Number = 101 });
        clock.Advance(TimeSpan.FromHours(1));
        Assert.That(effect.IsDisposed, Is.False);
        await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        clock.Advance(TimeSpan.Zero);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(101), Is.Null);
        Assert.That(effect.IsDisposed, Is.True);
    }

    /// <summary>Refreshing before expiry moves the deadline rather than allowing an old tick to remove the buff.</summary>
    [Test]
    public async Task RefreshUsesNewDeadlineAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var definition = new MagicEffectDefinition { Number = 102 };
        var effect = new MagicEffect(clock, TimeSpan.FromSeconds(2), definition);
        await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        clock.Advance(TimeSpan.FromSeconds(1));
        await player.MagicEffectList.AddEffectAsync(new MagicEffect(clock, TimeSpan.FromSeconds(5), definition));
        clock.Advance(TimeSpan.FromSeconds(1));
        // A callback queued before Change may still run after the deadline was refreshed.
        typeof(MagicEffect).GetMethod("OnTimerTimeout", BindingFlags.Instance | BindingFlags.NonPublic)!
            .Invoke(effect, new object?[] { null });
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(102), Is.SameAs(effect));
        clock.Advance(TimeSpan.FromSeconds(4));
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(102), Is.Null);
    }

    /// <summary>An old effect already disposing cannot discard a newly applied replacement with the same id.</summary>
    [Test]
    public async Task RefreshReplacesEffectAlreadyDisposingAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var definition = new MagicEffectDefinition { Number = 103 };
        var retiring = new PausedEffect(definition);
        await player.MagicEffectList.AddEffectAsync(retiring).ConfigureAwait(false);
        var disposal = retiring.DisposeAsync().AsTask();
        await retiring.Entered.Task.ConfigureAwait(false);
        var replacement = new MagicEffect(Timeout.InfiniteTimeSpan, definition);
        await player.MagicEffectList.AddEffectAsync(replacement).ConfigureAwait(false);
        retiring.Release.SetResult();
        await disposal.ConfigureAwait(false);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(103), Is.SameAs(replacement));
        Assert.DoesNotThrow(replacement.ResetTimer);
        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>Snapshots remain stable and cannot be cast back to the mutable live dictionary.</summary>
    [Test]
    public async Task PublishedEffectsAreImmutableSnapshotsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var before = player.MagicEffectList.ActiveEffects;
        var effect = new MagicEffect(Timeout.InfiniteTimeSpan, new MagicEffectDefinition { Number = 104 });
        await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        var during = player.MagicEffectList.ActiveEffects;
        Assert.That(before, Is.Empty);
        Assert.That(during.Keys, Is.EqualTo(new short[] { 104 }));
        Assert.Throws<NotSupportedException>(() => ((IDictionary<short, MagicEffect>)during).Clear());
        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
        Assert.That(during, Has.Count.EqualTo(1));
        Assert.That(player.MagicEffectList.ActiveEffects, Is.Empty);
    }

    /// <summary>A master skill with both PvM and PvP power-up definitions extends both durations only once.</summary>
    [Test]
    public async Task MasterSkillDurationExtensionAppliesOnceAcrossPvmAndPvpDefinitionsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var masterSkill = CreateMasterBuffSkill(
            skillNumber: 501,
            pvmDurationSeconds: 60f,
            pvpDurationSeconds: 30f,
            pvmPowerUpValue: 10f,
            pvpPowerUpValue: 5f,
            extendsDuration: true,
            valueFormula: "level * 2",
            targetAttribute: Stats.DefenseBase);

        var skillEntry = new BasicModel.SkillEntry { Skill = masterSkill, Level = 5 };
        player.CreateMagicEffectPowerUp(skillEntry);

        Assert.That(skillEntry.PowerUpDuration!.Value, Is.EqualTo(70f).Within(0.001f));
        Assert.That(skillEntry.PowerUpDurationPvp!.Value, Is.EqualTo(40f).Within(0.001f));
        Assert.That(skillEntry.PowerUps, Has.Length.EqualTo(1));
        Assert.That(skillEntry.PowerUps![0].BuffPowerUp.Value, Is.EqualTo(20f).Within(0.001f));
        Assert.That(skillEntry.PowerUpsPvp, Has.Length.EqualTo(1));
        Assert.That(skillEntry.PowerUpsPvp![0].BuffPowerUp.Value, Is.EqualTo(15f).Within(0.001f));
    }

    /// <summary>A PvM-only master skill extends duration once and falls back PowerUpsPvp to PowerUps.</summary>
    [Test]
    public async Task MasterSkillDurationExtensionWorksForPvmOnlySkillAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var masterSkill = CreateMasterBuffSkill(
            skillNumber: 502,
            pvmDurationSeconds: 45f,
            pvpDurationSeconds: null,
            pvmPowerUpValue: 12f,
            pvpPowerUpValue: null,
            extendsDuration: true,
            valueFormula: "level * 3",
            targetAttribute: Stats.DefenseBase);

        var skillEntry = new BasicModel.SkillEntry { Skill = masterSkill, Level = 4 };
        player.CreateMagicEffectPowerUp(skillEntry);

        Assert.That(skillEntry.PowerUpDuration!.Value, Is.EqualTo(57f).Within(0.001f));
        Assert.That(skillEntry.PowerUpDurationPvp!.Value, Is.EqualTo(57f).Within(0.001f));
        Assert.That(skillEntry.PowerUpsPvp, Is.SameAs(skillEntry.PowerUps));
        Assert.That(skillEntry.PowerUps![0].BuffPowerUp.Value, Is.EqualTo(24f).Within(0.001f));
    }

    /// <summary>Missing base master skills in SkillList are skipped safely while fractional bonuses scale by 100.</summary>
    [Test]
    public async Task MissingBaseMasterSkillIsFilteredSafelyAndFractionalDurationScalesAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var missingBaseMasterSkill = CreateMasterBuffSkill(
            skillNumber: 503,
            pvmDurationSeconds: 30f,
            pvpDurationSeconds: 20f,
            pvmPowerUpValue: 8f,
            pvpPowerUpValue: 4f,
            extendsDuration: true,
            valueFormula: "level * 5",
            targetAttribute: Stats.DefenseBase);

        var topMasterSkill = CreateMasterBuffSkill(
            skillNumber: 504,
            pvmDurationSeconds: 30f,
            pvpDurationSeconds: 20f,
            pvmPowerUpValue: 8f,
            pvpPowerUpValue: 4f,
            extendsDuration: true,
            valueFormula: "level * 0.1",
            targetAttribute: Stats.DefenseBase,
            replacedSkill: missingBaseMasterSkill);

        var skillEntry = new BasicModel.SkillEntry { Skill = topMasterSkill, Level = 2 };
        Assert.DoesNotThrow(() => player.CreateMagicEffectPowerUp(skillEntry));

        // 0.2 < 1 scales by 100 to +20 seconds and is applied once across PvM and PvP durations.
        Assert.That(skillEntry.PowerUpDuration!.Value, Is.EqualTo(50f).Within(0.001f));
        Assert.That(skillEntry.PowerUpDurationPvp!.Value, Is.EqualTo(40f).Within(0.001f));
        Assert.That(skillEntry.PowerUps![0].BuffPowerUp.Value, Is.EqualTo(8.2f).Within(0.001f));
        Assert.That(skillEntry.PowerUpsPvp![0].BuffPowerUp.Value, Is.EqualTo(4.2f).Within(0.001f));
    }

    /// <summary>When a base master skill is present in SkillList, both chain entries extend duration once each.</summary>
    [Test]
    public async Task ChainedMasterSkillsExtendBothDurationsOncePerEntryAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var baseMasterSkill = CreateMasterBuffSkill(
            skillNumber: 505,
            pvmDurationSeconds: 30f,
            pvpDurationSeconds: 15f,
            pvmPowerUpValue: 10f,
            pvpPowerUpValue: 6f,
            extendsDuration: true,
            valueFormula: "level * 2",
            targetAttribute: Stats.DefenseBase);

        var topMasterSkill = CreateMasterBuffSkill(
            skillNumber: 506,
            pvmDurationSeconds: 30f,
            pvpDurationSeconds: 15f,
            pvmPowerUpValue: 10f,
            pvpPowerUpValue: 6f,
            extendsDuration: true,
            valueFormula: "level * 3",
            targetAttribute: Stats.DefenseBase,
            replacedSkill: baseMasterSkill);

        await player.SkillList!.AddLearnedSkillAsync(baseMasterSkill).ConfigureAwait(false);
        player.SkillList.GetSkill(505)!.Level = 3; // +6s
        var topSkillEntry = new BasicModel.SkillEntry { Skill = topMasterSkill, Level = 2 }; // +6s
        player.CreateMagicEffectPowerUp(topSkillEntry);

        // Total extension is +6s (top) + +6s (base) = +12s applied once to PvM and PvP.
        Assert.That(topSkillEntry.PowerUpDuration!.Value, Is.EqualTo(42f).Within(0.001f));
        Assert.That(topSkillEntry.PowerUpDurationPvp!.Value, Is.EqualTo(27f).Within(0.001f));
        Assert.That(topSkillEntry.PowerUps![0].BuffPowerUp.Value, Is.EqualTo(22f).Within(0.001f));
        Assert.That(topSkillEntry.PowerUpsPvp![0].BuffPowerUp.Value, Is.EqualTo(18f).Within(0.001f));
    }

    /// <summary>Concurrent exclusive subtype casts never leave two active effects or double-stacked stats.</summary>
    [Test]
    public async Task ConcurrentSameSubTypeAddEffectNeverStacksExclusiveBuffsAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        _ = player.ViewPlugIns.GetPlugIn<IActivateMagicEffectPlugIn>();
        _ = player.ViewPlugIns.GetPlugIn<IDeactivateMagicEffectPlugIn>();
        var baselineDefense = player.Attributes![Stats.DefenseBase];
        var definitions = Enumerable.Range(110, 8)
            .Select(id => new MagicEffectDefinition { Number = (short)id, SubType = 5 })
            .ToArray();

        for (var round = 0; round < 16; round++)
        {
            using var gate = new ManualResetEventSlim(false);
            var effects = definitions
                .Select(def => CreateEffect(clock, def, TimeSpan.FromSeconds(10), 15f, Stats.DefenseBase))
                .ToArray();

            var tasks = effects.Select(effect => Task.Run(async () =>
            {
                gate.Wait();
                await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
            })).ToArray();

            gate.Set();
            await Task.WhenAll(tasks).ConfigureAwait(false);

            var activeOfSubType = player.MagicEffectList.ActiveEffects.Values
                .Where(e => e.Definition.SubType == 5)
                .ToList();
            Assert.That(activeOfSubType, Has.Count.EqualTo(1));
            Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense + 15f));
            foreach (var effect in effects)
            {
                var isWinner = ReferenceEquals(effect, activeOfSubType[0]);
                Assert.That(effect.IsDisposed, Is.EqualTo(!isWinner));
            }
        }

        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense));
    }

    /// <summary>Subtype eviction disposes outside _addLock and notifies deactivation before activation.</summary>
    [Test]
    public async Task SubTypeReplacementDisposesOutsideLockAndPreservesNotificationOrderAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var events = new List<string>();
        Mock.Get(player.ViewPlugIns.GetPlugIn<IActivateMagicEffectPlugIn>()!)
            .Setup(p => p.ActivateMagicEffectAsync(It.IsAny<MagicEffect>(), It.IsAny<IAttackable>()))
            .Returns<MagicEffect, IAttackable>((effect, _) =>
            {
                events.Add($"activate:{effect.Id}");
                return ValueTask.CompletedTask;
            });
        Mock.Get(player.ViewPlugIns.GetPlugIn<IDeactivateMagicEffectPlugIn>()!)
            .Setup(p => p.DeactivateMagicEffectAsync(It.IsAny<MagicEffect>(), It.IsAny<IAttackable>()))
            .Returns<MagicEffect, IAttackable>((effect, _) =>
            {
                events.Add($"deactivate:{effect.Id}");
                return ValueTask.CompletedTask;
            });

        var firstDef = new MagicEffectDefinition { Number = 120, SubType = 7 };
        var secondDef = new MagicEffectDefinition { Number = 121, SubType = 7 };
        var first = new PausedEffect(firstDef);
        var second = new MagicEffect(Timeout.InfiniteTimeSpan, secondDef);

        await player.MagicEffectList.AddEffectAsync(first).ConfigureAwait(false);
        var replacementTask = player.MagicEffectList.AddEffectAsync(second).AsTask();
        await first.Entered.Task.ConfigureAwait(false);

        // Lock must already be released while awaiting retired effect disposal.
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(120), Is.Null);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(121), Is.SameAs(second));

        first.Release.SetResult();
        await replacementTask.ConfigureAwait(false);

        Assert.That(events, Is.EqualTo(new[] { "activate:120", "deactivate:120", "activate:121" }));
        Assert.That(first.IsDisposed, Is.True);
        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>Consuming a SubType 0 item preserves unrelated SubType 0 buffs while SubType > 0 replaces conflicts.</summary>
    [Test]
    public async Task ConsumeItemPreservesSubTypeZeroBuffsAndReplacesPositiveSubTypeAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var baselineDefense = player.Attributes![Stats.DefenseBase];
        var baselineHealth = player.Attributes[Stats.MaximumHealth];
        var existingZero = new MagicEffect(
            Timeout.InfiniteTimeSpan,
            new MagicEffectDefinition { Number = 130, SubType = 0 },
            new MagicEffect.ElementWithTarget(new SimpleElement(30f, AggregateType.AddRaw), Stats.DefenseBase));
        var existingSubType = new MagicEffect(
            Timeout.InfiniteTimeSpan,
            new MagicEffectDefinition { Number = 132, SubType = 9 },
            new MagicEffect.ElementWithTarget(new SimpleElement(12f, AggregateType.AddRaw), Stats.DefenseBase));
        await player.MagicEffectList.AddEffectAsync(existingZero).ConfigureAwait(false);
        await player.MagicEffectList.AddEffectAsync(existingSubType).ConfigureAwait(false);

        var handler = new ApplyMagicEffectConsumeHandlerPlugIn();
        var zeroItem = CreateConsumableItem(effectNumber: 131, subType: 0, Stats.MaximumHealth, 50f);
        Assert.That(await handler.ConsumeItemAsync(player, zeroItem, null, FruitUsage.Undefined), Is.True);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(130), Is.SameAs(existingZero));
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(131), Is.Not.Null);
        Assert.That(existingZero.IsDisposed, Is.False);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense + 42f));
        Assert.That(player.Attributes[Stats.MaximumHealth], Is.EqualTo(baselineHealth + 50f));

        var exclusiveItem = CreateConsumableItem(effectNumber: 133, subType: 9, Stats.DefenseBase, 25f);
        Assert.That(await handler.ConsumeItemAsync(player, exclusiveItem, null, FruitUsage.Undefined), Is.True);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(132), Is.Null);
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(133), Is.Not.Null);
        Assert.That(existingSubType.IsDisposed, Is.True);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense + 55f));
        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>TryUpdateEffect upgrades stronger negative debuffs and preserves positive buff precedence.</summary>
    [Test]
    public async Task TryUpdateEffectUsesMagnitudeForNegativeDebuffsAndPositiveBuffsAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var baselineDefense = player.Attributes![Stats.DefenseBase];
        var debuffDef = new MagicEffectDefinition { Number = 140, SubType = 0 };
        var buffDef = new MagicEffectDefinition { Number = 141, SubType = 0 };

        await player.MagicEffectList.AddEffectAsync(
            CreateEffect(clock, debuffDef, TimeSpan.FromSeconds(5), -20f, Stats.DefenseBase)).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense - 20f));

        await player.MagicEffectList.AddEffectAsync(
            CreateEffect(clock, debuffDef, TimeSpan.FromSeconds(10), -50f, Stats.DefenseBase)).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense - 50f));

        var weakerDebuff = CreateEffect(clock, debuffDef, TimeSpan.FromSeconds(20), -20f, Stats.DefenseBase);
        await player.MagicEffectList.AddEffectAsync(weakerDebuff).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense - 50f));
        Assert.That(weakerDebuff.IsDisposed, Is.True);

        await player.MagicEffectList.AddEffectAsync(
            CreateEffect(clock, buffDef, TimeSpan.FromSeconds(5), 20f, Stats.DefenseBase)).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense - 30f));

        await player.MagicEffectList.AddEffectAsync(
            CreateEffect(clock, buffDef, TimeSpan.FromSeconds(10), 50f, Stats.DefenseBase)).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense));

        var weakerBuff = CreateEffect(clock, buffDef, TimeSpan.FromSeconds(20), 20f, Stats.DefenseBase);
        await player.MagicEffectList.AddEffectAsync(weakerBuff).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense));
        Assert.That(weakerBuff.IsDisposed, Is.True);

        clock.Advance(TimeSpan.FromSeconds(10));
        Assert.That(player.MagicEffectList.ActiveEffects, Is.Empty);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense));
    }

    /// <summary>Fixed-seed replay preserves subtype exclusivity, SubType 0 isolation, and exact stat totals.</summary>
    [Test]
    public async Task FixedSeedReplayPreservesSubTypeExclusivityAndAttributeInvariantsAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var baselineDefense = player.Attributes![Stats.DefenseBase];
        var rng = new Random(4204);
        var definitions = new[]
        {
            new MagicEffectDefinition { Number = 150, SubType = 1 },
            new MagicEffectDefinition { Number = 151, SubType = 1 },
            new MagicEffectDefinition { Number = 152, SubType = 2 },
            new MagicEffectDefinition { Number = 153, SubType = 2 },
            new MagicEffectDefinition { Number = 154, SubType = 0 },
            new MagicEffectDefinition { Number = 155, SubType = 0 },
        };

        for (var step = 0; step < 80; step++)
        {
            var def = definitions[rng.Next(definitions.Length)];
            var magnitude = rng.Next(1, 6) * 10f;
            var signedValue = def.Number == 155 ? -magnitude : magnitude;
            var duration = TimeSpan.FromSeconds(rng.Next(2, 8));
            await player.MagicEffectList.AddEffectAsync(
                CreateEffect(clock, def, duration, signedValue, Stats.DefenseBase)).ConfigureAwait(false);

            if (step % 4 == 0)
            {
                clock.Advance(TimeSpan.FromSeconds(1));
            }

            var active = player.MagicEffectList.ActiveEffects.Values.ToList();
            var positiveSubTypes = active.Where(e => e.Definition.SubType > 0)
                .Select(e => e.Definition.SubType)
                .ToList();
            Assert.That(positiveSubTypes.Distinct().Count(), Is.EqualTo(positiveSubTypes.Count));
            Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense + active.Sum(e => e.Value)));
        }

        clock.Advance(TimeSpan.FromSeconds(10));
        Assert.That(player.MagicEffectList.ActiveEffects, Is.Empty);
        Assert.That(player.Attributes[Stats.DefenseBase], Is.EqualTo(baselineDefense));
    }

    private static BasicModel.Skill CreateMasterBuffSkill(
        short skillNumber,
        float pvmDurationSeconds,
        float? pvpDurationSeconds,
        float pvmPowerUpValue,
        float? pvpPowerUpValue,
        bool extendsDuration,
        string valueFormula,
        AttributeDefinition targetAttribute,
        Skill? replacedSkill = null)
    {
        var effectDef = new BasicModel.MagicEffectDefinition
        {
            Number = skillNumber,
            Duration = CreateConstantValue(pvmDurationSeconds),
            DurationPvp = pvpDurationSeconds is { } pvpSec ? CreateConstantValue(pvpSec) : null,
        };

        effectDef.PowerUpDefinitions.Add(CreatePowerUpDefinition(targetAttribute, pvmPowerUpValue));
        if (pvpPowerUpValue is { } pvpValue)
        {
            effectDef.PowerUpDefinitionsPvp.Add(CreatePowerUpDefinition(targetAttribute, pvpValue));
        }

        return new BasicModel.Skill
        {
            Number = skillNumber,
            Name = $"MasterBuff_{skillNumber}",
            MagicEffectDef = effectDef,
            MasterDefinition = new BasicModel.MasterSkillDefinition
            {
                MaximumLevel = 20,
                ExtendsDuration = extendsDuration,
                ValueFormula = valueFormula,
                TargetAttribute = targetAttribute,
                Aggregation = AggregateType.AddRaw,
                ReplacedSkill = replacedSkill,
            },
        };
    }

    private static BasicModel.PowerUpDefinition CreatePowerUpDefinition(AttributeDefinition targetAttribute, float value)
    {
        return new BasicModel.PowerUpDefinition
        {
            TargetAttribute = targetAttribute,
            Boost = CreateConstantValue(value),
        };
    }

    private static BasicModel.PowerUpDefinitionValue CreateConstantValue(float value)
    {
        var definitionValue = new BasicModel.PowerUpDefinitionValue();
        definitionValue.ConstantValue.Value = value;
        definitionValue.ConstantValue.AggregateType = AggregateType.AddRaw;
        return definitionValue;
    }

    private static MagicEffect CreateEffect(
        TimeProvider clock,
        MagicEffectDefinition definition,
        TimeSpan duration,
        float value,
        AttributeDefinition targetAttribute)
        => new(
            clock,
            duration,
            definition,
            new MagicEffect.ElementWithTarget(new SimpleElement(value, AggregateType.AddRaw), targetAttribute));

    private static Item CreateConsumableItem(
        short effectNumber,
        byte subType,
        AttributeDefinition targetAttribute,
        float boostValue)
    {
        var powerUpDef = new Persistence.BasicModel.PowerUpDefinition
        {
            TargetAttribute = targetAttribute,
            Boost = new Persistence.BasicModel.PowerUpDefinitionValue
            {
                ConstantValue = { Value = boostValue, AggregateType = AggregateType.AddRaw },
            },
        };
        var effectDef = new Persistence.BasicModel.MagicEffectDefinition
        {
            Number = effectNumber,
            SubType = subType,
            Duration = new Persistence.BasicModel.PowerUpDefinitionValue
            {
                ConstantValue = { Value = 60f, AggregateType = AggregateType.AddRaw },
            },
        };
        effectDef.PowerUpDefinitions.Add(powerUpDef);

        return new Item
        {
            Durability = 1,
            Definition = new ItemDefinition
            {
                ConsumeEffect = effectDef,
                Durability = 1,
            },
        };
    }
    private sealed class PausedEffect(MagicEffectDefinition definition)
        : MagicEffect(Timeout.InfiniteTimeSpan, definition)
    {
        internal TaskCompletionSource Entered { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal TaskCompletionSource Release { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);

        protected override async ValueTask DisposeAsyncCore()
        {
            this.Entered.SetResult();
            await this.Release.Task.ConfigureAwait(false);
            await base.DisposeAsyncCore().ConfigureAwait(false);
        }
    }
}

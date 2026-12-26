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
using MUnique.OpenMU.Pathfinding;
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
        var addReplacement = player.MagicEffectList.AddEffectAsync(replacement).AsTask();
        Assert.That(await player.MagicEffectList.TryGetEffectAsync(103), Is.SameAs(replacement));
        retiring.Release.SetResult();
        await Task.WhenAll(disposal, addReplacement).ConfigureAwait(false);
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

    /// <summary>Poison and bleeding timers stay dormant until MagicEffectsList registration arms them.</summary>
    [Test]
    public async Task PeriodicEffectsRemainDormantBeforeRegistrationAndTickOnScheduleAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.1f);
        var owner = new RecordingAttackable(initialHealth: 200f);
        var poisonDef = CreatePeriodicDefinition(number: 105, targetAttribute: Stats.IsPoisoned);
        var bleedingDef = CreatePeriodicDefinition(number: 106, targetAttribute: Stats.IsBleeding);

        var poison = new PoisonMagicEffect(
            clock, new SimpleElement(1f, AggregateType.AddRaw), poisonDef, TimeSpan.FromSeconds(7), attacker, owner);
        var bleeding = new BleedingMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            bleedingDef,
            TimeSpan.FromSeconds(3.5),
            attacker,
            owner,
            damage: 15.8f);

        clock.Advance(TimeSpan.FromSeconds(30));
        Assert.That(owner.DamageEvents, Is.Empty);

        await owner.MagicEffectList.AddEffectAsync(poison).ConfigureAwait(false);
        await owner.MagicEffectList.AddEffectAsync(bleeding).ConfigureAwait(false);

        clock.Advance(TimeSpan.FromMilliseconds(999));
        Assert.That(owner.DamageEvents, Is.Empty);

        clock.Advance(TimeSpan.FromMilliseconds(1));
        Assert.That(owner.DamageEvents, Is.EqualTo(new[] { ("Bleeding", 15u) }));

        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(owner.DamageEvents, Is.EqualTo(new[] { ("Bleeding", 15u), ("Bleeding", 15u) }));

        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(owner.DamageEvents, Is.EqualTo(new[]
        {
            ("Bleeding", 15u),
            ("Bleeding", 15u),
            ("Bleeding", 15u),
            ("Poison", 20u),
        }));

        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(await owner.MagicEffectList.TryGetEffectAsync(106), Is.Null);
        Assert.That(owner.DamageEvents, Has.Count.EqualTo(4));

        clock.Advance(TimeSpan.FromSeconds(2));
        Assert.That(owner.DamageEvents, Has.Count.EqualTo(5));
        Assert.That(owner.DamageEvents[^1], Is.EqualTo(("Poison", 20u)));

        clock.Advance(TimeSpan.FromSeconds(2));
        Assert.That(await owner.MagicEffectList.TryGetEffectAsync(105), Is.Null);
        clock.Advance(TimeSpan.FromSeconds(9));
        Assert.That(owner.DamageEvents, Has.Count.EqualTo(5));
    }

    /// <summary>Concurrent periodic callbacks exit cleanly while an earlier poison or bleeding tick is in-flight.</summary>
    [TestCase(true)]
    [TestCase(false)]
    public async Task PeriodicEffectBlocksReentrantTicksAsync(bool isPoison)
    {
        var clock = new ManualVirtualTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.25f);
        var firstEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseFirst = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var owner = new RecordingAttackable(initialHealth: 100f, firstEntered, releaseFirst);

        var interval = isPoison ? TimeSpan.FromMilliseconds(3000) : TimeSpan.FromMilliseconds(1000);
        MagicEffect effect = isPoison
            ? new PoisonMagicEffect(
                clock,
                new SimpleElement(1f, AggregateType.AddRaw),
                CreatePeriodicDefinition(107, Stats.IsPoisoned),
                TimeSpan.FromSeconds(30),
                attacker,
                owner)
            : new BleedingMagicEffect(
                clock,
                new SimpleElement(1f, AggregateType.AddRaw),
                CreatePeriodicDefinition(108, Stats.IsBleeding),
                TimeSpan.FromSeconds(30),
                attacker,
                owner,
                damage: 12f);

        await owner.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);

        clock.Advance(interval);
        await firstEntered.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
        Assert.That(owner.DamageEvents, Has.Count.EqualTo(1));

        // Overlapping ticks while the first tick is awaiting must be blocked by the Interlocked guard.
        clock.Advance(interval);
        clock.Advance(interval);
        Assert.That(owner.DamageEvents, Has.Count.EqualTo(1));

        releaseFirst.SetResult();
        await Task.Yield();
        await Task.Delay(5).ConfigureAwait(false);

        clock.Advance(interval);
        Assert.That(owner.DamageEvents, Has.Count.EqualTo(2));

        await owner.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>DisposeAsyncCore stops periodic timers and suppresses ticks before EffectTimeOut completes.</summary>
    [TestCase(true)]
    [TestCase(false)]
    public async Task PeriodicEffectSuppressesTicksDuringDisposeAsyncCoreAsync(bool isPoison)
    {
        var clock = new ManualVirtualTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.2f);
        var owner = new RecordingAttackable(initialHealth: 100f);
        var interval = isPoison ? TimeSpan.FromMilliseconds(3000) : TimeSpan.FromMilliseconds(1000);

        MagicEffect effect = isPoison
            ? new PoisonMagicEffect(
                clock,
                new SimpleElement(1f, AggregateType.AddRaw),
                CreatePeriodicDefinition(109, Stats.IsPoisoned),
                TimeSpan.FromSeconds(30),
                attacker,
                owner)
            : new BleedingMagicEffect(
                clock,
                new SimpleElement(1f, AggregateType.AddRaw),
                CreatePeriodicDefinition(110, Stats.IsBleeding),
                TimeSpan.FromSeconds(30),
                attacker,
                owner,
                damage: 10f);

        await owner.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);

        var timeoutEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseTimeout = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        effect.EffectTimeOut += async _ =>
        {
            timeoutEntered.TrySetResult();
            await releaseTimeout.Task.ConfigureAwait(false);
        };

        var disposeTask = effect.DisposeAsync().AsTask();
        await timeoutEntered.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);

        clock.Advance(interval);
        clock.Advance(interval);
        // Simulate a stale queued timer callback arriving while DisposeAsyncCore is awaiting EffectTimeOut.
        typeof(MagicEffect).GetMethod("OnPeriodicTimerTick", BindingFlags.Instance | BindingFlags.NonPublic)!
            .Invoke(effect, new object?[] { null });

        Assert.That(owner.DamageEvents, Is.Empty);

        releaseTimeout.SetResult();
        await disposeTask.ConfigureAwait(false);
        clock.Advance(interval);
        Assert.That(owner.DamageEvents, Is.Empty);
    }

    /// <summary>Fractional tick damage below 1.0f never dispatches a 0u damage call.</summary>
    [Test]
    public async Task PeriodicEffectSkipsZeroTruncatedFractionalDamageAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.03f);
        var owner = new RecordingAttackable(initialHealth: 30f);

        // 30 * 0.03 = 0.9f (< 1.0f), and bleeding damage 0.99f (< 1.0f) must both be suppressed.
        var poison = new PoisonMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            CreatePeriodicDefinition(111, Stats.IsPoisoned),
            TimeSpan.FromSeconds(10),
            attacker,
            owner);
        var bleeding = new BleedingMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            CreatePeriodicDefinition(112, Stats.IsBleeding),
            TimeSpan.FromSeconds(10),
            attacker,
            owner,
            damage: 0.99f);

        await owner.MagicEffectList.AddEffectAsync(poison).ConfigureAwait(false);
        await owner.MagicEffectList.AddEffectAsync(bleeding).ConfigureAwait(false);

        for (var second = 0; second < 9; second++)
        {
            clock.Advance(TimeSpan.FromSeconds(1));
        }

        Assert.That(owner.DamageEvents, Is.Empty);
        await owner.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>Non-finite periodic tick damage (NaN or Infinity) never dispatches corrupted damage.</summary>
    [Test]
    public async Task PeriodicEffectSkipsNonFiniteDamageAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: float.PositiveInfinity);
        var owner = new RecordingAttackable(initialHealth: 100f);

        var poison = new PoisonMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            CreatePeriodicDefinition(117, Stats.IsPoisoned),
            TimeSpan.FromSeconds(10),
            attacker,
            owner);
        var bleeding = new BleedingMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            CreatePeriodicDefinition(118, Stats.IsBleeding),
            TimeSpan.FromSeconds(10),
            attacker,
            owner,
            damage: float.PositiveInfinity);

        await owner.MagicEffectList.AddEffectAsync(poison).ConfigureAwait(false);
        await owner.MagicEffectList.AddEffectAsync(bleeding).ConfigureAwait(false);

        for (var second = 0; second < 6; second++)
        {
            clock.Advance(TimeSpan.FromSeconds(1));
        }

        Assert.That(owner.DamageEvents, Is.Empty);
        await owner.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// DisposeAsync disposes finish and periodic timers once without post-dispose Change or sync Dispose.
    /// </summary>
    [Test]
    public async Task DisposeAsyncDisposesTimersOnceWithoutPostDisposeChangeAsync()
    {
        var clock = new StrictTimerTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.1f);
        var owner = new RecordingAttackable(initialHealth: 100f);
        var effect = new PoisonMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            CreatePeriodicDefinition(119, Stats.IsPoisoned),
            TimeSpan.FromSeconds(10),
            attacker,
            owner);

        await owner.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        await effect.DisposeAsync().ConfigureAwait(false);

        Assert.That(clock.Timers, Has.Count.EqualTo(2));
        foreach (var timer in clock.Timers)
        {
            Assert.That(timer.DisposeAsyncCount, Is.EqualTo(1));
            Assert.That(timer.DisposeCount, Is.EqualTo(0));
            Assert.That(timer.ChangeAfterDisposeCount, Is.EqualTo(0));
        }
    }

    /// <summary>Synchronous Dispose disposes finish and periodic timers once without post-dispose Change.</summary>
    [Test]
    public void SyncDisposeDisposesTimersOnceWithoutPostDisposeChange()
    {
        var clock = new StrictTimerTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.1f);
        var owner = new RecordingAttackable(initialHealth: 100f);
        var effect = new PoisonMagicEffect(
            clock,
            new SimpleElement(1f, AggregateType.AddRaw),
            CreatePeriodicDefinition(120, Stats.IsPoisoned),
            TimeSpan.FromSeconds(10),
            attacker,
            owner);

        effect.StartTimer();
        effect.Dispose();

        Assert.That(clock.Timers, Has.Count.EqualTo(2));
        foreach (var timer in clock.Timers)
        {
            Assert.That(timer.DisposeCount, Is.EqualTo(1));
            Assert.That(timer.DisposeAsyncCount, Is.EqualTo(0));
            Assert.That(timer.ChangeAfterDisposeCount, Is.EqualTo(0));
        }
    }

    /// <summary>Fixed-seed poison and bleeding replay produces identical damage logs and final health.</summary>
    [Test]
    public async Task FixedSeedPeriodicCombatReplayIsDeterministicAsync()
    {
        var firstRun = await RunFixedSeedPeriodicReplayAsync(seed: 20260404).ConfigureAwait(false);
        var secondRun = await RunFixedSeedPeriodicReplayAsync(seed: 20260404).ConfigureAwait(false);

        Assert.That(firstRun.Events, Is.Not.Empty);
        Assert.That(firstRun.Events.All(e => e.Damage >= 1u), Is.True);
        Assert.That(secondRun.Events, Is.EqualTo(firstRun.Events));
        Assert.That(secondRun.FinalHealth, Is.EqualTo(firstRun.FinalHealth));
    }

    /// <summary>ApplyMagicEffectAsync wires attacker/owner TimeProvider into poison and bleeding effects.</summary>
    [Test]
    public async Task ApplyMagicEffectUsesPlayerTimeProviderForPoisonAndBleedingAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var attacker = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        typeof(Player).GetField("_timeProvider", BindingFlags.Instance | BindingFlags.NonPublic)!
            .SetValue(attacker, clock);
        attacker.Attributes!.AddElement(
            new SimpleElement(0.2f, AggregateType.AddRaw), Stats.PoisonDamageMultiplier);
        var target = new RecordingAttackable(initialHealth: 100f);

        var poisonDef = CreatePeriodicDefinition(115, Stats.IsPoisoned);
        var bleedingDef = CreatePeriodicDefinition(116, Stats.IsBleeding);
        var poisonSkill = new SkillEntry
        {
            Skill = new Skill { MagicEffectDef = poisonDef },
            PowerUpChance = new SimpleElement(1f, AggregateType.AddRaw),
            PowerUpDuration = new SimpleElement(10f, AggregateType.AddRaw),
            PowerUps = [(Stats.IsPoisoned, new SimpleElement(1f, AggregateType.AddRaw))],
        };
        var bleedingSkill = new SkillEntry
        {
            Skill = new Skill { MagicEffectDef = bleedingDef },
            PowerUpChance = new SimpleElement(1f, AggregateType.AddRaw),
            PowerUpDuration = new SimpleElement(10f, AggregateType.AddRaw),
            PowerUps = [(Stats.IsBleeding, new SimpleElement(1f, AggregateType.AddRaw))],
        };

        await target.ApplyMagicEffectAsync(attacker, poisonSkill).ConfigureAwait(false);
        await target.ApplyMagicEffectAsync(attacker, bleedingSkill, new HitInfo(10, 0, DamageAttributes.Undefined))
            .ConfigureAwait(false);

        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(target.DamageEvents, Is.EqualTo(new[] { ("Bleeding", 6u) }));

        clock.Advance(TimeSpan.FromSeconds(1));
        clock.Advance(TimeSpan.FromSeconds(1));
        Assert.That(target.DamageEvents, Is.EqualTo(new[]
        {
            ("Bleeding", 6u),
            ("Bleeding", 6u),
            ("Bleeding", 6u),
            ("Poison", 20u),
        }));

        await target.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
    }

    /// <summary>Disposing the list batches removal into one empty snapshot with zero deactivate notifications.</summary>
    [Test]
    public async Task DisposeAsyncSkipsDeactivateNotificationsAndPublishesSharedEmptySnapshotAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var baselineStrength = player.Attributes![Stats.TotalStrength];
        var initialEmptySnapshot = player.MagicEffectList.ActiveEffects;
        var deactivatePlugIn = Mock.Get(player.ViewPlugIns.GetPlugIn<IDeactivateMagicEffectPlugIn>()!);

        var effects = new List<MagicEffect>();
        for (short i = 1; i <= 5; i++)
        {
            var definition = new MagicEffectDefinition { Number = i, InformObservers = true };
            var effect = new MagicEffect(
                Timeout.InfiniteTimeSpan,
                definition,
                new MagicEffect.ElementWithTarget(new SimpleElement(10, AggregateType.AddRaw), Stats.TotalStrength));
            effects.Add(effect);
            await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        }

        Assert.That(player.Attributes[Stats.TotalStrength], Is.EqualTo(baselineStrength + 50));
        deactivatePlugIn.Invocations.Clear();

        await player.MagicEffectList.DisposeAsync().ConfigureAwait(false);

        deactivatePlugIn.Verify(
            p => p.DeactivateMagicEffectAsync(It.IsAny<MagicEffect>(), It.IsAny<IAttackable>()),
            Times.Never);
        Assert.That(player.MagicEffectList.ActiveEffects, Is.SameAs(initialEmptySnapshot));
        Assert.That(player.MagicEffectList.VisibleEffects, Is.Empty);
        Assert.That(player.Attributes[Stats.TotalStrength], Is.EqualTo(baselineStrength));
        Assert.That(effects.All(e => e.IsDisposed), Is.True);
    }

    /// <summary>Clearing all effects on a live player still sends deactivate notifications and removes power-ups.</summary>
    [Test]
    public async Task ClearAllEffectsOnLivePlayerNotifiesDeactivateAndRemovesPowerUpsAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var baselineStrength = player.Attributes![Stats.TotalStrength];
        var initialEmptySnapshot = player.MagicEffectList.ActiveEffects;
        var deactivatePlugIn = Mock.Get(player.ViewPlugIns.GetPlugIn<IDeactivateMagicEffectPlugIn>()!);

        for (short i = 10; i < 13; i++)
        {
            var definition = new MagicEffectDefinition { Number = i, InformObservers = true };
            var effect = new MagicEffect(
                Timeout.InfiniteTimeSpan,
                definition,
                new MagicEffect.ElementWithTarget(new SimpleElement(5, AggregateType.AddRaw), Stats.TotalStrength));
            await player.MagicEffectList.AddEffectAsync(effect).ConfigureAwait(false);
        }

        deactivatePlugIn.Invocations.Clear();

        await player.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);

        deactivatePlugIn.Verify(
            p => p.DeactivateMagicEffectAsync(It.IsAny<MagicEffect>(), player),
            Times.Exactly(3));
        Assert.That(player.MagicEffectList.ActiveEffects, Is.SameAs(initialEmptySnapshot));
        Assert.That(player.MagicEffectList.VisibleEffects, Is.Empty);
        Assert.That(player.Attributes[Stats.TotalStrength], Is.EqualTo(baselineStrength));
    }

    private static async Task<(List<(string Kind, uint Damage)> Events, float FinalHealth)>
        RunFixedSeedPeriodicReplayAsync(int seed)
    {
        var rng = new Random(seed);
        var clock = new ManualVirtualTimeProvider();
        var attacker = CreateAttacker(poisonMultiplier: 0.04f);
        var owner = new RecordingAttackable(initialHealth: 250f, subtractHealthOnDamage: true);
        var poisonDef = CreatePeriodicDefinition(113, Stats.IsPoisoned);
        var bleedingDef = CreatePeriodicDefinition(114, Stats.IsBleeding);

        for (var step = 0; step < 18; step++)
        {
            if (step == 0 || (step % 7 == 0 && rng.NextDouble() < 0.7))
            {
                var poison = new PoisonMagicEffect(
                    clock,
                    new SimpleElement(1f, AggregateType.AddRaw),
                    poisonDef,
                    TimeSpan.FromSeconds(rng.Next(4, 10)),
                    attacker,
                    owner);
                await owner.MagicEffectList.AddEffectAsync(poison).ConfigureAwait(false);
            }

            if (step == 1 || (step % 5 == 0 && rng.NextDouble() < 0.8))
            {
                var bleedDamage = (float)(rng.NextDouble() * 8.0);
                var bleeding = new BleedingMagicEffect(
                    clock,
                    new SimpleElement(1f, AggregateType.AddRaw),
                    bleedingDef,
                    TimeSpan.FromSeconds(rng.Next(2, 6)),
                    attacker,
                    owner,
                    bleedDamage);
                await owner.MagicEffectList.AddEffectAsync(bleeding).ConfigureAwait(false);
            }

            clock.Advance(TimeSpan.FromSeconds(1));
        }

        await owner.MagicEffectList.ClearAllEffectsAsync().ConfigureAwait(false);
        return (owner.DamageEvents.ToList(), owner.CurrentHealth);
    }

    private static MagicEffectDefinition CreatePeriodicDefinition(short number, AttributeDefinition targetAttribute)
    {
        var definition = new Persistence.BasicModel.MagicEffectDefinition { Number = number };
        definition.PowerUpDefinitions.Add(
            new Persistence.BasicModel.PowerUpDefinition { TargetAttribute = targetAttribute });
        return definition;
    }

    private static IAttacker CreateAttacker(float poisonMultiplier)
    {
        var attributes = new Mock<IAttributeSystem>();
        attributes.Setup(a => a[Stats.PoisonDamageMultiplier]).Returns(poisonMultiplier);
        var attacker = new Mock<IAttacker>();
        attacker.SetupGet(a => a.Attributes).Returns(attributes.Object);
        return attacker.Object;
    }

    private sealed class RecordingAttackable : IAttackable
    {
        private readonly TaskCompletionSource? _firstTickEntered;
        private readonly TaskCompletionSource? _releaseFirstTick;
        private readonly bool _subtractHealthOnDamage;
        private int _gateUsed;

        public RecordingAttackable(
            float initialHealth,
            TaskCompletionSource? firstTickEntered = null,
            TaskCompletionSource? releaseFirstTick = null,
            bool subtractHealthOnDamage = false)
        {
            this.CurrentHealth = initialHealth;
            this._firstTickEntered = firstTickEntered;
            this._releaseFirstTick = releaseFirstTick;
            this._subtractHealthOnDamage = subtractHealthOnDamage;
            var attributes = new Mock<IAttributeSystem>();
            attributes.Setup(a => a[Stats.CurrentHealth]).Returns(() => this.CurrentHealth);
            this.Attributes = attributes.Object;
            this.MagicEffectList = new MagicEffectsList(this);
        }

        public event EventHandler<DeathInformation>? Died;

        public ushort Id => 1;

        public GameMap CurrentMap => null!;

        public Point Position { get; set; }

        public IAttributeSystem Attributes { get; }

        public MagicEffectsList MagicEffectList { get; }

        public bool IsAlive => this.CurrentHealth > 0f;

        public bool IsTeleporting => false;

        public DeathInformation? LastDeath => null;

        public float CurrentHealth { get; private set; }

        public List<(string Kind, uint Damage)> DamageEvents { get; } = new();

        public ValueTask<HitInfo?> AttackByAsync(
            IAttacker attacker, SkillEntry? skill, bool isCombo, double damageFactor = 1.0, bool? isFinalStreakHit = null)
            => ValueTask.FromResult<HitInfo?>(null);

        public ValueTask ReflectDamageAsync(IAttacker reflector, uint damage) => ValueTask.CompletedTask;

        public ValueTask ApplyPoisonDamageAsync(IAttacker initialAttacker, uint damage)
            => this.RecordDamageAsync("Poison", damage);

        public ValueTask ApplyBleedingDamageAsync(IAttacker initialAttacker, uint damage)
            => this.RecordDamageAsync("Bleeding", damage);

        public ValueTask KillInstantlyAsync()
        {
            this.CurrentHealth = 0f;
            this.Died?.Invoke(this, new DeathInformation(0, string.Empty, default, 0));
            return ValueTask.CompletedTask;
        }

        private async ValueTask RecordDamageAsync(string kind, uint damage)
        {
            this.DamageEvents.Add((kind, damage));
            if (this._subtractHealthOnDamage)
            {
                this.CurrentHealth = Math.Max(0f, this.CurrentHealth - damage);
            }

            if (this._firstTickEntered is not null
                && this._releaseFirstTick is not null
                && Interlocked.Exchange(ref this._gateUsed, 1) == 0)
            {
                this._firstTickEntered.TrySetResult();
                await this._releaseFirstTick.Task.ConfigureAwait(false);
            }
        }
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

    private sealed class StrictTimerTimeProvider : TimeProvider
    {
        public List<StrictTimer> Timers { get; } = new();

        public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
        {
            var timer = new StrictTimer();
            this.Timers.Add(timer);
            return timer;
        }
    }

    private sealed class StrictTimer : ITimer
    {
        public int DisposeCount { get; private set; }

        public int DisposeAsyncCount { get; private set; }

        public int ChangeAfterDisposeCount { get; private set; }

        public bool Change(TimeSpan dueTime, TimeSpan period)
        {
            if (this.DisposeCount > 0 || this.DisposeAsyncCount > 0)
            {
                this.ChangeAfterDisposeCount++;
                return false;
            }

            return true;
        }

        public void Dispose() => this.DisposeCount++;

        public ValueTask DisposeAsync()
        {
            this.DisposeAsyncCount++;
            return ValueTask.CompletedTask;
        }
    }
}

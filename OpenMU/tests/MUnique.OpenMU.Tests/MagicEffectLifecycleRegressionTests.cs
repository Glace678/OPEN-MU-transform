// <copyright file="MagicEffectLifecycleRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Attributes;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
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

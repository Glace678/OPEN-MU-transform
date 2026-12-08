// <copyright file="AreaSkillAttackAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

using System.Buffers;
using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Action to attack with a skill which inflicts damage to an area of the current map of the player.
/// </summary>
public class AreaSkillAttackAction
{
    private const int UndefinedTarget = 0xFFFF;
    private const short ElectricSpikeSkillId = 65;

    /// <summary>
    /// Upper bound for the number of deferred (delayed) skill-hit tasks a single cast may schedule.
    /// </summary>
    private const int MaximumDeferredSkillHits = 64;

    private static readonly ConcurrentDictionary<AreaSkillSettings, FrustumBasedTargetFilter> FrustumFilters = new();

    /// <summary>
    /// Performs the skill by the player at the specified area.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="extraTargetId">The extra target identifier.</param>
    /// <param name="skillId">The skill identifier.</param>
    /// <param name="targetAreaCenter">The coordinates of the center of the target area.</param>
    /// <param name="rotation">The rotation in which the player is looking.</param>
    /// <param name="hitImplicitlyForExplicitSkill">If set to <c>true</c>, hit implicitly for explicit skills.</param>
    public async ValueTask AttackAsync(
        Player player,
        ushort extraTargetId,
        ushort skillId,
        Point targetAreaCenter,
        byte rotation,
        bool hitImplicitlyForExplicitSkill = false)
    {
        if (!player.IsAlive)
        {
            return;
        }

        var skillEntry = player.SkillList?.GetSkill(skillId);
        if (skillEntry?.Skill is not { } skill || skill.SkillType == SkillType.PassiveBoost)
        {
            return;
        }

        if (await IsRejectedBySpeedHackCheckAsync(player, skill).ConfigureAwait(false))
        {
            return;
        }

        if (!await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false))
        {
            return;
        }

        if (ShouldPerformAutomaticHits(skill, hitImplicitlyForExplicitSkill))
        {
            await this.PerformAutomaticHitsAsync(player, extraTargetId, targetAreaCenter, skillEntry, skill, rotation)
                .ConfigureAwait(false);
        }

        await player.ForEachWorldObserverAsync<IShowAreaSkillAnimationPlugIn>(
            p => p.ShowAreaSkillAnimationAsync(player, skill, targetAreaCenter, rotation),
            true).ConfigureAwait(false);
    }

    /// <summary>
    /// Applies the skill damage, elemental effects, and plugin callbacks to a single validated target.
    /// </summary>
    /// <param name="player">The attacking player.</param>
    /// <param name="skillEntry">The skill entry.</param>
    /// <param name="target">The target object.</param>
    /// <param name="targetAreaCenter">The center coordinate of the cast.</param>
    /// <param name="isCombo">If set to <c>true</c>, applies combo attack multipliers.</param>
    internal async ValueTask ApplySkillAsync(
        Player player,
        SkillEntry skillEntry,
        IAttackable target,
        Point targetAreaCenter,
        bool isCombo)
    {
        skillEntry.ThrowNotInitializedProperty(skillEntry.Skill is null, nameof(skillEntry.Skill));
        var skill = skillEntry.Skill;

        if (skill.SkillType == SkillType.Buff)
        {
            await target.ApplyMagicEffectAsync(player, skillEntry).ConfigureAwait(false);
            return;
        }

        var attackerLife = new SkillHitLifetime(player);
        var victimLife = new SkillHitLifetime(target);
        if (!attackerLife.IsCurrent(player) || !victimLife.IsCurrent(target) || player.CurrentMap != target.CurrentMap)
        {
            return;
        }

        var hitWeight = skill.NumberOfHitsPerAttack > 1 ? 1.0 / skill.NumberOfHitsPerAttack : 1.0;
        bool? isFinalStreakHit = skill.NumberOfHitsPerAttack > 1 ? false : null;
        var hitInfo = await target
            .AttackByAsync(player, skillEntry, isCombo, hitWeight, isFinalStreakHit)
            .ConfigureAwait(false);
        if (victimLife.IsCurrent(target) && attackerLife.IsCurrent(player))
        {
            await target.TryApplyElementalEffectsAsync(player, skillEntry, hitInfo).ConfigureAwait(false);
        }

        for (var hit = 2;
             hit <= skill.NumberOfHitsPerAttack && victimLife.IsCurrent(target) && attackerLife.IsCurrent(player);
             hit++)
        {
            var isLastHit = hit == skill.NumberOfHitsPerAttack;
            await target.AttackByAsync(player, skillEntry, isCombo, hitWeight, isLastHit).ConfigureAwait(false);
        }

        await InvokeAreaSkillStrategyAsync(player, target, skillEntry, targetAreaCenter, hitInfo).ConfigureAwait(false);
    }

    private static bool ShouldPerformAutomaticHits(Skill skill, bool hitImplicitlyForExplicitSkill)
        => skill.SkillType is SkillType.AreaSkillAutomaticHits or SkillType.AreaSkillExplicitTarget or SkillType.Buff
           || (skill.SkillType is SkillType.AreaSkillExplicitHits && hitImplicitlyForExplicitSkill);

    private static async ValueTask<bool> IsRejectedBySpeedHackCheckAsync(Player player, Skill skill)
    {
        if (skill.SkillType is SkillType.Buff or SkillType.Regeneration)
        {
            return false;
        }

        if (player.GameContext.PlugInManager.GetPlugInPoint<ISpeedHackCheatCheckPlugIn>() is not { } speedCheck)
        {
            return false;
        }

        var eventArgs = new SpeedHackCheckEventArgs();
        await speedCheck.AttackCheatCheckAsync(player, eventArgs).ConfigureAwait(false);
        return eventArgs.IsCheatDetected;
    }

    private static async ValueTask InvokeAreaSkillStrategyAsync(
        Player player,
        IAttackable target,
        SkillEntry skillEntry,
        Point targetAreaCenter,
        HitInfo? hitInfo)
    {
        var plugInManager = player.GameContext.PlugInManager;
        if (plugInManager.GetStrategy<short, IAreaSkillPlugIn>(skillEntry.Skill!.Number) is { } strategy)
        {
            await strategy
                .AfterTargetGotAttackedAsync(player, target, skillEntry, targetAreaCenter, hitInfo)
                .ConfigureAwait(false);
            return;
        }

        var baseSkill = skillEntry.GetBaseSkill();
        if (plugInManager.GetStrategy<short, IAreaSkillPlugIn>(baseSkill.Number) is { } baseStrategy)
        {
            await baseStrategy
                .AfterTargetGotAttackedAsync(player, target, skillEntry, targetAreaCenter, hitInfo)
                .ConfigureAwait(false);
        }
    }

    private static bool AreaSkillSettingsAreDefault([NotNullWhen(true)] AreaSkillSettings? settings)
    {
        if (settings is null)
        {
            return true;
        }

        return !settings.UseDeferredHits
               && settings.DelayPerOneDistance <= TimeSpan.Zero
               && settings.MinimumNumberOfHitsPerTarget == 1
               && settings.MaximumNumberOfHitsPerTarget == 1
               && settings.MinimumNumberOfHitsPerAttack == 0
               && settings.MaximumNumberOfHitsPerAttack == 0
               && Math.Abs(settings.HitChancePerDistanceMultiplier - 1.0) <= 0.00001f;
    }

    private static FrustumBasedTargetFilter GetOrCreateFrustumFilter(AreaSkillSettings settings)
        => FrustumFilters.GetOrAdd(
            settings,
            static s => new FrustumBasedTargetFilter(
                s.FrustumStartWidth,
                s.FrustumEndWidth,
                s.FrustumDistance,
                s.ProjectileCount > 0 ? s.ProjectileCount : 1));

    private static IAttackable? TryResolveValidExtraTarget(Player player, Skill skill, ushort extraTargetId)
    {
        var extraTarget = extraTargetId != UndefinedTarget ? player.GetObject(extraTargetId) as IAttackable : null;
        if (player.Logger.IsEnabled(LogLevel.Debug))
        {
            player.Logger.LogDebug(
                "GetTargets: skill={Skill}, extraTargetId={ExtraTargetId}, extraTarget={ExtraTarget}",
                skill.Name,
                extraTargetId,
                extraTarget?.ToString() ?? "null");
        }

        if (extraTarget is not null
            && extraTarget.CheckSkillTargetRestrictions(player, skill)
            && player.IsInRange(extraTarget.Position, skill.Range + 2)
            && !extraTarget.IsAtSafezone())
        {
            return extraTarget;
        }

        return null;
    }

    private static bool MatchesAreaTargetCandidate(
        IAttackable candidate,
        in AreaTargetFilter filter,
        ushort excludedExtraTargetId)
    {
        if (candidate.Id == excludedExtraTargetId
            || ReferenceEquals(candidate, filter.Caster)
            || candidate.IsAtSafezone()
            || !candidate.IsActive())
        {
            return false;
        }

        if (filter.Frustum is not null
            && !filter.Frustum.IsTargetWithinBounds(filter.Caster, candidate, filter.Rotation))
        {
            return false;
        }

        if (filter.UseTargetAreaFilter && candidate.GetDistanceTo(filter.AreaCenter) >= filter.TargetAreaRadius)
        {
            return false;
        }

        if (!filter.HitsPlayers && candidate is Player)
        {
            return false;
        }

        if (candidate is Monster { SummonedBy: not null })
        {
            return false;
        }

        return candidate.CheckSkillTargetRestrictions(filter.Caster, filter.Skill);
    }

    private static AreaTargetFilter BuildAreaTargetFilter(Player player, Point targetAreaCenter, Skill skill, byte rotation)
    {
        var settings = skill.AreaSkillSettings;
        var frustum = settings is { UseFrustumFilter: true } ? GetOrCreateFrustumFilter(settings) : null;
        var useArea = settings is { UseTargetAreaFilter: true };
        var radius = useArea ? settings!.TargetAreaDiameter * 0.5f : 0.0f;
        return new AreaTargetFilter(
            player,
            skill,
            targetAreaCenter,
            rotation,
            frustum,
            useArea,
            radius,
            player.GameContext.Configuration.AreaSkillHitsPlayer);
    }

    private static int CollectTargetsIntoBuffer(
        Player player,
        Point targetAreaCenter,
        Skill skill,
        byte rotation,
        ushort extraTargetId,
        out IAttackable[] rentedBuffer)
    {
        var validExtra = TryResolveValidExtraTarget(player, skill, extraTargetId);
        if (skill.SkillType == SkillType.AreaSkillExplicitTarget)
        {
            if (validExtra is null)
            {
                rentedBuffer = [];
                return 0;
            }

            rentedBuffer = ArrayPool<IAttackable>.Shared.Rent(1);
            rentedBuffer[0] = validExtra;
            return 1;
        }

        IList<IAttackable>? rawCandidates = null;
        if (player.IsInRange(targetAreaCenter, skill.Range + 2) && player.CurrentMap is { } currentMap)
        {
            var range = skill.AreaSkillSettings?.EffectRange > 0 ? skill.AreaSkillSettings.EffectRange : skill.Range;
            rawCandidates = currentMap.GetAttackablesInRange(targetAreaCenter, range);
        }

        var maxCapacity = (validExtra is not null ? 1 : 0) + (rawCandidates?.Count ?? 0);
        if (maxCapacity == 0)
        {
            rentedBuffer = [];
            return 0;
        }

        rentedBuffer = ArrayPool<IAttackable>.Shared.Rent(maxCapacity);
        var count = 0;
        if (validExtra is not null)
        {
            rentedBuffer[count++] = validExtra;
        }

        if (rawCandidates is not null && rawCandidates.Count > 0)
        {
            var filter = BuildAreaTargetFilter(player, targetAreaCenter, skill, rotation);
            for (var i = 0; i < rawCandidates.Count; i++)
            {
                var candidate = rawCandidates[i];
                if (MatchesAreaTargetCandidate(candidate, in filter, extraTargetId))
                {
                    rentedBuffer[count++] = candidate;
                }
            }
        }

        return count;
    }

    private static void SortTargetsByCasterDistanceInPlace(Player player, Span<IAttackable> targets)
    {
        if (targets.Length <= 1)
        {
            return;
        }

        var distancePairs = ArrayPool<TargetDistancePair>.Shared.Rent(targets.Length);
        try
        {
            var span = distancePairs.AsSpan(0, targets.Length);
            for (var i = 0; i < targets.Length; i++)
            {
                span[i] = new TargetDistancePair(targets[i], player.GetDistanceTo(targets[i]));
            }

            span.Sort(static (a, b) => a.Distance.CompareTo(b.Distance));
            for (var i = 0; i < targets.Length; i++)
            {
                targets[i] = span[i].Target;
            }
        }
        finally
        {
            ArrayPool<TargetDistancePair>.Shared.Return(distancePairs, clearArray: true);
        }
    }

    private static bool CanCasterExecuteAutomaticHits(Player player, Skill skill)
    {
        if (player.Attributes is not { } attributes)
        {
            return false;
        }

        if (attributes[Stats.IsStunned] > 0)
        {
            player.Logger.LogWarning("Probably Hacker - player {player} is attacking in stunned state", player);
            return false;
        }

        if (attributes[Stats.IsAsleep] > 0)
        {
            player.Logger.LogWarning("Probably Hacker - player {player} is attacking in sleep state", player);
            return false;
        }

        if (player.IsAtSafezone())
        {
            player.Logger.LogWarning("Probably Hacker - player {player} is attacking from safezone", player);
            return false;
        }

        if (skill.MovesToTarget && attributes[Stats.EquippedWeaponCount] == 0)
        {
            return false;
        }

        return attributes[Stats.AmmunitionConsumptionRate] <= attributes[Stats.AmmunitionAmount];
    }

    private static MultiProjectilePlan BuildExecutionPlan(
        Player player,
        AreaSkillSettings settings,
        Span<IAttackable> targets,
        ushort extraTargetId,
        byte clientRotation)
    {
        var maxAttacks = settings.MaximumNumberOfHitsPerAttack == 0
            ? int.MaxValue
            : settings.MaximumNumberOfHitsPerAttack;
        var minAttacks = settings.MinimumNumberOfHitsPerAttack == 0
            ? maxAttacks
            : settings.MinimumNumberOfHitsPerAttack;

        if (settings is not { UseFrustumFilter: true, ProjectileCount: > 1 })
        {
            return new MultiProjectilePlan(
                null,
                ExtraProjectiles: 0,
                ProjectileCount: 1,
                AttackRounds: settings.MaximumNumberOfHitsPerTarget,
                MinAttacks: minAttacks,
                MaxAttacks: maxAttacks,
                EffectiveRotation: clientRotation,
                ResolvedExtraTarget: null);
        }

        SortTargetsByCasterDistanceInPlace(player, targets);
        var filter = GetOrCreateFrustumFilter(settings);
        var extraProjectiles = (int)player.Attributes![Stats.ExtraProjectiles];
        var projectileCount = settings.ProjectileCount + extraProjectiles;
        IAttackable? matchedExtra = null;
        for (var i = 0; i < targets.Length; i++)
        {
            if (targets[i].Id == extraTargetId)
            {
                matchedExtra = targets[i];
                break;
            }
        }

        var effectiveRotation = clientRotation;
        if (matchedExtra is not null)
        {
            var angle = (float)player.Position.GetAngleDegreeTo(matchedExtra.Position);
            effectiveRotation = (byte)((angle / 360.0f) * 256.0f);
        }

        return new MultiProjectilePlan(
            filter,
            extraProjectiles,
            projectileCount,
            AttackRounds: 1,
            MinAttacks: projectileCount,
            MaxAttacks: projectileCount,
            effectiveRotation,
            matchedExtra);
    }

    private static double ComputeTargetHitChance(
        Player player,
        IAttackable target,
        AreaSkillSettings settings,
        int attackRound,
        int attackCount,
        int minAttacks)
    {
        if (attackRound >= settings.MinimumNumberOfHitsPerTarget)
        {
            return Math.Pow(settings.HitChancePerDistanceMultiplier, player.GetDistanceTo(target));
        }

        if (attackCount >= minAttacks)
        {
            return 0.5;
        }

        return 1.0;
    }

    private static async ValueTask ApplyElectricSpikePartyDrainAsync(Player caster, GameMap? castMap)
    {
        if (castMap is null
            || caster.Attributes?[Stats.NearbyPartyMemberCount] is not > 0
            || caster.Party?.PartyList is not { } partyList)
        {
            return;
        }

        for (var i = 0; i < partyList.Count; i++)
        {
            if (partyList[i] is not Player member || ReferenceEquals(member, caster))
            {
                continue;
            }

            await DrainSinglePartyMemberForElectricSpikeAsync(caster, castMap, member).ConfigureAwait(false);
        }
    }

    private static async ValueTask DrainSinglePartyMemberForElectricSpikeAsync(
        Player caster,
        GameMap castMap,
        Player member)
    {
        if (member.PlayerState.CurrentState != PlayerState.EnteredWorld
            || !member.IsAlive
            || member.CurrentMap != castMap
            || member.IsAtSafezone()
            || member.Attributes is not { } memberAttributes)
        {
            return;
        }

        bool isObservingCaster;
        using (await member.ObserverLock.ReaderLockAsync().ConfigureAwait(false))
        {
            isObservingCaster = member.Observers.Contains(caster);
        }

        if (!isObservingCaster)
        {
            return;
        }

        var currentHp = memberAttributes[Stats.CurrentHealth];
        if (currentHp > 1.0f)
        {
            var drainedHp = Math.Max(1.0f, currentHp * 0.8f);
            if (Math.Abs(drainedHp - currentHp) > float.Epsilon)
            {
                memberAttributes[Stats.CurrentHealth] = drainedHp;
            }
        }

        var currentMp = memberAttributes[Stats.CurrentMana];
        if (currentMp > 0.0f)
        {
            var drainedMp = Math.Max(0.0f, currentMp * 0.95f);
            if (Math.Abs(drainedMp - currentMp) > float.Epsilon)
            {
                memberAttributes[Stats.CurrentMana] = drainedMp;
            }
        }
    }

    private async ValueTask PerformAutomaticHitsAsync(
        Player player,
        ushort extraTargetId,
        Point targetAreaCenter,
        SkillEntry skillEntry,
        Skill skill,
        byte rotation)
    {
        if (!CanCasterExecuteAutomaticHits(player, skill))
        {
            return;
        }

        var isCombo = player.ComboState is { } comboState
                      && await comboState.RegisterSkillAsync(skill).ConfigureAwait(false);

        IAttackable? extraTarget;
        if (skill.AreaSkillSettings is not { } areaSkillSettings || AreaSkillSettingsAreDefault(areaSkillSettings))
        {
            extraTarget = await this.HitDefaultTargetsDirectAsync(
                    player,
                    extraTargetId,
                    targetAreaCenter,
                    skillEntry,
                    skill,
                    rotation,
                    isCombo)
                .ConfigureAwait(false);
        }
        else
        {
            extraTarget = await this.AttackConfiguredTargetsAsync(
                    player,
                    extraTargetId,
                    targetAreaCenter,
                    skillEntry,
                    skill,
                    areaSkillSettings,
                    rotation,
                    isCombo)
                .ConfigureAwait(false);
        }

        if (isCombo)
        {
            await player.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(
                p => p.ShowComboAnimationAsync(player, extraTarget),
                true).ConfigureAwait(false);
        }
    }

    private async ValueTask<IAttackable?> HitDefaultTargetsDirectAsync(
        Player player,
        ushort extraTargetId,
        Point targetAreaCenter,
        SkillEntry skillEntry,
        Skill skill,
        byte rotation,
        bool isCombo)
    {
        var validExtra = TryResolveValidExtraTarget(player, skill, extraTargetId);
        IAttackable? hitExtra = null;
        if (validExtra is not null)
        {
            hitExtra = validExtra;
            await this.ApplySkillAsync(player, skillEntry, validExtra, targetAreaCenter, isCombo).ConfigureAwait(false);
        }

        if (skill.SkillType == SkillType.AreaSkillExplicitTarget
            || !player.IsInRange(targetAreaCenter, skill.Range + 2)
            || player.CurrentMap is not { } currentMap)
        {
            return hitExtra;
        }

        var range = skill.AreaSkillSettings?.EffectRange > 0 ? skill.AreaSkillSettings.EffectRange : skill.Range;
        var candidates = currentMap.GetAttackablesInRange(targetAreaCenter, range);
        var filter = BuildAreaTargetFilter(player, targetAreaCenter, skill, rotation);
        for (var i = 0; i < candidates.Count; i++)
        {
            var candidate = candidates[i];
            if (!MatchesAreaTargetCandidate(candidate, in filter, extraTargetId))
            {
                continue;
            }

            await this.ApplySkillAsync(player, skillEntry, candidate, targetAreaCenter, isCombo).ConfigureAwait(false);
        }

        return hitExtra;
    }

    private async ValueTask<IAttackable?> AttackConfiguredTargetsAsync(
        Player player,
        ushort extraTargetId,
        Point targetAreaCenter,
        SkillEntry skillEntry,
        Skill skill,
        AreaSkillSettings settings,
        byte rotation,
        bool isCombo)
    {
        var targetCount = CollectTargetsIntoBuffer(
            player,
            targetAreaCenter,
            skill,
            rotation,
            extraTargetId,
            out var targetsBuffer);

        DeferredSkillHit[]? deferredBuffer = null;
        var deferredCount = 0;
        var scheduledDeferred = false;
        try
        {
            var plan = BuildExecutionPlan(
                player,
                settings,
                targetsBuffer.AsSpan(0, targetCount),
                extraTargetId,
                rotation);
            var casterLife = new SkillHitLifetime(player);
            var castMap = player.CurrentMap;
            var timeProvider = player.TimeProvider;
            var castStartedTimestamp = timeProvider.GetTimestamp();

            var (attackCount, extraTarget) = await this.EvaluateProjectileRoundsAsync(
                    player,
                    extraTargetId,
                    targetAreaCenter,
                    skillEntry,
                    settings,
                    targetsBuffer,
                    targetCount,
                    plan,
                    casterLife,
                    castMap,
                    isCombo,
                    (due, target) =>
                    {
                        if (deferredCount >= MaximumDeferredSkillHits)
                        {
                            return;
                        }

                        deferredBuffer ??= ArrayPool<DeferredSkillHit>.Shared.Rent(MaximumDeferredSkillHits);
                        deferredBuffer[deferredCount] = new DeferredSkillHit(
                            due,
                            deferredCount,
                            target,
                            new SkillHitLifetime(target));
                        deferredCount++;
                    })
                .ConfigureAwait(false);

            if (deferredBuffer is not null && deferredCount > 0)
            {
                scheduledDeferred = true;
                this.ScheduleDeferredDelivery(
                    player,
                    skillEntry,
                    targetAreaCenter,
                    isCombo,
                    casterLife,
                    castMap,
                    timeProvider,
                    castStartedTimestamp,
                    deferredBuffer,
                    deferredCount);
            }

            if (skill.Number == ElectricSpikeSkillId && attackCount > 0)
            {
                await ApplyElectricSpikePartyDrainAsync(player, castMap).ConfigureAwait(false);
            }

            return extraTarget;
        }
        finally
        {
            if (targetsBuffer.Length > 0)
            {
                ArrayPool<IAttackable>.Shared.Return(targetsBuffer, clearArray: true);
            }

            if (!scheduledDeferred && deferredBuffer is not null)
            {
                ArrayPool<DeferredSkillHit>.Shared.Return(deferredBuffer, clearArray: true);
            }
        }
    }

    private async ValueTask<(int AttackCount, IAttackable? ExtraTarget)> EvaluateProjectileRoundsAsync(
        Player player,
        ushort extraTargetId,
        Point targetAreaCenter,
        SkillEntry skillEntry,
        AreaSkillSettings settings,
        IAttackable[] targetsBuffer,
        int targetCount,
        MultiProjectilePlan plan,
        SkillHitLifetime casterLife,
        GameMap? castMap,
        bool isCombo,
        Action<TimeSpan, IAttackable> enqueueDeferredHit)
    {
        var extraTarget = plan.ResolvedExtraTarget;
        var attackCount = 0;
        var currentDelay = TimeSpan.Zero;

        for (var projectileIndex = 0;
             projectileIndex < plan.ProjectileCount && attackCount < plan.MaxAttacks;
             projectileIndex++)
        {
            for (var attackRound = 0;
                 attackRound < plan.AttackRounds && attackCount < plan.MaxAttacks;
                 attackRound++)
            {
                (attackCount, extraTarget) = await this.EvaluateSingleAttackRoundAsync(
                        player,
                        extraTargetId,
                        targetAreaCenter,
                        skillEntry,
                        settings,
                        targetsBuffer,
                        targetCount,
                        plan,
                        casterLife,
                        castMap,
                        isCombo,
                        projectileIndex,
                        attackRound,
                        currentDelay,
                        attackCount,
                        extraTarget,
                        enqueueDeferredHit)
                    .ConfigureAwait(false);
                currentDelay += settings.DelayBetweenHits;
            }
        }

        return (attackCount, extraTarget);
    }

    private async ValueTask<(int AttackCount, IAttackable? ExtraTarget)> EvaluateSingleAttackRoundAsync(
        Player player,
        ushort extraTargetId,
        Point targetAreaCenter,
        SkillEntry skillEntry,
        AreaSkillSettings settings,
        IAttackable[] targetsBuffer,
        int targetCount,
        MultiProjectilePlan plan,
        SkillHitLifetime casterLife,
        GameMap? castMap,
        bool isCombo,
        int projectileIndex,
        int attackRound,
        TimeSpan currentDelay,
        int attackCount,
        IAttackable? extraTarget,
        Action<TimeSpan, IAttackable> enqueueDeferredHit)
    {
        for (var i = 0; i < targetCount && attackCount < plan.MaxAttacks; i++)
        {
            var target = targetsBuffer[i];
            if (target.Id == extraTargetId)
            {
                extraTarget = target;
            }

            if (!casterLife.IsCurrent(player) || target.CurrentMap != castMap || !target.IsAlive)
            {
                continue;
            }

            if (plan.Filter is not null
                && !plan.Filter.IsTargetWithinBounds(
                    player,
                    target,
                    plan.EffectiveRotation,
                    projectileIndex,
                    plan.ExtraProjectiles))
            {
                continue;
            }

            var hitChance = ComputeTargetHitChance(player, target, settings, attackRound, attackCount, plan.MinAttacks);
            if (hitChance < 1.0 && !Rand.NextRandomBool(hitChance))
            {
                continue;
            }

            var attackDelay = currentDelay + (settings.DelayPerOneDistance * player.GetDistanceTo(target));
            attackCount++;
            if (attackDelay == TimeSpan.Zero)
            {
                if (!target.IsAtSafezone() && target.IsActive())
                {
                    await this.ApplySkillAsync(player, skillEntry, target, targetAreaCenter, isCombo)
                        .ConfigureAwait(false);
                }
            }
            else
            {
                enqueueDeferredHit(attackDelay, target);
            }

            if (plan.Filter is not null)
            {
                break;
            }
        }

        return (attackCount, extraTarget);
    }

    private void ScheduleDeferredDelivery(
        Player player,
        SkillEntry skillEntry,
        Point targetAreaCenter,
        bool isCombo,
        SkillHitLifetime casterLife,
        GameMap? castMap,
        TimeProvider timeProvider,
        long castStartedTimestamp,
        DeferredSkillHit[] rentedHits,
        int hitCount)
    {
        rentedHits.AsSpan(0, hitCount).Sort(static (a, b) =>
            a.Due != b.Due ? a.Due.CompareTo(b.Due) : a.Order.CompareTo(b.Order));
        var cancelToken = player.SkillCancelTokenSource?.Token ?? default;

        DeferredAction.Start(() => this.DeliverDeferredHitsAsync(
            player,
            skillEntry,
            targetAreaCenter,
            isCombo,
            casterLife,
            castMap,
            timeProvider,
            castStartedTimestamp,
            rentedHits,
            hitCount,
            cancelToken));
    }

    private async Task DeliverDeferredHitsAsync(
        Player player,
        SkillEntry skillEntry,
        Point targetAreaCenter,
        bool isCombo,
        SkillHitLifetime casterLife,
        GameMap? castMap,
        TimeProvider timeProvider,
        long castStartedTimestamp,
        DeferredSkillHit[] rentedHits,
        int hitCount,
        CancellationToken cancelToken)
    {
        try
        {
            for (var i = 0; i < hitCount; i++)
            {
                if (cancelToken.IsCancellationRequested || !casterLife.IsCurrent(player))
                {
                    break;
                }

                var hit = rentedHits[i];
                try
                {
                    var elapsed = timeProvider.GetElapsedTime(castStartedTimestamp);
                    var remaining = hit.Due - elapsed;
                    if (remaining > TimeSpan.Zero)
                    {
                        await Task.Delay(remaining, timeProvider, cancelToken).ConfigureAwait(false);
                    }

                    await player.RunPersistenceExclusiveAsync(() =>
                        casterLife.IsCurrent(player)
                        && player.IsActive()
                        && !player.IsAtSafezone()
                        && hit.Life.IsCurrent(hit.Target)
                        && hit.Target.CurrentMap == castMap
                        && hit.Target.IsActive()
                        && !hit.Target.IsAtSafezone()
                            ? this.ApplySkillAsync(player, skillEntry, hit.Target, targetAreaCenter, isCombo)
                            : ValueTask.CompletedTask).ConfigureAwait(false);
                }
                catch (OperationCanceledException)
                {
                    break;
                }
                catch (Exception ex)
                {
                    player.Logger.LogError(ex, "Unexpected error during deferred area skill hit for {Player}.", player);
                }
            }
        }
        finally
        {
            ArrayPool<DeferredSkillHit>.Shared.Return(rentedHits, clearArray: true);
        }
    }

    private readonly record struct AreaTargetFilter(
        Player Caster,
        Skill Skill,
        Point AreaCenter,
        byte Rotation,
        FrustumBasedTargetFilter? Frustum,
        bool UseTargetAreaFilter,
        float TargetAreaRadius,
        bool HitsPlayers);

    private readonly record struct TargetDistancePair(IAttackable Target, double Distance);

    private readonly record struct DeferredSkillHit(
        TimeSpan Due,
        int Order,
        IAttackable Target,
        SkillHitLifetime Life);

    private readonly record struct MultiProjectilePlan(
        FrustumBasedTargetFilter? Filter,
        int ExtraProjectiles,
        int ProjectileCount,
        int AttackRounds,
        int MinAttacks,
        int MaxAttacks,
        byte EffectiveRotation,
        IAttackable? ResolvedExtraTarget);
}

// <copyright file="AreaSkillAttackAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Skills;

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
    /// Upper bound for the number of deferred (delayed) skill-hit tasks a single cast may schedule,
    /// so a large area hit cannot spawn an unbounded number of pending timers.
    /// </summary>
    private const int MaximumDeferredSkillHits = 64;

    private static readonly ConcurrentDictionary<AreaSkillSettings, FrustumBasedTargetFilter> FrustumFilters = new();

    /// <summary>
    /// Performs the skill by the player at the specified area. Additionally, to the target area, a target object can be specified.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="extraTargetId">The extra target identifier.</param>
    /// <param name="skillId">The skill identifier.</param>
    /// <param name="targetAreaCenter">The coordinates of the center of the target area.</param>
    /// <param name="rotation">The rotation in which the player is looking. It's not really relevant for the hitted objects yet, but for some directed skills in the future it might be.</param>
    /// <param name="hitImplicitlyForExplicitSkill">If set to <c>true</c>, hit implicitly for <see cref="SkillType.AreaSkillExplicitHits"/>.</param>
    public async ValueTask AttackAsync(Player player, ushort extraTargetId, ushort skillId, Point targetAreaCenter,
        byte rotation, bool hitImplicitlyForExplicitSkill = false)
    {
        // A dead player must not keep attacking/casting after death (DPS, kill score, state changes).
        if (!player.IsAlive)
        {
            return;
        }

        var skillEntry = player.SkillList?.GetSkill(skillId);
        if (skillEntry?.Skill is not { } skill || skill.SkillType == SkillType.PassiveBoost)
        {
            return;
        }

        if (skill.SkillType != SkillType.Buff && skill.SkillType != SkillType.Regeneration)
        {
            if (player.GameContext.PlugInManager.GetPlugInPoint<ISpeedHackCheatCheckPlugIn>() is { } speedCheck)
            {
                var eventArgs = new SpeedHackCheckEventArgs();
                await speedCheck.AttackCheatCheckAsync(player, eventArgs).ConfigureAwait(false);
                if (eventArgs.IsCheatDetected)
                {
                    return;
                }
            }
        }

        if (!await player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false))
        {
            return;
        }

        if (skill.SkillType is SkillType.AreaSkillAutomaticHits or SkillType.AreaSkillExplicitTarget or SkillType.Buff
            || (skill.SkillType is SkillType.AreaSkillExplicitHits && hitImplicitlyForExplicitSkill))
        {
            // todo: delayed automatic hits, like evil spirit, flame, triple shot... when hitImplicitlyForExplicitSkill = true.
            await this.PerformAutomaticHitsAsync(player, extraTargetId, targetAreaCenter, skillEntry!, skill, rotation)
                .ConfigureAwait(false);
        }

        await player.ForEachWorldObserverAsync<IShowAreaSkillAnimationPlugIn>(p => p.ShowAreaSkillAnimationAsync(player,
            skill, targetAreaCenter, rotation), true).ConfigureAwait(false);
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

    private static IEnumerable<IAttackable> GetTargets(Player player, Point targetAreaCenter, Skill skill,
        byte rotation, ushort extraTargetId)
    {
        var isExtraTargetDefined = extraTargetId != UndefinedTarget;
        var extraTarget = isExtraTargetDefined ? player.GetObject(extraTargetId) as IAttackable : null;

        player.Logger.LogDebug(
            "GetTargets: skill={Skill}, extraTargetId={ExtraTargetId}, extraTarget={ExtraTarget}", skill.Name,
                extraTargetId, extraTarget?.ToString() ?? "null");

        if (skill.SkillType == SkillType.AreaSkillExplicitTarget)
        {
            if (extraTarget?.CheckSkillTargetRestrictions(player, skill) is true
                && player.IsInRange(extraTarget.Position, skill.Range + 2)
                && !extraTarget.IsAtSafezone())
            {
                yield return extraTarget;
            }

            yield break;
        }

        // Include the explicit extra target if it's valid and in range
        if (extraTarget is not null
            && extraTarget.CheckSkillTargetRestrictions(player, skill)
            && player.IsInRange(extraTarget.Position, skill.Range + 2)
            && !extraTarget.IsAtSafezone())
        {
            yield return extraTarget;
        }

        var targetsInRange = GetTargetsInRange(player, targetAreaCenter, skill, rotation);
        for (int i = 0; i < targetsInRange.Count; i++)
        {
            var target = targetsInRange[i];

            // Skip the extra target if we already yielded it
            if (target.Id == extraTargetId)
            {
                continue;
            }

            yield return target;
        }
    }

    private static IList<IAttackable> GetTargetsInRange(Player player, Point targetAreaCenter, Skill skill, byte rotation)
    {
        // GAP-FU-01: never trust the client-supplied area center; require it to be within
        // the caster's cast range, matching the explicit-target path above.
        if (!player.IsInRange(targetAreaCenter, skill.Range + 2))
        {
            return Array.Empty<IAttackable>();
        }

        if (player.CurrentMap is not { } currentMap)
        {
            return Array.Empty<IAttackable>();
        }

        var areaSkillSettings = skill.AreaSkillSettings;
        var range = areaSkillSettings?.EffectRange > 0 ? areaSkillSettings.EffectRange : skill.Range;
        var candidates = currentMap.GetAttackablesInRange(targetAreaCenter, range);
        if (candidates.Count == 0)
        {
            return candidates;
        }

        var filter = CreateAreaTargetFilter(player, targetAreaCenter, skill, areaSkillSettings, rotation);
        var writeIndex = 0;
        for (int i = 0; i < candidates.Count; i++)
        {
            var target = candidates[i];
            if (!filter.Matches(target))
            {
                continue;
            }

            if (writeIndex != i)
            {
                candidates[writeIndex] = target;
            }

            writeIndex++;
        }

        return TrimFilteredCandidates(candidates, writeIndex);
    }

    private static AreaTargetFilter CreateAreaTargetFilter(
        Player player,
        Point targetAreaCenter,
        Skill skill,
        AreaSkillSettings? areaSkillSettings,
        byte rotation)
    {
        FrustumBasedTargetFilter? frustumFilter = null;
        if (areaSkillSettings is { UseFrustumFilter: true })
        {
            frustumFilter = FrustumFilters.GetOrAdd(
                areaSkillSettings,
                static s => new FrustumBasedTargetFilter(
                    s.FrustumStartWidth,
                    s.FrustumEndWidth,
                    s.FrustumDistance,
                    s.ProjectileCount > 0 ? s.ProjectileCount : 1));
        }

        var useTargetAreaFilter = areaSkillSettings is { UseTargetAreaFilter: true };
        var targetAreaRadius = useTargetAreaFilter ? areaSkillSettings!.TargetAreaDiameter * 0.5f : 0f;
        var hitsPlayer = player.GameContext.Configuration.AreaSkillHitsPlayer;
        return new AreaTargetFilter(
            player,
            targetAreaCenter,
            skill,
            rotation,
            frustumFilter,
            useTargetAreaFilter,
            targetAreaRadius,
            hitsPlayer);
    }

    private static IList<IAttackable> TrimFilteredCandidates(IList<IAttackable> candidates, int count)
    {
        if (candidates is List<IAttackable> list)
        {
            if (count < list.Count)
            {
                list.RemoveRange(count, list.Count - count);
            }

            return list;
        }

        var filtered = new List<IAttackable>(count);
        for (int i = 0; i < count; i++)
        {
            filtered.Add(candidates[i]);
        }

        return filtered;
    }

    private async ValueTask PerformAutomaticHitsAsync(Player player, ushort extraTargetId, Point targetAreaCenter,
        SkillEntry skillEntry, Skill skill, byte rotation)
    {
        if (player.Attributes is not { } attributes)
        {
            return;
        }

        if (attributes[Stats.IsStunned] > 0)
        {
            player.Logger.LogWarning("Probably Hacker - player {player} is attacking in stunned state", player);
            return;
        }

        if (attributes[Stats.IsAsleep] > 0)
        {
            player.Logger.LogWarning("Probably Hacker - player {player} is attacking in sleep state", player);
            return;
        }

        if (player.IsAtSafezone())
        {
            player.Logger.LogWarning("Probably Hacker - player {player} is attacking from safezone", player);
            return;
        }

        // Skills that move attacker to target (e.g., Twisting Slash, Death Stab) require a weapon
        if (skill.MovesToTarget && player.Attributes[Stats.EquippedWeaponCount] == 0)
        {
            return;
        }

        if (player.Attributes[Stats.AmmunitionConsumptionRate] > player.Attributes[Stats.AmmunitionAmount])
        {
            return;
        }

        bool isCombo = false;
        if (player.ComboState is { } comboState)
        {
            isCombo = await comboState.RegisterSkillAsync(skill).ConfigureAwait(false);
        }

        IAttackable? extraTarget = null;
        var targets = GetTargets(player, targetAreaCenter, skill, rotation, extraTargetId);
        if (skill.AreaSkillSettings is not { } areaSkillSettings
            || AreaSkillSettingsAreDefault(areaSkillSettings))
        {
            // Just hit all targets once.
            foreach (var target in targets)
            {
                if (target.Id == extraTargetId)
                {
                    extraTarget = target;
                }

                await this.ApplySkillAsync(player, skillEntry, target, targetAreaCenter, isCombo).ConfigureAwait(false);
            }
        }
        else
        {
            extraTarget = await this.AttackTargetsAsync(player, extraTargetId, targetAreaCenter, skillEntry,
                areaSkillSettings, targets, rotation, isCombo).ConfigureAwait(false);
        }

        if (isCombo)
        {
            await player.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(p => p.ShowComboAnimationAsync(player,
                extraTarget), true).ConfigureAwait(false);
        }
    }

    private async Task<IAttackable?> AttackTargetsAsync(
        Player player,
        ushort extraTargetId,
        Point targetAreaCenter,
        SkillEntry skillEntry,
        AreaSkillSettings settings,
        IEnumerable<IAttackable> targets,
        byte rotation,
        bool isCombo)
    {
        var cast = new AreaCast(this, player, skillEntry, targetAreaCenter, settings, isCombo);
        return await cast.RunAsync(targets, extraTargetId, rotation).ConfigureAwait(false);
    }

    internal async ValueTask ApplySkillAsync(Player player, SkillEntry skillEntry, IAttackable target, Point targetAreaCenter, bool isCombo)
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

        var hitWeight = skill.NumberOfHitsPerAttack > 1 ? (1.0 / skill.NumberOfHitsPerAttack) : 1.0;
        var hitInfo = await target.AttackByAsync(player, skillEntry, isCombo, hitWeight,
            skill.NumberOfHitsPerAttack > 1 ? false : null).ConfigureAwait(false);
        if (victimLife.IsCurrent(target) && attackerLife.IsCurrent(player))
        {
            await target.TryApplyElementalEffectsAsync(player, skillEntry, hitInfo).ConfigureAwait(false);
        }

        for (int hit = 2; hit <= skill.NumberOfHitsPerAttack && victimLife.IsCurrent(target) && attackerLife.IsCurrent(player); hit++)
        {
            await target.AttackByAsync(player, skillEntry, isCombo, hitWeight, hit == skill.NumberOfHitsPerAttack).ConfigureAwait(false);
        }

        if (player.GameContext.PlugInManager.GetStrategy<short, IAreaSkillPlugIn>(skillEntry.Skill.Number) is { } strategy)
        {
            await strategy.AfterTargetGotAttackedAsync(player, target, skillEntry, targetAreaCenter, hitInfo).ConfigureAwait(false);
            return;
        }

        var baseSkill = skillEntry.GetBaseSkill();
        if (player.GameContext.PlugInManager.GetStrategy<short, IAreaSkillPlugIn>(baseSkill.Number) is { } baseSkillStrategy)
        {
            await baseSkillStrategy.AfterTargetGotAttackedAsync(player, target, skillEntry, targetAreaCenter, hitInfo)
                .ConfigureAwait(false);
        }
    }

    private static async ValueTask ApplyElectricSpikePartyDrainAsync(Player caster, GameMap? castMap)
    {
        // A party formed after actors became mutual observers has no new AOI add event.
        // Membership and the observed actor on this map are authoritative, not the cached counter.
        if (castMap is null || caster.Party?.PartyList is not { } partyList)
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

    private readonly record struct AreaTargetFilter(
        Player Caster,
        Point TargetAreaCenter,
        Skill Skill,
        byte Rotation,
        FrustumBasedTargetFilter? FrustumFilter,
        bool UseTargetAreaFilter,
        float TargetAreaRadius,
        bool HitsPlayer)
    {
        public bool Matches(IAttackable target)
        {
            if (target == this.Caster || target.IsAtSafezone() || !target.IsActive())
            {
                return false;
            }

            if (this.FrustumFilter is not null
                && !this.FrustumFilter.IsTargetWithinBounds(this.Caster, target, this.Rotation))
            {
                return false;
            }

            if (this.UseTargetAreaFilter && !(target.GetDistanceTo(this.TargetAreaCenter) < this.TargetAreaRadius))
            {
                return false;
            }

            if (!this.HitsPlayer && target is Player)
            {
                return false;
            }

            // Exclude summoned monsters from implicit area attacks
            return target is not Monster { SummonedBy: not null }
                && target.CheckSkillTargetRestrictions(this.Caster, this.Skill);
        }
    }

    private sealed class AreaCast(
        AreaSkillAttackAction action,
        Player player,
        SkillEntry skill,
        Point center,
        AreaSkillSettings settings,
        bool combo)
    {
        private readonly GameMap? _map = player.CurrentMap;
        private readonly SkillHitLifetime _life = new(player);
        private readonly long _started = player.TimeProvider.GetTimestamp();
        private readonly CancellationToken _cancel = player.SkillCancelTokenSource?.Token ?? default;
        private readonly List<PendingHit> _pending = new();
        private int _maximum = settings.MaximumNumberOfHitsPerAttack == 0
            ? int.MaxValue : settings.MaximumNumberOfHitsPerAttack;
        private int _minimum;
        private int _count;
        private int _rounds = settings.MaximumNumberOfHitsPerTarget;
        private int _projectiles = 1;
        private int _extraProjectiles;
        private IAttackable? _extraTarget;
        private FrustumBasedTargetFilter? _filter;
        private TimeSpan _roundDelay;

        public async ValueTask<IAttackable?> RunAsync(IEnumerable<IAttackable> targets, ushort extraId, byte rotation)
        {
            var ordered = targets.ToList();
            this._minimum = settings.MinimumNumberOfHitsPerAttack == 0
                ? this._maximum : settings.MinimumNumberOfHitsPerAttack;
            if (settings is { UseFrustumFilter: true, ProjectileCount: > 1 })
            {
                this.ConfigureProjectiles(ordered, extraId, ref rotation);
            }

            for (var projectile = 0; projectile < this._projectiles && this._count < this._maximum; projectile++)
            {
                for (var round = 0; round < this._rounds && this._count < this._maximum; round++)
                {
                    await this.ResolveRoundAsync(ordered, extraId, rotation, projectile, round).ConfigureAwait(false);
                    this._roundDelay += settings.DelayBetweenHits;
                }
            }

            if (this._pending.Count > 0)
            {
                this._pending.Sort(static (a, b) =>
                    a.Due != b.Due ? a.Due.CompareTo(b.Due) : a.Order.CompareTo(b.Order));
                DeferredAction.Start(this.DeliverAsync);
            }

            if (skill.Skill?.Number == ElectricSpikeSkillId && this._count > 0)
            {
                await ApplyElectricSpikePartyDrainAsync(player, this._map).ConfigureAwait(false);
            }

            return this._extraTarget;
        }

        private void ConfigureProjectiles(List<IAttackable> targets, ushort extraId, ref byte rotation)
        {
            targets.Sort((a, b) => player.GetDistanceTo(a).CompareTo(player.GetDistanceTo(b)));
            this._filter = FrustumFilters.GetOrAdd(settings, static s => new FrustumBasedTargetFilter(
                s.FrustumStartWidth, s.FrustumEndWidth, s.FrustumDistance, s.ProjectileCount));
            this._extraProjectiles = (int)player.Attributes![Stats.ExtraProjectiles];
            this._projectiles = settings.ProjectileCount + this._extraProjectiles;
            this._rounds = 1;
            this._maximum = this._minimum = this._projectiles;
            this._extraTarget = targets.FirstOrDefault(t => t.Id == extraId);
            if (this._extraTarget is not null)
            {
                var angle = player.Position.GetAngleDegreeTo(this._extraTarget.Position);
                rotation = (byte)(angle / 360.0 * 256.0);
            }
        }

        private async ValueTask ResolveRoundAsync(
            List<IAttackable> targets, ushort extraId, byte rotation, int projectile, int round)
        {
            foreach (var target in targets)
            {
                if (this._count >= this._maximum)
                {
                    return;
                }

                if (target.Id == extraId)
                {
                    this._extraTarget = target;
                }

                if (!this.IsHit(target, rotation, projectile, round))
                {
                    continue;
                }

                this._count++;
                var due = this._roundDelay + (settings.DelayPerOneDistance * player.GetDistanceTo(target));
                if (due == TimeSpan.Zero)
                {
                    await this.ApplyIfCurrentAsync(new PendingHit(due, 0, target, new(target))).ConfigureAwait(false);
                }
                else if (this._pending.Count < MaximumDeferredSkillHits)
                {
                    this._pending.Add(new PendingHit(due, this._pending.Count, target, new(target)));
                }

                if (this._filter is not null)
                {
                    return;
                }
            }
        }

        private bool IsHit(IAttackable target, byte rotation, int projectile, int round)
        {
            if (!this._life.IsCurrent(player) || target.CurrentMap != this._map || !target.IsAlive)
            {
                return false;
            }

            if (this._filter?.IsTargetWithinBounds(
                player, target, rotation, projectile, this._extraProjectiles) == false)
            {
                return false;
            }

            var chance = this._count < this._minimum ? 1.0 : 0.5;
            if (round >= settings.MinimumNumberOfHitsPerTarget)
            {
                chance = Math.Pow(settings.HitChancePerDistanceMultiplier, player.GetDistanceTo(target));
            }

            return chance >= 1.0 || Rand.NextRandomBool(chance);
        }

        private async Task DeliverAsync()
        {
            foreach (var hit in this._pending)
            {
                try
                {
                    if (this._cancel.IsCancellationRequested || !this._life.IsCurrent(player))
                    {
                        return;
                    }

                    var remaining = hit.Due - player.TimeProvider.GetElapsedTime(this._started);
                    if (remaining > TimeSpan.Zero)
                    {
                        await Task.Delay(remaining, player.TimeProvider, this._cancel).ConfigureAwait(false);
                    }

                    await player.RunPersistenceExclusiveAsync(() => this.ApplyIfCurrentAsync(hit))
                        .ConfigureAwait(false);
                }
                catch (OperationCanceledException) when (this._cancel.IsCancellationRequested)
                {
                    return;
                }
                catch (Exception ex)
                {
                    player.Logger.LogError(ex, "Deferred area skill hit failed for {Player}.", player);
                }
            }
        }

        private ValueTask ApplyIfCurrentAsync(PendingHit hit)
            => this._life.IsCurrent(player) && player.IsActive() && !player.IsAtSafezone()
                && hit.Life.IsCurrent(hit.Target) && hit.Target.CurrentMap == this._map
                && hit.Target.IsActive() && !hit.Target.IsAtSafezone()
                ? action.ApplySkillAsync(player, skill, hit.Target, center, combo) : ValueTask.CompletedTask;

        private readonly record struct PendingHit(TimeSpan Due, int Order, IAttackable Target, SkillHitLifetime Life);
    }
}

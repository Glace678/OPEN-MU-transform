// <copyright file="CombatHandler.AttackExecution.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 普通攻击、目标技能、范围技能及连招执行。
// 入口：ExecuteAttackAsync、ExecuteComboAttackAsync。
// 协作：共享 CombatHandler.cs 持有的状态和依赖。
// 冷却用离散 ticks；范围攻击仍采用现有目标顺序。

namespace MUnique.OpenMU.GameLogic.Offline;

using System.Collections.Concurrent;
using System.Runtime.CompilerServices;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Bots;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.Skills;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;

public sealed partial class CombatHandler
{
    private async ValueTask ExecuteAttackAsync(IAttackable target)
    {
        var skill = this.SelectAttackSkill();
        if (skill == null && this._config?.FallbackBasicAttack != true)
        {
            return;
        }

        await this.ExecuteAttackAsync(target, skill, false).ConfigureAwait(false);
    }

    private async ValueTask ExecuteAttackAsync(IAttackable target, SkillEntry? skillEntry, bool isCombo)
    {
        // Last line of defense for the "bot must never become an outlaw" invariant: no strike ever
        // leaves this handler against a player who isn't a legal PvP target right now.
        if (target is Player playerTarget && !BotPvpRules.IsLegalPvpTarget(this._player, playerTarget))
        {
            return;
        }

        this._player.Rotation = this._player.GetDirectionTo(target);
        this._player.LastAttackUtc = this._player.UtcNow;

        if (skillEntry?.Skill is not { } skill)
        {
            await this.ExecutePhysicalAttackAsync(target).ConfigureAwait(false);
            return;
        }

        if (skill.SkillType is SkillType.AreaSkillAutomaticHits or SkillType.AreaSkillExplicitTarget
            or SkillType.AreaSkillExplicitHits)
        {
            await this.ExecuteAreaSkillAttackAsync(target, skillEntry, isCombo).ConfigureAwait(false);
        }
        else
        {
            await this.ExecuteTargetedSkillAttackAsync(target, skill).ConfigureAwait(false);
        }
    }

    private async ValueTask ExecutePhysicalAttackAsync(IAttackable target)
    {
        await target.AttackByAsync(this._player, null, false).ConfigureAwait(false);

        await this._player.ForEachWorldObserverAsync<IShowAnimationPlugIn>(
            p => p.ShowAnimationAsync(this._player, 120, target, this._player.Rotation),
            includeThis: true).ConfigureAwait(false);
    }

    private async ValueTask ExecuteAreaSkillAttackAsync(IAttackable target, SkillEntry skillEntry, bool isCombo)
    {
        if (!await this._player.TryConsumeForSkillAsync(skillEntry).ConfigureAwait(false))
        {
            return;
        }

        var skill = skillEntry.Skill!;

        if (isCombo)
        {
            await this._player.ForEachWorldObserverAsync<IShowSkillAnimationPlugIn>(
                p => p.ShowComboAnimationAsync(this._player, target),
                includeThis: true).ConfigureAwait(false);
        }

        var rotationByte = (byte)(this._player.Position.GetAngleDegreeTo(target.Position) / 360.0 * 255.0);
        await this._player.ForEachWorldObserverAsync<IShowAreaSkillAnimationPlugIn>(
            p => p.ShowAreaSkillAnimationAsync(this._player, skill, target.Position, rotationByte),
            includeThis: true).ConfigureAwait(false);

        var monstersInRange = this._player.CurrentMap?
            .GetAttackablesInRange(target.Position, skill.Range)
            .OfType<Monster>()
            .Where(this.IsMonsterAttackable)
            ?? [];

        foreach (var monster in monstersInRange)
        {
            await monster.AttackByAsync(this._player, skillEntry, isCombo).ConfigureAwait(false);
        }

        // A player target is hit by the area skill as well. Outside of free-for-all events ONLY the
        // target itself (the self-defense aggressor): any bystanding player in the blast radius is
        // deliberately spared - a bot's self-defense must never splash uninvolved players, no
        // matter what it casts. Inside a mini game with free player killing (Chaos Castle) there
        // are no uninvolved players, so the skill splashes the other participants like any area
        // skill would. The legality re-check right at the strike closes the last race: the target
        // was legal when it was picked, but the situation may have changed in the meantime.
        IEnumerable<Player> playerTargets;
        if (this._player.CurrentMiniGame is { AllowPlayerKilling: true })
        {
            playerTargets = this._player.CurrentMap?
                    .GetAttackablesInRange(target.Position, skill.Range)
                    .OfType<Player>()
                    .Where(p => !ReferenceEquals(p, this._player))
                ?? [];
        }
        else
        {
            playerTargets = target is Player playerTarget ? [playerTarget] : [];
        }

        foreach (var player in playerTargets)
        {
            if (player.IsAlive && !player.IsAtSafezone()
                && BotPvpRules.IsLegalPvpTarget(this._player, player))
            {
                await player.AttackByAsync(this._player, skillEntry, isCombo).ConfigureAwait(false);
            }
        }
    }

    private async ValueTask ExecuteTargetedSkillAttackAsync(IAttackable target, Skill skill)
    {
        var strategy = this._player.GameContext.PlugInManager.GetStrategy<short, ITargetedSkillPlugin>(skill.Number)
            ?? DefaultPlugin;
        await strategy.PerformSkillAsync(this._player, target, (ushort)skill.Number).ConfigureAwait(false);
    }

    private async ValueTask ExecuteComboAttackAsync()
    {
        if (this._currentTarget is null)
        {
            this._currentComboStep = 0;
            return;
        }

        var ids = this.GetConfiguredComboSkillIds();
        if (ids.Count < MinComboSkillCount)
        {
            await this.ExecuteAttackAsync(this._currentTarget).ConfigureAwait(false);
            return;
        }

        var skillId = (ushort)ids[this._currentComboStep % ids.Count];
        var skillEntry = this._player.SkillList?.GetSkill(skillId);

        if (skillEntry?.Skill is { } currentSkill && !this._currentTarget.IsInRange(this._player.Position,
            (byte)currentSkill.Range + 1))
        {
            this._currentComboStep = 0;
            return;
        }

        bool isAreaSkill =
            skillEntry?.Skill?.SkillType is SkillType.AreaSkillAutomaticHits or SkillType.AreaSkillExplicitTarget
                or SkillType.AreaSkillExplicitHits;
        var comboState = this._player.ComboState;
        var stateBefore = comboState?.CurrentState;

        if (isAreaSkill)
        {
            bool isActuallyCombo = false;
            if (skillEntry?.Skill is { } skill && comboState is not null)
            {
                isActuallyCombo = await comboState.RegisterSkillAsync(skill).ConfigureAwait(false);
            }

            await this.ExecuteAttackAsync(this._currentTarget, skillEntry, isActuallyCombo).ConfigureAwait(false);

            if (isActuallyCombo)
            {
                this._skillCooldownTicks = ComboFinisherDelayTicks;
                this._currentComboStep = 0;
            }
            else
            {
                this._skillCooldownTicks = InterSkillDelayTicks;
                this._currentComboStep++;
            }
        }
        else
        {
            await this.ExecuteAttackAsync(this._currentTarget, skillEntry, false).ConfigureAwait(false);

            var stateAfter = comboState?.CurrentState;
            if (stateBefore != comboState?.InitialState && stateAfter == comboState?.InitialState)
            {
                this._skillCooldownTicks = ComboFinisherDelayTicks;
                this._currentComboStep = 0;
            }
            else
            {
                this._skillCooldownTicks = InterSkillDelayTicks;
                this._currentComboStep++;
            }
        }
    }
}

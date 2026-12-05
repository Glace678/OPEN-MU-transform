// <copyright file="CombatHandler.Recovery.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 用吸血技能恢复离线角色生命。
// 入口：PerformDrainLifeRecoveryAsync。
// 协作：共享 CombatHandler.cs 持有的状态和依赖。
// 只从既有技能 ID 和当前目标中选取，保留资源检查。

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
    /// <summary>
    /// Performs health recovery through Drain Life attacks if configured.
    /// </summary>
    public async ValueTask PerformDrainLifeRecoveryAsync()
    {
        if (this._config is null || this._player.Attributes is null || !this._config.UseDrainLife)
        {
            return;
        }

        double maxHp = this._player.Attributes[Stats.MaximumHealth];
        if (maxHp <= 0)
        {
            return;
        }

        double hp = this._player.Attributes[Stats.CurrentHealth];
        int hpPercent = (int)(hp * 100.0 / maxHp);
        if (hpPercent <= this._config.HealThresholdPercent)
        {
            var drainSkill = this.FindDrainLifeSkill();
            if (drainSkill is not null)
            {
                this.RefreshTarget();
                if (this._currentTarget is not null)
                {
                    await this.ExecuteAttackAsync(this._currentTarget, drainSkill, false).ConfigureAwait(false);
                }
            }
        }
    }

    private SkillEntry? FindDrainLifeSkill()
    {
        return this._player.SkillList?.Skills.FirstOrDefault(s =>
            s.Skill is { Number: DrainLifeBaseSkillId or DrainLifeStrengthenerSkillId or DrainLifeMasterySkillId });
    }
}

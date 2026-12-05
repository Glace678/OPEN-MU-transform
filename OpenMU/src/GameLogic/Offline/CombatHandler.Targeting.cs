// <copyright file="CombatHandler.Targeting.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 离线角色索敌和安全狩猎成本估算。
// 入口：RefreshTarget、IsSafeTarget。
// 协作：共享 CombatHandler.cs 持有的状态和依赖。
// 沿用攻击率、等级和生命占比阈值。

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
    /// Determines whether the monster is one the bot can fight without dying, judged by the monster's
    /// REAL combat stats instead of its nominal level: the average hit it lands (its base damage minus
    /// the bot's PvM defense, the same subtraction the damage formula applies) must not exceed
    /// <see cref="SafeHitHealthShare"/> of the bot's maximum health. A monster's level says nothing
    /// about its punch - the high-end maps (Swamp of Calmness, LaCleon, the event fortresses) field
    /// "level ~120" monsters which hit for 1000-2300 base damage, several times what regular maps'
    /// monsters of the same level deal - so a level cap sent high-level bots in modest gear straight
    /// into a death loop there. Judging by damage also scales naturally with equipment: better armor
    /// raises the bot's defense and unlocks tougher maps, exactly like it does for a real player.
    /// The bot's own offense must in turn exceed the monster's defense (<see cref="MinAttackAdvantage"/>),
    /// so it never besieges a tank monster it can barely scratch, and the monster's level must not
    /// exceed the bot's own by more than <see cref="LevelHeadroom"/> (on reset servers: its reset-aware
    /// effective level, see <see cref="BotResetHandler.GetEffectiveLevel"/>).
    /// Shared by the combat AI and the bot navigator, so a bot never stops travelling for (or engages)
    /// a monster it should not fight.
    /// </summary>
    /// <param name="player">The bot player.</param>
    /// <param name="monster">The monster definition.</param>
    public static bool IsSafeTarget(Player player, MonsterDefinition monster)
    {
        var (monsterLevel, averageDamage, monsterDefense, monsterHealth, monsterAttackRate) = GetMonsterCombatStats(
            monster);
        if (monsterLevel <= 0 || player.Attributes is not { } attributes)
        {
            return false;
        }

        // Reset-aware: on servers with the reset feature a freshly reset character is nominally a
        // low level again but keeps the strength of its resets - the effective level keeps it from
        // being locked out of the maps it just hunted on. The headroom (<see cref="LevelHeadroom"/>)
        // lets a low-level character fight monsters a few levels above its own.
        if (monsterLevel > BotResetHandler.GetEffectiveLevel(player) + LevelHeadroom)
        {
            return false;
        }

        var netHit = Math.Max(0f, averageDamage - attributes[Stats.DefensePvm]) * GetExpectedHitShare(player,
            monsterAttackRate);
        if (netHit > SafeHitHealthShare * Math.Max(1f, attributes[Stats.MaximumHealth]))
        {
            return false;
        }

        var attackPower = GetAttackPower(player);
        if (attackPower <= monsterDefense * MinAttackAdvantage)
        {
            return false;
        }

        return (attackPower - monsterDefense) * GetHitBudget(player, monsterLevel) >= monsterHealth;
    }

    private static (int Level, float AverageDamage, float Defense, float Health,
        float AttackRate) GetMonsterCombatStats(MonsterDefinition monster)
    {
        return MonsterStatsCache.GetValue(
            monster,
            static m =>
            {
                float GetValue(AttributeDefinition attribute)
                    => m.Attributes.FirstOrDefault(a => a.AttributeDefinition == attribute)?.Value ?? 0f;

                var level = (int)GetValue(Stats.Level);
                var averageDamage = (GetValue(Stats.MinimumPhysBaseDmg) + GetValue(Stats.MaximumPhysBaseDmg)) / 2f;
                return new StrongBox<(int, float, float, float, float)>((level, averageDamage, GetValue(
                    Stats.DefenseBase), GetValue(Stats.MaximumHealth), GetValue(Stats.AttackRatePvm)));
            }).Value;
    }

    /// <summary>
    /// How much of the monster's average hit actually lands on the bot, over time: the engine rolls
    /// every monster swing against the bot's defense rate (see the hit chance in
    /// <see cref="AttackableExtensions"/>), so an agility-based character tanks by DODGING, not by
    /// soaking. Judging its safety by the raw hit alone declared every such build too squishy for
    /// anything past the starter maps - and left the whole caster population stuck on Lorencia.
    /// The dodge credit is capped (a bot must not bet its life on a lucky evade streak).
    /// </summary>
    private static float GetExpectedHitShare(Player player, float monsterAttackRate)
    {
        const float minimumAssumedHitChance = 0.25f;
        if (monsterAttackRate <= 0f || player.Attributes is not { } attributes)
        {
            return 1f;
        }

        var defenseRate = AttackableExtensions.GetDefenseRatePvm(player);
        var hitChance = defenseRate < monsterAttackRate ? 1f - (defenseRate / monsterAttackRate) : 0.03f;
        return Math.Clamp(hitChance, minimumAssumedHitChance, 1f);
    }

    /// <summary>
    /// A rough estimate of the bot's punch: its best base damage kind (physical for fighters, wizardry
    /// for casters, curse for summoners) plus the strongest attack skill it has learned - enough to tell
    /// apart "kills this monster at a reasonable pace" from "barely scratches it".
    /// </summary>
    /// <summary>
    /// Counts the monsters standing close enough to the target to be caught by an area skill aimed at it.
    /// This is what decides whether the bot swings around itself or picks its single-target skill - the
    /// hunting range is far too wide an area to answer that: it holds every monster of the ground.
    /// </summary>
    private static int CountPackAround(IAttackable? target, List<IAttackable> targets)
    {
        if (target is null)
        {
            return 1;
        }

        return targets.Count(m => m.GetDistanceTo(target) <= AreaSkillClusterRange);
    }

    private static float GetAttackPower(Player player)
    {
        if (player.Attributes is not { } attributes)
        {
            return 0f;
        }

        var physical = (attributes[Stats.MinimumPhysBaseDmg] + attributes[Stats.MaximumPhysBaseDmg]) / 2f;

        // The Min/Max wizardry damage is what a caster actually hits with (energy feeds it, see the
        // class attribute relations); Stats.WizardryBaseDmg is only the bonus channel of the staff's
        // rise - reading it made every caster look like it had no offense at all, so it never passed
        // the checks below for anything but the starter maps and stayed there forever.
        var wizardry = (attributes[Stats.MinimumWizBaseDmg] + attributes[Stats.MaximumWizBaseDmg]) / 2f;
        var curse = (attributes[Stats.MinimumCurseBaseDmg] + attributes[Stats.MaximumCurseBaseDmg]) / 2f;
        var skillDamage = 0;
        foreach (var entry in player.SkillList?.Skills ?? [])
        {
            if (entry.Skill is { AttackDamage: > 0 } skill && skill.AttackDamage > skillDamage)
            {
                skillDamage = skill.AttackDamage;
            }
        }

        return Math.Max(physical, Math.Max(wizardry, curse)) + skillDamage;
    }

    /// <summary>
    /// The number of net hits the bot may take to kill the monster (see <see cref="MaxHitsToKill"/>),
    /// stretched by <see cref="MasterHitBudgetFactor"/> for a mastered bot fighting a monster which
    /// actually pays it master experience (see <see cref="MasterHitBudgetFactor"/>).
    /// </summary>
    private static int GetHitBudget(Player player, int monsterLevel)
    {
        var configuration = player.GameContext.Configuration;
        var isMastered = player.SelectedCharacter?.CharacterClass?.IsMasterClass == true
                         && (player.Attributes?[Stats.Level] ?? 0) >= configuration.MaximumLevel;

        return isMastered && monsterLevel >= configuration.MinimumMonsterLevelForMasterExperience
            ? MaxHitsToKill * MasterHitBudgetFactor
            : MaxHitsToKill;
    }

    private void RefreshTarget()
    {
        // The best-skill choice is cached for the duration of one tick (it is needed for both the range
        // check and the actual attack); a new tick starts with a fresh choice.
        this._tickBestSkill = null;
        this._tickBestSkillComputed = false;

        // Self-defense has priority over farming: a player who recently attacked this bot becomes the
        // target, as long as they are still viable and anywhere near. Without this the bot placidly
        // keeps hitting monsters while a player kills it. The aggressor memory only sets the PRIORITY,
        // though - whether the bot may actually strike is decided by BotPvpRules per attack: the grudge
        // outlives the game's self-defense window, and striking outside of it would turn the bot into
        // an outlaw (see BotPvpRules.IsLegalPvpTarget).
        if (this._config?.UseSelfDefense == true
            && this._player.RecentAggressor is { } aggressor
            && aggressor.IsInRange(this._player.Position, this.HuntingRange * 2)
            && BotPvpRules.IsLegalPvpTarget(this._player, aggressor))
        {
            this._currentTarget = aggressor;
            return;
        }

        if (this._currentTarget is { } t && !this.IsTargetStillValid(t))
        {
            this._currentTarget = null;
        }

        if (this._currentTarget is null)
        {
            var targets = this.GetAttackableTargetsInHuntingRange().ToList();
            var candidates = targets
                .Where(m => m.Id != this._unreachableTargetId || DateTime.UtcNow >= this._unreachableTargetUntilUtc)
                .OrderBy(m => m.GetDistanceTo(this._player))
                .Take(this.IsBot ? 2 : 1)
                .ToList();

            // A bot chooses randomly among the two nearest candidates instead of strictly the nearest
            // one: with many bots on one ground, deterministic nearest-first makes them all dogpile the
            // same monster and roam as a pack, which looks distinctly bot-like and wastes damage on
            // overkill. A player's own offline session keeps hitting the nearest monster - it is his
            // character's hunting efficiency, not a crowd to camouflage.
            this._currentTarget = candidates.SelectRandom();
            this._nearbyMonsterCount = targets.Count;
            this._targetsAroundCurrent = CountPackAround(this._currentTarget, targets);
        }
        else
        {
            var targets = this.GetAttackableTargetsInHuntingRange().ToList();
            this._nearbyMonsterCount = targets.Count;
            this._targetsAroundCurrent = CountPackAround(this._currentTarget, targets);
        }
    }

    private IEnumerable<Monster> GetAttackableMonstersInHuntingRange()
    {
        if (this._player.CurrentMap is not { } map)
        {
            return [];
        }

        return map.GetAttackablesInRange(this.OriginPosition, this.HuntingRange)
            .OfType<Monster>()
            .Where(this.IsMonsterAttackable);
    }

    /// <summary>
    /// The regular target pool are the attackable monsters; inside a mini game which allows player
    /// killing (Chaos Castle) the other participants join it - there everyone is opposition, and a
    /// bot which placidly farms monsters while being cut down would be the obvious odd one out.
    /// </summary>
    private IEnumerable<IAttackable> GetAttackableTargetsInHuntingRange()
    {
        if (this._player.CurrentMap is not { } map)
        {
            return [];
        }

        var freeForAll = this._player.CurrentMiniGame is { AllowPlayerKilling: true };
        return map.GetAttackablesInRange(this.OriginPosition, this.HuntingRange)
            .Where(attackable => attackable switch
            {
                Monster monster => this.IsMonsterAttackable(monster),
                Player player => freeForAll && this.IsEventRivalAttackable(player),
                _ => false,
            });
    }

    private bool IsEventRivalAttackable(Player target)
    {
        return !ReferenceEquals(target, this._player)
               && target.IsAlive
               && !target.IsAtSafezone()
               && !target.IsTeleporting
               && BotPvpRules.IsLegalPvpTarget(this._player, target);
    }

    private bool IsTargetInAttackRange(IAttackable target, byte range)
    {
        return target.IsInRange(this._player.Position, range);
    }

    private bool IsTargetStillValid(IAttackable target)
    {
        // A player target must stay legal for the whole fight: the self-defense window can expire
        // mid-fight (the player stopped hitting back and ran), and every further strike past that
        // point would be an unprovoked attack that escalates the bot's own hero state.
        if (target is Player playerTarget && !BotPvpRules.IsLegalPvpTarget(this._player, playerTarget))
        {
            return false;
        }

        return target.IsAlive
               && !target.IsAtSafezone()
               && !target.IsTeleporting
               && target.IsInRange(this.OriginPosition, this.HuntingRange);
    }

    private bool IsMonsterAttackable(Monster monster)
    {
        return monster.IsAlive
               && !monster.IsAtSafezone()
               && monster.Definition.ObjectKind == NpcObjectKind.Monster
               && this.IsWithinSafeHuntLevel(monster);
    }

    /// <summary>
    /// With <see cref="IMuHelperSettings.OnlyHuntSafeMonsters"/> (server-side bots), the combat AI only
    /// engages monsters which pass the same <see cref="IsSafeTarget"/> check the bot navigator hunts by.
    /// Without this, a bot travelling through hostile territory picks a fight with any monster that
    /// comes within range - including ones far too strong - and dies. Human offline sessions keep the
    /// unrestricted behavior, since the player chose their hunting spot deliberately.
    /// </summary>
    private bool IsWithinSafeHuntLevel(Monster monster)
    {
        if (this._config?.OnlyHuntSafeMonsters != true)
        {
            return true;
        }

        if (this._player.CurrentMiniGame is not null)
        {
            // Inside a mini game event the opposition is not the bot's choice - it fights what
            // the event throws at it, like every other participant. Refusing "unsafe" waves
            // would leave the bot idling in the middle of a Blood Castle.
            return true;
        }

        return IsSafeTarget(this._player, monster.Definition);
    }

    private int CountMonstersAttackingPlayer()
    {
        return this.GetAttackableMonstersInHuntingRange()
            .Count(m => m.IsTargetingPlayer(this._player));
    }
}

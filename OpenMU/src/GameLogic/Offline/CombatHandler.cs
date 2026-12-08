// <copyright file="CombatHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 离线战斗每轮入口、冷却和共用状态。
// 入口：PerformAttackAsync 和 DecrementCooldown。
// Targeting、SkillSelection、AttackExecution、Recovery 按职责处理每一步。
// 各计数器沿用离散离线战斗时钟；不可把 ticks 当毫秒。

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

/// <summary>
/// Handles combat logic including target selection, attacks, combo attacks, and skill usage.
/// </summary>
public sealed partial class CombatHandler
{
    private const byte DefaultRange = 1;

    private const byte BowRange = 6;

    /// <summary>
    /// How many levels above its own a bot may still consider a monster: without it, a level-1
    /// character (0 resets, 0 master level) could never engage anything above its nominal level.
    /// The real safety net is the damage/defense/hit-budget math below, not this ceiling, so a
    /// modest headroom is safe.
    /// </summary>
    private const int LevelHeadroom = 5;

    /// <summary>Item group of the Horn of Fenrir, the pet behind <see cref="DamageType.Fenrir"/>.</summary>
    private const byte FenrirItemGroup = 13;

    /// <summary>Item number of the Horn of Fenrir within <see cref="FenrirItemGroup"/>.</summary>
    private const short FenrirItemNumber = 37;

    /// <summary>
    /// See <see cref="IsSafeTarget"/>: the largest share of the bot's maximum health a single average
    /// monster hit may take for the monster to count as safe. Sized so the bot survives several hits
    /// even when a few monsters aggro at once, with the healing handler (potions at 60%) keeping up.
    /// Tightened from 0.20 with the player-meta stat builds: their small health pools mean melee bots
    /// (which stand inside the monster pack) need a bigger margin per hit to survive a swarm.
    /// </summary>
    private const float SafeHitHealthShare = 0.15f;

    /// <summary>
    /// See <see cref="IsSafeTarget"/>: the bot's attack power must exceed the monster's defense by this
    /// factor. Without it a bot picks fights it can barely scratch - e.g. the Vulcanus tank monsters
    /// (defense ~340, health ~100k) shrug off a modestly geared bot's hits, the "fight" lasts minutes,
    /// and the accumulated damage kills the bot even though every single hit it takes looks survivable.
    /// </summary>
    private const float MinAttackAdvantage = 1.2f;

    /// <summary>
    /// See <see cref="IsSafeTarget"/>: the monster must die within this many net hits of the bot.
    /// The per-hit checks alone let a fighter "safely" besiege a 100k-health tank monster for ten
    /// minutes, until its potions ran dry and it died anyway - the fight length itself is the risk.
    /// At the offline AI's attack pace this bounds a kill to roughly a minute or two.
    /// </summary>
    private const int MaxHitsToKill = 100;

    /// <summary>
    /// See <see cref="IsSafeTarget"/>: how much longer a mastered bot may take to kill a monster which
    /// pays master experience. Master experience is only granted for monsters of at least
    /// <c>GameConfiguration.MinimumMonsterLevelForMasterExperience</c>, and those hold 40.000+ health -
    /// out of reach of the regular hit budget for a bot in the gear it collects from drops, which left
    /// mastered bots hunting monsters that pay them nothing at all. Since a character at the maximum
    /// level earns nothing else either, a long fight it survives beats a quick one worth zero: the
    /// budget is stretched for those monsters only, while the survivability check below is NOT - a bot
    /// still refuses a monster whose hits it cannot take.
    /// </summary>
    private const int MasterHitBudgetFactor = 3;

    private const int ComboFinisherDelayTicks = 3;

    private const int InterSkillDelayTicks = 1;

    private const int MinComboSkillCount = 3;

    /// <summary>After this many consecutive failed approaches the target counts as unreachable.</summary>
    private const int MaxApproachFailures = 3;

    /// <summary>
    /// A skill scoring at least this share of the best score counts as equally good, and reach decides
    /// between them. Deliberately narrow: it is meant to level out the flat bonus of comparable spells,
    /// not to trade away a skill which is genuinely stronger.
    /// </summary>
    private const float EquivalentSkillScoreShare = 0.9f;

    /// <summary>
    /// How many monsters an area skill is credited with at most. A pack does make one worth more than a
    /// single-target skill, but not without bound - the extra targets are usually spread over the area,
    /// and not all of them are actually caught.
    /// </summary>
    private const int MaxScoredAreaTargets = 5;

    /// <summary>The distance around the current target within which monsters count as one pack.</summary>
    private const int AreaSkillClusterRange = 3;

    private const short DrainLifeBaseSkillId = 214;

    private const short DrainLifeStrengthenerSkillId = 458;

    private const short DrainLifeMasterySkillId = 462;

    /// <summary>How long an unreachable target is ignored before it may be considered again.</summary>
    private static readonly TimeSpan UnreachableTargetBlacklistDuration = TimeSpan.FromSeconds(10);

    private static readonly TargetedSkillDefaultPlugin DefaultPlugin = new();

    /// <summary>
    /// Cache of the combat-relevant stats of monster definitions (config data, immutable at runtime),
    /// so the safety checks of hundreds of bots don't re-scan the attribute lists every tick. Keyed by
    /// the <see cref="MonsterDefinition"/> instance via <see cref="ConditionalWeakTable{TKey,TValue}"/>
    /// so distinct configurations or reloaded definitions never share stale stats and unloaded definitions can be GC'd.
    /// </summary>
    private static readonly ConditionalWeakTable<MonsterDefinition, StrongBox<(int Level, float AverageDamage,
        float Defense, float Health, float AttackRate)>> MonsterStatsCache = new();

    private readonly OfflinePlayer _player;

    private readonly IMuHelperSettings? _config;

    private readonly MovementHandler _movementHandler;

    private readonly ConditionalSkillSlot[] _conditionalSkillSlots;

    private IAttackable? _currentTarget;

    private int _nearbyMonsterCount;

    private int _targetsAroundCurrent = 1;

    private int _currentComboStep;

    private int _skillCooldownTicks;

    private int _approachFailures;

    private ushort _unreachableTargetId;

    private DateTime _unreachableTargetUntilUtc = DateTime.MinValue;

    private SkillEntry? _tickBestSkill;

    private bool _tickBestSkillComputed;

    private DateTime _engageAtUtc = DateTime.MinValue;

    /// <summary>
    /// Initializes a new instance of the <see cref="CombatHandler"/> class.
    /// </summary>
    /// <param name="player">The offline player.</param>
    /// <param name="config">The MU helper settings.</param>
    /// <param name="movementHandler">The movement handler.</param>
    public CombatHandler(OfflinePlayer player, IMuHelperSettings? config, MovementHandler movementHandler)
    {
        this._player = player;
        this._config = config;
        this._movementHandler = movementHandler;
        this._conditionalSkillSlots = config is null ? [] :
        [
            new ConditionalSkillSlot(config.ActivationSkill1Id, config.Skill1UseTimer, config.DelayMinSkill1,
                config.Skill1UseCondition, config.Skill1ConditionAttacking, config.Skill1SubCondition),
            new ConditionalSkillSlot(config.ActivationSkill2Id, config.Skill2UseTimer, config.DelayMinSkill2,
                config.Skill2UseCondition, config.Skill2ConditionAttacking, config.Skill2SubCondition),
        ];
    }

    /// <summary>
    /// Gets the remaining skill cooldown ticks.
    /// </summary>
    public int SkillCooldownTicks => this._skillCooldownTicks;

    /// <summary>
    /// Gets the hunting range in tiles.
    /// </summary>
    public byte HuntingRange => CalculateHuntingRange(this._config);

    /// <summary>
    /// Gets the position to hunt around. Dynamic so bots can roam between hunting grounds.
    /// </summary>
    private Point OriginPosition => this._player.HuntingOrigin;

    /// <summary>
    /// Gets a value indicating whether this session animates a server-side bot rather than the offline
    /// session of a real player. Bots trade a bit of hunting efficiency for looking human (reaction
    /// delay, target spread); a player's offline session must behave exactly as it did before the bots
    /// moved into this handler.
    /// </summary>
    private bool IsBot => this._player.Account?.IsBot == true;

    /// <summary>
    /// Decrements the skill cooldown counter by one tick.
    /// </summary>
    public void DecrementCooldown()
    {
        if (this._skillCooldownTicks > 0)
        {
            this._skillCooldownTicks--;
        }
    }

    /// <summary>
    /// Performs combat attacks on targets.
    /// </summary>
    public async ValueTask PerformAttackAsync()
    {
        var previousTarget = this._currentTarget;
        this.RefreshTarget();

        if (this._currentTarget is null)
        {
            return;
        }

        // A human doesn't strike the very same instant a new target appears: give each fresh target a
        // small randomized reaction delay (the bot faces it, then engages) - the perfectly metronomic
        // instant-strike cadence is one of the clearest bot giveaways. Only bots pay for the disguise:
        // a player's own offline session must hunt exactly as fast as it always did.
        if (this.IsBot)
        {
            var now = this._player.UtcNow;
            if (!ReferenceEquals(previousTarget, this._currentTarget))
            {
                this._engageAtUtc = now.AddMilliseconds(Rand.NextInt(250, 900));
            }

            if (now < this._engageAtUtc)
            {
                this._player.Rotation = this._player.GetDirectionTo(this._currentTarget);
                return;
            }
        }

        byte attackRange = this.GetEffectiveAttackRange();
        if (!this.IsTargetInAttackRange(this._currentTarget, attackRange))
        {
            if (await this._movementHandler.MoveCloserToTargetAsync(this._currentTarget, attackRange).ConfigureAwait(
                false))
            {
                this._approachFailures = 0;
            }
            else if (++this._approachFailures >= MaxApproachFailures)
            {
                // The target is in (Euclidean) range but no walkable path leads to it - e.g. a monster
                // across a wall or river. Blacklist it briefly and drop it, so the bot picks another
                // target (or moves on) instead of standing in front of the obstacle forever.
                this._unreachableTargetId = this._currentTarget.Id;
                this._unreachableTargetUntilUtc = this._player.UtcNow + UnreachableTargetBlacklistDuration;
                this._currentTarget = null;
                this._approachFailures = 0;
            }

            return;
        }

        this._approachFailures = 0;

        if (this._config?.UseCombo == true)
        {
            await this.ExecuteComboAttackAsync().ConfigureAwait(false);
        }
        else
        {
            await this.ExecuteAttackAsync(this._currentTarget).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Holds the configuration for one conditional skill slot, along with its mutable last-use timestamp.
    /// </summary>
    private sealed class ConditionalSkillSlot(int skillId, bool useTimer, int timerIntervalSeconds, bool useCondition,
        bool conditionAttacking, int subCondition)
    {
        public int SkillId { get; } = skillId;
        public bool UseTimer { get; } = useTimer;
        public int TimerIntervalSeconds { get; } = timerIntervalSeconds;
        public bool UseCondition { get; } = useCondition;
        public bool ConditionAttacking { get; } = conditionAttacking;
        public int SubCondition { get; } = subCondition;
        public DateTime LastUseTime { get; set; }
    }
}

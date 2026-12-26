// <copyright file="BotNavigator.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 离线机器人路线控制器，持有计时器、行进状态及路由池。
// 入口：Start 和 Dispose；每轮调用 SafeEvaluateAsync。
// BotNavigator.*.cs 按任务取舍、战斗地点、跨图及路径规划分工。
// 定时器不得重入；UTC 用于冷却和任务间隔。

namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Drives a bot's high-level navigation. It picks a hunting ground that suits the bot's level from
/// the monster spawn areas of the current map and points the bot's <see cref="OfflinePlayer.HuntingOrigin"/>
/// at it. The existing offline movement handler then walks the bot there (using the server pathfinder)
/// and the combat handler hunts locally - so a bot which spawns in town finds its own way to the monsters.
/// </summary>
internal sealed partial class BotNavigator : AsyncDisposable
{
    /// <summary>
    /// A bot only warps to another map if it offers safe monsters at least this many levels stronger.
    /// Sized as a hysteresis band: the safety verdict for a borderline monster flips when the bot's
    /// defense changes with its buffs, and a small margin let two maps leapfrog each other on every
    /// re-evaluation - the bot ping-ponged between them on warp cooldown.
    /// </summary>
    private const int WarpImprovementMargin = 8;

    /// <summary>
    /// Below this level a bot never warps: it stays on its class starting map (e.g. elves in Noria,
    /// summoners in Elvenland), so the newbie maps stay populated instead of everyone drifting to one map.
    /// </summary>
    private const int MinWarpLevel = 30;

    /// <summary>Width of the level band of areas we randomize between, so bots don't all stack on one spot.</summary>
    private const int BandWidth = 3;

    /// <summary>Range (tiles) around the origin that counts as "at the hunting ground".</summary>
    private const int HuntingRange = 6;

    /// <summary>
    /// Distance (tiles) at which a hunting ground counts as half as attractive as one the bot is standing on.
    /// See <see cref="GroundWeight"/>.
    /// </summary>
    private const int ProximityFalloff = 64;

    /// <summary>
    /// Width (tiles) of the box a hunting ground point is sampled from when the spawn area itself is smaller.
    /// See <see cref="TryPickWalkablePoint"/>.
    /// </summary>
    private const int GroundScatterSpan = 2 * HuntingRange;

    /// <summary>
    /// Share of the shopping cooldown the next trip is spread over, so that bots which shopped together
    /// don't come back together. See <see cref="NextShoppingCheckUtc"/>.
    /// </summary>
    private const double ShoppingSpread = 0.4;

    /// <summary>
    /// Share of the buff check interval the next check is spread over, so bots don't all walk to the
    /// buff NPC at once. See <see cref="NextBuffCheckUtc"/>.
    /// </summary>
    private const double BuffSpread = 0.4;

    /// <summary>
    /// How far the bot looks for an actual live monster to home in on. MU spawn areas span most of the map
    /// (e.g. Lorencia's are ~86x233 / ~105x68 tiles) with only a few dozen monsters each, so their monsters
    /// sit ~20 tiles apart. Walking to a random tile inside such an area almost never lands within the 6-tile
    /// combat range of a real monster - the bot arrives, finds nothing to fight, and wanders off. So once the
    /// bot is anywhere in the region it scans this radius for the nearest live monster and heads straight for
    /// it. Kept modest so the per-tick area-of-interest scan stays cheap even with hundreds of bots.
    /// </summary>
    private const int MonsterSeekRadius = 40;

    /// <summary>Item group of potions (healing and mana potions share group 14).</summary>
    private const int HealPotionGroup = 14;

    /// <summary>Item number of the Large Healing Potion within <see cref="HealPotionGroup"/>.</summary>
    private const int HealPotionNumber = 3;

    /// <summary>Item number of the Large Mana Potion within <see cref="HealPotionGroup"/>.</summary>
    private const int ManaPotionNumber = 6;

    /// <summary>
    /// How many charges an emergency refill stocks up (the potion item's Durability holds the remaining
    /// count; one is spent per heal). Spread over as many item stacks as the definition's stack size
    /// needs: a Large Healing Potion holds three charges per stack, so a bot handed a single 255-charge
    /// "potion" carried an item the game cannot produce - its stack never looked low again (the shopping
    /// loop for that potion kind went dead), and stacking it with a bought one underflowed the count.
    /// </summary>
    private const int EmergencyPotionCharges = 21;

    /// <summary>
    /// Emergency refill threshold: normally the bot restocks potions by BUYING them at a merchant (see
    /// <see cref="BotShoppingHandler"/>, triggered well above this level); only when a stack still runs
    /// this low (e.g. no Zen, merchant unreachable) is it topped up out of thin air as a last resort,
    /// so the bot never dies over an empty bottle.
    /// </summary>
    private const int HealPotionRefillBelow = 10;

    /// <summary>Number of path steps to issue per travel hop. Short hops let the bot stop and fight between hops.</summary>
    private const int StepsPerHop = 3;

    /// <summary>
    /// How far the travel destination may drift (e.g. a roaming monster the bot homes in on) before the
    /// cached route is re-planned. Re-planning a whole-map A* every tick just to consume three steps
    /// starved the pathfinder pool once dozens of bots traveled at the same time.
    /// </summary>
    private const int PathReuseTolerance = 4;

    /// <summary>How close (tiles) the bot must be to the merchant to trade.</summary>
    private const int MerchantTalkRange = 3;

    /// <summary>
    /// If a monster is within this range the bot stops traveling and lets the combat handler engage.
    /// MUST equal the combat hunting range: the combat handler only ever targets monsters within
    /// <see cref="CombatHandler.HuntingRange"/> of the bot, so stopping for anything further away would
    /// hand control to the combat handler for a monster it never fights - the bot would freeze in place
    /// (stop travelling, but find nothing to attack) until the monster happened to wander off.
    /// </summary>
    private const int TravelStopRange = HuntingRange;

    /// <summary>Search limit for the travel pathfinder, generous enough for a full cross-map route.</summary>
    private const int TravelSearchLimit = 20000;

    /// <summary>
    /// Heuristic weight while traveling: keeps weighted A* fast on obstructed maps without severe distortion.
    /// </summary>
    private const int TravelHeuristicWeight = 2;

    private const int MaxPointPickAttempts = 25;

    /// <summary>A party member keeps within this distance (tiles) of its leader; beyond it, it walks back.</summary>
    private const int FollowDistance = 10;

    /// <summary>
    /// Distance (tiles) a cooled-down target must move from its failed position to reset its cooldown early.
    /// </summary>
    private const int UnreachableTargetMoveResetDistance = 4;

    /// <summary>Maximum number of per-bot unreachable target cooldown entries retained at once.</summary>
    private const int MaxUnreachableTargetCooldowns = 64;

    /// <summary>
    /// Hunting grounds closer than this (tiles) to a recent death site are avoided after the same
    /// player killed the bot repeatedly (see <see cref="OfflinePlayer.TryGetDeathSiteToAvoid"/>),
    /// so the bot farms somewhere else instead of walking back into the same lost fight.
    /// </summary>
    private const int DeathSiteAvoidanceRange = 30;

    /// <summary>
    /// Share of the picks the best ranked map takes when the bot chooses where to hunt (see
    /// <see cref="PickByRank"/>); the runners-up split what is left, on the same terms. Below a half on
    /// purpose: at a half the fourth map of a level band and everything behind it share a few percent
    /// between them, which left Karutan, Icarus and Kanturu with three or four bots each while the top
    /// map held a hundred. The bot still prefers the best ground - every candidate it draws from is
    /// already a step up from where it stands - it just does not treat the runner-up as worthless.
    /// </summary>
    private const double BestCandidateShare = 0.35;

    /// <summary>The game's own warp action, so a bot travels on exactly a player's terms - fare included.</summary>
    private static readonly WarpAction WarpAction = new();

    /// <summary>
    /// Cache of which maps' safezone spawn gates have a walkable tile, so a bot may safely be sent
    /// there. Keyed by the resolved safezone map's id, not its number: map numbers are not unique -
    /// the Devil Squares share number 9, and a server can host several game configurations whose
    /// maps carry the same numbers over different terrain. See <see cref="HasWalkableSpawnGate"/>.
    /// </summary>
    private static readonly ConcurrentDictionary<Guid, bool> WalkableSpawnGateCache = new();

    private static readonly TimeSpan EvaluationInterval = TimeSpan.FromSeconds(1);

    private static readonly TimeSpan EmptyGroundGrace = TimeSpan.FromSeconds(8);

    /// <summary>How often the bot checks its backpack for equippable upgrades.</summary>
    private static readonly TimeSpan EquipCheckInterval = TimeSpan.FromSeconds(8);

    /// <summary>How often the bot considers whether it needs a shopping trip.</summary>
    private static readonly TimeSpan ShoppingCheckInterval = TimeSpan.FromSeconds(30);

    /// <summary>Cooldown after a shopping trip before considering the next one.</summary>
    private static readonly TimeSpan ShoppingCooldown = TimeSpan.FromMinutes(10);

    /// <summary>
    /// How often the bot re-evaluates whether it should claim a buff NPC's free buff: a level-eligible
    /// bot could claim it right away, so the check re-fires quickly while the buff has not yet been applied.
    /// </summary>
    private static readonly TimeSpan BuffCheckInterval = TimeSpan.FromSeconds(30);

    /// <summary>
    /// Cooldown after a buff trip before considering the next one, so bots which just got the buff
    /// (and level-eligible ones which could not claim it) don't re-walk to the NPC every check interval.
    /// </summary>
    private static readonly TimeSpan BuffCooldown = TimeSpan.FromMinutes(10);

    /// <summary>Minimum time between two cross-map warps, so a bot does not bounce between maps (a real player does not hop maps every minute either).</summary>
    private static readonly TimeSpan WarpCooldown = TimeSpan.FromMinutes(3);

    /// <summary>
    /// Backoff after a warp scan finds no better map, avoiding full-world scans on every 1-second tick
    /// while stationary on an optimal map. Bypassed immediately on level, map, defense, or barren changes.
    /// </summary>
    internal static readonly TimeSpan WarpNoCandidateBackoff = TimeSpan.FromSeconds(15);

    /// <summary>
    /// How long a bot may go without landing a single hit before it treats its map as barren and steps
    /// down (see <see cref="TryPickEasierMap"/>). Long enough that a walk across a map, a merchant trip
    /// or a quiet stretch between spawns does not count as one.
    /// </summary>
    private static readonly TimeSpan BarrenMapDuration = TimeSpan.FromMinutes(3);

    /// <summary>Cooldown for following the party leader to another map (shorter, so the group regroups quickly).</summary>
    private static readonly TimeSpan FollowWarpCooldown = TimeSpan.FromSeconds(20);

    /// <summary>
    /// How long the party leader has to stay on a map before its bots follow him there. A leader who is
    /// only passing through (a town trip for supplies, a gate on the way somewhere) must not drag his
    /// whole party across the world and back - real party members wait to see where he settles, too.
    /// </summary>
    private static readonly TimeSpan LeaderSettleTime = TimeSpan.FromSeconds(20);

    /// <summary>
    /// Bounds of the random delay between becoming eligible for a character reset and performing it.
    /// A real player finishes the fight, walks to town, maybe trades first - and 250 bots resetting
    /// the very second they hit the required level would be an obvious give-away (and a thundering
    /// herd of simultaneous re-gearing). The delay is rolled per bot when it becomes eligible.
    /// </summary>
    private static readonly TimeSpan MinResetDelay = TimeSpan.FromMinutes(1);

    /// <summary>Upper bound of the random reset delay, see <see cref="MinResetDelay"/>.</summary>
    private static readonly TimeSpan MaxResetDelay = TimeSpan.FromMinutes(10);

    /// <summary>
    /// If the bot's position has not changed for this long, it is considered stuck (a wedged walk, or a
    /// monster it can't reach). The navigator then forces a fresh destination, so the bot gets going again.
    /// </summary>
    private static readonly TimeSpan StuckTimeout = TimeSpan.FromSeconds(8);

    /// <summary>
    /// Stuck timeout when huntable monsters are nearby: much longer, because a bot standing still while
    /// monsters are around is usually just fighting them from one tile. It still eventually fires, which
    /// breaks the rare deadlock of a monster that is in range but cannot be attacked or reached.
    /// </summary>
    private static readonly TimeSpan StuckWithMonstersTimeout = TimeSpan.FromSeconds(30);

    /// <summary>Cooldown before retrying whole-map pathfinding to a previously unreachable monster or event target.</summary>
    private static readonly TimeSpan UnreachableTargetCooldownDuration = TimeSpan.FromSeconds(15);

    /// <summary>Cooldown before retrying whole-map pathfinding to a previously unreachable party leader.</summary>
    private static readonly TimeSpan UnreachableLeaderCooldownDuration = TimeSpan.FromSeconds(10);

    /// <summary>
    /// A pool of full-map pathfinders for long-distance travel. The pooled (scoped) pathfinder rejects
    /// start/end further apart than ~16 tiles, so travel uses a <see cref="FullGridNetwork"/> which resolves
    /// routes across the whole map. A pathfinder is not safe for concurrent use, so we keep a small pool and
    /// hand one out per call: several bots can plan routes in parallel (a single shared instance serialized
    /// every bot and starved navigation once the population reached the hundreds), while the pool size caps
    /// how many CPU cores whole-map searches may occupy at once.
    /// </summary>
    private static readonly int TravelPathFinderPoolSize = Math.Clamp(Environment.ProcessorCount / 3, 2, 6);

    internal static readonly SemaphoreSlim TravelPathFinderPool = new(TravelPathFinderPoolSize,
        TravelPathFinderPoolSize);

    private static readonly ConcurrentBag<PathFinder> TravelPathFinders = CreateTravelPathFinderPool();

    private readonly OfflinePlayer _player;

    private readonly TimeProvider _timeProvider;

    private readonly Func<CancellationToken, ValueTask>? _evaluateAsyncOverride;

    private readonly Func<DateTime>? _utcNowProvider;

    private readonly CancellationTokenSource _cts = new();

    private readonly Dictionary<ushort, UnreachableTargetCooldown> _unreachableTargets = new();

    private readonly PeriodicTimer _timer;

    private LeaderFollowCooldown? _leaderFollowCooldown;

    private Task? _loopTask;

    private DateTime? _emptyGroundSince;

    private int _isEvaluating;

    private GameMap? _navigationMap;

    private Point _destination;

    private bool _hasDestination;

    private Monster? _homingTarget;

    private DateTime _lastWarpUtc = DateTime.MinValue;

    private DateTime _nextWarpScanUtc = DateTime.MinValue;

    private GameMapDefinition? _lastWarpScanMap;

    private int _lastWarpScanPlainLevel = -1;

    private bool _lastWarpScanWasBarren;

    private float _lastWarpScanDefensePvm;

    private float _lastWarpScanMaxHealth;

    private readonly List<(WarpInfo Warp, GameMapDefinition Map, int Level)> _warpCandidates = new();

    private Point _lastPosition;

    private DateTime _lastMoveUtc = DateTime.MinValue;

    private DateTime _nextEquipCheckUtc = DateTime.MinValue;

    private IList<PathResultNode>? _travelPath;

    private int _travelPathIndex;

    private Point _travelPathTarget;

    private Point? _shoppingTarget;

    /// <summary>Target position of the current buff trip, or null, if there is none.</summary>
    private Point? _buffTarget;

    /// <summary>
    /// When the bot considers a buff trip again. Like the shopping check, the first one is spread over the
    /// cooldown (not "now"), so bots don't all march to the Elf Soldier at once.
    /// </summary>
    private DateTime _nextBuffCheckUtc;

    /// <summary>
    /// When this bot looks at its supplies again. Bots come up with the server, so starting them all at
    /// "now" sent the whole population to the same merchant in the same minute - and since the cooldown
    /// was the same for everyone, nothing ever broke that herd apart again. The first check is therefore
    /// spread over the cooldown, and every following one is spread around it.
    /// </summary>
    private DateTime _nextShoppingCheckUtc;

    private DateTime? _resetDueAtUtc;

    private short? _leaderMapNumber;

    private DateTime _leaderOnMapSinceUtc = DateTime.MinValue;

    /// <summary>
    /// Initializes a new instance of the <see cref="BotNavigator"/> class.
    /// </summary>
    /// <param name="player">The bot player.</param>
    public BotNavigator(OfflinePlayer player)
        : this(player, null, null, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="BotNavigator"/> class.
    /// </summary>
    /// <param name="player">The bot player.</param>
    /// <param name="timeProvider">The optional time provider for periodic ticks and settle timing.</param>
    public BotNavigator(OfflinePlayer player, TimeProvider? timeProvider)
        : this(player, timeProvider, null, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="BotNavigator"/> class with an optional UTC clock override.
    /// </summary>
    /// <param name="player">The bot player.</param>
    /// <param name="utcNowProvider">Optional UTC clock override for deterministic tests.</param>
    public BotNavigator(OfflinePlayer player, Func<DateTime>? utcNowProvider)
        : this(player, null, null, utcNowProvider)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="BotNavigator"/> class with an optional evaluation hook for tests.
    /// </summary>
    /// <param name="player">The bot player.</param>
    /// <param name="timeProvider">The optional time provider for periodic ticks and settle timing.</param>
    /// <param name="evaluateAsyncOverride">Optional evaluation callback used by deterministic concurrency tests.</param>
    internal BotNavigator(
        OfflinePlayer player,
        TimeProvider? timeProvider,
        Func<CancellationToken, ValueTask>? evaluateAsyncOverride)
        : this(player, timeProvider, evaluateAsyncOverride, null)
    {
    }

    private BotNavigator(
        OfflinePlayer player,
        TimeProvider? timeProvider,
        Func<CancellationToken, ValueTask>? evaluateAsyncOverride,
        Func<DateTime>? utcNowProvider)
    {
        this._player = player;
        this._timeProvider = timeProvider ?? player.TimeProvider;
        this._evaluateAsyncOverride = evaluateAsyncOverride;
        this._utcNowProvider = utcNowProvider;
        this._timer = new PeriodicTimer(EvaluationInterval, this._timeProvider);
        var nowUtc = this.UtcNow();
        this._nextBuffCheckUtc = nowUtc + (BuffCooldown * Rand.NextDouble());
        this._nextShoppingCheckUtc = nowUtc + (ShoppingCooldown * Rand.NextDouble());
    }

    internal int FailedTravelPathSearchCount { get; private set; }

    internal int UnreachableTargetCooldownCount => this._unreachableTargets.Count;

    internal bool HasLeaderFollowCooldown => this._leaderFollowCooldown.HasValue;

    /// <summary>Gets the active sticky homing target, if any.</summary>
    internal Monster? HomingTarget => this._homingTarget;

    internal GameMap? NavigationMap => this._navigationMap;

    internal bool HasDestination => this._hasDestination;

    internal Point Destination => this._destination;

    /// <summary>Gets the currently cached travel path, if any.</summary>
    internal IList<PathResultNode>? TravelPath => this._travelPath;

    internal int TravelPathIndex => this._travelPathIndex;

    internal Point TravelPathTarget => this._travelPathTarget;

    internal Point? ShoppingTarget => this._shoppingTarget;

    internal Point? BuffTarget => this._buffTarget;

    internal DateTime? ResetDueAtUtc
    {
        get => this._resetDueAtUtc;
        set => this._resetDueAtUtc = value;
    }
    /// <summary>
    /// Starts the periodic navigation evaluation. The start delay is jittered per bot, so hundreds of
    /// navigators do not all fire on the same second boundary (smoother load, less robotic synchrony).
    /// </summary>
    public void Start()
    {
        if (this._loopTask is not null || this.IsDisposing || this.IsDisposed)
        {
            return;
        }

        this._loopTask = this.RunLoopAsync(this._cts.Token);
    }

    internal void SetMapScopedStateForTest(
        GameMap map,
        Point? destination = null,
        Point? shoppingTarget = null,
        Point? buffTarget = null)
    {
        this._navigationMap = map;
        if (destination is { } dest)
        {
            this._destination = dest;
            this._hasDestination = true;
        }

        if (shoppingTarget is { } shop)
        {
            this._shoppingTarget = shop;
            this._player.IsOnShoppingTrip = true;
        }

        if (buffTarget is { } buff)
        {
            this._buffTarget = buff;
            this._player.IsOnBuffTrip = true;
        }
    }

    /// <summary>
    /// Clears all map-scoped navigation state and associates subsequent state with <paramref name="map"/>.
    /// </summary>
    private void ResetNavigationState(GameMap? map)
    {
        this._navigationMap = map;
        this._destination = default;
        this._hasDestination = false;
        this._homingTarget = null;
        this.ClearTravelPath();
        this.ClearUnreachableCooldowns();
        this._shoppingTarget = null;
        this._buffTarget = null;
        this._player.IsOnShoppingTrip = false;
        this._player.IsOnBuffTrip = false;
        this._emptyGroundSince = null;
    }

    /// <summary>
    /// Detects map transitions and resets all map-scoped navigation state when the active map changed.
    /// </summary>
    /// <returns>True, if a map transition was detected and state was reset.</returns>
    private bool EnsureCurrentMapState(GameMap currentMap)
    {
        if (ReferenceEquals(this._navigationMap, currentMap))
        {
            return false;
        }

        this.ResetNavigationState(currentMap);
        this._lastPosition = this._player.Position;
        this._lastMoveUtc = this.UtcNow();
        return true;
    }

    private bool TrySyncActiveMap(ref GameMap map)
    {
        if (this._player.CurrentMap is not { } liveMap)
        {
            this.ResetNavigationState(null);
            return false;
        }

        if (!ReferenceEquals(liveMap, map))
        {
            map = liveMap;
            this.EnsureCurrentMapState(map);
        }

        return true;
    }

    private void SetDestination(GameMap map, Point destination)
    {
        this._navigationMap = map;
        this._destination = destination;
        this._hasDestination = true;
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        this._timer.Dispose();
        try
        {
            await this._cts.CancelAsync().ConfigureAwait(false);
        }
        catch (ObjectDisposedException)
        {
            // Already cancelled and disposed synchronously.
        }

        await this.AwaitLoopShutdownAsync().ConfigureAwait(false);
        this._navigationMap = null;
        this._homingTarget = null;
        this.ClearTravelPath();
        this.ClearUnreachableCooldowns();
        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            this._timer.Dispose();
            try
            {
                this._cts.Cancel();
            }
            catch (ObjectDisposedException)
            {
                // Ignore if already disposed.
            }

            this._navigationMap = null;
            this._homingTarget = null;
            this.ClearTravelPath();
            this.ClearUnreachableCooldowns();
            this._cts.Dispose();
        }

        base.Dispose(disposing);
    }

    private DateTime UtcNow() => this._utcNowProvider?.Invoke() ?? this._timeProvider.GetUtcNow().UtcDateTime;

    private void ClearTravelPath()
    {
        this._travelPath = null;
        this._travelPathIndex = 0;
        this._travelPathTarget = default;
    }

    private void ClearUnreachableCooldowns()
    {
        this._unreachableTargets.Clear();
        this._leaderFollowCooldown = null;
    }

    private void ClearLeaderFollowCooldown()
    {
        this._leaderFollowCooldown = null;
    }

    private bool IsTargetOnUnreachableCooldown(IAttackable target, DateTime nowUtc)
    {
        if (!this._unreachableTargets.TryGetValue(target.Id, out var cooldown))
        {
            return false;
        }

        if (nowUtc >= cooldown.ExpiresAtUtc
            || target.Position.EuclideanDistanceTo(cooldown.Position) > UnreachableTargetMoveResetDistance)
        {
            this._unreachableTargets.Remove(target.Id);
            return false;
        }

        return true;
    }

    private void RecordUnreachableTarget(IAttackable target)
    {
        var nowUtc = this.UtcNow();
        if (!this._unreachableTargets.ContainsKey(target.Id)
            && this._unreachableTargets.Count >= MaxUnreachableTargetCooldowns)
        {
            this.PruneOrEvictUnreachableTargets(nowUtc);
        }

        this._unreachableTargets[target.Id] = new UnreachableTargetCooldown(
            nowUtc + UnreachableTargetCooldownDuration,
            target.Position);
    }

    private void PruneOrEvictUnreachableTargets(DateTime nowUtc)
    {
        List<ushort>? expired = null;
        ushort oldestKey = 0;
        var oldestExpiry = DateTime.MaxValue;
        var hasOldest = false;

        foreach (var entry in this._unreachableTargets)
        {
            if (entry.Value.ExpiresAtUtc <= nowUtc)
            {
                expired ??= new List<ushort>();
                expired.Add(entry.Key);
            }
            else if (!hasOldest || entry.Value.ExpiresAtUtc < oldestExpiry)
            {
                oldestKey = entry.Key;
                oldestExpiry = entry.Value.ExpiresAtUtc;
                hasOldest = true;
            }
        }

        if (expired is not null)
        {
            foreach (var key in expired)
            {
                this._unreachableTargets.Remove(key);
            }
        }

        if (this._unreachableTargets.Count >= MaxUnreachableTargetCooldowns && hasOldest)
        {
            this._unreachableTargets.Remove(oldestKey);
        }
    }

    private bool IsLeaderFollowOnCooldown(Player leader, GameMap map)
    {
        if (this._leaderFollowCooldown is not { } cooldown)
        {
            return false;
        }

        var nowUtc = this.UtcNow();
        if (cooldown.LeaderId != leader.Id
            || cooldown.MapNumber != map.Definition.Number
            || nowUtc >= cooldown.ExpiresAtUtc
            || leader.Position.EuclideanDistanceTo(cooldown.Position) > UnreachableTargetMoveResetDistance)
        {
            this._leaderFollowCooldown = null;
            return false;
        }

        return true;
    }

    private void RecordUnreachableLeader(Player leader, GameMap map)
    {
        this._leaderFollowCooldown = new LeaderFollowCooldown(
            leader.Id,
            map.Definition.Number,
            leader.Position,
            this.UtcNow() + UnreachableLeaderCooldownDuration);
    }

    private async Task RunLoopAsync(CancellationToken cancellationToken)
    {
        var initialDelay = TimeSpan.FromMilliseconds(2000 + Rand.NextInt(0, 1500));
        await Task.Delay(initialDelay, this._timeProvider, cancellationToken).ConfigureAwait(false);

        while (await this._timer.WaitForNextTickAsync(cancellationToken).ConfigureAwait(false))
        {
            cancellationToken.ThrowIfCancellationRequested();
            await this.SafeEvaluateAsync(cancellationToken).ConfigureAwait(false);
        }
    }

    private async ValueTask AwaitLoopShutdownAsync()
    {
        if (this._loopTask is not { } loopTask)
        {
            return;
        }

        try
        {
            await loopTask.ConfigureAwait(false);
        }
        catch (Exception ex) when (ex is OperationCanceledException or ObjectDisposedException)
        {
            // Expected during shutdown.
        }
        catch (Exception ex)
        {
            this._player.Logger.LogError(
                ex,
                "Error in bot navigator loop task for {Account}.",
                this._player.AccountLoginName);
        }
    }

    private readonly record struct UnreachableTargetCooldown(DateTime ExpiresAtUtc, Point Position);

    private readonly record struct LeaderFollowCooldown(
        ushort LeaderId,
        short MapNumber,
        Point Position,
        DateTime ExpiresAtUtc);
}

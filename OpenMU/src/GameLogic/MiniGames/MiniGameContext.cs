// <copyright file="MiniGameContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 活动上下文的依赖、地图、参与状态和扩展契约。
// 入口：构造函数；Lifecycle 分部控制报名、开局与收尾。
// MapEvents 管理地形与波次，Rewards 管理奖励和排名。
// 活动结束令牌与进入锁由上下文统一持有。

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System.Collections.Concurrent;
using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.DataModel.Statistics;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <summary>
/// The context of a mini game.
/// </summary>
public partial class MiniGameContext : AsyncDisposable, IEventStateProvider
{
    private readonly IGameContext _gameContext;

    private readonly IMapInitializer _mapInitializer;

    private readonly AsyncReaderWriterLock _enterLock = new();

    private readonly HashSet<Player> _enteredPlayers = new();

    private readonly ConcurrentDictionary<MonsterDefinition, bool> _rewardRelatedKills;

    private readonly CancellationTokenSource _gameEndedCts = new();

    private readonly ConcurrentDictionary<byte, MiniGameSpawnWave> _currentSpawnWaves = new();

    private readonly List<ChangeEventContext> _remainingEvents = new();

    private readonly MatchEventQueue _events;
    private readonly ITimer _timer;
    private readonly MatchDeadlines _schedule;
    private int _tickPending;
    private bool _finishRequested;
    private bool _rankingWritten;
    private int _cleanupStarted;
    private readonly TaskCompletionSource _cleanupFinished = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private volatile MiniGameState _state;

    /// <summary>Gets the event clock for subclass signals.</summary>
    protected TimeProvider Clock { get; }

    /// <summary>Gets the owned event-loop completion, including natural disposal.</summary>
    internal Task Completion { get; }

    /// <summary>
    /// Initializes a new instance of the <see cref="MiniGameContext"/> class.
    /// </summary>
    /// <param name="key">The key of this context.</param>
    /// <param name="definition">The definition of the mini game.</param>
    /// <param name="gameContext">The game context, to which this game belongs.</param>
    /// <param name="mapInitializer">The map initializer, which is used when the event starts.</param>
    public MiniGameContext(MiniGameMapKey key, MiniGameDefinition definition,
        IGameContext gameContext, IMapInitializer mapInitializer)
        : this(key, definition, gameContext, mapInitializer, TimeProvider.System)
    {
    }

    /// <summary>Creates a MiniGameContext with a realm-owned clock.</summary>
    public MiniGameContext(MiniGameMapKey key, MiniGameDefinition definition,
        IGameContext gameContext, IMapInitializer mapInitializer, TimeProvider? timeProvider = null)
    {
        this.Clock = timeProvider ?? TimeProvider.System;
        this._gameContext = gameContext;
        this._mapInitializer = mapInitializer;
        this.Key = key;
        this.Definition = definition;
        this.Logger = this._gameContext.LoggerFactory.CreateLogger(this.GetType());
        this.DropGenerator = this._gameContext.DropGenerator;

        this.Map = this.CreateMap();

        this._rewardRelatedKills = new(
            this.Definition.Rewards
                .Where(r => r.RequiredKill is not null)
                .Select(r => new KeyValuePair<MonsterDefinition, bool>(r.RequiredKill!, false))
                .Distinct());

        this.State = MiniGameState.Open;

        this._schedule = new MatchDeadlines(this.Clock.GetUtcNow(), definition);
        this._events = new MatchEventQueue(this.Logger);
        var interval = TimeSpan.FromSeconds(1);
        this._timer = this.Clock.CreateTimer(_ => this.QueueTick(), null, interval, interval);
        this.Completion = this.DisposeWhenFinishedAsync();
    }

    /// <summary>
    /// Gets the key of this instance, which should be unique within a <see cref="IGameContext"/>.
    /// </summary>
    public MiniGameMapKey Key { get; }

    /// <summary>
    /// Gets the definition of the game.
    /// </summary>
    public MiniGameDefinition Definition { get; }

    /// <summary>
    /// Gets the map on which the game takes place.
    /// </summary>
    public GameMap Map { get; }

    /// <summary>
    /// Gets the current state of the game.
    /// </summary>
    public MiniGameState State
    {
        get => this._state;
        private set => this._state = value;
    }

    /// <inheritdoc />
    public bool IsEventRunning => this.State == MiniGameState.Playing;

    /// <summary>
    /// Gets the player count.
    /// </summary>
    public int PlayerCount
    {
        get
        {
            using var l = this._enterLock.ReaderLock();
            return this._enteredPlayers.Count(p => p.IsAlive);
        }
    }

    /// <summary>
    /// Gets a value indicating whether it's allowed to kill other players without consequences.
    /// </summary>
    public virtual bool AllowPlayerKilling { get; }

    /// <summary>
    /// Gets the remaining time of the event, in case it has been finished by the player earlier than the timeout.
    /// </summary>
    protected virtual TimeSpan RemainingTime => TimeSpan.Zero;

    /// <summary>
    /// Gets a value indicating whether a winner is existing.
    /// </summary>
    protected virtual Player? Winner => null;

    /// <summary>
    /// Gets the logger for this instance.
    /// </summary>
    protected ILogger Logger { get; }

    /// <summary>
    /// Gets the <see cref="CancellationToken"/> which is cancelled when the game ends.
    /// </summary>
    protected CancellationToken GameEndedToken => this._gameEndedCts.Token;

    /// <summary>
    /// Gets the next event which targets should be fulfilled by the players.
    /// </summary>
    protected ChangeEventContext? NextEvent { get; private set; }

    /// <summary>
    /// Gets or sets the drop generator which should be used during the mini game.
    /// </summary>
    protected IDropGenerator DropGenerator { get; set; }

    /// <summary>
    /// Gets the minimum player count to start the game.
    /// </summary>
    protected virtual int MinimumPlayerCount => 1;

    /// <summary>
    /// Determines whether an item allowed to be equipped during this game.
    /// </summary>
    /// <param name="item">The item.</param>
    public virtual bool IsItemAllowedToEquip(Item item)
    {
        // Additional checks can be implemented in specific mini games.
        return true;
    }

    /// <summary>
    /// Determines whether performing the specified skill is allowed during the mini game.
    /// </summary>
    /// <param name="skill">The skill.</param>
    /// <param name="attacker">The attacker or skill performer.</param>
    /// <param name="target">The target.</param>
    public virtual bool IsSkillAllowed(Skill skill, Player attacker, IAttackable target)
    {
        // Additional checks can be implemented in specific mini games.
        return true;
    }

    /// <inheritdoc />
    public override string ToString()
    {
        return $"{this.Definition.Name} for {this._gameContext}";
    }

    /// <summary>
    /// Gives the rewards to the player.
    /// </summary>
    /// <param name="player">The player who should receive the rewards.</param>
    /// <param name="rank">The rank of the player in the current game.</param>
    /// <returns>The bonus score and the given money.</returns>
    protected async Task<(int BonusScore, int GivenMoney)> GiveRewardsAndGetBonusScoreAsync(Player player, int rank)
    {
        int bonusScore = 0;
        int givenMoney = 0;
        var rewards = this.Definition.Rewards.Where(r => this.DoesRewardApply(player, rank, r));
        foreach (var reward in rewards)
        {
            var result = await this.GiveRewardAsync(player, reward).ConfigureAwait(false);
            bonusScore += result.BonusScore;
            givenMoney += result.GivenMoney;
        }

        return (bonusScore, givenMoney);
    }

    private async ValueTask<(int BonusScore, int GivenMoney)> GiveRewardAsync(Player player, MiniGameReward reward)
    {
        switch (reward.RewardType)
        {
            case MiniGameRewardType.Experience:
                await player.AddExperienceAsync(reward.RewardAmount, null).ConfigureAwait(false);
                break;
            case MiniGameRewardType.ExperiencePerRemainingSeconds:
                var seconds = (int)this.RemainingTime.TotalSeconds;
                if (seconds > 0)
                {
                    await player.AddExperienceAsync(seconds * reward.RewardAmount, null).ConfigureAwait(false);
                }

                break;
            case MiniGameRewardType.Money:
                if (!player.TryAddMoney(reward.RewardAmount))
                {
                    await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.AwardMoneyFailByFullInventory))
                        .ConfigureAwait(false);
                    return (0, 0);
                }

                return (0, reward.RewardAmount);
            case MiniGameRewardType.Item:
                await this.GiveItemRewardAsync(player, reward).ConfigureAwait(false);
                break;
            case MiniGameRewardType.ItemDrop:
                await this.GiveItemRewardAsync(player, reward, true).ConfigureAwait(false);
                break;
            case MiniGameRewardType.Score:
                return (reward.RewardAmount, 0);
            case MiniGameRewardType.Undefined:
                this.Logger.LogWarning($"Undefined reward type in {reward.GetId()}");
                break;
            default:
                this.Logger.LogError($"Reward type {reward.RewardType} in {reward.GetId()} is not implemented!");
                throw new NotImplementedException($"Reward type {reward.RewardType} is not implemented");
        }

        return (0, 0);
    }
}

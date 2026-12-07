// <copyright file="ChaosCastleContext.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System;
using System.Collections.Concurrent;
using System.Threading;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Pathfinding;
using Nito.Disposables.Internals;

/// <summary>
/// The context of a chaos castle game.
/// </summary>
/// <remarks>
/// A chaos castle event works like that:
///   First, one to 70 players enter the chaos castle.
///   The map starts as a safezone.
///   Then the event starts:
///     * The map terrain is redefined of not being a safezone anymore.
///     * The map is filled up to 100 objects with NPCs
///   Then, these objects fight each other. If the player dies, the event is over for that player.
///   If a npc dies, it doesn't re-spawn. There is a 50% chance, that a died monster explodes and moves players nearby (range 3)
///   by <see cref="BlowOutDistance"/>, depending on the distance to the killed monster.
///   During the game, the map is getting smaller (so-called "Trap Status") after a certain amount of objects died
///   at the following number of remaining objects:
///     * less than 40
///     * less than 30
///     * less than 20
/// A player has won, if:
///   1) It's the last remaining object on the map
///   2) The time is up and it has the highest kill count
/// Rewards: A jewel and/or an ancient item.
///
/// Different to the original chaos castle, we don't apply additional damage when players get moved.
/// </remarks>
public sealed partial class ChaosCastleContext : MiniGameContext
{
    private const int MaxObjectsCount = 100;

    private const int MonsterKillPoints = 2;
    private const int PlayerKillPoints = 1;

    private static readonly (int Min, int Max)[] BlowOutDistance =
    {
        (3, 4),
        (3, 4),
        (2, 3),
        (0, 1),
    };

    private readonly IRandomizer _explosionRandom;
    private readonly IGameContext _gameContext;
    private readonly IMapInitializer _mapInitializer;
    private readonly ConcurrentDictionary<string, PlayerGameState> _gameStates = new();
    private readonly ConcurrentDictionary<Monster, byte> _monsters = new();

    private IReadOnlyCollection<(string Name, int Score, int BonusExp, int BonusMoney)>? _highScoreTable;
    private TimeSpan _remainingTime;
    private Player? _winner;
    private int _aliveMonstersCount;
    private ChaosCastleStatus _currentCastleStatus = ChaosCastleStatus.Running;

    /// <summary>
    /// Initializes a new instance of the <see cref="ChaosCastleContext"/> class.
    /// </summary>
    /// <param name="key">The key of this context.</param>
    /// <param name="definition">The definition of the mini game.</param>
    /// <param name="gameContext">The game context, to which this game belongs.</param>
    /// <param name="mapInitializer">The map initializer, which is used when the event starts.</param>
    public ChaosCastleContext(MiniGameMapKey key, MiniGameDefinition definition,
        IGameContext gameContext, IMapInitializer mapInitializer)
        : this(key, definition, gameContext, mapInitializer, TimeProvider.System)
    {
    }

    /// <summary>Creates a ChaosCastleContext with a realm-owned clock.</summary>
    public ChaosCastleContext(MiniGameMapKey key, MiniGameDefinition definition,
        IGameContext gameContext, IMapInitializer mapInitializer, TimeProvider? timeProvider = null)
        : this(key, definition, gameContext, mapInitializer, timeProvider, Rand.GetRandomizer())
    {
    }

    internal ChaosCastleContext(MiniGameMapKey key, MiniGameDefinition definition,
        IGameContext gameContext, IMapInitializer mapInitializer, TimeProvider? timeProvider, IRandomizer explosionRandom)
        : base(key, definition, gameContext, mapInitializer, timeProvider)
    {
        this._explosionRandom = explosionRandom;
        this._gameContext = gameContext;
        this._mapInitializer = mapInitializer;

        this.Logger.LogDebug("Event {0} created, game id {1}", this.Definition.Name, (this._gameContext as IGameServerContext)?.Id ?? 0);
    }

    /// <inheritdoc />
    public override bool AllowPlayerKilling => true;

    /// <inheritdoc />
    protected override Player? Winner => this._winner;

    /// <inheritdoc />
    protected override TimeSpan RemainingTime => this._remainingTime;

    /// <inheritdoc />
    protected override int MinimumPlayerCount => 1;

    /// <inheritdoc />
    public override bool IsItemAllowedToEquip(Item item)
    {
        if (item.Definition is not { } definition)
        {
            return false;
        }

        switch (definition.Group, definition.Number)
        {
            case (13, 2): // Uniria
            case (13, 3): // Dino
            case (13, 37): // Fenrir
                return false;
            default:
                if (definition.BasePowerUpAttributes.Any(a => a.TargetAttribute == Stats.TransformationSkin))
                {
                    return false;
                }

                break;
        }

        return base.IsItemAllowedToEquip(item);
    }

    /// <inheritdoc />
    public override bool IsSkillAllowed(Skill skill, Player attacker, IAttackable target)
    {
        if (!base.IsSkillAllowed(skill, attacker, target))
        {
            return false;
        }

        if (skill.SkillType == SkillType.SummonMonster)
        {
            // It's not allowed to summon a monster.
            return false;
        }

        if (skill.SkillType == SkillType.Buff && target != attacker)
        {
            // It's only allowed to buff the own player.
            return false;
        }

        return true;
    }

    /// <inheritdoc/>
    protected override async ValueTask OnObjectRemovedFromMapAsync((GameMap Map, ILocateable Object) args)
    {
        if (args.Object is Player player)
        {
            await this.UpdateStateAsync(ChaosCastleStatus.Ended, player, 0).ConfigureAwait(false);
        }

        await base.OnObjectRemovedFromMapAsync(args).ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected override async ValueTask OnGameStartAsync(ICollection<Player> players)
    {
        this.Logger.LogDebug("Starting the game... Event: {0}, game id {1}", this.Definition.Name,
            (this._gameContext as IGameServerContext)?.Id ?? 0);
        foreach (var player in players)
        {
            this._gameStates.TryAdd(player.Name, new PlayerGameState(player));
        }

        await base.OnGameStartAsync(players).ConfigureAwait(false);

        await this.SpawnMonstersAsync().ConfigureAwait(false);

        this._remainingTime = this.Definition.GameDuration;
        this._currentCastleStatus = ChaosCastleStatus.Started;
        await this.UpdateStateForAllAsync().ConfigureAwait(false);
        this._currentCastleStatus = ChaosCastleStatus.Running;
    }

    /// <inheritdoc />
    protected override async ValueTask GameEndedAsync(ICollection<Player> finishers)
    {
        this.Logger.LogDebug("Game ended... Event: {0}, game id {1}", this.Definition.Name,
            (this._gameContext as IGameServerContext)?.Id ?? 0);
        this._currentCastleStatus = ChaosCastleStatus.Ended;
        await this.UpdateStateForAllAsync().ConfigureAwait(false);

        var sortedFinishers = finishers
            .Select(f => this._gameStates.GetValueOrDefault(f.Name))
            .WhereNotNull()
            .OrderByDescending(state => state.Player.IsAlive)
            .ThenByDescending(state => state.Score)
            .ThenBy(state => state.Player.Name, StringComparer.Ordinal)
            .ToList();

        var scoreList = new List<(string Name, int Score, int BonusExp, int BonusMoney)>();
        int rank = 0;
        foreach (var state in sortedFinishers)
        {
            if (state.Player.IsAlive)
            {
                this._winner ??= state.Player;
            }
            rank++;
            state.Rank = rank;
            var (bonusScore, givenMoney) = await this.GiveRewardsAndGetBonusScoreAsync(state.Player, rank).ConfigureAwait(false);
            state.AddScore(bonusScore);

            scoreList.Add((
                state.Player.Name,
                state.Score,
                this.Definition.Rewards.FirstOrDefault(r => r.RewardType == MiniGameRewardType.Experience
                    && (r.Rank is null || r.Rank == rank))?.RewardAmount ?? 0,
                givenMoney));
        }

        this._highScoreTable = scoreList.AsReadOnly();

        await this.SaveRankingAsync(sortedFinishers.Select(state => (state.Rank, state.Player.SelectedCharacter!,
            state.Score))).ConfigureAwait(false);
        await base.GameEndedAsync(finishers).ConfigureAwait(false);
    }

    /// <inheritdoc />
    protected internal override async ValueTask ShowScoreAsync(Player player)
    {
        if (this._highScoreTable is { } table)
        {
            var isSuccessful = this._winner is not null;
            var (name, score, bonusExp, bonusMoney) = table.FirstOrDefault(t => t.Name == player.Name);
            if (name is null)
            {
                return;
            }

            await player.InvokeViewPlugInAsync<IBloodCastleScoreTableViewPlugin>(p => p.ShowScoreTableAsync(
                isSuccessful, name, score, bonusExp, bonusMoney)).ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    protected override async ValueTask UpdateMatchAsync(TimeSpan elapsed, TimeSpan remaining)
    {
        this._remainingTime = remaining;
        await this.UpdateStateForAllAsync().ConfigureAwait(false);
        if (this.HasGameEnded())
        {
            this.FinishEvent();
        }
    }

    private async ValueTask UpdateStateForAllAsync()
    {
        var objectCount = this._aliveMonstersCount + this.PlayerCount;
        var currentStatus = this._currentCastleStatus;
        this.Logger.LogDebug("UpdateState {0} for all players. Object Count: {1}", currentStatus, objectCount);
        await this.ForEachPlayerAsync(player => this.UpdateStateAsync(currentStatus, player, objectCount)).ConfigureAwait(false);
        if (currentStatus is ChaosCastleStatus.RunningShrinkingStageOne
            or ChaosCastleStatus.RunningShrinkingStageTwo or ChaosCastleStatus.RunningShrinkingStageThree)
        {
            this._currentCastleStatus = ChaosCastleStatus.Running;
            await this.ForEachPlayerAsync(player => this.UpdateStateAsync(ChaosCastleStatus.Running, player,
                objectCount)).ConfigureAwait(false);
        }
    }

    private async Task UpdateStateAsync(ChaosCastleStatus status, Player player, int objectCount)
    {
        await player.InvokeViewPlugInAsync<IChaosCastleStateViewPlugin>(
            p =>
                p.UpdateStateAsync(
                    status,
                    this._remainingTime,
                    MaxObjectsCount,
                    objectCount))
            .ConfigureAwait(false);
    }

    private sealed class PlayerGameState
    {
        private int _score;

        public PlayerGameState(Player player)
        {
            if (player.SelectedCharacter?.CharacterClass is null)
            {
                throw new InvalidOperationException($"The player '{player}' is in the wrong state");
            }

            this.Player = player;
        }

        public Player Player { get; }

        public int Score => this._score;

        public int Rank { get; set; }

        public void AddScore(int value)
        {
            Interlocked.Add(ref this._score, value);
        }
    }
}

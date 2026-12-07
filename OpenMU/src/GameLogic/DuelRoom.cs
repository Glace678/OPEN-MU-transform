// <copyright file="DuelRoom.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Threading;
using Nito.AsyncEx;

/// <summary>
/// The state of the duel.
/// </summary>
public enum DuelState
{
    /// <summary>
    /// Duel state is undefined.
    /// </summary>
    Undefined,

    /// <summary>
    /// A duel was requested.
    /// </summary>
    DuelRequested,

    /// <summary>
    /// Duel request was refused.
    /// </summary>
    DuelRefused,

    /// <summary>
    /// Duel failed to start.
    /// </summary>
    DuelStartFailed,

    /// <summary>
    /// Duel request was accepted.
    /// </summary>
    DuelAccepted,

    /// <summary>
    /// Duel has started.
    /// </summary>
    DuelStarted,

    /// <summary>
    /// Dual was cancelled.
    /// </summary>
    DuelCancelled,

    /// <summary>
    /// Duel has finished.
    /// </summary>
    DuelFinished,
}

/// <summary>
/// A class that manages a duel between two players.
/// </summary>
public sealed partial class DuelRoom : AsyncDisposable
{
    private readonly object _stateSync = new();
    private readonly TimeProvider _timeProvider;
    private readonly CancellationToken _shutdownToken;
    private readonly int _maximumScore;
    private readonly int _maximumSpectators;
    private CancellationTokenSource? _cts = new();
    private Player[] _spectators = [];
    private byte _scoreRequester;
    private byte _scoreOpponent;
    private int _state;
    private int _loopStarted;
    private int _completionStarted;
    private bool _enteredArena;

    /// <summary>
    /// Initializes a new instance of the <see cref="DuelRoom" /> class.
    /// </summary>
    /// <param name="area">The duel area.</param>
    /// <param name="requester">The requester.</param>
    /// <param name="opponent">The opponent.</param>
    public DuelRoom(DuelArea area, Player requester, Player opponent)
        : this(area, requester, opponent, TimeProvider.System)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="DuelRoom"/> class with a specified clock.
    /// </summary>
    /// <param name="area">The duel area.</param>
    /// <param name="requester">The requester.</param>
    /// <param name="opponent">The opponent.</param>
    /// <param name="timeProvider">The room clock.</param>
    public DuelRoom(DuelArea area, Player requester, Player opponent, TimeProvider timeProvider)
    {
        this._timeProvider = timeProvider;
        this._shutdownToken = this._cts!.Token;
        this.Area = area;
        this.Index = area.Index;
        this.Requester = requester;
        this.Opponent = opponent;
        this.CreatedAt = timeProvider.GetUtcNow().UtcDateTime;

        this._maximumScore = requester.GameContext.Configuration.DuelConfiguration?.MaximumScore ?? 10;
        this._maximumSpectators = requester.GameContext.Configuration.DuelConfiguration
            ?.MaximumSpectatorsPerDuelRoom ?? 10;
    }

    /// <summary>
    /// Gets the area of the duel.
    /// </summary>
    public DuelArea Area { get; }

    /// <summary>
    /// Gets the index of the area of the duel.
    /// </summary>
    public int Index { get; }

    /// <summary>
    /// Gets or sets the <see cref="DateTime"/> of the start of the duel.
    /// </summary>
    public DateTime CreatedAt { get; set; }

    /// <summary>
    /// Gets the player that requested the duel.
    /// </summary>
    public Player Requester { get; }

    /// <summary>
    /// Gets the player that accepted the duel.
    /// </summary>
    public Player Opponent { get; }

    /// <summary>
    /// Gets or sets the score of the player that requested the duel.
    /// </summary>
    public byte ScoreRequester
    {
        get
        {
            lock (this._stateSync)
            {
                return this._scoreRequester;
            }
        }

        set => this.SetScore(this.Requester, value);
    }

    /// <summary>
    /// Gets or sets the score of the player that accepted the duel.
    /// </summary>
    public byte ScoreOpponent
    {
        get
        {
            lock (this._stateSync)
            {
                return this._scoreOpponent;
            }
        }

        set => this.SetScore(this.Opponent, value);
    }

    /// <summary>
    /// Gets or sets the state; terminal states cannot be overwritten.
    /// </summary>
    public DuelState State
    {
        get => (DuelState)Volatile.Read(ref this._state);

        set
        {
            lock (this._stateSync)
            {
                if (!IsTerminal(this.State))
                {
                    this.SetState(value);
                }
            }
        }
    }

    /// <summary>
    /// Gets a lock object used to update the score of the duel.
    /// </summary>
    public AsyncLock Lock { get; } = new();

    /// <summary>
    /// Gets the duel room spectators list.
    /// </summary>
    public List<Player> Spectators => Volatile.Read(ref this._spectators).ToList();

    /// <summary>
    /// Gets all the players taking part in the duel, either as duelists or spectators.
    /// </summary>
    public IEnumerable<Player> AllPlayers
    {
        get
        {
            yield return this.Requester;

            yield return this.Opponent;

            var spectators = Volatile.Read(ref this._spectators);
            for (var index = spectators.Length - 1; index >= 0; index--)
            {
                yield return spectators[index];
            }
        }
    }

    /// <summary>
    /// Gets a value indicating whether the duel room still has spectator slots.
    /// </summary>
    public bool IsOpen => Volatile.Read(ref this._spectators).Length < this._maximumSpectators;

    /// <summary>
    /// Gets a value indicating whether the player is participating in the duel as a duelist.
    /// </summary>
    /// <param name="player">The player.</param>
    public bool IsDuelist(Player player)
    {
        return this.Requester == player || this.Opponent == player;
    }

    /// <summary>Records one valid score event before the terminal transition.</summary>
    /// <param name="participant">The duelist who scored.</param>
    internal void RecordWin(Player participant)
    {
        lock (this._stateSync)
        {
            if (this.State != DuelState.DuelStarted || !this.IsDuelist(participant))
            {
                return;
            }

            var score = participant == this.Requester ? this._scoreRequester : this._scoreOpponent;
            this.ApplyScore(participant, (byte)Math.Min(byte.MaxValue, score + 1));
        }
    }

    private static bool IsTerminal(DuelState state)
        => state is DuelState.DuelFinished or DuelState.DuelCancelled
            or DuelState.DuelRefused or DuelState.DuelStartFailed;

    private void SetScore(Player participant, byte value)
    {
        lock (this._stateSync)
        {
            if (!IsTerminal(this.State))
            {
                this.ApplyScore(participant, value);
            }
        }
    }

    private void ApplyScore(Player participant, byte value)
    {
        if (participant == this.Requester)
        {
            this._scoreRequester = value;
        }
        else
        {
            this._scoreOpponent = value;
        }

        if (value >= this._maximumScore)
        {
            this.SetState(DuelState.DuelFinished);
        }
    }

    private void SetState(DuelState state)
    {
        this._enteredArena |= state is DuelState.DuelAccepted or DuelState.DuelStarted;
        Volatile.Write(ref this._state, (int)state);
    }
}

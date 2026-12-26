// <copyright file="GateNpc.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Threading;

/// <summary>
/// Represents a <see cref="NonPlayerCharacter"/> which is a gate to another map.
/// When a player gets close to the gate, it will warp the player to the target gate,
/// if the player is in the same party as the summoner.
/// </summary>
public class GateNpc : NonPlayerCharacter, ISummonable
{
    private const int Range = 2;
    private static readonly TimeSpan CheckInterval = TimeSpan.FromSeconds(1);

    private readonly ILogger<GateNpc> _logger;
    private readonly long _expiresAtTick;
    private readonly List<Player> _playersInRange = new();
    private readonly HashSet<Guid> _enteredCharacterIds = new();
    private readonly HashSet<Player> _enteredPlayers = new();
    private MapAiScheduler.Registration? _registration;
    private int _selfDisposeTriggered;
    private int _enterCount;

    /// <summary>
    /// Initializes a new instance of the <see cref="GateNpc" /> class.
    /// </summary>
    /// <param name="spawnInfo">The spawn information.</param>
    /// <param name="stats">The stats.</param>
    /// <param name="map">The map.</param>
    /// <param name="summonedBy">The summoned by.</param>
    /// <param name="targetGate">The target gate.</param>
    /// <param name="lifespan">The lifespan.</param>
    public GateNpc(MonsterSpawnArea spawnInfo, MonsterDefinition stats, GameMap map, Player summonedBy,
        ExitGate targetGate, TimeSpan lifespan)
        : base(spawnInfo, stats, map)
    {
        this.SummonedBy = summonedBy;
        this.TargetGate = targetGate;
        this._logger = summonedBy.GameContext.LoggerFactory.CreateLogger<GateNpc>();
        this._expiresAtTick = Environment.TickCount64 + (long)lifespan.TotalMilliseconds;
        this._registration = this.CurrentMap.AiScheduler.Schedule(this.Id, CheckInterval, this.TickAsync);
    }

    /// <inheritdoc />
    public Player SummonedBy { get; }

    /// <summary>
    /// Gets the target gate.
    /// </summary>
    public ExitGate TargetGate { get; }

    /// <inheritdoc />
    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            this.StopScheduleFireAndForget();
        }

        base.Dispose(disposing);
    }

    /// <inheritdoc />
    protected override async ValueTask DisposeAsyncCore()
    {
        var registration = Interlocked.Exchange(ref this._registration, null);
        if (registration is not null)
        {
            await registration.Stop().ConfigureAwait(false);
        }

        await base.DisposeAsyncCore().ConfigureAwait(false);
    }

    private async ValueTask TickAsync(CancellationToken cancellationToken)
    {
        if (cancellationToken.IsCancellationRequested || this.IsDisposing || this.IsDisposed)
        {
            return;
        }

        if (Environment.TickCount64 >= this._expiresAtTick)
        {
            this.TriggerSelfDispose();
            return;
        }

        if (!this.SummonedBy.IsAlive)
        {
            this._logger.LogInformation("Closing the gate, player is dead or offline");
            this.TriggerSelfDispose();
            return;
        }

        try
        {
            await this.WarpPlayersInRangeAsync(cancellationToken).ConfigureAwait(false);
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            // Expected during cancellation or map shutdown.
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error in GateNpc task.");
            this.TriggerSelfDispose();
        }
    }

    private async ValueTask WarpPlayersInRangeAsync(CancellationToken cancellationToken)
    {
        this.CollectPlayersInRange();
        foreach (var player in this._playersInRange)
        {
            if (cancellationToken.IsCancellationRequested)
            {
                return;
            }

            if (await this.TryWarpPlayerAsync(player).ConfigureAwait(false))
            {
                this.TriggerSelfDispose();
                return;
            }
        }
    }

    private async ValueTask<bool> TryWarpPlayerAsync(Player player)
    {
        var characterId = player.SelectedCharacter?.Id;
        if ((characterId.HasValue && this._enteredCharacterIds.Contains(characterId.Value))
            || this._enteredPlayers.Contains(player))
        {
            return false;
        }

        this._logger.LogInformation("Player {player} passes the gate ({enterCount})", player, this._enterCount);
        if (!await player.TryWarpToAsync(this.TargetGate).ConfigureAwait(false))
        {
            return false;
        }

        if (characterId.HasValue)
        {
            this._enteredCharacterIds.Add(characterId.Value);
        }

        this._enteredPlayers.Add(player);
        this._enterCount++;
        if (this._enterCount < this.SummonedBy.GameContext.Configuration.MaximumPartySize)
        {
            return false;
        }

        this._logger.LogInformation(
            "Closing the gate, maximum entrances reached ({enterCount})",
            this._enterCount);
        return true;
    }

    private void CollectPlayersInRange()
    {
        this._playersInRange.Clear();
        if (this.SummonedBy.Party is not { } party)
        {
            if (this.IsPlayerInRange(this.SummonedBy))
            {
                this._playersInRange.Add(this.SummonedBy);
            }

            return;
        }

        if (party.PartyList is IPartyMember[] members)
        {
            this.AddPlayersInRange(members);
            return;
        }

        var partyList = party.PartyList;
        for (var i = 0; i < partyList.Count; i++)
        {
            if (partyList[i] is Player player && this.IsPlayerInRange(player))
            {
                this._playersInRange.Add(player);
            }
        }
    }

    private void AddPlayersInRange(IPartyMember[] members)
    {
        foreach (var member in members)
        {
            if (member is Player player && this.IsPlayerInRange(player))
            {
                this._playersInRange.Add(player);
            }
        }
    }

    private void StopScheduleFireAndForget()
    {
        var registration = Interlocked.Exchange(ref this._registration, null);
        if (registration is not null)
        {
            _ = registration.Stop();
        }
    }

    private void TriggerSelfDispose()
    {
        if (Interlocked.Exchange(ref this._selfDisposeTriggered, 1) != 0)
        {
            return;
        }

        this.StopScheduleFireAndForget();
        _ = Task.Run(this.DisposeSafelyAsync);
    }

    private async Task DisposeSafelyAsync()
    {
        try
        {
            await this.DisposeAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            this._logger.LogError(ex, "Error disposing GateNpc.");
        }
    }

    private bool IsPlayerInRange(Player player)
    {
        return player.IsActive() && player.IsInRange(this, Range) && this.CurrentMap == player.CurrentMap;
    }
}
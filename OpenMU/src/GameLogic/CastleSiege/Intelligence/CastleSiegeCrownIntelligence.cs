// <copyright file="CastleSiegeCrownIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege.Intelligence;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.GameLogic.CastleSiege.NPC;

/// <summary>
/// Tracks the player operating the Castle Siege Crown.
/// </summary>
public sealed class CastleSiegeCrownIntelligence : CastleSiegeNpcIntelligenceBase, IDisposable
{
    private static readonly TimeSpan TrackingInterval = TimeSpan.FromSeconds(1);
    private readonly CastleSiegeContext _context;
    private ITimer? _timer;

    /// <summary>
    /// Initializes a new instance of the <see cref="CastleSiegeCrownIntelligence"/> class.
    /// </summary>
    /// <param name="context">The Castle Siege context.</param>
    public CastleSiegeCrownIntelligence(CastleSiegeContext context)
    {
        this._context = context;
    }

    /// <inheritdoc />
    public override void Start()
    {
        this._timer ??= this._context.Clock.CreateTimer(
            static state => ((CastleSiegeCrownIntelligence)state!).TryTrack(),
            this,
            TrackingInterval,
            TrackingInterval);
    }

    /// <inheritdoc />
    public override void Pause()
    {
        this._timer?.Dispose();
        this._timer = null;
    }

    /// <summary>
    /// Executes one player-tracking tick.
    /// </summary>
    /// <returns>A task that represents the asynchronous tracking operation.</returns>
    public ValueTask TickAsync()
    {
        this.Track();
        return ValueTask.CompletedTask;
    }

    private void Track()
    {
        if (this.Npc is not CastleSiegeCrown crown)
        {
            return;
        }

        if (this._context.CurrentState != CastleSiegeState.Start)
        {
            this._context.CrownUser = null;
            crown.State = CastleSiegeCrownState.Locked;
            return;
        }

        // Filter the candidates by the very same capture rules which the crown mechanics apply
        // afterwards, and only then select one. Otherwise an ineligible player standing on the crown
        // (for example without a guild of the attacking side) would shadow an eligible one, just
        // because his entity id happens to be lower.
        var nearbyPlayers = crown.CurrentMap.GetAttackablesInRange(crown.Position, 1)
            .OfType<Player>()
            .Where(player => player.IsAlive && player.CurrentMap == crown.CurrentMap)
            .ToList();
        var candidate = nearbyPlayers
            .Where(player => CastleSiegeCrownMechanics.GetCaptureSide(this._context, player) is not null)
            .MinBy(player => player.Id)
            ?? nearbyPlayers.MinBy(player => player.Id);
        this._context.CrownUser = candidate;
    }

    /// <inheritdoc />
    public void Dispose()
    {
        this.Pause();
    }

    private void TryTrack()
    {
        if (!this._context.ExecutionLock.Wait(0))
        {
            return;
        }

        try
        {
            if (this._timer is not null)
            {
                this.Track();
            }
        }
        catch (Exception ex)
        {
            this._context.GameContext.LoggerFactory.CreateLogger(this.GetType())
                .LogError(ex, "Could not sample the Castle Siege occupant.");
        }
        finally
        {
            this._context.ExecutionLock.Release();
        }
    }
}

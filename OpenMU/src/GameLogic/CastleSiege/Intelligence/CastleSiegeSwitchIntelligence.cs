// <copyright file="CastleSiegeSwitchIntelligence.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.CastleSiege.Intelligence;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.GameLogic.CastleSiege.NPC;

/// <summary>
/// Tracks the player standing at a Castle Siege Crown switch.
/// </summary>
public sealed class CastleSiegeSwitchIntelligence : CastleSiegeNpcIntelligenceBase, IDisposable
{
    private static readonly TimeSpan TrackingInterval = TimeSpan.FromSeconds(1);
    private readonly CastleSiegeContext _context;
    private ITimer? _timer;

    /// <summary>
    /// Initializes a new instance of the <see cref="CastleSiegeSwitchIntelligence"/> class.
    /// </summary>
    /// <param name="context">The Castle Siege context.</param>
    public CastleSiegeSwitchIntelligence(CastleSiegeContext context)
    {
        this._context = context;
    }

    /// <inheritdoc />
    public override void Start()
    {
        this._timer ??= this._context.Clock.CreateTimer(
            static state => ((CastleSiegeSwitchIntelligence)state!).TryTrack(),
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
        if (this.Npc is not CastleSiegeSwitch siegeSwitch)
        {
            return;
        }

        var candidate = this._context.CurrentState == CastleSiegeState.Start
            ? siegeSwitch.CurrentMap.GetAttackablesInRange(siegeSwitch.Position, 1)
                .OfType<Player>()
                .Where(player => player.IsAlive
                                 && player.CurrentMap == siegeSwitch.CurrentMap)
                .MinBy(player => player.Id)
            : null;
        siegeSwitch.Occupant = candidate;
        this._context.SwitchUsers[siegeSwitch.SwitchIndex] = candidate;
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

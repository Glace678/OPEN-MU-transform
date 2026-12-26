// <copyright file="PlayerConnectedEventArgs.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer;

using System.Threading;
using MUnique.OpenMU.GameLogic;

/// <summary>
/// Event arguments for the <see cref="IGameServerListener.PlayerConnected"/> event.
/// </summary>
public class PlayerConnectedEventArgs : EventArgs
{
    private Action? _onAdmissionReserved;

    /// <summary>
    /// Initializes a new instance of the <see cref="PlayerConnectedEventArgs"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    public PlayerConnectedEventArgs(Player player)
        : this(player, null)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="PlayerConnectedEventArgs"/> class.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="onAdmissionReserved">Callback invoked once the player slot is reserved.</param>
    internal PlayerConnectedEventArgs(Player player, Action? onAdmissionReserved)
    {
        this.ConntectedPlayer = player;
        this._onAdmissionReserved = onAdmissionReserved;
    }

    /// <summary>
    /// Gets the conntected player.
    /// </summary>
    public Player ConntectedPlayer { get; }

    /// <summary>
    /// Signals that the server has finished reserving the player's admission slot.
    /// </summary>
    internal void CompleteAdmissionReservation()
    {
        Interlocked.Exchange(ref this._onAdmissionReserved, null)?.Invoke();
    }
}
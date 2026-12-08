// <copyright file="AdmissionGate.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameServer;

/// <summary>Closes new registrations without serializing concurrent login callbacks.</summary>
internal sealed class AdmissionGate
{
    private readonly object _sync = new();
    private bool _open;
    private int _active;
    private TaskCompletionSource? _drain;

    /// <summary>Reopens a fully drained listener generation.</summary>
    internal void Open()
    {
        lock (this._sync)
        {
            if (this._active != 0)
            {
                throw new InvalidOperationException("Previous session registrations have not drained.");
            }

            this._drain = null;
            this._open = true;
        }
    }

    /// <summary>Acquires a short registration lease, never held for the player's lifetime.</summary>
    /// <returns>Whether admission is still open.</returns>
    internal bool TryEnter()
    {
        lock (this._sync)
        {
            if (!this._open)
            {
                return false;
            }

            this._active++;
            return true;
        }
    }

    /// <summary>Releases the lease only after the player's registration or disposal has finished.</summary>
    internal void Exit()
    {
        lock (this._sync)
        {
            if (--this._active == 0)
            {
                this._drain?.TrySetResult();
            }
        }
    }

    /// <summary>Closes new admissions atomically and joins accepted registrations.</summary>
    /// <returns>The completion of the last registration in this generation.</returns>
    internal ValueTask CloseAsync()
    {
        lock (this._sync)
        {
            this._open = false;
            if (this._active == 0)
            {
                return ValueTask.CompletedTask;
            }

            var signal = this._drain ??= new(TaskCreationOptions.RunContinuationsAsynchronously);
            return new ValueTask(signal.Task);
        }
    }
}

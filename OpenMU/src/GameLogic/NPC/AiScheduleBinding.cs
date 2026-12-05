// <copyright file="AiScheduleBinding.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.NPC;

using System.Threading;

/// <summary>A cancelable observation/life epoch. Old continuations never take over a newer epoch.</summary>
internal sealed class AiScheduleBinding(Func<CancellationToken, ValueTask> tick)
{
    private readonly object _gate = new();
    private MapAiScheduler.Registration? _current;
    private int _executing;
    private bool _disposed;

    internal void Start(NonPlayerCharacter npc)
    {
        lock (this._gate)
        {
            if (this._current is null && !this._disposed && !npc.IsDisposing && !npc.IsDisposed)
            {
                this._current = npc.CurrentMap.AiScheduler.Schedule(npc.Id, npc.Definition.AttackDelay, this.RunAsync);
            }
        }
    }

    internal void Stop(bool permanently = false)
    {
        MapAiScheduler.Registration? old;
        lock (this._gate)
        {
            this._disposed |= permanently;
            old = this._current;
            this._current = null;
        }

        if (old is not null)
        {
            _ = old.Stop();
        }
    }

    private async ValueTask RunAsync(CancellationToken token)
    {
        if (Interlocked.Exchange(ref this._executing, 1) != 0)
        {
            return;
        }

        try
        {
            if (!token.IsCancellationRequested)
            {
                await tick(token).ConfigureAwait(false);
            }
        }
        finally
        {
            Volatile.Write(ref this._executing, 0);
        }
    }
}

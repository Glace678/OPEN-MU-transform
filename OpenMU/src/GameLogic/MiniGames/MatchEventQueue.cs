// <copyright file="MatchEventQueue.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Owns all admitted callbacks: a single reader applies them in FIFO order and observes every failure.

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System.Threading;
using System.Threading.Channels;

internal sealed class MatchEventQueue
{
    private readonly AsyncLocal<bool> _isRunningOnQueue = new();
    private readonly Channel<Entry> _channel = Channel.CreateUnbounded<Entry>(
        new UnboundedChannelOptions { SingleReader = true, AllowSynchronousContinuations = false });

    internal MatchEventQueue(ILogger logger) => this.Drained = this.ReadAsync(logger);

    internal Task Drained { get; }

    internal bool IsRunningOnQueue => this._isRunningOnQueue.Value;

    internal void Post(Func<ValueTask> action) => this._channel.Writer.TryWrite(new Entry(action, null));

    internal ValueTask InvokeAsync(Func<ValueTask> action)
    {
        var promise = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        return this._channel.Writer.TryWrite(new Entry(action, promise))
            ? new ValueTask(promise.Task)
            : ValueTask.CompletedTask;
    }

    internal void Complete() => this._channel.Writer.TryComplete();

    private async Task ReadAsync(ILogger logger)
    {
        this._isRunningOnQueue.Value = true;
        try
        {
            await foreach (var entry in this._channel.Reader.ReadAllAsync().ConfigureAwait(false))
            {
                try
                {
                    await entry.Action().ConfigureAwait(false);
                    entry.Promise?.TrySetResult();
                }
                catch (Exception ex)
                {
                    logger.LogError(ex, "Mini game event callback failed.");
                    entry.Promise?.TrySetException(ex);
                }
            }
        }
        finally
        {
            this._isRunningOnQueue.Value = false;
        }
    }

    private readonly record struct Entry(Func<ValueTask> Action, TaskCompletionSource? Promise);
}

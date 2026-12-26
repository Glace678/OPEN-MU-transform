// <copyright file="AsyncDisposable.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

/// <summary>
/// Base class for classes which want to implement <see cref="IAsyncDisposable"/>.
/// </summary>
public class AsyncDisposable : Disposable, IAsyncDisposable
{
    private readonly object _disposeSync = new();
    private Task? _disposeTask;

    /// <inheritdoc />
    public ValueTask DisposeAsync()
    {
        TaskCompletionSource completion;
        lock (this._disposeSync)
        {
            if (this._disposeTask is not null)
            {
                return new ValueTask(this._disposeTask);
            }

            if (!this.TryBeginDispose())
            {
                return ValueTask.CompletedTask;
            }

            completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            this._disposeTask = completion.Task;
        }

        return new ValueTask(this.ExecuteDisposeAsync(completion));
    }

    /// <summary>
    /// Performs application-defined tasks associated with freeing, releasing, or
    /// resetting unmanaged resources asynchronously.
    /// </summary>
    [System.Diagnostics.CodeAnalysis.SuppressMessage("Style", "VSTHRD200:Use \"Async\" suffix for async methods",
        Justification = "This naming is suggested by microsoft itself.")]
    protected virtual ValueTask DisposeAsyncCore()
    {
        return ValueTask.CompletedTask;
    }

    private async Task ExecuteDisposeAsync(TaskCompletionSource completion)
    {
        try
        {
            await this.DisposeAsyncCore().ConfigureAwait(false);
            this.Dispose(true);
            GC.SuppressFinalize(this);
            this.FinishDispose(succeeded: true);
            completion.TrySetResult();
        }
        catch (Exception ex)
        {
            this.FinishDispose(succeeded: false);
            completion.TrySetException(ex);
            _ = completion.Task.Exception;
            throw;
        }
    }

    private void FinishDispose(bool succeeded)
    {
        this.CompleteDispose(succeeded);
        lock (this._disposeSync)
        {
            this._disposeTask = null;
        }
    }
}

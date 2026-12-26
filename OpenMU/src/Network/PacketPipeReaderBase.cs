// <copyright file="PacketPipeReaderBase.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network;

using System.Buffers;
using System.Diagnostics;
using System.IO.Pipelines;
using System.Threading;
using Pipelines.Sockets.Unofficial;

/// <summary>
/// Base class for all classes which read mu online data packets from a <see cref="PipeReader"/>.
/// </summary>
/// <remarks>
/// Things to consider here:
///  * Do not call FlushAsync if the reader can't start until FlushAsync finishes, as that may cause a deadlock.
///  * Ensure that only one context "owns" a PipeReader or PipeWriter or accesses them. These types are not thread-safe.
/// </remarks>
public abstract class PacketPipeReaderBase
{
    /// <summary>
    /// Default mid-batch flush watermark in bytes. When unflushed bytes in a downstream <see cref="PipeWriter"/>
    /// reach or exceed this threshold during a coalesced read batch, a flush is triggered immediately to honor
    /// bounded pipe backpressure.
    /// </summary>
    protected const long MidBatchFlushWatermarkBytes = 16 * 1024;

    /// <summary>
    /// Shared pause threshold for internal codec pipes (64 KiB, above the 65,535-byte max 16-bit packet size).
    /// </summary>
    internal const long InternalPipePauseWriterThresholdBytes = 64 * 1024;

    /// <summary>
    /// Shared resume threshold for internal codec pipes (32 KiB).
    /// </summary>
    internal const long InternalPipeResumeWriterThresholdBytes = 32 * 1024;

    /// <summary>
    /// Shared options for internal codec pipes: disables SynchronizationContext capture and enforces
    /// bounded backpressure thresholds above the maximum 16-bit packet length (65,535 bytes).
    /// </summary>
    internal static readonly PipeOptions InternalPipeOptions = new(
        pauseWriterThreshold: InternalPipePauseWriterThresholdBytes,
        resumeWriterThreshold: InternalPipeResumeWriterThresholdBytes,
        useSynchronizationContext: false);

    private readonly byte[] _headerBuffer = new byte[3];
    private int _completed;
    private int _downstreamCompleted;
    private int _sourceCompleted;

    /// <summary>
    /// Gets or sets the <see cref="PipeReader"/> from which the packets can be read from at <see cref="ReadSourceAsync"/>.
    /// </summary>
    protected PipeReader Source { get; set; } = null!; // will be set in derived classes

    /// <summary>
    /// Completes <paramref name="writer"/> while ignoring benign completion races when the writer
    /// has already been completed or disposed.
    /// </summary>
    /// <param name="writer">The pipe writer to complete.</param>
    /// <param name="exception">The exception to report, or <c>null</c> for normal completion.</param>
    /// <returns>A value task representing the asynchronous completion operation.</returns>
    protected static async ValueTask TryCompleteWriterAsync(PipeWriter writer, Exception? exception = null)
    {
        try
        {
            await writer.CompleteAsync(exception).ConfigureAwait(false);
        }
        catch (Exception ex) when (ex is InvalidOperationException or ObjectDisposedException)
        {
            // Writer was already completed or disposed concurrently.
        }
    }

    /// <summary>
    /// Reads the mu online packet.
    /// </summary>
    /// <param name="packet">The mu online packet.</param>
    /// <returns><see langword="true" />, if the flush was successful or not required.<see langword="false" />, if the pipe reader is completed and no longer reading data.</returns>
    protected abstract ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet);

    /// <summary>
    /// Flushes any buffered output produced while processing a read batch.
    /// Called once after a read batch when at least one packet was processed and reading was not cancelled or completed.
    /// </summary>
    /// <returns>
    ///   <see langword="true" />, if the flush was successful or not required.
    ///   <see langword="false" />, if the downstream pipe reader is completed and no longer reading data.
    /// </returns>
    protected virtual ValueTask<bool> FlushBatchAsync() => ValueTask.FromResult(true);

    /// <summary>
    /// Called when the <see cref="Source"/> completed.
    /// </summary>
    /// <param name="exception">The exception, if any occurred; Otherwise, <c>null</c>.</param>
    protected abstract ValueTask OnCompleteAsync(Exception? exception);

    /// <summary>
    /// Starts reading from <see cref="Source"/> on a background loop and observes any unexpected
    /// exception so teardown failures never become unobserved task exceptions.
    /// </summary>
    protected void StartReading()
    {
        _ = this.ReadSourceObservedAsync();
    }

    /// <summary>
    /// Registers a completion callback on <paramref name="downstreamWriter"/> so that when the
    /// downstream reader completes, any pending read on <see cref="Source"/> is canceled and this
    /// stage unwinds promptly.
    /// </summary>
    /// <param name="downstreamWriter">The downstream pipe writer fed by this reader.</param>
    protected void RegisterDownstreamCompletion(PipeWriter downstreamWriter)
    {
#pragma warning disable CS0618 // Always invoked for System.IO.Pipelines.Pipe; flush-stopped exit remains as fallback.
        downstreamWriter.OnReaderCompleted(
            static (_, state) =>
            {
                var reader = (PacketPipeReaderBase)state!;
                reader.OnDownstreamReaderCompleted();
            },
            this);
#pragma warning restore CS0618
    }

    /// <summary>
    /// Completes <see cref="Source"/> at most once, ignoring benign races when the reader was
    /// already completed or disposed.
    /// </summary>
    /// <param name="exception">The exception to report, or <c>null</c> for normal completion.</param>
    /// <returns>A value task representing the asynchronous completion operation.</returns>
    protected async ValueTask TryCompleteSourceAsync(Exception? exception = null)
    {
        if (Interlocked.Exchange(ref this._sourceCompleted, 1) == 1 || this.Source is not { } source)
        {
            return;
        }

        try
        {
            await source.CompleteAsync(exception).ConfigureAwait(false);
        }
        catch (Exception ex) when (ex is InvalidOperationException or ObjectDisposedException)
        {
            // Source was already completed or disposed concurrently.
        }
    }

    /// <summary>
    /// Calls <see cref="OnCompleteAsync"/> only once, even if multiple exit paths of the
    /// read loop trigger it.
    /// </summary>
    /// <param name="exception">The exception, if any occurred; Otherwise, <c>null</c>.</param>
    /// <returns>The value task.</returns>
    protected ValueTask TryOnCompleteAsync(Exception? exception)
    {
        return Interlocked.Exchange(ref this._completed, 1) == 1
            ? default
            : this.OnCompleteAsync(exception);
    }

    /// <summary>
    /// Reads from the <see cref="Source"/> until it's completed or cancelled.
    /// </summary>
    /// <returns>The task.</returns>
    protected async Task ReadSourceAsync()
    {
        if (this.Source is null)
        {
            throw new InvalidOperationException("Source must be set before.");
        }

        try
        {
            while (Volatile.Read(ref this._downstreamCompleted) == 0)
            {
                var completed = await this.ReadBufferAsync().ConfigureAwait(false);

                // Stop reading if there's no more data coming
                if (completed)
                {
                    break;
                }
            }
        }
        catch (ConnectionAbortedException)
        {
            // we can ignore that.
        }
        catch (Exception e)
        {
            await this.TryOnCompleteAsync(e).ConfigureAwait(false);
            return;
        }

        await this.TryOnCompleteAsync(null).ConfigureAwait(false);
    }

    /// <summary>
    /// Tries to flush the writer.
    /// </summary>
    /// <param name="pipeWriter">The pipe writer.</param>
    /// <returns>
    ///   <see langword="true" />, if the flush was successful; <see langword="false" />, if the flush was canceled or
    ///   the pipe reader is completed and no longer reading data.
    /// </returns>
    protected async ValueTask<bool> TryFlushWriterAsync(PipeWriter pipeWriter)
    {
        var flushResult = await pipeWriter.FlushAsync().ConfigureAwait(false);
        return !flushResult.IsCompleted && !flushResult.IsCanceled;
    }

    /// <summary>
    /// Flushes <paramref name="pipeWriter"/> only when its buffered unflushed bytes have reached
    /// <see cref="MidBatchFlushWatermarkBytes"/>, or when unflushed byte tracking is unavailable.
    /// </summary>
    /// <param name="pipeWriter">The downstream pipe writer.</param>
    /// <returns>
    ///   <see langword="true" />, if the flush was successful or deferred.
    ///   <see langword="false" />, if the downstream pipe reader is completed and no longer reading data.
    /// </returns>
    protected ValueTask<bool> TryFlushWriterIfThresholdReachedAsync(PipeWriter pipeWriter)
    {
        if (pipeWriter.CanGetUnflushedBytes && pipeWriter.UnflushedBytes < MidBatchFlushWatermarkBytes)
        {
            return ValueTask.FromResult(true);
        }

        return this.TryFlushWriterAsync(pipeWriter);
    }

    private async Task ReadSourceObservedAsync()
    {
        try
        {
            await this.ReadSourceAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            // ReadSourceAsync already forwards errors to TryOnCompleteAsync; observe any
            // unexpected teardown exception so it never fires UnobservedTaskException.
            Debug.WriteLine($"Unhandled exception in {this.GetType().Name} read loop: {ex}");
        }
    }

    private void OnDownstreamReaderCompleted()
    {
        Volatile.Write(ref this._downstreamCompleted, 1);
        if (Volatile.Read(ref this._completed) == 1)
        {
            return;
        }

        try
        {
            this.Source?.CancelPendingRead();
        }
        catch (Exception ex) when (ex is InvalidOperationException or ObjectDisposedException)
        {
            // Source was already completed or disposed concurrently.
        }
    }

    private async Task<bool> ReadBufferAsync()
    {
        ReadResult result = await this.Source.ReadAsync().ConfigureAwait(false);
        ReadOnlySequence<byte> buffer = result.Buffer;

        var readingCancelledOrCompleted = false;
        var processedAnyPacket = false;
        while (buffer.Length >= 2)
        {
            // No temporary header copy on the common contiguous path. Copy only
            // a straddling prefix; an incomplete C2/C4 header waits for more data.
            int available = (int)Math.Min(buffer.Length, 3);
            var prefix = buffer.FirstSpan;
            if (prefix.Length < available)
            {
                buffer.Slice(0, available).CopyTo(this._headerBuffer);
                prefix = this._headerBuffer.AsSpan(0, available);
            }

            int headerSize = ArrayExtensions.GetPacketHeaderSize(prefix[0]);
            if (prefix.Length < headerSize)
            {
                break;
            }

            int length = headerSize == 2 ? prefix[1] : headerSize == 3 ? (prefix[1] << 8) | prefix[2] : 0;
            if (headerSize == 0 || length < headerSize)
            {
                prefix[..available].CopyTo(this._headerBuffer);
                this._headerBuffer.AsSpan(available).Clear();
                var exception = new InvalidPacketHeaderException(this._headerBuffer, result.Buffer, buffer.Start);
                await this.TryCompleteSourceAsync(exception).ConfigureAwait(false);
                await this.TryOnCompleteAsync(exception).ConfigureAwait(false);
                throw exception;
            }

            if (buffer.Length >= length)
            {
                var packet = buffer.Slice(0, length);
                if (!await this.ReadPacketAsync(packet).ConfigureAwait(false))
                {
                    readingCancelledOrCompleted = true;
                    break;
                }

                processedAnyPacket = true;
                buffer = buffer.Slice(buffer.GetPosition(length), buffer.End);
            }
            else
            {
                // read more
                break;
            }
        }

        if (processedAnyPacket && !readingCancelledOrCompleted
            && !await this.FlushBatchAsync().ConfigureAwait(false))
        {
            readingCancelledOrCompleted = true;
        }

        // Always release the active read before signaling completion. When stopping early inside
        // the loop, keep examined at buffer.Start so unexamined buffered bytes remain readable.
        var examined = readingCancelledOrCompleted ? buffer.Start : buffer.End;
        this.Source.AdvanceTo(buffer.Start, examined);

        if (result.IsCanceled || result.IsCompleted)
        {
            await this.TryOnCompleteAsync(null).ConfigureAwait(false);
        }

        return result.IsCanceled || result.IsCompleted || readingCancelledOrCompleted;
    }
}
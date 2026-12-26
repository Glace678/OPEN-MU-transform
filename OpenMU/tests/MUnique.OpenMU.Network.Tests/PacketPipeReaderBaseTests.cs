// <copyright file="PacketPipeReaderBaseTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Buffers;
using System.IO.Pipelines;
using System.Threading;

/// <summary>
/// Regression tests for <see cref="PacketPipeReaderBase"/> flush cancellation and buffer advancement.
/// </summary>
[TestFixture]
public class PacketPipeReaderBaseTests
{
    /// <summary>
    /// Verifies that <see cref="PacketPipeReaderBase.TryFlushWriterAsync"/> returns <see langword="false"/>
    /// when <see cref="PipeWriter.CancelPendingFlush"/> cancels a flush with buffered bytes.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task TryFlushWriterAsyncReturnsFalseWhenPendingFlushIsCanceledAsync()
    {
        var sourcePipe = new Pipe();
        var targetPipe = new Pipe();
        var reader = new TestPacketPipeReader(sourcePipe.Reader);

        targetPipe.Writer.Write(new byte[] { 0xC1, 0x03, 0x01 });
        targetPipe.Writer.CancelPendingFlush();

        var continued = await reader.InvokeTryFlushWriterAsync(targetPipe.Writer).ConfigureAwait(false);

        Assert.That(continued, Is.False);
    }

    /// <summary>
    /// Verifies that <see cref="PacketPipeReaderBase.TryFlushWriterAsync"/> does not bypass
    /// <see cref="PipeWriter.FlushAsync"/> when <see cref="PipeWriter.UnflushedBytes"/> is zero,
    /// and still observes <see cref="FlushResult.IsCanceled"/> and <see cref="FlushResult.IsCompleted"/>.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task TryFlushWriterAsyncObservesCanceledAndCompletedWhenUnflushedBytesIsZeroAsync()
    {
        var sourcePipe = new Pipe();
        var reader = new TestPacketPipeReader(sourcePipe.Reader);

        var canceledPipe = new Pipe();
        Assert.That(canceledPipe.Writer.UnflushedBytes, Is.EqualTo(0));
        canceledPipe.Writer.CancelPendingFlush();
        var canceledResult = await reader.InvokeTryFlushWriterAsync(canceledPipe.Writer).ConfigureAwait(false);
        Assert.That(canceledResult, Is.False);

        var completedPipe = new Pipe();
        await completedPipe.Reader.CompleteAsync().ConfigureAwait(false);
        Assert.That(completedPipe.Writer.UnflushedBytes, Is.EqualTo(0));
        var completedResult = await reader.InvokeTryFlushWriterAsync(completedPipe.Writer).ConfigureAwait(false);
        Assert.That(completedResult, Is.False);
    }

    /// <summary>
    /// Verifies that canceling a pending read advances the source <see cref="PipeReader"/>
    /// before invoking <see cref="PacketPipeReaderBase.OnCompleteAsync"/>.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task CancelPendingReadAdvancesSourceBeforeOnCompleteAsync()
    {
        var pipe = new Pipe();
        var events = new List<string>();
        var trackingReader = new TrackingPipeReader(pipe.Reader, events);
        var reader = new TestPacketPipeReader(trackingReader, events);

        var readTask = reader.StartAsync();
        pipe.Reader.CancelPendingRead();

        await readTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(reader.CompletedCount, Is.EqualTo(1));
        Assert.That(reader.CompletedException, Is.Null);
        Assert.That(trackingReader.AdvanceToCount, Is.EqualTo(1));
        Assert.That(events, Is.EqualTo(new[] { "AdvanceTo", "OnComplete" }));
        Assert.DoesNotThrow(() => pipe.Reader.TryRead(out _));
    }

    /// <summary>
    /// Verifies that a trailing partial frame at EOF delivers preceding complete packets,
    /// advances the source <see cref="PipeReader"/> before completion, and leaves no active read.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task TrailingPartialFrameAtEofAdvancesSourceBeforeOnCompleteAsync()
    {
        var pipe = new Pipe();
        var events = new List<string>();
        var trackingReader = new TrackingPipeReader(pipe.Reader, events);
        var reader = new TestPacketPipeReader(trackingReader, events);

        var validPacket = new byte[] { 0xC1, 0x04, 0x01, 0x02 };
        var partialPacket = new byte[] { 0xC1, 0x06, 0xAA, 0xBB };
        await pipe.Writer.WriteAsync(validPacket).ConfigureAwait(false);
        await pipe.Writer.WriteAsync(partialPacket).ConfigureAwait(false);
        await pipe.Writer.CompleteAsync().ConfigureAwait(false);

        await reader.StartAsync().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(reader.ReceivedPackets, Has.Count.EqualTo(1));
        Assert.That(reader.ReceivedPackets[0], Is.EqualTo(validPacket));
        Assert.That(reader.CompletedCount, Is.EqualTo(1));
        Assert.That(reader.CompletedException, Is.Null);
        Assert.That(trackingReader.AdvanceToCount, Is.EqualTo(1));
        Assert.That(events, Is.EqualTo(new[] { "AdvanceTo", "OnComplete" }));

        var hasRemaining = pipe.Reader.TryRead(out var remaining);
        Assert.That(hasRemaining, Is.True);
        Assert.That(remaining.Buffer.ToArray(), Is.EqualTo(partialPacket));
        pipe.Reader.AdvanceTo(remaining.Buffer.End);
    }

    /// <summary>
    /// Verifies that when <see cref="PacketPipeReaderBase.ReadPacketAsync"/> stops early
    /// (for example due to a canceled downstream flush), subsequent buffered packets are not processed,
    /// <see cref="PipeReader.AdvanceTo(SequencePosition, SequencePosition)"/> advances examined to
    /// <see cref="ReadOnlySequence{T}.Start"/> before completion, and remaining bytes stay readable.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task EarlyReaderStopPropagatesAndPreservesUnexaminedBufferAsync()
    {
        var pipe = new Pipe();
        var targetPipe = new Pipe();
        var events = new List<string>();
        var trackingReader = new TrackingPipeReader(pipe.Reader, events);
        var reader = new TestPacketPipeReader(trackingReader, events);

        reader.OnPacketAsync = async packet =>
        {
            targetPipe.Writer.Write(packet.ToArray());
            targetPipe.Writer.CancelPendingFlush();
            return await reader.InvokeTryFlushWriterAsync(targetPipe.Writer).ConfigureAwait(false);
        };

        var twoPackets = new byte[] { 0xC1, 0x03, 0x11, 0xC1, 0x03, 0x22 };
        await pipe.Writer.WriteAsync(twoPackets).ConfigureAwait(false);

        await reader.StartAsync().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(reader.ReceivedPackets, Has.Count.EqualTo(1));
        Assert.That(reader.ReceivedPackets[0], Is.EqualTo(new byte[] { 0xC1, 0x03, 0x11 }));
        Assert.That(reader.CompletedCount, Is.EqualTo(1));
        Assert.That(reader.CompletedException, Is.Null);
        Assert.That(trackingReader.AdvanceToCount, Is.EqualTo(1));
        Assert.That(trackingReader.LastConsumedEqualsExamined, Is.True);
        Assert.That(events, Is.EqualTo(new[] { "AdvanceTo", "OnComplete" }));

        var hasRemaining = pipe.Reader.TryRead(out var remaining);
        Assert.That(hasRemaining, Is.True);
        Assert.That(remaining.Buffer.ToArray(), Is.EqualTo(twoPackets));
        pipe.Reader.AdvanceTo(remaining.Buffer.End);
    }

    /// <summary>
    /// Verifies that an invalid packet header completes the source directly without calling
    /// <see cref="PipeReader.AdvanceTo(SequencePosition, SequencePosition)"/> afterward.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task InvalidPacketHeaderCompletesWithoutCallingAdvanceToAsync()
    {
        var pipe = new Pipe();
        var events = new List<string>();
        var trackingReader = new TrackingPipeReader(pipe.Reader, events);
        var reader = new TestPacketPipeReader(trackingReader, events);

        await pipe.Writer.WriteAsync(new byte[] { 0xDE, 0xAD, 0xBE, 0xEF }).ConfigureAwait(false);

        await reader.StartAsync().WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(reader.CompletedCount, Is.EqualTo(1));
        Assert.That(reader.CompletedException, Is.TypeOf<InvalidPacketHeaderException>());
        Assert.That(trackingReader.AdvanceToCount, Is.EqualTo(0));
        Assert.That(events, Is.EqualTo(new[] { "Complete", "OnComplete" }));
    }

    private sealed class TestPacketPipeReader : PacketPipeReaderBase
    {
        private readonly List<string>? _events;

        public TestPacketPipeReader(PipeReader source, List<string>? events = null)
        {
            this.Source = source;
            this._events = events;
        }

        public Func<ReadOnlySequence<byte>, ValueTask<bool>>? OnPacketAsync { get; set; }

        public List<byte[]> ReceivedPackets { get; } = new();

        public int CompletedCount { get; private set; }

        public Exception? CompletedException { get; private set; }

        public Task StartAsync() => this.ReadSourceAsync();

        public ValueTask<bool> InvokeTryFlushWriterAsync(PipeWriter pipeWriter) => this.TryFlushWriterAsync(pipeWriter);

        protected override async ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet)
        {
            this.ReceivedPackets.Add(packet.ToArray());
            if (this.OnPacketAsync is not null)
            {
                return await this.OnPacketAsync(packet).ConfigureAwait(false);
            }

            return true;
        }

        protected override ValueTask OnCompleteAsync(Exception? exception)
        {
            this.CompletedCount++;
            this.CompletedException = exception;
            this._events?.Add("OnComplete");
            return ValueTask.CompletedTask;
        }
    }

    private sealed class TrackingPipeReader : PipeReader
    {
        private readonly PipeReader _inner;
        private readonly List<string> _events;

        public TrackingPipeReader(PipeReader inner, List<string> events)
        {
            this._inner = inner;
            this._events = events;
        }

        public int AdvanceToCount { get; private set; }

        public bool LastConsumedEqualsExamined { get; private set; }

        public override void AdvanceTo(SequencePosition consumed)
        {
            this.AdvanceToCount++;
            this.LastConsumedEqualsExamined = true;
            this._events.Add("AdvanceTo");
            this._inner.AdvanceTo(consumed);
        }

        public override void AdvanceTo(SequencePosition consumed, SequencePosition examined)
        {
            this.AdvanceToCount++;
            this.LastConsumedEqualsExamined = consumed.Equals(examined);
            this._events.Add("AdvanceTo");
            this._inner.AdvanceTo(consumed, examined);
        }

        public override void CancelPendingRead() => this._inner.CancelPendingRead();

        public override void Complete(Exception? exception = null)
        {
            this._events.Add("Complete");
            this._inner.Complete(exception);
        }

        public override ValueTask CompleteAsync(Exception? exception = null)
        {
            this._events.Add("Complete");
            return this._inner.CompleteAsync(exception);
        }

        public override ValueTask<ReadResult> ReadAsync(CancellationToken cancellationToken = default)
            => this._inner.ReadAsync(cancellationToken);

        public override bool TryRead(out ReadResult result) => this._inner.TryRead(out result);
    }
}

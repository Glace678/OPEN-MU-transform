// <copyright file="ExtendedPipeWriterTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Buffers;
using System.Diagnostics.Metrics;
using System.IO.Pipelines;
using System.Threading;

/// <summary>
/// Unit tests for <see cref="ExtendedPipeWriter"/> covering bounded span clearing,
/// capture integrity, and backpressure isolation.
/// </summary>
[TestFixture]
public class ExtendedPipeWriterTests
{
    private static readonly Meter TestMeter = new("MUnique.OpenMU.Network.Tests.ExtendedPipeWriter");
    private static readonly Counter<long> TestWriteCounter = TestMeter.CreateCounter<long>("bytes_written");

    /// <summary>
    /// Verifies that <see cref="ExtendedPipeWriter.GetSpan(int)"/> clears only <c>sizeHint</c> bytes
    /// when <c>sizeHint</c> is positive, leaving the remainder of the segment untouched.
    /// </summary>
    /// <param name="withCapture">Whether a capture writer is attached.</param>
    [TestCase(false)]
    [TestCase(true)]
    public void GetSpanClearsOnlySizeHintBytesWhenPositive(bool withCapture)
    {
        var backing = new byte[4096];
        backing.AsSpan().Fill(0xAB);
        var target = new FixedBufferPipeWriter(backing);
        var writer = new ExtendedPipeWriter(target, TestWriteCounter);
        if (withCapture)
        {
            var capturePipe = new Pipe();
            writer.PendingCaptureWriter = capturePipe.Writer;
        }

        const int sizeHint = 12;
        var span = writer.GetSpan(sizeHint);

        Assert.That(span.Length, Is.EqualTo(backing.Length));
        for (int i = 0; i < sizeHint; i++)
        {
            Assert.That(span[i], Is.EqualTo(0), $"Byte {i} within sizeHint should be zeroed.");
        }

        for (int i = sizeHint; i < span.Length; i++)
        {
            Assert.That(span[i], Is.EqualTo(0xAB), $"Byte {i} beyond sizeHint should remain untouched.");
        }
    }

    /// <summary>
    /// Verifies that <see cref="ExtendedPipeWriter.GetSpan(int)"/> falls back to clearing
    /// the entire segment when <c>sizeHint</c> is zero.
    /// </summary>
    /// <param name="withCapture">Whether a capture writer is attached.</param>
    [TestCase(false)]
    [TestCase(true)]
    public void GetSpanWithZeroSizeHintClearsFullSegment(bool withCapture)
    {
        var backing = new byte[256];
        backing.AsSpan().Fill(0xCD);
        var target = new FixedBufferPipeWriter(backing);
        var writer = new ExtendedPipeWriter(target, TestWriteCounter);
        if (withCapture)
        {
            var capturePipe = new Pipe();
            writer.PendingCaptureWriter = capturePipe.Writer;
        }

        var span = writer.GetSpan(0);

        for (int i = 0; i < span.Length; i++)
        {
            Assert.That(span[i], Is.EqualTo(0), $"Byte {i} should be zeroed when sizeHint is 0.");
        }
    }

    /// <summary>
    /// Verifies that packets written via <see cref="ExtendedPipeWriter.GetSpan(int)"/> are delivered
    /// identically to both the target pipe and the capture pipe.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task CaptureReceivesIdenticalBytesWithBoundedClearAsync()
    {
        var targetPipe = new Pipe();
        var capturePipe = new Pipe();
        var writer = new ExtendedPipeWriter(targetPipe.Writer, TestWriteCounter)
        {
            PendingCaptureWriter = capturePipe.Writer,
        };

        var packet = new byte[] { 0xC1, 0x0C, 0x11, 0x00, 0x01, 0x02, 0x00, 0x00, 0x05, 0x06, 0x00, 0x08 };
        var span = writer.GetSpan(packet.Length);
        packet.CopyTo(span);
        writer.Advance(packet.Length);
        await writer.FlushAsync().ConfigureAwait(false);

        var targetRead = await targetPipe.Reader.ReadAsync().ConfigureAwait(false);
        var captureRead = await capturePipe.Reader.ReadAsync().ConfigureAwait(false);

        Assert.That(targetRead.Buffer.ToArray(), Is.EqualTo(packet));
        Assert.That(captureRead.Buffer.ToArray(), Is.EqualTo(packet));
    }

    /// <summary>
    /// Verifies that a full capture pipe under backpressure does not stall
    /// <see cref="ExtendedPipeWriter.FlushAsync(CancellationToken)"/> to the target pipe.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task FullCapturePipeDoesNotStallTargetFlushAsync()
    {
        var targetPipe = new Pipe(new PipeOptions(pauseWriterThreshold: 0, resumeWriterThreshold: 0));
        var capturePipe = new Pipe(new PipeOptions(pauseWriterThreshold: 16, resumeWriterThreshold: 8));
        var writer = new ExtendedPipeWriter(targetPipe.Writer, TestWriteCounter)
        {
            PendingCaptureWriter = capturePipe.Writer,
        };

        var packet = new byte[32];
        packet.AsSpan().Fill(0x5A);

        for (int i = 0; i < 3; i++)
        {
            var span = writer.GetSpan(packet.Length);
            packet.CopyTo(span);
            writer.Advance(packet.Length);

            var flushTask = writer.FlushAsync().AsTask();
            var completed = await Task.WhenAny(flushTask, Task.Delay(TimeSpan.FromSeconds(2))).ConfigureAwait(false);
            Assert.That(completed, Is.SameAs(flushTask), $"Flush {i} stalled on a full capture pipe.");
            await flushTask.ConfigureAwait(false);
        }

        var targetRead = await targetPipe.Reader.ReadAsync().ConfigureAwait(false);
        Assert.That(targetRead.Buffer.Length, Is.EqualTo(96));
    }

    /// <summary>
    /// Verifies that even if a capture writer ignores <see cref="PipeWriter.CancelPendingFlush"/>
    /// and keeps its flush task incomplete, the target flush still completes immediately.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task UnresponsiveCaptureFlushDoesNotStallTargetFlushAsync()
    {
        var targetPipe = new Pipe(new PipeOptions(pauseWriterThreshold: 0, resumeWriterThreshold: 0));
        var stalledCapture = new StalledFlushPipeWriter();
        var writer = new ExtendedPipeWriter(targetPipe.Writer, TestWriteCounter)
        {
            PendingCaptureWriter = stalledCapture,
        };

        var packet = new byte[] { 0xC1, 0x04, 0xF1, 0x00 };
        packet.CopyTo(writer.GetSpan(packet.Length));
        writer.Advance(packet.Length);

        var flushTask = writer.FlushAsync().AsTask();
        var completed = await Task.WhenAny(flushTask, Task.Delay(TimeSpan.FromSeconds(2))).ConfigureAwait(false);

        Assert.That(completed, Is.SameAs(flushTask), "Target flush stalled on unresponsive capture writer.");
        Assert.That(stalledCapture.CancelPendingFlushCalled, Is.True);
        await flushTask.ConfigureAwait(false);

        var targetRead = await targetPipe.Reader.ReadAsync().ConfigureAwait(false);
        Assert.That(targetRead.Buffer.ToArray(), Is.EqualTo(packet));
    }

    private sealed class FixedBufferPipeWriter : PipeWriter
    {
        private readonly byte[] _buffer;

        public FixedBufferPipeWriter(byte[] buffer)
        {
            this._buffer = buffer;
        }

        public override bool CanGetUnflushedBytes => true;

        public override long UnflushedBytes => 0;

        public override void Advance(int bytes)
        {
        }

        public override void CancelPendingFlush()
        {
        }

        public override void Complete(Exception? exception = null)
        {
        }

        public override ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
        {
            return ValueTask.FromResult(new FlushResult(false, false));
        }

        public override Memory<byte> GetMemory(int sizeHint = 0)
        {
            return this._buffer.AsMemory();
        }

        public override Span<byte> GetSpan(int sizeHint = 0)
        {
            return this._buffer.AsSpan();
        }
    }

    private sealed class StalledFlushPipeWriter : PipeWriter
    {
        private readonly byte[] _buffer = new byte[256];
        private readonly TaskCompletionSource<FlushResult> _neverCompletes = new();

        public bool CancelPendingFlushCalled { get; private set; }

        public override void Advance(int bytes)
        {
        }

        public override void CancelPendingFlush()
        {
            this.CancelPendingFlushCalled = true;
        }

        public override void Complete(Exception? exception = null)
        {
        }

        public override ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
        {
            return new ValueTask<FlushResult>(this._neverCompletes.Task);
        }

        public override Memory<byte> GetMemory(int sizeHint = 0)
        {
            return this._buffer.AsMemory();
        }

        public override Span<byte> GetSpan(int sizeHint = 0)
        {
            return this._buffer.AsSpan();
        }
    }
}

// <copyright file="CryptoPipelineBatchFlushTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Buffers;
using System.IO.Pipelines;
using System.Threading;
using MUnique.OpenMU.Network.SimpleModulus;
using MUnique.OpenMU.Network.Xor;

/// <summary>
/// Tests for per-batch flushing and mid-batch backpressure across crypto pipeline stages.
/// </summary>
[TestFixture]
public class CryptoPipelineBatchFlushTests
{
    /// <summary>
    /// Verifies that single-packet writes flush immediately without waiting for a second packet
    /// across all four crypto pipeline stages (C1 and C3).
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task SinglePacketFlushesImmediatelyThroughFullClientToServerPipelineAsync()
    {
        var transport = new Pipe();
        var smEncryptor = new PipelinedSimpleModulusEncryptor(
            transport.Writer,
            PipelinedSimpleModulusEncryptor.DefaultClientKey);
        var xorEncryptor = new PipelinedXor32Encryptor(smEncryptor.Writer);
        var smDecryptor = new PipelinedSimpleModulusDecryptor(
            transport.Reader,
            PipelinedSimpleModulusDecryptor.DefaultServerKey);
        var xorDecryptor = new PipelinedXor32Decryptor(smDecryptor.Reader);

        var c1Packet = CreateC1Packet(16, 0x11);
        var c3Packet = CreateC3Packet(18, 0x22);

        xorEncryptor.Writer.Write(c1Packet);
        await xorEncryptor.Writer.FlushAsync().ConfigureAwait(false);
        var firstReceived = await ReadExactPacketsAsync(xorDecryptor.Reader, 1)
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);
        Assert.That(firstReceived, Is.EqualTo(new[] { c1Packet }));

        xorEncryptor.Writer.Write(c3Packet);
        await xorEncryptor.Writer.FlushAsync().ConfigureAwait(false);
        var secondReceived = await ReadExactPacketsAsync(xorDecryptor.Reader, 1)
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);
        Assert.That(secondReceived, Is.EqualTo(new[] { c3Packet }));

        await xorEncryptor.Writer.CompleteAsync().ConfigureAwait(false);
        await xorDecryptor.Reader.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that a coalesced burst below the mid-batch watermark flushes the downstream
    /// writer only once per read batch for <see cref="PipelinedXor32Encryptor"/>.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task Xor32EncryptorCoalescedBurstFlushesOncePerBatchAsync()
    {
        var downstream = new Pipe();
        var countingWriter = new CountingPipeWriter(downstream.Writer);
        var encryptor = new PipelinedXor32Encryptor(countingWriter);
        var decryptor = new PipelinedXor32Decryptor(downstream.Reader);

        var expected = CreateMixedBurst(16);
        encryptor.Writer.Write(ConcatPackets(expected));
        await encryptor.Writer.FlushAsync().ConfigureAwait(false);

        var received = await ReadExactPacketsAsync(decryptor.Reader, expected.Length)
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);

        Assert.That(received, Is.EqualTo(expected));
        Assert.That(countingWriter.FlushCount, Is.EqualTo(1));

        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);
        await decryptor.Reader.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that a coalesced burst below the mid-batch watermark flushes the downstream
    /// writer only once per read batch for <see cref="PipelinedSimpleModulusEncryptor"/>.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task SimpleModulusEncryptorCoalescedBurstFlushesOncePerBatchAsync()
    {
        var downstream = new Pipe();
        var countingWriter = new CountingPipeWriter(downstream.Writer);
        var encryptor = new PipelinedSimpleModulusEncryptor(
            countingWriter,
            PipelinedSimpleModulusEncryptor.DefaultClientKey);
        var decryptor = new PipelinedSimpleModulusDecryptor(
            downstream.Reader,
            PipelinedSimpleModulusDecryptor.DefaultServerKey);

        var expected = CreateMixedBurst(16);
        encryptor.Writer.Write(ConcatPackets(expected));
        await encryptor.Writer.FlushAsync().ConfigureAwait(false);

        var received = await ReadExactPacketsAsync(decryptor.Reader, expected.Length)
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);

        Assert.That(received, Is.EqualTo(expected));
        Assert.That(countingWriter.FlushCount, Is.EqualTo(1));

        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);
        await decryptor.Reader.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies exact wire output and ordering across fragmented, single, and coalesced C1/C2/C3/C4
    /// packets flowing through all four crypto stages.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task FragmentedAndCoalescedMixedStreamPreservesExactWireOutputAsync()
    {
        var transport = new Pipe();
        var smEncryptor = new PipelinedSimpleModulusEncryptor(
            transport.Writer,
            PipelinedSimpleModulusEncryptor.DefaultClientKey);
        var xorEncryptor = new PipelinedXor32Encryptor(smEncryptor.Writer);
        var smDecryptor = new PipelinedSimpleModulusDecryptor(
            transport.Reader,
            PipelinedSimpleModulusDecryptor.DefaultServerKey);
        var xorDecryptor = new PipelinedXor32Decryptor(smDecryptor.Reader);

        byte[][] expected =
        [
            CreateC1Packet(12, 1),
            CreateC2Packet(300, 2),
            CreateC3Packet(25, 3),
            CreateC4Packet(280, 4),
            CreateC1Packet(8, 5),
            CreateC3Packet(14, 6),
        ];

        var wireStream = ConcatPackets(expected);
        int[] chunkSizes = [1, 5, 19, 137, 200, 50, wireStream.Length];
        int offset = 0;
        foreach (var size in chunkSizes)
        {
            int take = Math.Min(size, wireStream.Length - offset);
            if (take <= 0)
            {
                break;
            }

            xorEncryptor.Writer.Write(wireStream.AsSpan(offset, take));
            await xorEncryptor.Writer.FlushAsync().ConfigureAwait(false);
            offset += take;
        }

        var received = await ReadExactPacketsAsync(xorDecryptor.Reader, expected.Length)
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);

        Assert.That(received, Is.EqualTo(expected));

        await xorEncryptor.Writer.CompleteAsync().ConfigureAwait(false);
        await xorDecryptor.Reader.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that a large coalesced batch exceeding the mid-batch watermark triggers mid-batch
    /// flushes and honors bounded downstream pipe backpressure in <see cref="PipelinedXor32Encryptor"/>.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task Xor32EncryptorHonorsBoundedPipeBackpressureMidBatchAsync()
    {
        var downstream = new Pipe(new PipeOptions(
            pauseWriterThreshold: 4 * 1024,
            resumeWriterThreshold: 2 * 1024,
            useSynchronizationContext: false));
        var countingWriter = new CountingPipeWriter(downstream.Writer);
        var encryptor = new PipelinedXor32Encryptor(countingWriter);

        var packets = CreateLargeBurst(packetCount: 160, packetSize: 320);
        encryptor.Writer.Write(ConcatPackets(packets));
        await encryptor.Writer.FlushAsync().ConfigureAwait(false);

        await countingWriter.FirstFlushTriggered.Task
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);
        Assert.That(countingWriter.FlushCount, Is.GreaterThanOrEqualTo(1));

        var decryptor = new PipelinedXor32Decryptor(downstream.Reader);
        var received = await ReadExactPacketsAsync(decryptor.Reader, packets.Length)
            .WaitAsync(TimeSpan.FromSeconds(5))
            .ConfigureAwait(false);

        Assert.That(received, Is.EqualTo(packets));
        Assert.That(countingWriter.FlushCount, Is.GreaterThan(1));
        Assert.That(countingWriter.FlushCount, Is.LessThan(packets.Length / 4));

        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);
        await decryptor.Reader.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that a large coalesced batch exceeding the mid-batch watermark triggers mid-batch
    /// flushes and honors bounded downstream pipe backpressure in <see cref="PipelinedSimpleModulusEncryptor"/>.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task SimpleModulusEncryptorHonorsBoundedPipeBackpressureMidBatchAsync()
    {
        var downstream = new Pipe(new PipeOptions(
            pauseWriterThreshold: 4 * 1024,
            resumeWriterThreshold: 2 * 1024,
            useSynchronizationContext: false));
        var countingWriter = new CountingPipeWriter(downstream.Writer);
        var encryptor = new PipelinedSimpleModulusEncryptor(
            countingWriter,
            PipelinedSimpleModulusEncryptor.DefaultClientKey);

        var packets = CreateLargeBurst(packetCount: 140, packetSize: 320);
        encryptor.Writer.Write(ConcatPackets(packets));
        await encryptor.Writer.FlushAsync().ConfigureAwait(false);

        await countingWriter.FirstFlushTriggered.Task
            .WaitAsync(TimeSpan.FromSeconds(3))
            .ConfigureAwait(false);
        Assert.That(countingWriter.FlushCount, Is.GreaterThanOrEqualTo(1));

        var decryptor = new PipelinedSimpleModulusDecryptor(
            downstream.Reader,
            PipelinedSimpleModulusDecryptor.DefaultServerKey);
        var received = await ReadExactPacketsAsync(decryptor.Reader, packets.Length)
            .WaitAsync(TimeSpan.FromSeconds(5))
            .ConfigureAwait(false);

        Assert.That(received, Is.EqualTo(packets));
        Assert.That(countingWriter.FlushCount, Is.GreaterThan(1));
        Assert.That(countingWriter.FlushCount, Is.LessThan(packets.Length / 4));

        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);
        await decryptor.Reader.CompleteAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that <see cref="PacketPipeReaderBase.FlushBatchAsync"/> is skipped when no complete
    /// packet was read, called once per coalesced batch, and skipped when reading stops early.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task PacketPipeReaderBaseCallsFlushBatchOnlyWhenPacketsProcessedAsync()
    {
        var pipe = new Pipe();
        var reader = new RecordingPacketPipeReader(pipe.Reader);
        var runTask = reader.StartAsync();

        // Incomplete packet only: must not invoke FlushBatchAsync.
        pipe.Writer.Write(new byte[] { 0xC1, 0x05, 0x01 });
        await pipe.Writer.FlushAsync().ConfigureAwait(false);
        await Task.Delay(30).ConfigureAwait(false);
        Assert.That(reader.PacketCount, Is.EqualTo(0));
        Assert.That(reader.FlushBatchCount, Is.EqualTo(0));

        // Finish first packet + coalesce 2 more packets in the same read: 1 FlushBatchAsync call.
        pipe.Writer.Write(new byte[] { 0x02, 0x03, 0xC1, 0x03, 0x0A, 0xC1, 0x03, 0x0B });
        await pipe.Writer.FlushAsync().ConfigureAwait(false);
        await reader.WaitForFlushCountAsync(1).WaitAsync(TimeSpan.FromSeconds(3)).ConfigureAwait(false);
        Assert.That(reader.PacketCount, Is.EqualTo(3));
        Assert.That(reader.FlushBatchCount, Is.EqualTo(1));

        // Return false from ReadPacketAsync on next packet: must stop without calling FlushBatchAsync.
        reader.StopOnNextPacket = true;
        pipe.Writer.Write(new byte[] { 0xC1, 0x03, 0x0C });
        await pipe.Writer.FlushAsync().ConfigureAwait(false);
        await runTask.WaitAsync(TimeSpan.FromSeconds(3)).ConfigureAwait(false);
        Assert.That(reader.FlushBatchCount, Is.EqualTo(1));
    }

    private static byte[] CreateC1Packet(int length, byte seed)
    {
        var data = new byte[length];
        data[0] = 0xC1;
        data[1] = (byte)length;
        data[2] = 0x10;
        FillPayload(data, 3, seed);
        return data;
    }

    private static byte[] CreateC2Packet(int length, byte seed)
    {
        var data = new byte[length];
        data[0] = 0xC2;
        data[1] = (byte)(length >> 8);
        data[2] = (byte)(length & 0xFF);
        data[3] = 0x20;
        FillPayload(data, 4, seed);
        return data;
    }

    private static byte[] CreateC3Packet(int length, byte seed)
    {
        var data = new byte[length];
        data[0] = 0xC3;
        data[1] = (byte)length;
        data[2] = 0xF1;
        FillPayload(data, 3, seed);
        return data;
    }

    private static byte[] CreateC4Packet(int length, byte seed)
    {
        var data = new byte[length];
        data[0] = 0xC4;
        data[1] = (byte)(length >> 8);
        data[2] = (byte)(length & 0xFF);
        data[3] = 0xF3;
        FillPayload(data, 4, seed);
        return data;
    }

    private static void FillPayload(byte[] data, int startIndex, byte seed)
    {
        for (int i = startIndex; i < data.Length; i++)
        {
            data[i] = (byte)((seed + (i * 29)) & 0xFF);
        }
    }

    private static byte[][] CreateMixedBurst(int count)
    {
        var packets = new byte[count][];
        for (int i = 0; i < count; i++)
        {
            packets[i] = (i % 2 == 0) ? CreateC1Packet(24, (byte)i) : CreateC3Packet(24, (byte)i);
        }

        return packets;
    }

    private static byte[][] CreateLargeBurst(int packetCount, int packetSize)
    {
        var packets = new byte[packetCount][];
        for (int i = 0; i < packetCount; i++)
        {
            packets[i] = (i % 2 == 0)
                ? CreateC2Packet(packetSize, (byte)i)
                : CreateC4Packet(packetSize, (byte)i);
        }

        return packets;
    }

    private static byte[] ConcatPackets(byte[][] packets)
    {
        var totalLength = 0;
        foreach (var packet in packets)
        {
            totalLength += packet.Length;
        }

        var buffer = new byte[totalLength];
        int offset = 0;
        foreach (var packet in packets)
        {
            Buffer.BlockCopy(packet, 0, buffer, offset, packet.Length);
            offset += packet.Length;
        }

        return buffer;
    }

    private static async Task<List<byte[]>> ReadExactPacketsAsync(PipeReader reader, int expectedPackets)
    {
        var received = new List<byte[]>(expectedPackets);
        var headerBuffer = new byte[3];
        while (received.Count < expectedPackets)
        {
            var result = await reader.ReadAsync().ConfigureAwait(false);
            var buffer = result.Buffer;
            while (buffer.Length >= 2)
            {
                int available = (int)Math.Min(buffer.Length, 3);
                buffer.Slice(0, available).CopyTo(headerBuffer);
                int headerSize = ArrayExtensions.GetPacketHeaderSize(headerBuffer[0]);
                if (available < headerSize)
                {
                    break;
                }

                int length = headerSize == 2
                    ? headerBuffer[1]
                    : (headerBuffer[1] << 8) | headerBuffer[2];
                if (buffer.Length < length)
                {
                    break;
                }

                received.Add(buffer.Slice(0, length).ToArray());
                buffer = buffer.Slice(length);
            }

            reader.AdvanceTo(buffer.Start, buffer.End);
            if (result.IsCompleted)
            {
                break;
            }
        }

        return received;
    }

    private sealed class CountingPipeWriter : PipeWriter
    {
        private readonly PipeWriter _inner;
        private int _flushCount;

        public CountingPipeWriter(PipeWriter inner)
        {
            this._inner = inner;
        }

        public int FlushCount => Volatile.Read(ref this._flushCount);

        public TaskCompletionSource FirstFlushTriggered { get; } =
            new(TaskCreationOptions.RunContinuationsAsynchronously);

        public override bool CanGetUnflushedBytes => this._inner.CanGetUnflushedBytes;

        public override long UnflushedBytes => this._inner.UnflushedBytes;

        public override void Advance(int bytes) => this._inner.Advance(bytes);

        public override void CancelPendingFlush() => this._inner.CancelPendingFlush();

        public override void Complete(Exception? exception = null) => this._inner.Complete(exception);

        public override ValueTask CompleteAsync(Exception? exception = null) =>
            this._inner.CompleteAsync(exception);

        public override ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
        {
            Interlocked.Increment(ref this._flushCount);
            this.FirstFlushTriggered.TrySetResult();
            return this._inner.FlushAsync(cancellationToken);
        }

        public override Memory<byte> GetMemory(int sizeHint = 0) => this._inner.GetMemory(sizeHint);

        public override Span<byte> GetSpan(int sizeHint = 0) => this._inner.GetSpan(sizeHint);
    }

    private sealed class RecordingPacketPipeReader : PacketPipeReaderBase
    {
        private int _packetCount;
        private int _flushBatchCount;
        private TaskCompletionSource? _flushSignal;

        public RecordingPacketPipeReader(PipeReader source)
        {
            this.Source = source;
        }

        public int PacketCount => Volatile.Read(ref this._packetCount);

        public int FlushBatchCount => Volatile.Read(ref this._flushBatchCount);

        public bool StopOnNextPacket { get; set; }

        public Task StartAsync() => this.ReadSourceAsync();

        public Task WaitForFlushCountAsync(int targetCount)
        {
            if (this.FlushBatchCount >= targetCount)
            {
                return Task.CompletedTask;
            }

            var tcs = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            this._flushSignal = tcs;
            return this.FlushBatchCount >= targetCount ? Task.CompletedTask : tcs.Task;
        }

        protected override ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet)
        {
            if (this.StopOnNextPacket)
            {
                return ValueTask.FromResult(false);
            }

            Interlocked.Increment(ref this._packetCount);
            return ValueTask.FromResult(true);
        }

        protected override ValueTask<bool> FlushBatchAsync()
        {
            Interlocked.Increment(ref this._flushBatchCount);
            this._flushSignal?.TrySetResult();
            return ValueTask.FromResult(true);
        }

        protected override ValueTask OnCompleteAsync(Exception? exception) => ValueTask.CompletedTask;
    }
}

// <copyright file="SimpleModulusHeaderTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Buffers;
using System.IO.Pipelines;
using MUnique.OpenMU.Network.SimpleModulus;

/// <summary>
/// Regression tests for 2-byte 0xC1, 3-byte 0xC2, fragmented, and malformed headers
/// in <see cref="PipelinedSimpleModulusEncryptor"/> and <see cref="PipelinedSimpleModulusDecryptor"/>.
/// </summary>
[TestFixture]
public class SimpleModulusHeaderTests
{
    private static readonly TimeSpan ReadTimeout = TimeSpan.FromSeconds(3);

    /// <summary>
    /// Verifies that 2-byte 0xC1 and 3-byte 0xC2 pass-through frames succeed in the encryptor.
    /// </summary>
    /// <param name="packet">The raw pass-through packet bytes.</param>
    /// <returns>The task.</returns>
    [TestCase(new byte[] { 0xC1, 0x02 })]
    [TestCase(new byte[] { 0xC2, 0x00, 0x03 })]
    public async Task EncryptorPassesThroughMinimalControlFramesAsync(byte[] packet)
    {
        var outputPipe = new Pipe();
        var encryptor = new PipelinedSimpleModulusEncryptor(outputPipe.Writer);

        encryptor.Writer.Write(packet);
        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);

        var actual = await ReadAllBytesAsync(outputPipe.Reader).ConfigureAwait(false);
        Assert.That(actual, Is.EqualTo(packet));
    }

    /// <summary>
    /// Verifies that 2-byte 0xC1 and 3-byte 0xC2 pass-through frames succeed in the decryptor.
    /// </summary>
    /// <param name="packet">The raw pass-through packet bytes.</param>
    /// <returns>The task.</returns>
    [TestCase(new byte[] { 0xC1, 0x02 })]
    [TestCase(new byte[] { 0xC2, 0x00, 0x03 })]
    public async Task DecryptorPassesThroughMinimalControlFramesAsync(byte[] packet)
    {
        var inputPipe = new Pipe();
        var decryptor = new PipelinedSimpleModulusDecryptor(inputPipe.Reader);

        inputPipe.Writer.Write(packet);
        await inputPipe.Writer.CompleteAsync().ConfigureAwait(false);

        var actual = await ReadAllBytesAsync(decryptor.Reader).ConfigureAwait(false);
        Assert.That(actual, Is.EqualTo(packet));
    }

    /// <summary>
    /// Verifies that 2-byte 0xC1 and 3-byte 0xC2 frames pass through a full encryptor-to-decryptor cycle.
    /// </summary>
    /// <param name="packet">The raw pass-through packet bytes.</param>
    /// <returns>The task.</returns>
    [TestCase(new byte[] { 0xC1, 0x02 })]
    [TestCase(new byte[] { 0xC2, 0x00, 0x03 })]
    public async Task EncryptDecryptCyclePassesThroughMinimalControlFramesAsync(byte[] packet)
    {
        var wirePipe = new Pipe();
        var encryptor = new PipelinedSimpleModulusEncryptor(wirePipe.Writer);
        var decryptor = new PipelinedSimpleModulusDecryptor(
            wirePipe.Reader,
            PipelinedSimpleModulusDecryptor.DefaultClientKey);

        encryptor.Writer.Write(packet);
        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);

        var actual = await ReadAllBytesAsync(decryptor.Reader).ConfigureAwait(false);
        Assert.That(actual, Is.EqualTo(packet));
    }

    /// <summary>
    /// Verifies that 1-byte fragmented mixed-width frames (including trailing 2-byte 0xC1)
    /// pass through the encryptor cleanly without stale header bytes leaking.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task EncryptorHandlesFragmentedOneByteChunksAsync()
    {
        byte[] streamBytes = [0xC2, 0x00, 0x05, 0xAA, 0xBB, 0xC1, 0x02, 0xC2, 0x00, 0x03, 0xC1, 0x02];
        var outputPipe = new Pipe();
        var encryptor = new PipelinedSimpleModulusEncryptor(outputPipe.Writer);

        foreach (var singleByte in streamBytes)
        {
            await encryptor.Writer.WriteAsync(new[] { singleByte }).ConfigureAwait(false);
        }

        await encryptor.Writer.CompleteAsync().ConfigureAwait(false);

        var actual = await ReadAllBytesAsync(outputPipe.Reader).ConfigureAwait(false);
        Assert.That(actual, Is.EqualTo(streamBytes));
    }

    /// <summary>
    /// Verifies that 1-byte fragmented mixed-width frames (including trailing 2-byte 0xC1)
    /// pass through the decryptor cleanly without stale header bytes leaking.
    /// </summary>
    /// <returns>The task.</returns>
    [Test]
    public async Task DecryptorHandlesFragmentedOneByteChunksAsync()
    {
        byte[] streamBytes = [0xC2, 0x00, 0x05, 0xAA, 0xBB, 0xC1, 0x02, 0xC2, 0x00, 0x03, 0xC1, 0x02];
        var inputPipe = new Pipe();
        var decryptor = new PipelinedSimpleModulusDecryptor(inputPipe.Reader);

        foreach (var singleByte in streamBytes)
        {
            await inputPipe.Writer.WriteAsync(new[] { singleByte }).ConfigureAwait(false);
        }

        await inputPipe.Writer.CompleteAsync().ConfigureAwait(false);

        var actual = await ReadAllBytesAsync(decryptor.Reader).ConfigureAwait(false);
        Assert.That(actual, Is.EqualTo(streamBytes));
    }

    /// <summary>
    /// Verifies that the decryptor rejects truncated or non-block-aligned 0xC3/0xC4 packets on the pipe.
    /// </summary>
    /// <param name="packet">The malformed encrypted packet bytes.</param>
    [TestCase(new byte[] { 0xC3, 0x02 })]
    [TestCase(new byte[] { 0xC3, 0x05, 0x01, 0x02, 0x03 })]
    [TestCase(new byte[] { 0xC4, 0x00, 0x03 })]
    [TestCase(new byte[] { 0xC4, 0x00, 0x06, 0x01, 0x02, 0x03 })]
    public void DecryptorRejectsTruncatedEncryptedPacketsFromPipe(byte[] packet)
    {
        var inputPipe = new Pipe();
        var decryptor = new PipelinedSimpleModulusDecryptor(inputPipe.Reader);

        Assert.ThrowsAsync<ArgumentException>(async () =>
        {
            await inputPipe.Writer.WriteAsync(packet).ConfigureAwait(false);
            await inputPipe.Writer.CompleteAsync().ConfigureAwait(false);
            await ReadAllBytesAsync(decryptor.Reader).ConfigureAwait(false);
        });
    }

    /// <summary>
    /// Verifies that both codecs reject invalid headers and declared lengths shorter than header size on the pipe.
    /// </summary>
    /// <param name="packet">The malformed packet bytes.</param>
    [TestCase(new byte[] { 0x00, 0x02 })]
    [TestCase(new byte[] { 0xFF, 0x03, 0x00 })]
    [TestCase(new byte[] { 0xC3, 0x01 })]
    [TestCase(new byte[] { 0xC4, 0x00, 0x02 })]
    public void BothCodecsRejectInvalidOrShortHeaderLengthFromPipe(byte[] packet)
    {
        var encryptOutputPipe = new Pipe();
        var encryptor = new PipelinedSimpleModulusEncryptor(encryptOutputPipe.Writer);

        Assert.ThrowsAsync<InvalidPacketHeaderException>(async () =>
        {
            await encryptor.Writer.WriteAsync(packet).ConfigureAwait(false);
            await encryptor.Writer.CompleteAsync().ConfigureAwait(false);
            await ReadAllBytesAsync(encryptOutputPipe.Reader).ConfigureAwait(false);
        });

        var decryptInputPipe = new Pipe();
        var decryptor = new PipelinedSimpleModulusDecryptor(decryptInputPipe.Reader);

        Assert.ThrowsAsync<InvalidPacketHeaderException>(async () =>
        {
            await decryptInputPipe.Writer.WriteAsync(packet).ConfigureAwait(false);
            await decryptInputPipe.Writer.CompleteAsync().ConfigureAwait(false);
            await ReadAllBytesAsync(decryptor.Reader).ConfigureAwait(false);
        });
    }

    /// <summary>
    /// Verifies that direct <c>ReadPacketAsync</c> calls on both codecs reject 0/1-byte frames,
    /// invalid header types, and truncated 0xC3/0xC4 frames with <see cref="ArgumentException"/>.
    /// </summary>
    /// <param name="packet">The malformed packet bytes.</param>
    [TestCase(new byte[] { })]
    [TestCase(new byte[] { 0xC1 })]
    [TestCase(new byte[] { 0xC2, 0x00 })]
    [TestCase(new byte[] { 0xC3 })]
    [TestCase(new byte[] { 0xC3, 0x01 })]
    [TestCase(new byte[] { 0xC3, 0x05, 0x01 })]
    [TestCase(new byte[] { 0xC4, 0x00 })]
    [TestCase(new byte[] { 0xC4, 0x00, 0x02 })]
    [TestCase(new byte[] { 0xC4, 0x00, 0x05, 0x01 })]
    [TestCase(new byte[] { 0xFF, 0x02 })]
    public void BothCodecsRejectMalformedDirectReadPacketAsync(byte[] packet)
    {
        var encryptOutputPipe = new Pipe();
        var encryptor = new ExposedSimpleModulusEncryptor(encryptOutputPipe.Writer);
        var sequence = new ReadOnlySequence<byte>(packet);

        Assert.ThrowsAsync<ArgumentException>(async () =>
            await encryptor.InvokeReadPacketAsync(sequence).ConfigureAwait(false));

        var decryptInputPipe = new Pipe();
        var decryptor = new ExposedSimpleModulusDecryptor(decryptInputPipe.Reader);

        Assert.ThrowsAsync<ArgumentException>(async () =>
            await decryptor.InvokeReadPacketAsync(sequence).ConfigureAwait(false));
    }

    private static async Task<byte[]> ReadAllBytesAsync(PipeReader reader)
    {
        var collected = new List<byte>();
        while (true)
        {
            var result = await reader.ReadAsync().AsTask().WaitAsync(ReadTimeout).ConfigureAwait(false);
            foreach (var segment in result.Buffer)
            {
                collected.AddRange(segment.ToArray());
            }

            reader.AdvanceTo(result.Buffer.End);
            if (result.IsCompleted)
            {
                break;
            }
        }

        return collected.ToArray();
    }

    private sealed class ExposedSimpleModulusEncryptor : PipelinedSimpleModulusEncryptor
    {
        public ExposedSimpleModulusEncryptor(PipeWriter target)
            : base(target)
        {
        }

        public ValueTask<bool> InvokeReadPacketAsync(ReadOnlySequence<byte> packet)
        {
            return this.ReadPacketAsync(packet);
        }
    }

    private sealed class ExposedSimpleModulusDecryptor : PipelinedSimpleModulusDecryptor
    {
        public ExposedSimpleModulusDecryptor(PipeReader source)
            : base(source)
        {
        }

        public ValueTask<bool> InvokeReadPacketAsync(ReadOnlySequence<byte> packet)
        {
            return this.ReadPacketAsync(packet);
        }
    }
}

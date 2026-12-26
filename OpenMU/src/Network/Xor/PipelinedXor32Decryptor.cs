// <copyright file="PipelinedXor32Decryptor.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Xor;

using System.Buffers;
using System.IO.Pipelines;
using MUnique.OpenMU.Network;

/// <summary>
/// Pipelined decryptor which uses a 32 byte key for a xor encryption.
/// It's typically used to decrypt packets sent by the client to the server.
/// </summary>
public class PipelinedXor32Decryptor : PacketPipeReaderBase, IPipelinedDecryptor
{
    private readonly Pipe _pipe = new(InternalPipeOptions);
    private readonly byte[] _xor32Key;

    /// <summary>
    /// Initializes a new instance of the <see cref="PipelinedXor32Decryptor"/> class.
    /// </summary>
    /// <param name="source">The source.</param>
    public PipelinedXor32Decryptor(PipeReader source)
        : this(source, DefaultKeys.Xor32Key)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="PipelinedXor32Decryptor"/> class.
    /// </summary>
    /// <param name="source">The source.</param>
    /// <param name="xor32Key">The xor32 key.</param>
    public PipelinedXor32Decryptor(PipeReader source, byte[] xor32Key)
    {
        if (xor32Key.Length != 32)
        {
            throw new ArgumentException($"Xor32key must have a size of 32 bytes, but is {xor32Key.Length} bytes long.");
        }

        this.Source = source;
        // Clone the key so external mutation of the passed array (or the shared default) doesn't affect us. (Code5#14)
        this._xor32Key = (byte[])xor32Key.Clone();
        this.RegisterDownstreamCompletion(this._pipe.Writer);
        this.StartReading();
    }

    /// <inheritdoc/>
    public PipeReader Reader => this._pipe.Reader;

    /// <inheritdoc />
    protected override async ValueTask OnCompleteAsync(Exception? exception)
    {
        await TryCompleteWriterAsync(this._pipe.Writer, exception).ConfigureAwait(false);
        await this.TryCompleteSourceAsync(exception).ConfigureAwait(false);
    }

    /// <summary>
    /// Reads the mu online packet.
    /// Decrypts the packet and writes it into our pipe.
    /// </summary>
    /// <param name="packet">The mu online packet.</param>
    /// <returns><see langword="true" />, if the flush was successful or not required.<see langword="false" />, if the pipe reader is completed and no longer reading data.</returns>
    protected override ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet)
    {
        this.DecryptAndWrite(packet);
        return this.TryFlushWriterIfThresholdReachedAsync(this._pipe.Writer);
    }

    /// <inheritdoc />
    protected override ValueTask<bool> FlushBatchAsync()
    {
        return this.TryFlushWriterAsync(this._pipe.Writer);
    }

    private void DecryptAndWrite(ReadOnlySequence<byte> packet)
    {
        // The next line is getting a span from the writer which is at least as big as the packet.
        // As I found out, it's initially about 2 kb in size and gets smaller within further
        // usage. If the previous span was used up, a new piece of memory is getting provided for us.
        var span = this._pipe.Writer.GetSpan((int)packet.Length);

        // we just want to work on a span with the exact size of the packet.
        var target = span.Slice(0, (int)packet.Length);
        packet.CopyTo(target);

        var headerSize = target.GetPacketHeaderSize();
        if (headerSize <= 0 || target.Length <= headerSize)
        {
            // Unknown packet prefix or a frame shorter than its header: decrypting it would
            // corrupt the XOR chain. Fail the pipeline instead of silently producing garbage.
            var headerBytes = target[..Math.Min(3, target.Length)].ToArray();
            throw new InvalidPacketHeaderException(headerBytes, packet, packet.Start);
        }

        for (var i = target.Length - 1; i > headerSize; i--)
        {
            target[i] = (byte)(target[i] ^ target[i - 1] ^ this._xor32Key[i % 32]);
        }

        this._pipe.Writer.Advance(target.Length);
    }
}
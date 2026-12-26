// <copyright file="PipelinedXor32Encryptor.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Xor;

using System.Buffers;
using System.IO.Pipelines;
using MUnique.OpenMU.Network;

/// <summary>
/// Pipelined encryptor which uses a 32 byte key for a xor encryption.
/// It's typically used to encrypt packet sent by the client to the server.
/// </summary>
public class PipelinedXor32Encryptor : PacketPipeReaderBase, IPipelinedEncryptor
{
    private readonly PipeWriter _target;
    private readonly Pipe _pipe = new(InternalPipeOptions);
    private readonly byte[] _xor32Key;

    /// <summary>
    /// Initializes a new instance of the <see cref="PipelinedXor32Encryptor"/> class.
    /// </summary>
    /// <param name="target">The target.</param>
    public PipelinedXor32Encryptor(PipeWriter target)
        : this(target, DefaultKeys.Xor32Key)
    {
    }

    /// <summary>
    /// Initializes a new instance of the <see cref="PipelinedXor32Encryptor"/> class.
    /// </summary>
    /// <param name="target">The target.</param>
    /// /// <param name="xor32Key">The xor32 key.</param>
    public PipelinedXor32Encryptor(PipeWriter target, byte[] xor32Key)
    {
        if (xor32Key.Length != 32)
        {
            throw new ArgumentException($"Xor32key must have a size of 32 bytes, but is {xor32Key.Length} bytes long.");
        }

        this.Source = this._pipe.Reader;
        this._target = target;
        // Clone the key so external mutation of the passed array (or the shared default) doesn't affect us. (Code5#14)
        this._xor32Key = (byte[])xor32Key.Clone();
        this.RegisterDownstreamCompletion(this._target);
        this.StartReading();
    }

    /// <inheritdoc/>
    public PipeWriter Writer => this._pipe.Writer;

    /// <inheritdoc />
    protected override async ValueTask OnCompleteAsync(Exception? exception)
    {
        await TryCompleteWriterAsync(this._target, exception).ConfigureAwait(false);
        await this.TryCompleteSourceAsync(exception).ConfigureAwait(false);
    }

    /// <summary>
    /// Reads the mu online packet.
    /// Encrypts the packet and writes it into the target.
    /// </summary>
    /// <param name="packet">The mu online packet.</param>
    /// <returns><see langword="true" />, if the flush was successful or not required.<see langword="false" />, if the pipe reader is completed and no longer reading data.</returns>
    protected override ValueTask<bool> ReadPacketAsync(ReadOnlySequence<byte> packet)
    {
        this.EncryptAndWrite(packet);
        return this.TryFlushWriterIfThresholdReachedAsync(this._target);
    }

    /// <inheritdoc />
    protected override ValueTask<bool> FlushBatchAsync()
    {
        return this.TryFlushWriterAsync(this._target);
    }

    private void EncryptAndWrite(ReadOnlySequence<byte> packet)
    {
        var span = this._target.GetSpan((int)packet.Length);
        var result = span.Slice(0, (int)packet.Length);
        packet.CopyTo(result);

        var headerSize = result.GetPacketHeaderSize();
        if (headerSize <= 0 || result.Length <= headerSize)
        {
            // Refuse to encrypt data with an unknown prefix; it would break the receiver's state.
            var headerBytes = result[..Math.Min(3, result.Length)].ToArray();
            throw new InvalidPacketHeaderException(headerBytes, packet, packet.Start);
        }

        for (int i = headerSize + 1; i < packet.Length; i++)
        {
            result[i] = (byte)(result[i] ^ result[i - 1] ^ this._xor32Key[i % 32]);
        }

        this._target.Advance(result.Length);
    }
}
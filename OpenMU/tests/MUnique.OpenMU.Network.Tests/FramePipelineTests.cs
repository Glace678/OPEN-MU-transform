// <copyright file="FramePipelineTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Buffers;
using System.IO.Pipelines;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;

/// <summary>Normal control and combat frames through the actual server pipe reader.</summary>
[TestFixture]
public class FramePipelineTests
{
    [Test]
    public async Task MixedWidthHeadersAndFinalControlFrameAreDeliveredInOrderAsync()
    {
        var pipe = new DuplexPipe(new PipeOptions(minimumSegmentSize: 16));
        using var connection = new Connection(pipe, null, null, NullLogger<Connection>.Instance);
        var frames = new List<byte[]>();
        connection.PacketReceived += frame =>
        {
            frames.Add(frame.ToArray());
            return ValueTask.CompletedTask;
        };
        var receive = connection.BeginReceiveAsync();
        byte[][] expected = [[0xc1, 3, 0x17], [0xc2, 0, 5, 7, 8], [0xc1, 2]];
        foreach (var frame in expected)
        {
            foreach (var b in frame)
            {
                await pipe.ReceivePipe.Writer.WriteAsync(new byte[] { b }).ConfigureAwait(false);
            }
        }

        await pipe.ReceivePipe.Writer.CompleteAsync().ConfigureAwait(false);
        await receive.WaitAsync(TimeSpan.FromSeconds(3)).ConfigureAwait(false);
        Assert.That(frames, Is.EqualTo(expected));
    }
}

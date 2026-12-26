// <copyright file="ConnectionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO.Pipelines;
using Microsoft.Extensions.Logging.Abstractions;

/// <summary>
/// Tests for <see cref="Connection"/>.
/// </summary>
[TestFixture]
public class ConnectionTests
{
    /// <summary>
    /// Tests if the connection is disconnected after a malformed packet was received.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectedByMalformedPacketReceivedAsync()
    {
        var malformedData = new byte[] { 0xDE, 0xAD, 0xBE, 0xEF };
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        var disconnected = false;
        connection.Disconnected += async () => disconnected = true;
        _ = connection.BeginReceiveAsync();
        try
        {
            await duplexPipe.ReceivePipe.Writer.WriteAsync(malformedData).ConfigureAwait(false);
        }
        catch
        {
            // we need to swallow the exception for this test, so we can check the connected flag afterwards.
        }

        for (int i = 0; i < 10 && !disconnected; i++)
        {
            await Task.Delay(10).ConfigureAwait(false);
        }

        Assert.That(connection.Connected, Is.False);
    }

    /// <summary>
    /// Tests if the reader (e.g. SocketConnection) gets an exception when it reads a malformed packet which leads to an exception.
    /// The consumer (e.g. SocketConnection) will take care to call <see cref="PipeReader.Complete"/> or <see cref="PipeReader.CompleteAsync"/>.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task ExceptionWhenFailingToEncryptSentPacketAsync()
    {
        var malformedData = new byte[] { 0xDE, 0xAD, 0xBE, 0xEF };
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, new Xor.PipelinedXor32Encryptor(duplexPipe.Output), new NullLogger<Connection>());

        _ = connection.BeginReceiveAsync();
        await connection.Output.WriteAsync(malformedData).ConfigureAwait(false);

        Assert.That(
            async () => await duplexPipe.SendPipe.Reader.ReadAsync().ConfigureAwait(false),
            Throws.TypeOf<InvalidPacketHeaderException>());
    }

    /// <summary>
    /// Tests if the connection is initially connected.
    /// </summary>
    [Test]
    public void InitiallyConnected()
    {
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        Assert.That(connection.Connected, Is.True);
    }

    /// <summary>
    /// Tests that <see cref="ActivityListener"/> receives safe scalar packet tags rather than a dangling sequence
    /// reference, and that recorded tags remain intact after pipe buffers advance.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task ReadPacketActivityTagsAreSafeScalarsAsync()
    {
        var stoppedActivities = new ConcurrentQueue<Activity>();
        using var listener = new ActivityListener
        {
            ShouldListenTo = source => source.Name == typeof(Connection).FullName,
            Sample = (ref ActivityCreationOptions<ActivityContext> _) => ActivitySamplingResult.AllDataAndRecorded,
            ActivityStopped = activity => stoppedActivities.Enqueue(activity),
        };
        ActivitySource.AddActivityListener(listener);

        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        var packetsReceived = 0;
        var allReceived = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        connection.PacketReceived += _ =>
        {
            if (System.Threading.Interlocked.Increment(ref packetsReceived) == 2)
            {
                allReceived.TrySetResult();
            }

            return ValueTask.CompletedTask;
        };

        var receiveTask = connection.BeginReceiveAsync();

        // Send a C1 packet (4 bytes) followed by a C2 packet (5 bytes) so the pipe advances between reads.
        await duplexPipe.ReceivePipe.Writer.WriteAsync(new byte[] { 0xC1, 0x04, 0x0E, 0xAA }).ConfigureAwait(false);
        await duplexPipe.ReceivePipe.Writer.WriteAsync(new byte[] { 0xC2, 0x00, 0x05, 0xF3, 0xBB }).ConfigureAwait(false);

        await allReceived.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await duplexPipe.ReceivePipe.Writer.CompleteAsync().ConfigureAwait(false);
        await receiveTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var recorded = stoppedActivities.Where(a => a.DisplayName == "Read Packet").ToList();
        Assert.That(recorded, Has.Count.EqualTo(2));

        Assert.That(recorded[0].GetTagItem("rawPacket"), Is.Null);
        Assert.That(recorded[0].GetTagItem("remoteEndPoint"), Is.EqualTo(connection.EndPoint));
        Assert.That(recorded[0].GetTagItem("packetLength"), Is.EqualTo(4L));
        Assert.That(recorded[0].GetTagItem("packetHeader"), Is.EqualTo((byte)0xC1));

        Assert.That(recorded[1].GetTagItem("rawPacket"), Is.Null);
        Assert.That(recorded[1].GetTagItem("remoteEndPoint"), Is.EqualTo(connection.EndPoint));
        Assert.That(recorded[1].GetTagItem("packetLength"), Is.EqualTo(5L));
        Assert.That(recorded[1].GetTagItem("packetHeader"), Is.EqualTo((byte)0xC2));
    }

    /// <summary>
    /// Tests that <see cref="Connection"/> skips populating activity tags when
    /// <see cref="Activity.IsAllDataRequested"/> is <see langword="false"/>.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task ReadPacketActivitySkipsTagsWhenDataNotRequestedAsync()
    {
        var stoppedActivities = new ConcurrentQueue<Activity>();
        using var listener = new ActivityListener
        {
            ShouldListenTo = source => source.Name == typeof(Connection).FullName,
            Sample = (ref ActivityCreationOptions<ActivityContext> _) => ActivitySamplingResult.PropagationData,
            ActivityStopped = activity => stoppedActivities.Enqueue(activity),
        };
        ActivitySource.AddActivityListener(listener);

        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        var received = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        connection.PacketReceived += _ =>
        {
            received.TrySetResult();
            return ValueTask.CompletedTask;
        };

        var receiveTask = connection.BeginReceiveAsync();
        await duplexPipe.ReceivePipe.Writer.WriteAsync(new byte[] { 0xC1, 0x04, 0x0E, 0x01 }).ConfigureAwait(false);
        await received.Task.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        await duplexPipe.ReceivePipe.Writer.CompleteAsync().ConfigureAwait(false);
        await receiveTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        var recorded = stoppedActivities.Where(a => a.DisplayName == "Read Packet").ToList();
        Assert.That(recorded, Has.Count.EqualTo(1));
        Assert.That(recorded[0].IsAllDataRequested, Is.False);
        Assert.That(recorded[0].TagObjects, Is.Empty);
    }
}
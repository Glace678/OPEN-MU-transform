// <copyright file="ConnectionDisconnectCancellationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Diagnostics;
using System.IO.Pipelines;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Network.Xor;

/// <summary>
/// Deterministic regression tests for slow-client backpressure cancellation and safe flush abort
/// during <see cref="Connection.DisconnectAsync"/> and read-loop teardown (OMU-09).
/// </summary>
[TestFixture]
public class ConnectionDisconnectCancellationTests
{
    private const int FixedSeed = 20260909;
    private const int ChunkSizeBytes = 4096;
    private const int MaxFillChunks = 64;
    private const int DisconnectUnblockBudgetMs = 50;

    /// <summary>
    /// Probe C: filling a slow-client pipe past the 64 KiB pause threshold stalls <see cref="ConnectionExtensions.SendAsync(IConnection, Func{int})"/>
    /// in <see cref="PipeWriter.FlushAsync"/>; <see cref="Connection.DisconnectAsync"/> must cancel the flush and unblock the sender within 50 ms.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectCancelsStalledFlushPromptlyAsync()
    {
        var payload = CreateDeterministicC2Frame(ChunkSizeBytes, FixedSeed);
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());

        var stalledSend = await StartStalledSendAsync(connection, payload).ConfigureAwait(false);
        Assert.That(stalledSend.IsCompleted, Is.False, "Expected SendAsync to stall once pipe pause threshold is reached.");

        var stopwatch = Stopwatch.StartNew();
        await connection.DisconnectAsync().ConfigureAwait(false);
        await stalledSend.WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        stopwatch.Stop();

        Assert.That(connection.Connected, Is.False);
        Assert.That(connection.DisconnectToken.IsCancellationRequested, Is.True);
        Assert.That(
            stopwatch.Elapsed.TotalMilliseconds,
            Is.LessThan(DisconnectUnblockBudgetMs),
            $"Stalled SendAsync took {stopwatch.Elapsed.TotalMilliseconds:F2} ms to unblock after DisconnectAsync.");
    }

    /// <summary>
    /// Verifies that multiple senders queued on <see cref="IConnection.OutputLock"/> behind a stalled flush
    /// all exit cleanly without throwing when <see cref="Connection.DisconnectAsync"/> is called.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectUnblocksQueuedSendersWaitingOnOutputLockAsync()
    {
        var payload = CreateDeterministicC2Frame(ChunkSizeBytes, FixedSeed + 1);
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());

        var stalledSend = await StartStalledSendAsync(connection, payload).ConfigureAwait(false);
        var queuedSends = new Task[8];
        for (int i = 0; i < queuedSends.Length; i++)
        {
            queuedSends[i] = SendFrameAsync(connection, payload, CancellationToken.None);
        }

        Assert.That(queuedSends.All(t => !t.IsCompleted), Is.True, "Queued senders should be waiting on OutputLock.");

        var stopwatch = Stopwatch.StartNew();
        await connection.DisconnectAsync().ConfigureAwait(false);
        await Task.WhenAll(queuedSends.Prepend(stalledSend)).WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        stopwatch.Stop();

        Assert.That(
            stopwatch.Elapsed.TotalMilliseconds,
            Is.LessThan(DisconnectUnblockBudgetMs),
            $"Queued senders took {stopwatch.Elapsed.TotalMilliseconds:F2} ms to unblock after DisconnectAsync.");
    }

    /// <summary>
    /// Verifies that a caller-supplied <see cref="CancellationToken"/> cancels a stalled send while the connection remains open
    /// and releases <see cref="IConnection.OutputLock"/> cleanly.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task CallerCancellationTokenCancelsStalledSendWhileConnectedAsync()
    {
        var payload = CreateDeterministicC2Frame(ChunkSizeBytes, FixedSeed + 2);
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        using var callerCts = new CancellationTokenSource();

        var stalledSend = await StartStalledSendAsync(connection, payload, callerCts.Token).ConfigureAwait(false);
        Assert.That(stalledSend.IsCompleted, Is.False);

        var stopwatch = Stopwatch.StartNew();
        await callerCts.CancelAsync().ConfigureAwait(false);

        Assert.ThrowsAsync<OperationCanceledException>(
            async () => await stalledSend.WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false));
        stopwatch.Stop();

        Assert.That(connection.Connected, Is.True);
        Assert.That(stopwatch.Elapsed.TotalMilliseconds, Is.LessThan(DisconnectUnblockBudgetMs));

        await connection.DisconnectAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
    }

    /// <summary>
    /// Verifies that <see cref="IConnection.Disconnected"/> callbacks are never invoked while holding
    /// <see cref="IConnection.OutputLock"/> and can safely perform reentrant connection calls.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectedCallbackDoesNotHoldOutputLockOrDeadlockAsync()
    {
        var payload = CreateDeterministicC2Frame(ChunkSizeBytes, FixedSeed + 3);
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        var callbackExecuted = false;

        connection.Disconnected += async () =>
        {
            Assert.That(connection.Connected, Is.False);
            Assert.That(connection.DisconnectToken.IsCancellationRequested, Is.True);
            using (await connection.OutputLock.LockAsync().ConfigureAwait(false))
            {
                // Acquiring OutputLock inside Disconnected must not deadlock.
            }

            await connection.SendAsync(() => 0).ConfigureAwait(false);
            await connection.DisconnectAsync().ConfigureAwait(false);
            callbackExecuted = true;
        };

        var stalledSend = await StartStalledSendAsync(connection, payload).ConfigureAwait(false);

        var stopwatch = Stopwatch.StartNew();
        await connection.DisconnectAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        await stalledSend.WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        stopwatch.Stop();

        Assert.That(callbackExecuted, Is.True);
        Assert.That(stopwatch.Elapsed.TotalMilliseconds, Is.LessThan(DisconnectUnblockBudgetMs));
    }

    /// <summary>
    /// Verifies that calling <see cref="ConnectionExtensions.SendAsync(IConnection, Func{int})"/> after disconnect and dispose
    /// exits cleanly without throwing <see cref="ObjectDisposedException"/> or <see cref="InvalidOperationException"/>.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task SendAfterDisconnectAndDisposeExitsCleanlyWithoutThrowingAsync()
    {
        var duplexPipe = new DuplexPipe();
        var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        await connection.DisconnectAsync().ConfigureAwait(false);
        connection.Dispose();

        var builderCalled = false;
        using var callerCts = new CancellationTokenSource();

        await connection.SendAsync(() =>
        {
            builderCalled = true;
            return 4;
        }).ConfigureAwait(false);

        await connection.SendAsync(
            () =>
            {
                builderCalled = true;
                return 4;
            },
            callerCts.Token).ConfigureAwait(false);

        Assert.That(builderCalled, Is.False);
        Assert.That(connection.DisconnectToken.IsCancellationRequested, Is.True);
    }

    /// <summary>
    /// Verifies that peer-initiated read completion (<see cref="PacketPipeReaderBase.OnCompleteAsync"/>)
    /// unblocks a stalled <see cref="ConnectionExtensions.SendAsync(IConnection, Func{int})"/> cleanly.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task PeerCompletionWhileFlushStalledUnblocksSenderCleanlyAsync()
    {
        var payload = CreateDeterministicC2Frame(ChunkSizeBytes, FixedSeed + 4);
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());
        var receiveTask = connection.BeginReceiveAsync();

        var stalledSend = await StartStalledSendAsync(connection, payload).ConfigureAwait(false);
        Assert.That(stalledSend.IsCompleted, Is.False);

        var stopwatch = Stopwatch.StartNew();
        await duplexPipe.ReceivePipe.Writer.CompleteAsync().ConfigureAwait(false);
        await Task.WhenAll(receiveTask, stalledSend).WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        stopwatch.Stop();

        Assert.That(connection.Connected, Is.False);
        Assert.That(stopwatch.Elapsed.TotalMilliseconds, Is.LessThan(DisconnectUnblockBudgetMs));
    }

    /// <summary>
    /// Verifies that slow-client backpressure behind a <see cref="PipelinedXor32Encryptor"/>
    /// also unblocks cleanly when <see cref="Connection.DisconnectAsync"/> is called.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectCancelsStalledFlushWithEncryptionPipeAsync()
    {
        var payload = CreateDeterministicC2Frame(ChunkSizeBytes, FixedSeed + 5);
        var duplexPipe = new DuplexPipe();
        var encryptor = new PipelinedXor32Encryptor(duplexPipe.Output);
        using var connection = new Connection(duplexPipe, null, encryptor, new NullLogger<Connection>());

        var stalledSend = await StartStalledSendAsync(connection, payload).ConfigureAwait(false);
        Assert.That(stalledSend.IsCompleted, Is.False);

        var stopwatch = Stopwatch.StartNew();
        await connection.DisconnectAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        await stalledSend.WaitAsync(TimeSpan.FromSeconds(1)).ConfigureAwait(false);
        stopwatch.Stop();

        Assert.That(connection.Connected, Is.False);
        Assert.That(stopwatch.Elapsed.TotalMilliseconds, Is.LessThan(DisconnectUnblockBudgetMs));
    }

    private static byte[] CreateDeterministicC2Frame(int lengthBytes, int seed)
    {
        var frame = new byte[lengthBytes];
        new Random(seed).NextBytes(frame);
        frame[0] = 0xC2;
        frame[1] = (byte)(lengthBytes >> 8);
        frame[2] = (byte)(lengthBytes & 0xFF);
        frame[3] = 0x01;
        return frame;
    }

    private static async Task<Task> StartStalledSendAsync(
        IConnection connection,
        byte[] frame,
        CancellationToken cancellationToken = default)
    {
        for (int i = 0; i < MaxFillChunks; i++)
        {
            var sendTask = SendFrameAsync(connection, frame, cancellationToken);
            if (!sendTask.IsCompleted)
            {
                return sendTask;
            }

            await sendTask.ConfigureAwait(false);
        }

        Assert.Fail($"SendAsync never stalled after writing {MaxFillChunks * frame.Length} bytes.");
        return Task.CompletedTask;
    }

    private static Task SendFrameAsync(
        IConnection connection,
        byte[] frame,
        CancellationToken cancellationToken)
    {
        return connection.SendAsync(
            () =>
            {
                var span = connection.Output.GetSpan(frame.Length)[..frame.Length];
                frame.CopyTo(span);
                return frame.Length;
            },
            cancellationToken).AsTask();
    }
}

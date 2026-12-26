// <copyright file="ConnectionExtensionsTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Buffers;
using System.IO.Pipelines;
using System.Net;
using System.Threading;
using System.Threading.Tasks.Sources;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.PlugIns;
using Nito.AsyncEx;

/// <summary>
/// Tests for <see cref="ConnectionExtensions"/>.
/// </summary>
[TestFixture]
public class ConnectionExtensionsTests
{
    /// <summary>
    /// Verifies that the state-passing overload completes synchronously when uncontended and releases the output lock.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task StatePassingSendCompletesSynchronouslyWhenUncontendedAsync()
    {
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());

        var sendTask = connection.SendAsync(
            (Header: (byte)0xC1, Code: (byte)0x18, Payload: (byte)0x42),
            static (conn, state) =>
            {
                const int length = 12;
                var span = conn.Output.GetSpan(length)[..length];
                span[0] = state.Header;
                span[1] = length;
                span[2] = state.Code;
                span[3] = state.Payload;
                return length;
            });

        Assert.That(sendTask.IsCompletedSuccessfully, Is.True);
        await sendTask.ConfigureAwait(false);

        AssertOutputLockIsReleased(connection);

        var readResult = await duplexPipe.SendPipe.Reader.ReadAsync().ConfigureAwait(false);
        var bytes = readResult.Buffer.ToArray();
        Assert.That(bytes.Length, Is.EqualTo(12));
        Assert.That(bytes[0], Is.EqualTo(0xC1));
        Assert.That(bytes[1], Is.EqualTo(12));
        Assert.That(bytes[2], Is.EqualTo(0x18));
        Assert.That(bytes[3], Is.EqualTo(0x42));
        duplexPipe.SendPipe.Reader.AdvanceTo(readResult.Buffer.End);
    }

    /// <summary>
    /// Verifies that returning zero length skips advance/flush and releases the output lock.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task ZeroLengthSkipsFlushAndReleasesLockAsync()
    {
        var writer = new ControlledPipeWriter();
        using var connection = new StubConnection(writer);

        var sendTask = connection.SendAsync(0, static (_, length) => length);
        Assert.That(sendTask.IsCompletedSuccessfully, Is.True);
        await sendTask.ConfigureAwait(false);

        Assert.That(writer.AdvanceCount, Is.EqualTo(0));
        Assert.That(writer.FlushCount, Is.EqualTo(0));
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that a disconnected connection short-circuits without invoking the packet builder.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectedConnectionSkipsBuilderAsync()
    {
        var writer = new ControlledPipeWriter();
        using var connection = new StubConnection(writer) { Connected = false };
        var invoked = false;

        var sendTask = connection.SendAsync(0, (_, _) =>
        {
            invoked = true;
            return 4;
        });

        Assert.That(sendTask.IsCompletedSuccessfully, Is.True);
        await sendTask.ConfigureAwait(false);
        Assert.That(invoked, Is.False);
        Assert.That(writer.FlushCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that a contended output lock takes the async slow path, writes after release, and releases the lock.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task ContendedLockWaitsAndWritesPacketAsync()
    {
        var writer = new ControlledPipeWriter();
        using var connection = new StubConnection(writer);

        var heldLock = await connection.OutputLock.LockAsync().ConfigureAwait(false);
        var builderCalled = false;

        var sendTask = connection.SendAsync(
            (byte)0x7A,
            (conn, marker) =>
            {
                builderCalled = true;
                var span = conn.Output.GetSpan(4)[..4];
                span[0] = 0xC1;
                span[1] = 4;
                span[2] = marker;
                span[3] = 0x01;
                return 4;
            });

        Assert.That(sendTask.IsCompleted, Is.False);
        Assert.That(builderCalled, Is.False);

        heldLock.Dispose();
        await sendTask.ConfigureAwait(false);

        Assert.That(builderCalled, Is.True);
        Assert.That(writer.AdvanceCount, Is.EqualTo(1));
        Assert.That(writer.FlushCount, Is.EqualTo(1));
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that disconnecting while waiting for a contended output lock skips the builder and releases the lock.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task DisconnectWhileWaitingForLockSkipsBuilderAndReleasesLockAsync()
    {
        var writer = new ControlledPipeWriter();
        using var connection = new StubConnection(writer);

        var heldLock = await connection.OutputLock.LockAsync().ConfigureAwait(false);
        var builderCalled = false;

        var sendTask = connection.SendAsync(0, (_, _) =>
        {
            builderCalled = true;
            return 4;
        });

        Assert.That(sendTask.IsCompleted, Is.False);
        connection.Connected = false;
        heldLock.Dispose();

        await sendTask.ConfigureAwait(false);
        Assert.That(builderCalled, Is.False);
        Assert.That(writer.FlushCount, Is.EqualTo(0));
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that an asynchronous flush keeps the output lock held until completion and releases it afterward.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task AsyncFlushHoldsLockUntilFlushCompletesAsync()
    {
        var writer = new ControlledPipeWriter { DeferFlush = true };
        using var connection = new StubConnection(writer);

        var sendTask = connection.SendAsync(4, static (conn, length) =>
        {
            _ = conn.Output.GetSpan(length)[..length];
            return length;
        });

        Assert.That(sendTask.IsCompleted, Is.False);
        var contendingLockTask = connection.OutputLock.LockAsync().AsTask();
        Assert.That(contendingLockTask.IsCompleted, Is.False);

        writer.CompleteDeferredFlush(new FlushResult(isCanceled: false, isCompleted: false));
        await sendTask.ConfigureAwait(false);

        using (await contendingLockTask.ConfigureAwait(false))
        {
        }

        Assert.That(writer.AdvanceCount, Is.EqualTo(1));
        Assert.That(writer.FlushCount, Is.EqualTo(1));
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that an exception from an asynchronous flush still releases the output lock.
    /// </summary>
    [Test]
    public void AsyncFlushExceptionReleasesLock()
    {
        var writer = new ControlledPipeWriter { DeferFlush = true };
        using var connection = new StubConnection(writer);

        var sendTask = connection.SendAsync(4, static (conn, length) =>
        {
            _ = conn.Output.GetSpan(length)[..length];
            return length;
        });

        Assert.That(sendTask.IsCompleted, Is.False);
        writer.FailDeferredFlush(new InvalidOperationException("flush failed"));

        Assert.That(async () => await sendTask.ConfigureAwait(false), Throws.TypeOf<InvalidOperationException>());
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that an exception thrown by the builder on the synchronous fast path releases the output lock.
    /// </summary>
    [Test]
    public void BuilderExceptionOnFastPathReleasesLock()
    {
        var writer = new ControlledPipeWriter();
        using var connection = new StubConnection(writer);

        var sendTask = connection.SendAsync(
            "boom",
            static (_, message) => throw new InvalidOperationException(message));

        Assert.That(async () => await sendTask.ConfigureAwait(false), Throws.TypeOf<InvalidOperationException>());
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that an exception thrown by the builder on the contended slow path releases the output lock.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task BuilderExceptionOnSlowPathReleasesLockAsync()
    {
        var writer = new ControlledPipeWriter();
        using var connection = new StubConnection(writer);

        var heldLock = await connection.OutputLock.LockAsync().ConfigureAwait(false);
        var sendTask = connection.SendAsync(
            "slow-boom",
            static (_, message) => throw new InvalidOperationException(message));

        heldLock.Dispose();

        Assert.That(async () => await sendTask.ConfigureAwait(false), Throws.TypeOf<InvalidOperationException>());
        AssertOutputLockIsReleased(connection);
    }

    /// <summary>
    /// Verifies that the legacy Func&lt;int&gt; overload preserves behavior and completes synchronously when uncontended.
    /// </summary>
    /// <returns>The async task.</returns>
    [Test]
    public async Task LegacyOverloadCompletesSynchronouslyAndWritesPacketAsync()
    {
        var duplexPipe = new DuplexPipe();
        using var connection = new Connection(duplexPipe, null, null, new NullLogger<Connection>());

        var sendTask = connection.SendAsync(() =>
        {
            var span = connection.Output.GetSpan(4)[..4];
            span[0] = 0xC1;
            span[1] = 4;
            span[2] = 0x0E;
            span[3] = 0x99;
            return 4;
        });

        Assert.That(sendTask.IsCompletedSuccessfully, Is.True);
        await sendTask.ConfigureAwait(false);
        AssertOutputLockIsReleased(connection);

        var readResult = await duplexPipe.SendPipe.Reader.ReadAsync().ConfigureAwait(false);
        Assert.That(readResult.Buffer.ToArray(), Is.EqualTo(new byte[] { 0xC1, 4, 0x0E, 0x99 }));
        duplexPipe.SendPipe.Reader.AdvanceTo(readResult.Buffer.End);
    }

    private static void AssertOutputLockIsReleased(IConnection connection)
    {
        var lockTask = connection.OutputLock.LockAsync().AsTask();
        Assert.That(lockTask.IsCompletedSuccessfully, Is.True, "OutputLock should be released.");
        lockTask.Result.Dispose();
    }

    private sealed class StubConnection : IConnection
    {
        public StubConnection(PipeWriter output)
        {
            this.Output = output;
        }

        public event AsyncEventHandler<ReadOnlySequence<byte>>? PacketReceived
        {
            add { }
            remove { }
        }

        public event AsyncEventHandler? Disconnected
        {
            add { }
            remove { }
        }

        public Guid Id { get; } = Guid.NewGuid();

        public bool Connected { get; set; } = true;

        public EndPoint? EndPoint => null;

        public EndPoint? LocalEndPoint => null;

        public PipeWriter Output { get; }

        public AsyncLock OutputLock { get; } = new();

        public Task BeginReceiveAsync() => Task.CompletedTask;

        public ValueTask DisconnectAsync()
        {
            this.Connected = false;
            return ValueTask.CompletedTask;
        }

        public void AddCaptureSink(IPacketCaptureSink sink)
        {
        }

        public void RemoveCaptureSink(IPacketCaptureSink sink)
        {
        }

        public void Dispose()
        {
        }
    }

    private sealed class ControlledPipeWriter : PipeWriter, IValueTaskSource<FlushResult>
    {
        private readonly byte[] _buffer = new byte[256];
        private ManualResetValueTaskSourceCore<FlushResult> _flushSource;

        public bool DeferFlush { get; set; }

        public int AdvanceCount { get; private set; }

        public int FlushCount { get; private set; }

        public override void Advance(int bytes) => this.AdvanceCount++;

        public override void CancelPendingFlush()
        {
        }

        public override void Complete(Exception? exception = null)
        {
        }

        public override ValueTask<FlushResult> FlushAsync(CancellationToken cancellationToken = default)
        {
            this.FlushCount++;
            if (!this.DeferFlush)
            {
                return new ValueTask<FlushResult>(new FlushResult(isCanceled: false, isCompleted: false));
            }

            this._flushSource.Reset();
            return new ValueTask<FlushResult>(this, this._flushSource.Version);
        }

        public void CompleteDeferredFlush(FlushResult result) => this._flushSource.SetResult(result);

        public void FailDeferredFlush(Exception exception) => this._flushSource.SetException(exception);

        public override Memory<byte> GetMemory(int sizeHint = 0) => this._buffer;

        public override Span<byte> GetSpan(int sizeHint = 0) => this._buffer;

        public FlushResult GetResult(short token) => this._flushSource.GetResult(token);

        public ValueTaskSourceStatus GetStatus(short token) => this._flushSource.GetStatus(token);

        public void OnCompleted(Action<object?> continuation, object? state, short token, ValueTaskSourceOnCompletedFlags flags)
            => this._flushSource.OnCompleted(continuation, state, token, flags);
    }
}

// <copyright file="ConnectionExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network;

using System.IO.Pipelines;
using System.Threading;

/// <summary>
/// Extension methods for <see cref="IConnection"/>.
/// Provides high-performance pipelined packet serialization and thread-safe transmission.
/// 提供面向 <see cref="IConnection"/> 的扩展方法，支持高性能流水线数据包序列化与线程安全传输.
/// </summary>
/// <remarks>
/// Architectural Contract / 架构契约:
/// 1. Concurrency: Acquires <see cref="IConnection.OutputLock"/> asynchronously before invoking packet builders to ensure single-writer exclusivity on the underlying <see cref="System.IO.Pipelines.PipeWriter"/>.
///    并发控制：在调用包构造器前异步获取连接输出锁，确保底层 PipeWriter 上的单写者互斥.
/// 2. Zero-Allocation: Packet builders directly format into the rented pipe memory buffer, returning the exact byte count.
///    零分配：包构造器直接向 PipeWriter 租借的内存段写入字节，返回精确写入长度.
/// 3. Lifecycle Guard: Drops transmission immediately if the connection is no longer connected.
///    生命周期守卫：当连接已断开时直接短路退出，规避悬挂连接上的无效锁竞争.
/// </remarks>
public static class ConnectionExtensions
{
    /// <summary>
    /// Sends a message asynchronously using a deferred packet builder delegate.
    /// 使用延迟包构造委托异步发送协议数据包.
    /// </summary>
    /// <param name="connection">The target network connection / 目标网络连接.</param>
    /// <param name="packetBuilder">
    /// The packet builder delegate which formats data directly into <see cref="IConnection.Output"/> and returns the total packet length in bytes.
    /// 包构造器委托，直接向连接输出流缓冲区写入数据并返回包的实际总字节长度.
    /// </param>
    /// <returns>A <see cref="ValueTask"/> representing the asynchronous operation / 表示异步发送操作的任务.</returns>
    public static ValueTask SendAsync(this IConnection connection, Func<int> packetBuilder)
        => connection.SendAsync(packetBuilder, static (_, builder) => builder(), CancellationToken.None);

    /// <summary>
    /// Sends a message asynchronously using a deferred packet builder delegate and cancellation token.
    /// 使用延迟包构造委托与取消令牌异步发送协议数据包.
    /// </summary>
    /// <param name="connection">The target network connection / 目标网络连接.</param>
    /// <param name="packetBuilder">
    /// The packet builder delegate which formats data directly into <see cref="IConnection.Output"/> and returns the total packet length in bytes.
    /// 包构造器委托，直接向连接输出流缓冲区写入数据并返回包的实际总字节长度.
    /// </param>
    /// <param name="cancellationToken">An optional caller cancellation token / 可选的调用方取消令牌.</param>
    /// <returns>A <see cref="ValueTask"/> representing the asynchronous operation / 表示异步发送操作的任务.</returns>
    public static ValueTask SendAsync(
        this IConnection connection,
        Func<int> packetBuilder,
        CancellationToken cancellationToken)
        => connection.SendAsync(packetBuilder, static (_, builder) => builder(), cancellationToken);

    /// <summary>
    /// Sends a message asynchronously using explicit state and a static-friendly packet builder delegate,
    /// completing synchronously without allocating an async state machine when uncontended.
    /// </summary>
    /// <typeparam name="TState">The type of state passed to <paramref name="packetBuilder"/>.</typeparam>
    /// <param name="connection">The target network connection.</param>
    /// <param name="state">The state passed into <paramref name="packetBuilder"/> to avoid closure captures.</param>
    /// <param name="packetBuilder">
    /// A delegate that writes the packet into <see cref="IConnection.Output"/> and returns the written byte count.
    /// </param>
    /// <returns>A <see cref="ValueTask"/> representing the send operation.</returns>
    public static ValueTask SendAsync<TState>(
        this IConnection connection,
        TState state,
        Func<IConnection, TState, int> packetBuilder)
        => connection.SendAsync(state, packetBuilder, CancellationToken.None);

    /// <summary>
    /// Sends a message asynchronously using explicit state, a static-friendly packet builder delegate,
    /// and a cancellation token, completing synchronously without allocating an async state machine when uncontended.
    /// </summary>
    /// <typeparam name="TState">The type of state passed to <paramref name="packetBuilder"/>.</typeparam>
    /// <param name="connection">The target network connection.</param>
    /// <param name="state">The state passed into <paramref name="packetBuilder"/> to avoid closure captures.</param>
    /// <param name="packetBuilder">
    /// A delegate that writes the packet into <see cref="IConnection.Output"/> and returns the written byte count.
    /// </param>
    /// <param name="cancellationToken">An optional caller cancellation token.</param>
    /// <returns>A <see cref="ValueTask"/> representing the send operation.</returns>
    public static ValueTask SendAsync<TState>(
        this IConnection connection,
        TState state,
        Func<IConnection, TState, int> packetBuilder,
        CancellationToken cancellationToken)
    {
        var disconnectToken = connection.DisconnectToken;
        if (!connection.Connected || disconnectToken.IsCancellationRequested)
        {
            return ValueTask.CompletedTask;
        }

        var (linkedCts, effectiveToken) = CreateEffectiveToken(disconnectToken, cancellationToken);
        Task<IDisposable> lockTask;
        try
        {
            lockTask = connection.OutputLock.LockAsync(effectiveToken).AsTask();
        }
        catch (OperationCanceledException) when (disconnectToken.IsCancellationRequested || !connection.Connected)
        {
            linkedCts?.Dispose();
            return ValueTask.CompletedTask;
        }
        catch (Exception ex)
        {
            linkedCts?.Dispose();
            return ValueTask.FromException(ex);
        }

        if (!lockTask.IsCompletedSuccessfully)
        {
            return SendSlowAsync(
                connection,
                state,
                packetBuilder,
                lockTask,
                disconnectToken,
                effectiveToken,
                linkedCts);
        }

        // Guaranteed non-blocking because lockTask.IsCompletedSuccessfully is true.
#pragma warning disable VSTHRD103
        var lockGuard = lockTask.Result;
#pragma warning restore VSTHRD103
        return WriteAndFlushLocked(
            connection,
            state,
            packetBuilder,
            lockGuard,
            disconnectToken,
            effectiveToken,
            linkedCts);
    }

    private static (CancellationTokenSource? LinkedCts, CancellationToken EffectiveToken) CreateEffectiveToken(
        CancellationToken disconnectToken,
        CancellationToken cancellationToken)
    {
        if (cancellationToken.CanBeCanceled && disconnectToken.CanBeCanceled)
        {
            var linked = CancellationTokenSource.CreateLinkedTokenSource(disconnectToken, cancellationToken);
            return (linked, linked.Token);
        }

        return (null, cancellationToken.CanBeCanceled ? cancellationToken : disconnectToken);
    }

    private static ValueTask WriteAndFlushLocked<TState>(
        IConnection connection,
        TState state,
        Func<IConnection, TState, int> packetBuilder,
        IDisposable lockGuard,
        CancellationToken disconnectToken,
        CancellationToken effectiveToken,
        CancellationTokenSource? linkedCts)
    {
        try
        {
            if (!connection.Connected || disconnectToken.IsCancellationRequested)
            {
                lockGuard.Dispose();
                linkedCts?.Dispose();
                return ValueTask.CompletedTask;
            }

            var length = packetBuilder(connection, state);
            if (length <= 0)
            {
                lockGuard.Dispose();
                linkedCts?.Dispose();
                return ValueTask.CompletedTask;
            }

            connection.Output.Advance(length);
            var flushTask = connection.Output.FlushAsync(effectiveToken);
            if (flushTask.IsCompletedSuccessfully)
            {
                // Guaranteed non-blocking and required to consume Pipe's IValueTaskSource token.
#pragma warning disable VSTHRD103
                _ = flushTask.GetAwaiter().GetResult();
#pragma warning restore VSTHRD103
                lockGuard.Dispose();
                linkedCts?.Dispose();
                return ValueTask.CompletedTask;
            }

            return CompleteFlushAsync(flushTask, lockGuard, connection, disconnectToken, linkedCts);
        }
        catch (OperationCanceledException) when (disconnectToken.IsCancellationRequested || !connection.Connected)
        {
            lockGuard.Dispose();
            linkedCts?.Dispose();
            return ValueTask.CompletedTask;
        }
        catch (Exception ex)
        {
            lockGuard.Dispose();
            linkedCts?.Dispose();
            return ValueTask.FromException(ex);
        }
    }

    private static async ValueTask CompleteFlushAsync(
        ValueTask<FlushResult> flushTask,
        IDisposable lockGuard,
        IConnection connection,
        CancellationToken disconnectToken,
        CancellationTokenSource? linkedCts)
    {
        try
        {
            using (linkedCts)
            using (lockGuard)
            {
                var flushResult = await flushTask.ConfigureAwait(false);
                if (flushResult.IsCanceled || flushResult.IsCompleted)
                {
                    return;
                }
            }
        }
        catch (OperationCanceledException) when (disconnectToken.IsCancellationRequested || !connection.Connected)
        {
            // Disconnect canceled the pending flush; exit cleanly.
        }
    }

    private static async ValueTask SendSlowAsync<TState>(
        IConnection connection,
        TState state,
        Func<IConnection, TState, int> packetBuilder,
        Task<IDisposable> lockTask,
        CancellationToken disconnectToken,
        CancellationToken effectiveToken,
        CancellationTokenSource? linkedCts)
    {
        try
        {
            using (linkedCts)
#pragma warning disable VSTHRD003
            using (await lockTask.ConfigureAwait(false))
#pragma warning restore VSTHRD003
            {
                if (!connection.Connected || disconnectToken.IsCancellationRequested)
                {
                    return;
                }

                var length = packetBuilder(connection, state);
                if (length > 0)
                {
                    connection.Output.Advance(length);
                    var flushResult = await connection.Output.FlushAsync(effectiveToken).ConfigureAwait(false);
                    if (flushResult.IsCanceled || flushResult.IsCompleted)
                    {
                        return;
                    }
                }
            }
        }
        catch (OperationCanceledException) when (disconnectToken.IsCancellationRequested || !connection.Connected)
        {
            // Disconnect canceled the lock wait or pending flush; exit cleanly.
        }
    }
}

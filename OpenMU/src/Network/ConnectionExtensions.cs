// <copyright file="ConnectionExtensions.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network;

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
    {
        return connection.SendAsync(packetBuilder, CancellationToken.None);
    }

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
    public static async ValueTask SendAsync(
        this IConnection connection,
        Func<int> packetBuilder,
        CancellationToken cancellationToken)
    {
        if (!connection.Connected)
        {
            return;
        }

        var disconnectToken = connection.DisconnectToken;
        using var linkedCts = cancellationToken.CanBeCanceled && disconnectToken.CanBeCanceled
            ? CancellationTokenSource.CreateLinkedTokenSource(disconnectToken, cancellationToken)
            : null;
        var effectiveToken = linkedCts?.Token
            ?? (cancellationToken.CanBeCanceled ? cancellationToken : disconnectToken);

        try
        {
            using var l = await connection.OutputLock.LockAsync(effectiveToken).ConfigureAwait(false);
            if (!connection.Connected || disconnectToken.IsCancellationRequested)
            {
                return;
            }

            var length = packetBuilder();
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
        catch (OperationCanceledException) when (disconnectToken.IsCancellationRequested || !connection.Connected)
        {
            // Disconnect canceled the lock wait or pending flush; exit cleanly.
        }
    }
}
// <copyright file="TradeParticipants.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 职责：协调交易双方玩家的持久化。
// 入口：交易域操作；上游：网络或本地行为。
// 下游：PlayerPersistence；不变量：非玩家商人不持有玩家上下文锁。
namespace MUnique.OpenMU.GameLogic.PlayerActions.Trade;

internal static class TradeParticipants
{
    internal static ValueTask RunAsync(ITrader left, ITrader? right, Func<ValueTask> operation)
        => (left, right) switch
        {
            (Player a, Player b) => a.RunWithParticipantAsync(b, operation),
            (Player a, _) => a.RunPersistenceExclusiveAsync(operation),
            (_, Player b) => b.RunPersistenceExclusiveAsync(operation),
            _ => operation(),
        };

    internal static ValueTask<T> RunAsync<T>(ITrader left, ITrader? right, Func<ValueTask<T>> operation)
        => (left, right) switch
        {
            (Player a, Player b) => a.RunWithParticipantAsync(b, operation),
            (Player a, _) => a.RunPersistenceExclusiveAsync(operation),
            (_, Player b) => b.RunPersistenceExclusiveAsync(operation),
            _ => operation(),
        };

    internal static ValueTask<bool> TryRunAsync(ITrader left, ITrader? right, Func<ValueTask> operation)
        => (left, right) switch
        {
            (Player a, Player b) => a.TryRunWithParticipantAsync(b, operation),
            (Player a, _) => a.TryRunPersistenceExclusiveAsync(operation),
            (_, Player b) => b.TryRunPersistenceExclusiveAsync(operation),
            _ => RunUnscopedAsync(operation),
        };

    internal static ValueTask<(bool Executed, T? Result)> TryRunAsync<T>(
        ITrader left,
        ITrader? right,
        Func<ValueTask<T>> operation)
        => (left, right) switch
        {
            (Player a, Player b) => a.TryRunWithParticipantAsync(b, operation),
            (Player a, _) => TryRunSingleAsync(a, operation),
            (_, Player b) => TryRunSingleAsync(b, operation),
            _ => RunUnscopedAsync(operation),
        };

    private static async ValueTask<bool> RunUnscopedAsync(Func<ValueTask> operation)
    {
        await operation().ConfigureAwait(false);
        return true;
    }

    private static async ValueTask<(bool Executed, T? Result)> RunUnscopedAsync<T>(Func<ValueTask<T>> operation)
    {
        var value = await operation().ConfigureAwait(false);
        return (true, value);
    }

    private static async ValueTask<(bool Executed, T? Result)> TryRunSingleAsync<T>(
        Player player,
        Func<ValueTask<T>> operation)
    {
        T? value = default;
        var executed = await player.TryRunPersistenceExclusiveAsync(async () =>
        {
            value = await operation().ConfigureAwait(false);
        }).ConfigureAwait(false);
        return (executed, value);
    }
}

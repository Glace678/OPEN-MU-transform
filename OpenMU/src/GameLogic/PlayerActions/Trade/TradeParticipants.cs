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
}

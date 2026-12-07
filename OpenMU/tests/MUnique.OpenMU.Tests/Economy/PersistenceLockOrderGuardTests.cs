// 职责：验证顺序、重入与逆序拒绝。
// 入口：NUnit；下游：生产 PlayerPersistence。
namespace MUnique.OpenMU.Tests.Economy;

using MUnique.OpenMU.GameLogic;

[TestFixture]
public class PersistenceLockOrderGuardTests
{
    [Test]
    public async Task NestedAndOrderedScopesAsync()
    {
        var pair = await new EconomyFixture().CreateAsync(2).ConfigureAwait(false);
        var (low, high) = (pair[0], pair[1]);
        var calls = 0;
        ValueTask RecordAsync()
        {
            calls++;
            return ValueTask.CompletedTask;
        }

        await low.RunPersistenceExclusiveAsync(() => low.RunPersistenceExclusiveAsync(RecordAsync));
        await low.RunWithParticipantAsync(low, RecordAsync);
        await low.RunWithParticipantAsync(high, () => low.RunPersistenceExclusiveAsync(RecordAsync));
        await high.RunWithParticipantAsync(low, () => low.RunPersistenceExclusiveAsync(RecordAsync));
        var failure = Assert.ThrowsAsync<InvalidOperationException>(async () =>
            await high.RunPersistenceExclusiveAsync(() => low.RunPersistenceExclusiveAsync(RecordAsync)));
        Assert.That(failure!.Message, Does.Contain("cannot follow"));
        Assert.That(calls, Is.EqualTo(4));
        Assert.That(await high.RunWithParticipantAsync(low, () => ValueTask.FromResult(42)), Is.EqualTo(42));
    }
}

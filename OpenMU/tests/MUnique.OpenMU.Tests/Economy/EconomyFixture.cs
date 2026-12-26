// 职责：真实领域玩家及带计数和可控失败的内存上下文。
// 入口：经济测试；上游：NUnit；下游：内存提供器；不变量：只注入边界失败，不模拟业务结算。
namespace MUnique.OpenMU.Tests.Economy;

using System.Collections.Concurrent;
using System.Reflection;
using System.Runtime.ExceptionServices;
using System.Threading;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;

internal sealed class EconomyFixture
{
    internal List<ContextMeter> Players { get; } = [];

    internal ConcurrentBag<ContextMeter> Trades { get; } = [];

    internal bool YieldOnSave { get; set; }

    internal bool FailNextTradeSave { get; set; }

    internal bool ThrowTradeSave { get; set; }

    internal Func<Task>? NextTradeBeforeSaveAsync { get; set; }

    internal async Task<Player[]> CreateAsync(int count, Action<int, Character>? configureCharacter = null)
    {
        var original = new InMemoryPersistenceContextProvider();
        var observed = EconomyProxy.Wrap<IPersistenceContextProvider>((method, args) =>
        {
            var value = EconomyProxy.Forward(original, method, args);
            if (method.Name == nameof(IPersistenceContextProvider.CreateNewPlayerContext))
            {
                var meter = new ContextMeter((IContext)value!, this);
                this.Players.Add(meter);
                return EconomyProxy.Wrap<IPlayerContext>(meter.Invoke);
            }

            if (method.Name == nameof(IPersistenceContextProvider.CreateNewTradeContext))
            {
                var meter = new ContextMeter((IContext)value!, this)
                {
                    FailSave = this.FailNextTradeSave,
                    ThrowOnSave = this.ThrowTradeSave,
                    BeforeSaveAsync = this.NextTradeBeforeSaveAsync,
                };
                this.Trades.Add(meter);
                this.FailNextTradeSave = false;
                this.ThrowTradeSave = false;
                this.NextTradeBeforeSaveAsync = null;
                return EconomyProxy.Wrap<IContext>(meter.Invoke);
            }

            return value;
        });
        var players = new Player[count];
        players[0] = await PlayerTestHelper.CreatePlayerWithProviderAsync(
            observed,
            c => configureCharacter?.Invoke(0, c)).ConfigureAwait(false);
        for (var i = 1; i < players.Length; i++)
        {
            var index = i;
            players[i] = await PlayerTestHelper.CreatePlayerAsync(
                players[0].GameContext,
                c => configureCharacter?.Invoke(index, c)).ConfigureAwait(false);
        }

        return players;
    }

    internal static Item NewItem(Player owner, ItemDefinition? definition = null)
    {
        var item = owner.PersistenceContext.CreateNew<Item>();
        item.Definition = definition ?? new ItemDefinition { Width = 1, Height = 1 };
        item.Durability = 1;
        return item;
    }

    internal sealed class ContextMeter(IContext original, EconomyFixture fixture)
    {
        private int _active;
        internal int Calls;
        internal int SaveCalls;
        internal int Overlaps;
        internal int DisposeCalls;
        internal bool FailSave { get; set; }
        internal bool ThrowOnSave { get; set; }
        internal bool FailDelete { get; set; }
        internal bool ThrowOnDelete { get; set; }
        internal Func<Task>? BeforeSaveAsync { get; set; }
        internal HashSet<object> Attached { get; } = new(ReferenceEqualityComparer.Instance);

        internal object? Invoke(MethodInfo method, object?[]? args)
        {
            if (method.Name == nameof(IContext.CaptureTrackingState))
            {
                var restore = (Action)EconomyProxy.Forward(original, method, args)!;
                return (Action)(() =>
                {
                    restore();
                    this.Attached.Add(args![0]!);
                });
            }

            if (method.Name is not ("SaveChangesAsync" or "DeleteAsync" or "Attach" or "Detach" or "Dispose"))
            {
                var value = EconomyProxy.Forward(original, method, args);
                if (method.Name == "CreateNew" && value is Item)
                {
                    this.Attached.Add(value);
                }

                return value;
            }

            Interlocked.Increment(ref this.Calls);
            if (Interlocked.Increment(ref this._active) > 1)
            {
                Interlocked.Increment(ref this.Overlaps);
            }

            if (method.Name is "SaveChangesAsync" or "DeleteAsync")
            {
                return this.CompleteAsync(method, args);
            }

            try
            {
                var result = EconomyProxy.Forward(original, method, args);
                if (method.Name == "Attach")
                {
                    this.Attached.Add(args![0]!);
                }
                else if (method.Name == "Detach")
                {
                    this.Attached.Remove(args![0]!);
                }
                else if (method.Name == "Dispose")
                {
                    Interlocked.Increment(ref this.DisposeCalls);
                }

                return result;
            }
            finally
            {
                Interlocked.Decrement(ref this._active);
            }
        }

        private async ValueTask<bool> CompleteAsync(MethodInfo method, object?[]? args)
        {
            try
            {
                if (method.Name == "SaveChangesAsync")
                {
                    Interlocked.Increment(ref this.SaveCalls);
                }

                if (method.Name == "SaveChangesAsync" && this.BeforeSaveAsync is { } beforeSave)
                {
                    await beforeSave().ConfigureAwait(false);
                }

                if (fixture.YieldOnSave)
                {
                    await Task.Yield();
                }

                if (method.Name == "SaveChangesAsync" && this.ThrowOnSave)
                {
                    throw new InvalidOperationException("Injected persistence failure.");
                }

                if (method.Name == "SaveChangesAsync" && this.FailSave)
                {
                    return false;
                }

                if (method.Name == "DeleteAsync" && this.ThrowOnDelete)
                {
                    throw new InvalidOperationException("Injected delete failure.");
                }

                if (method.Name == "DeleteAsync" && this.FailDelete)
                {
                    return false;
                }

                var ok = await ((ValueTask<bool>)EconomyProxy.Forward(original, method, args)!).ConfigureAwait(false);
                if (ok && method.Name == "DeleteAsync")
                {
                    this.Attached.Remove(args![0]!);
                }

                return ok;
            }
            finally
            {
                Interlocked.Decrement(ref this._active);
            }
        }
    }
}

/// <summary>Forwards a real context instead of replacing its storage semantics with a test double.</summary>
public class EconomyProxy : DispatchProxy
{
    private Func<MethodInfo, object?[]?, object?> _call = null!;

    internal static T Wrap<T>(Func<MethodInfo, object?[]?, object?> call)
        where T : class
    {
        var wrapper = Create<T, EconomyProxy>();
        ((EconomyProxy)(object)wrapper)._call = call;
        return wrapper;
    }

    internal static object? Forward(object source, MethodInfo method, object?[]? args)
    {
        try
        {
            return method.Invoke(source, args);
        }
        catch (TargetInvocationException error) when (error.InnerException is { } inner)
        {
            ExceptionDispatchInfo.Capture(inner).Throw();
            throw;
        }
    }

    protected override object? Invoke(MethodInfo? targetMethod, object?[]? args)
        => this._call(targetMethod!, args);
}

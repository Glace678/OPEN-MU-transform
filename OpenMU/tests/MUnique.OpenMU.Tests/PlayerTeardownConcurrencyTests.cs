// <copyright file="PlayerTeardownConcurrencyTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.ExceptionServices;
using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.Views.Login;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>
/// Regression tests for OMU-08 world teardown serialization and lock-coordinated persistence disposal.
/// </summary>
[TestFixture]
public class PlayerTeardownConcurrencyTests
{
    private static readonly TimeSpan TestTimeout = TimeSpan.FromSeconds(5);

    /// <summary>
    /// Verifies that overlapping <see cref="Player.RemoveFromGameAsync"/>, <see cref="Player.DisconnectAsync"/>,
    /// and <see cref="Player.SetSelectedCharacterAsync"/> calls fire <see cref="Player.PlayerLeftWorld"/> once
    /// and complete duel exit and skill list disposal without throwing.
    /// </summary>
    [Test]
    public async Task ConcurrentRemoveFromGameAndDisconnectFiresPlayerLeftWorldOnceAndExitsDuelSafelyAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        await using var opponent = await PlayerTestHelper.CreatePlayerAsync(player.GameContext).ConfigureAwait(false);
        ConfigureDuelExit(player, opponent);

        await using var duelRoom = new DuelRoom(new DuelArea(), player, opponent) { State = DuelState.DuelStarted };
        player.DuelRoom = duelRoom;
        opponent.DuelRoom = duelRoom;

        var leftWorldCount = 0;
        var enteredLeftWorld = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var releaseLeftWorld = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        player.PlayerLeftWorld += async _ =>
        {
            Interlocked.Increment(ref leftWorldCount);
            enteredLeftWorld.TrySetResult();
            await releaseLeftWorld.Task.ConfigureAwait(false);
        };

        var removeTask = Task.Run(() => player.RemoveFromGameAsync().AsTask());
        try
        {
            var firstCompleted = await Task.WhenAny(enteredLeftWorld.Task, removeTask)
                .WaitAsync(TestTimeout)
                .ConfigureAwait(false);
            if (firstCompleted == removeTask)
            {
                await removeTask.ConfigureAwait(false);
            }

            await enteredLeftWorld.Task.WaitAsync(TestTimeout).ConfigureAwait(false);
            var disconnectTask = Task.Run(() => player.DisconnectAsync().AsTask());
            var setNullTask = Task.Run(() => player.SetSelectedCharacterAsync(null).AsTask());

            await Task.Delay(50).ConfigureAwait(false);
            releaseLeftWorld.TrySetResult();

            await Task.WhenAll(removeTask, disconnectTask, setNullTask).WaitAsync(TestTimeout).ConfigureAwait(false);
        }
        finally
        {
            releaseLeftWorld.TrySetResult();
        }

        Assert.That(leftWorldCount, Is.EqualTo(1));
        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(player.DuelRoom, Is.Null);
        Assert.That(player.SkillList, Is.Null);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
    }

    /// <summary>
    /// Verifies that <see cref="Player.DisposeAsync"/> blocks until an in-flight <see cref="Player.SaveProgressAsync"/>
    /// finishes, disposes <see cref="Player.PersistenceContext"/> exactly once, and guards late persistence calls.
    /// </summary>
    [Test]
    public async Task DisposeAsyncWaitsForInFlightSaveAndGuardsSubsequentPersistenceCallsAsync()
    {
        var harness = new PersistenceProbeHarness();
        var player = await PlayerTestHelper.CreatePlayerWithProviderAsync(harness.Provider).ConfigureAwait(false);
        var contextProbe = harness.SingleContext;

        var saveEntered = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var allowSaveComplete = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        contextProbe.ArmSaveBarrier(saveEntered, allowSaveComplete);

        Task<bool> saveTask;
        using (ExecutionContext.SuppressFlow())
        {
            saveTask = Task.Run(() => player.SaveProgressAsync().AsTask());
        }

        Task disposeTask;
        try
        {
            await saveEntered.Task.WaitAsync(TestTimeout).ConfigureAwait(false);

            using (ExecutionContext.SuppressFlow())
            {
                disposeTask = Task.Run(() => player.DisposeAsync().AsTask());
            }

            await Task.Delay(50).ConfigureAwait(false);
            Assert.That(disposeTask.IsCompleted, Is.False);
            Assert.That(contextProbe.DisposeCalls, Is.EqualTo(0));

            allowSaveComplete.TrySetResult();
            await Task.WhenAll(saveTask, disposeTask).WaitAsync(TestTimeout).ConfigureAwait(false);
        }
        finally
        {
            allowSaveComplete.TrySetResult();
        }

        Assert.That(await saveTask.ConfigureAwait(false), Is.True);
        Assert.That(contextProbe.DisposedWhileSaveInFlight, Is.False);
        Assert.That(contextProbe.SaveCalls, Is.EqualTo(1));
        Assert.That(contextProbe.DisposeCalls, Is.EqualTo(1));

        await player.DisposeAsync().ConfigureAwait(false);
        Assert.That(contextProbe.DisposeCalls, Is.EqualTo(1));

        var lateSaveResult = await player.SaveProgressAsync().ConfigureAwait(false);
        Assert.That(lateSaveResult, Is.False);
        Assert.That(contextProbe.SaveCalls, Is.EqualTo(1));

        var executedAfterDispose = false;
        await player.RunPersistenceExclusiveAsync(() =>
        {
            executedAfterDispose = true;
            return ValueTask.CompletedTask;
        }).ConfigureAwait(false);
        Assert.That(executedAfterDispose, Is.False);
    }

    /// <summary>
    /// Verifies that <see cref="LogoutType.CloseGame"/> executes world teardown and progress save once.
    /// </summary>
    [Test]
    public async Task CloseGameLogoutExecutesTeardownAndSaveOnceAsync()
    {
        var harness = new PersistenceProbeHarness();
        await using var player = await PlayerTestHelper.CreatePlayerWithProviderAsync(harness.Provider)
            .ConfigureAwait(false);
        var contextProbe = harness.SingleContext;

        var leftWorldCount = 0;
        player.PlayerLeftWorld += _ =>
        {
            Interlocked.Increment(ref leftWorldCount);
            return ValueTask.CompletedTask;
        };

        await new LogoutAction().LogoutAsync(player, LogoutType.CloseGame).ConfigureAwait(false);

        Assert.That(leftWorldCount, Is.EqualTo(1));
        Assert.That(contextProbe.SaveCalls, Is.EqualTo(1));
        Assert.That(player.SelectedCharacter, Is.Null);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Finished));
    }

    /// <summary>
    /// Verifies that disposing a player from a <see cref="Player.PlayerDisconnected"/> callback during a
    /// packet-scoped <see cref="LogoutType.CloseGame"/> does not deadlock on the persistence lock.
    /// </summary>
    [Test]
    public async Task CloseGameLogoutInsidePersistenceScopeDisposesWithoutDeadlockAsync()
    {
        var harness = new PersistenceProbeHarness();
        var player = await PlayerTestHelper.CreatePlayerWithProviderAsync(harness.Provider).ConfigureAwait(false);
        var contextProbe = harness.SingleContext;
        player.PlayerDisconnected += p => p.DisposeAsync();

        await player.RunPersistenceExclusiveAsync(
            () => new LogoutAction().LogoutAsync(player, LogoutType.CloseGame))
            .AsTask()
            .WaitAsync(TestTimeout)
            .ConfigureAwait(false);

        Assert.That(contextProbe.SaveCalls, Is.EqualTo(1));
        Assert.That(contextProbe.DisposeCalls, Is.EqualTo(1));
        Assert.That(await player.SaveProgressAsync().ConfigureAwait(false), Is.False);
    }

    /// <summary>
    /// Verifies that a disposed <see cref="Player"/> is not retained by lifecycle gates or game context references.
    /// </summary>
    [Test]
    public async Task DisposedPlayerIsCollectedByGarbageCollectorAsync()
    {
        var seed = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var gameContext = seed.GameContext;
        await seed.DisposeAsync().ConfigureAwait(false);

        var playerRef = await CreateDisconnectAndDisposePlayerAsync(gameContext).ConfigureAwait(false);

        var collected = false;
        for (var attempt = 0; attempt < 5; attempt++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            if (!playerRef.TryGetTarget(out _))
            {
                collected = true;
                break;
            }
        }

        Assert.That(collected, Is.True, "Disposed player instance was still rooted after full GC.");
        Assert.That(gameContext.PlayerCount, Is.EqualTo(0));
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<WeakReference<Player>> CreateDisconnectAndDisposePlayerAsync(IGameContext gameContext)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(gameContext).ConfigureAwait(false);
        await gameContext.AddPlayerAsync(player).ConfigureAwait(false);
        await new LogoutAction().LogoutAsync(player, LogoutType.CloseGame).ConfigureAwait(false);
        await player.DisposeAsync().ConfigureAwait(false);
        return new WeakReference<Player>(player);
    }

    private static void ConfigureDuelExit(Player player, Player opponent)
    {
        player.Id = 1;
        opponent.Id = 2;
        var exitGate = new ExitGate
        {
            Map = player.CurrentMap!.Definition,
            IsSpawnGate = true,
            X1 = 10,
            X2 = 10,
            Y1 = 10,
            Y2 = 10,
        };
        player.CurrentMap.Definition.ExitGates.Add(exitGate);
        var duelConfig = new Mock<DuelConfiguration>();
        duelConfig.SetupAllProperties();
        duelConfig.Object.Exit = exitGate;
        player.GameContext.Configuration.DuelConfiguration = duelConfig.Object;
    }

    private sealed class PersistenceProbeHarness
    {
        private readonly InMemoryPersistenceContextProvider _inner = new();
        private readonly List<PlayerContextProbe> _contexts = new();

        public PersistenceProbeHarness()
        {
            this.Provider = MethodProxy.Create<IPersistenceContextProvider>(this.InvokeProvider);
        }

        public IPersistenceContextProvider Provider { get; }

        public PlayerContextProbe SingleContext => this._contexts[^1];

        private object? InvokeProvider(MethodInfo method, object?[]? args)
        {
            var result = MethodProxy.Forward(this._inner, method, args);
            if (method.Name == nameof(IPersistenceContextProvider.CreateNewPlayerContext))
            {
                var probe = new PlayerContextProbe((IPlayerContext)result!);
                this._contexts.Add(probe);
                return MethodProxy.Create<IPlayerContext>(probe.Invoke);
            }

            return result;
        }
    }

    private sealed class PlayerContextProbe
    {
        private readonly IPlayerContext _inner;
        private int _saveInFlight;
        private int _isDisposed;
        private TaskCompletionSource? _saveEntered;
        private TaskCompletionSource? _allowSaveComplete;

        public PlayerContextProbe(IPlayerContext inner)
        {
            this._inner = inner;
        }

        public int SaveCalls { get; private set; }

        public int DisposeCalls { get; private set; }

        public bool DisposedWhileSaveInFlight { get; private set; }

        public void ArmSaveBarrier(TaskCompletionSource saveEntered, TaskCompletionSource allowSaveComplete)
        {
            this._saveEntered = saveEntered;
            this._allowSaveComplete = allowSaveComplete;
        }

        public object? Invoke(MethodInfo method, object?[]? args)
        {
            if (method.Name == nameof(IDisposable.Dispose))
            {
                this.DisposeCalls++;
                if (Volatile.Read(ref this._saveInFlight) > 0)
                {
                    this.DisposedWhileSaveInFlight = true;
                }

                Volatile.Write(ref this._isDisposed, 1);
                this._inner.Dispose();
                return null;
            }

            if (method.Name == nameof(IContext.SaveChangesAsync))
            {
                return this.SaveChangesAsync((CancellationToken)args![0]!);
            }

            return MethodProxy.Forward(this._inner, method, args);
        }

        private async ValueTask<bool> SaveChangesAsync(CancellationToken cancellationToken)
        {
            if (Volatile.Read(ref this._isDisposed) != 0)
            {
                throw new ObjectDisposedException(nameof(IPlayerContext));
            }

            this.SaveCalls++;
            Interlocked.Increment(ref this._saveInFlight);
            try
            {
                var entered = Interlocked.Exchange(ref this._saveEntered, null);
                var release = Interlocked.Exchange(ref this._allowSaveComplete, null);
                if (entered is not null && release is not null)
                {
                    entered.TrySetResult();
                    await release.Task.ConfigureAwait(false);
                }

                return await this._inner.SaveChangesAsync(cancellationToken).ConfigureAwait(false);
            }
            finally
            {
                Interlocked.Decrement(ref this._saveInFlight);
            }
        }
    }

    private class MethodProxy : DispatchProxy
    {
        private Func<MethodInfo, object?[]?, object?> _handler = null!;

        public static T Create<T>(Func<MethodInfo, object?[]?, object?> handler)
            where T : class
        {
            var proxy = DispatchProxy.Create<T, MethodProxy>();
            ((MethodProxy)(object)proxy)._handler = handler;
            return proxy;
        }

        public static object? Forward(object target, MethodInfo method, object?[]? args)
        {
            try
            {
                return method.Invoke(target, args);
            }
            catch (TargetInvocationException ex) when (ex.InnerException is not null)
            {
                ExceptionDispatchInfo.Capture(ex.InnerException).Throw();
                return null;
            }
        }

        protected override object? Invoke(MethodInfo? targetMethod, object?[]? args)
            => this._handler(targetMethod!, args);
    }
}

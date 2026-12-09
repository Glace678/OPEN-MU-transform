// <copyright file="MuHelperLifecycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.Views.MuHelper;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;
using Basic = MUnique.OpenMU.Persistence.BasicModel;

/// <summary>Exercises the production MU Helper timer, charging, cancellation and restart contract.</summary>
[TestFixture]
public class MuHelperLifecycleTests
{
    private const int StartingZen = 1000;
    private const int Charge = 50;

    private static readonly TimeSpan WaitLimit = TimeSpan.FromSeconds(5);

    /// <summary>An unexpected collection failure retires the run and does not charge for the failed lookup.</summary>
    [Test]
    public async Task FailedCollectionRetiresAndCanRestartAsync()
    {
        var attempted = NewSignal();
        var stopped = NewSignal();
        var costReads = 0;
        var costStages = new Mock<IList<int>>();
        costStages.SetupGet(stages => stages.Count).Returns(1);
        costStages.SetupGet(stages => stages[0]).Returns(() =>
        {
            if (Interlocked.Increment(ref costReads) == 2)
            {
                attempted.TrySetResult();
                throw new InvalidOperationException("Test: transient stage lookup failure.");
            }

            return 5;
        });
        var clock = new ManualVirtualTimeProvider();
        var config = new MuHelperConfiguration
        {
            PayInterval = TimeSpan.FromMilliseconds(50),
            CostPerStage = costStages.Object,
        };
        await using var context = CreateGame(clock, config);
        await using var player = await CreatePlayerAsync(context).ConfigureAwait(false);
        var view = StatusView(player);
        SignalWhenStopped(view, stopped);

        Assert.That(await player.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes![Stats.IsMuHelperActive], Is.EqualTo(1));
        clock.Advance(config.PayInterval);
        await attempted.Task.WaitAsync(WaitLimit).ConfigureAwait(false);
        await stopped.Task.WaitAsync(WaitLimit).ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.Zero);
        Assert.That(player.Money, Is.EqualTo(StartingZen - Charge));

        Assert.That(await player.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.EqualTo(1));
        await player.MuHelper.StopAsync().ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.Zero);
        Assert.That(player.Money, Is.EqualTo(StartingZen - (2 * Charge)));
        view.Verify(status => status.StopAsync(), Times.Exactly(2));
    }

    /// <summary>A loop returning before the first timer wait must still clear the published run.</summary>
    [Test]
    public async Task ImmediatelyEndedRunDoesNotLeaveStickyActiveStateAsync()
    {
        var config = new MuHelperConfiguration { PayInterval = TimeSpan.Zero, CostPerStage = [] };
        await using var context = CreateGame(new ManualVirtualTimeProvider(), config);
        await using var player = await CreatePlayerAsync(context).ConfigureAwait(false);
        var stopped = NewSignal();
        var view = StatusView(player);
        SignalWhenStopped(view, stopped);

        Assert.That(await player.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        await stopped.Task.WaitAsync(WaitLimit).ConfigureAwait(false);
        Assert.That(player.Attributes![Stats.IsMuHelperActive], Is.Zero);
        config.PayInterval = TimeSpan.FromMinutes(1);
        Assert.That(await player.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.EqualTo(1));
        await player.MuHelper.StopAsync().ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.Zero);
        view.Verify(status => status.StopAsync(), Times.Exactly(2));
    }

    /// <summary>Explicit stops join the in-flight collection before another run can become active.</summary>
    [Test]
    public async Task StopsAndRestartDoNotOverlapRunOwnershipAsync()
    {
        var clock = new ManualVirtualTimeProvider();
        var config = new MuHelperConfiguration { PayInterval = TimeSpan.FromSeconds(1), CostPerStage = [5] };
        await using var context = CreateGame(clock, config);
        await using var player = await CreatePlayerAsync(context).ConfigureAwait(false);
        var view = StatusView(player);
        var collectionEntered = NewSignal();
        var finishCollection = NewSignal();
        PauseSecondCharge(view, collectionEntered, finishCollection);
        Assert.That(await player.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        var firstStop = Task.CompletedTask;
        var concurrentStop = Task.CompletedTask;
        try
        {
            clock.Advance(config.PayInterval);
            await collectionEntered.Task.WaitAsync(WaitLimit).ConfigureAwait(false);
            firstStop = player.MuHelper.StopAsync().AsTask();
            concurrentStop = player.MuHelper.StopAsync().AsTask();
            Assert.That(await player.MuHelper.TryStartAsync().AsTask().WaitAsync(WaitLimit).ConfigureAwait(false),
                Is.False);
            Assert.That(firstStop.IsCompleted, Is.False);
            Assert.That(concurrentStop.IsCompleted, Is.False);
        }
        finally
        {
            finishCollection.TrySetResult();
            await Task.WhenAll(firstStop, concurrentStop).WaitAsync(WaitLimit).ConfigureAwait(false);
        }

        Assert.That(player.Attributes![Stats.IsMuHelperActive], Is.Zero);
        view.Verify(status => status.StopAsync(), Times.Once);
        Assert.That(await player.MuHelper.TryStartAsync().ConfigureAwait(false), Is.True);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.EqualTo(1));
        await player.MuHelper.StopAsync().ConfigureAwait(false);
        Assert.That(player.Attributes[Stats.IsMuHelperActive], Is.Zero);
        Assert.That(player.Money, Is.EqualTo(StartingZen - (3 * Charge)));
        view.Verify(status => status.StopAsync(), Times.Exactly(2));
    }

    private static GameContext CreateGame(TimeProvider clock, MuHelperConfiguration helperConfig)
    {
        var config = new Basic.GameConfiguration
        {
            MaximumPartySize = 5,
            RecoveryInterval = int.MaxValue,
            MaximumInventoryMoney = int.MaxValue,
            ItemDropDuration = TimeSpan.FromMinutes(1),
        };
        config.Maps.Add(new Basic.GameMapDefinition { TerrainData = new byte[ushort.MaxValue + 3] });
        var initializer = new MapInitializer(
            config,
            NullLogger<MapInitializer>.Instance,
            NullDropGenerator.Instance,
            null);
        var logs = NullLoggerFactory.Instance;
        var context = new GameContext(
            config,
            new InMemoryPersistenceContextProvider(),
            initializer,
            logs,
            new PlugInManager(null, logs, null, null),
            NullDropGenerator.Instance,
            new ConfigurationChangeMediator()) { TimeProvider = clock };
        initializer.PlugInManager = context.PlugInManager;
        initializer.PathFinderPool = context.PathFinderPool;
        context.FeaturePlugIns.AddPlugIn(new MuHelperFeaturePlugIn { Configuration = helperConfig }, true);
        return context;
    }

    private static async ValueTask<Player> CreatePlayerAsync(GameContext context)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync(context).ConfigureAwait(false);
        player.Attributes![Stats.Level] = 10;
        player.Money = StartingZen;
        return player;
    }

    private static Mock<IMuHelperStatusUpdatePlugIn> StatusView(Player player)
        => Mock.Get(player.ViewPlugIns.GetPlugIn<IMuHelperStatusUpdatePlugIn>()!);

    private static TaskCompletionSource NewSignal() => new(TaskCreationOptions.RunContinuationsAsynchronously);

    private static void SignalWhenStopped(Mock<IMuHelperStatusUpdatePlugIn> view, TaskCompletionSource stopped)
        => view.Setup(status => status.StopAsync()).Callback(() => stopped.TrySetResult())
            .Returns(ValueTask.CompletedTask);

    private static void PauseSecondCharge(
        Mock<IMuHelperStatusUpdatePlugIn> view,
        TaskCompletionSource entered,
        TaskCompletionSource release)
    {
        var chargeCount = 0;
        view.Setup(status => status.ConsumeMoneyAsync(Charge)).Returns(() =>
        {
            if (Interlocked.Increment(ref chargeCount) == 2)
            {
                entered.TrySetResult();
                return new ValueTask(release.Task);
            }

            return ValueTask.CompletedTask;
        });
    }
}

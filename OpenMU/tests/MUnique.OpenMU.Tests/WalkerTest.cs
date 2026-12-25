// <copyright file="WalkerTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Tests for the <see cref="Walker"/>.
/// </summary>
[TestFixture]
public class WalkerTest
{
    private static readonly Point StartPoint = new(100, 100);

    /// <summary>
    /// Tests that starting a walk while another one is still running does not leave the previous walk
    /// loop behind. A loop which is orphaned this way used to keep its own (never cancelled) token,
    /// find no step to take, and then retry without ever awaiting anything - spinning a CPU core for
    /// the lifetime of the process and keeping the walk supporter alive with it.
    /// </summary>
    [Test]
    public async Task StartingASecondWalkDoesNotLeaveASpinningLoopAsync()
    {
        var supporter = new TestWalkSupporter();
        using var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(1));

        // Deliberately start twice without a StopAsync in between - that is the caller mistake which
        // stranded the first loop.
        var firstToken = await walker.InitializeWalkToAsync(new Point(110, 100), CreateSteps()).ConfigureAwait(false);
        await walker.StartWalkAsync(firstToken).ConfigureAwait(false);

        var secondToken = await walker.InitializeWalkToAsync(new Point(120, 100), CreateSteps()).ConfigureAwait(false);
        await walker.StartWalkAsync(secondToken).ConfigureAwait(false);

        await AssertNoLoopKeepsPollingAsync(supporter).ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that starting the very same walk twice does not leave the first loop behind either. This
    /// is the orphaning path which does not go through <see cref="Walker.InitializeWalkToAsync"/>, so
    /// it is only <see cref="Walker.StartWalkAsync"/> itself which can still end the previous loop.
    /// </summary>
    [Test]
    public async Task StartingTheSameWalkTwiceDoesNotLeaveASpinningLoopAsync()
    {
        var supporter = new TestWalkSupporter();
        using var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(1));

        var token = await walker.InitializeWalkToAsync(new Point(110, 100), CreateSteps()).ConfigureAwait(false);
        await walker.StartWalkAsync(token).ConfigureAwait(false);
        await walker.StartWalkAsync(token).ConfigureAwait(false);

        await AssertNoLoopKeepsPollingAsync(supporter).ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that concurrent walk requests for the same walker leave no loop behind. This is the shape
    /// the production bug actually had: several requests for the same object overlap, so a loop can be
    /// on its way into a stop while a newer walk is already installed. Every iteration starts its walk
    /// twice, so each one strands a loop unless the walker ends it.
    /// </summary>
    [Test]
    public async Task ConcurrentWalkRestartsLeaveNoRunningLoopAsync()
    {
        var supporter = new TestWalkSupporter();
        using var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(1));

        var tasks = new Task[8];
        for (var t = 0; t < tasks.Length; t++)
        {
            tasks[t] = Task.Run(async () =>
            {
                for (var i = 0; i < 50; i++)
                {
                    var token = await walker.InitializeWalkToAsync(new Point(110, 100), CreateSteps()).ConfigureAwait(false);

                    // Twice on purpose. A single start would lose the race against the other tasks
                    // most of the time - StartWalkAsync returns early once another task initialized
                    // its own walk in between - and then no loop would ever be started to strand.
                    await walker.StartWalkAsync(token).ConfigureAwait(false);
                    await walker.StartWalkAsync(token).ConfigureAwait(false);
                }
            });
        }

        await Task.WhenAll(tasks).ConfigureAwait(false);
        await walker.StopAsync().ConfigureAwait(false);

        await AssertNoLoopKeepsPollingAsync(supporter).ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that a walk loop ends when the walker is disposed while a walk is still in progress.
    /// </summary>
    [Test]
    public async Task DisposingWhileWalkingEndsTheLoopAsync()
    {
        var supporter = new TestWalkSupporter();
        var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(1));

        var token = await walker.InitializeWalkToAsync(new Point(110, 100), CreateSteps()).ConfigureAwait(false);
        await walker.StartWalkAsync(token).ConfigureAwait(false);

        walker.Dispose();

        await AssertNoLoopKeepsPollingAsync(supporter).ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that a walk executes steps in exact order, updates Position and Rotation, and clears
    /// <see cref="Walker.CurrentTarget"/> after the final step's delay completes.
    /// </summary>
    [Test]
    public async Task WalkExecutesStepsInOrderAndUpdatesPositionRotationAndTargetAsync()
    {
        var scheduler = new WalkScheduler(shardCount: 4);
        var supporter = new RecordingWalkSupporter();
        using var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(15), scheduler);

        var steps = new WalkingStep[]
        {
            new(new Point(100, 100), new Point(101, 100), Direction.East),
            new(new Point(101, 100), new Point(102, 101), Direction.SouthEast),
            new(new Point(102, 101), new Point(102, 102), Direction.South),
            new(new Point(102, 102), new Point(101, 102), Direction.West),
        };

        var target = new Point(101, 102);
        var token = await walker.InitializeWalkToAsync(target, steps).ConfigureAwait(false);
        Assert.That(walker.CurrentTarget, Is.EqualTo(target));

        await walker.StartWalkAsync(token).ConfigureAwait(false);
        await WaitUntilAsync(() => walker.CurrentTarget == default, TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(supporter.RecordedPositions, Is.EqualTo(new[]
        {
            new Point(101, 100),
            new Point(102, 101),
            new Point(102, 102),
            new Point(101, 102),
        }));
        Assert.That(supporter.RecordedRotations, Is.EqualTo(new[]
        {
            Direction.East,
            Direction.SouthEast,
            Direction.South,
            Direction.West,
        }));
        Assert.That(scheduler.ScheduledCount, Is.Zero);
        Assert.That(scheduler.ActiveTimerCount, Is.Zero);
    }

    /// <summary>
    /// Tests that <see cref="Walker"/> preserves <c>lastOffset</c> drift compensation and catches up
    /// immediately when a slow step causes <c>nextDelay &lt;= TimeSpan.Zero</c>.
    /// </summary>
    [Test]
    public async Task DriftCompensationCatchesUpImmediatelyWhenStepOvershootsAsync()
    {
        var scheduler = new WalkScheduler(shardCount: 4);
        var timestamps = new List<long>();
        var stepIndex = 0;
        var supporter = new RecordingWalkSupporter
        {
            OnPositionChanged = _ =>
            {
                var current = Interlocked.Increment(ref stepIndex);
                timestamps.Add(System.Diagnostics.Stopwatch.GetTimestamp());
                if (current == 1)
                {
                    Thread.Sleep(55);
                }
            },
        };

        using var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(20), scheduler);
        var token = await walker.InitializeWalkToAsync(new Point(104, 100), CreateSteps()).ConfigureAwait(false);
        await walker.StartWalkAsync(token).ConfigureAwait(false);

        await WaitUntilAsync(() => walker.CurrentTarget == default, TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        Assert.That(timestamps.Count, Is.EqualTo(4));
        var gapBetweenStep2AndStep3 = System.Diagnostics.Stopwatch.GetElapsedTime(timestamps[1], timestamps[2]);
        Assert.That(gapBetweenStep2AndStep3, Is.LessThan(TimeSpan.FromMilliseconds(15)));
    }

    /// <summary>
    /// Tests that re-entrant calls to <see cref="Walker.StopAsync"/>, <see cref="Walker.InitializeWalkToAsync"/>
    /// plus <see cref="Walker.StartWalkAsync"/>, and <see cref="Walker.Dispose"/> from inside a Position setter
    /// do not deadlock or cancel a newer walk.
    /// </summary>
    [Test]
    public async Task ReentrantCallsFromPositionCallbackDoNotDeadlockOrCancelNewerWalkAsync()
    {
        var scheduler = new WalkScheduler(shardCount: 4);

        // Case 1: Re-entrant StopAsync.
        var stopSupporter = new RecordingWalkSupporter();
        using var stopWalker = new Walker(stopSupporter.Object, _ => TimeSpan.FromMilliseconds(5), scheduler);
        stopSupporter.OnPositionChanged = position => stopWalker.StopAsync().GetAwaiter().GetResult();
        var stopToken = await stopWalker
            .InitializeWalkToAsync(new Point(104, 100), CreateSteps())
            .ConfigureAwait(false);
        await stopWalker.StartWalkAsync(stopToken).ConfigureAwait(false);
        await WaitUntilAsync(() => stopWalker.CurrentTarget == default, TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(stopSupporter.RecordedPositions.Count, Is.EqualTo(1));

        // Case 2: Re-entrant InitializeWalkToAsync + StartWalkAsync replaces walk without losing newer walk.
        var restartSupporter = new RecordingWalkSupporter();
        using var restartWalker = new Walker(restartSupporter.Object, _ => TimeSpan.FromMilliseconds(5), scheduler);
        var restarted = 0;
        var secondTarget = new Point(52, 50);
        var secondSteps = new WalkingStep[]
        {
            new(new Point(50, 50), new Point(51, 50), Direction.East),
            new(new Point(51, 50), new Point(52, 50), Direction.East),
        };
        restartSupporter.OnPositionChanged = position =>
        {
            if (Interlocked.Exchange(ref restarted, 1) == 0)
            {
                var nextToken = restartWalker
                    .InitializeWalkToAsync(secondTarget, secondSteps)
                    .GetAwaiter()
                    .GetResult();
                restartWalker.StartWalkAsync(nextToken).GetAwaiter().GetResult();
            }
        };
        var firstToken = await restartWalker
            .InitializeWalkToAsync(new Point(104, 100), CreateSteps())
            .ConfigureAwait(false);
        await restartWalker.StartWalkAsync(firstToken).ConfigureAwait(false);
        await WaitUntilAsync(
            () => restartWalker.CurrentTarget == default && restartSupporter.Position == secondTarget,
            TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(restartSupporter.Position, Is.EqualTo(secondTarget));

        // Case 3: Re-entrant Dispose.
        var disposeSupporter = new RecordingWalkSupporter();
        var disposeWalker = new Walker(disposeSupporter.Object, _ => TimeSpan.FromMilliseconds(5), scheduler);
        disposeSupporter.OnPositionChanged = _ => disposeWalker.Dispose();
        var disposeToken = await disposeWalker
            .InitializeWalkToAsync(new Point(104, 100), CreateSteps())
            .ConfigureAwait(false);
        await disposeWalker.StartWalkAsync(disposeToken).ConfigureAwait(false);
        await WaitUntilAsync(() => disposeWalker.CurrentTarget == default, TimeSpan.FromSeconds(5)).ConfigureAwait(false);
        Assert.That(disposeSupporter.RecordedPositions.Count, Is.EqualTo(1));
        Assert.That(scheduler.ActiveTimerCount, Is.Zero);
    }

    /// <summary>
    /// Tests that <see cref="Walker.GetDirectionsAsync"/> and <see cref="Walker.GetStepsAsync"/> write
    /// exact buffered data into caller buffers with zero heap allocations, and that
    /// <see cref="Walker.AbortPendingAsync"/> respects the walk token.
    /// </summary>
    [Test]
    public async Task GetDirectionsAndGetStepsCopyExactDataWithZeroAllocationsAsync()
    {
        var supporter = new RecordingWalkSupporter();
        using var walker = new Walker(supporter.Object, _ => TimeSpan.FromMilliseconds(10));
        var steps = new WalkingStep[]
        {
            new(new Point(10, 10), new Point(11, 10), Direction.East),
            new(new Point(11, 10), new Point(11, 11), Direction.South),
            new(new Point(11, 11), new Point(10, 11), Direction.West),
        };

        var token = await walker.InitializeWalkToAsync(new Point(10, 11), steps).ConfigureAwait(false);

        var directionBuffer = new Direction[4];
        var stepBuffer = new WalkingStep[4];
        var truncatedDirections = new Direction[2];
        var truncatedSteps = new WalkingStep[2];

        var directionCount = await walker.GetDirectionsAsync(directionBuffer).ConfigureAwait(false);
        var stepCount = await walker.GetStepsAsync(stepBuffer).ConfigureAwait(false);
        Assert.That(directionCount, Is.EqualTo(3));
        Assert.That(stepCount, Is.EqualTo(3));
        Assert.That(directionBuffer[..3], Is.EqualTo(new[] { Direction.West, Direction.South, Direction.East }));
        Assert.That(stepBuffer[..3], Is.EqualTo(new[] { steps[2], steps[1], steps[0] }));

        var truncatedDirCount = await walker.GetDirectionsAsync(truncatedDirections).ConfigureAwait(false);
        var truncatedStepCount = await walker.GetStepsAsync(truncatedSteps).ConfigureAwait(false);
        Assert.That(truncatedDirCount, Is.EqualTo(2));
        Assert.That(truncatedStepCount, Is.EqualTo(2));
        Assert.That(truncatedDirections, Is.EqualTo(new[] { Direction.West, Direction.South }));
        Assert.That(truncatedSteps, Is.EqualTo(new[] { steps[2], steps[1] }));

        // Measure zero allocations on steady-state calls.
        var before = GC.GetAllocatedBytesForCurrentThread();
        for (var i = 0; i < 64; i++)
        {
            _ = walker.GetDirectionsAsync(directionBuffer).Result;
            _ = walker.GetStepsAsync(stepBuffer).Result;
        }

        var allocated = GC.GetAllocatedBytesForCurrentThread() - before;
        Assert.That(allocated, Is.Zero);

        // Mismatched AbortPendingAsync leaves walk intact; matching token clears it.
        await walker.AbortPendingAsync(Guid.CreateVersion7()).ConfigureAwait(false);
        Assert.That(walker.CurrentTarget, Is.EqualTo(new Point(10, 11)));
        await walker.AbortPendingAsync(token).ConfigureAwait(false);
        Assert.That(walker.CurrentTarget, Is.EqualTo(default(Point)));
    }

    /// <summary>
    /// Tests that many concurrent walkers share at most <see cref="WalkScheduler.ShardCount"/> timers,
    /// drain cleanly beyond the per-callback batch limit, and dispose all shard timers once idle.
    /// </summary>
    [Test]
    public async Task SharedWalkSchedulerBoundsActiveTimersAndDisposesWhenIdleAsync()
    {
        var scheduler = new WalkScheduler(shardCount: 4);
        const int walkerCount = 80;
        var supporters = new RecordingWalkSupporter[walkerCount];
        var walkers = new Walker[walkerCount];
        var target = new Point(104, 100);

        try
        {
            for (var i = 0; i < walkerCount; i++)
            {
                supporters[i] = new RecordingWalkSupporter();
                walkers[i] = new Walker(supporters[i].Object, _ => TimeSpan.FromMilliseconds(15), scheduler);
                var token = await walkers[i].InitializeWalkToAsync(target, CreateSteps()).ConfigureAwait(false);
                await walkers[i].StartWalkAsync(token).ConfigureAwait(false);
            }

            Assert.That(scheduler.ActiveTimerCount, Is.LessThanOrEqualTo(scheduler.ShardCount));

            await WaitUntilAsync(
                () => walkers.All(w => w.CurrentTarget == default),
                TimeSpan.FromSeconds(10)).ConfigureAwait(false);

            foreach (var supporter in supporters)
            {
                Assert.That(supporter.Position, Is.EqualTo(target));
                Assert.That(supporter.RecordedPositions.Count, Is.EqualTo(4));
            }

            Assert.That(scheduler.ScheduledCount, Is.Zero);
            Assert.That(scheduler.ActiveTimerCount, Is.Zero);
        }
        finally
        {
            foreach (var walker in walkers)
            {
                walker?.Dispose();
            }
        }
    }

    private static async Task WaitUntilAsync(Func<bool> condition, TimeSpan timeout)
    {
        var start = System.Diagnostics.Stopwatch.GetTimestamp();
        while (!condition())
        {
            if (System.Diagnostics.Stopwatch.GetElapsedTime(start) > timeout)
            {
                Assert.Fail("Condition was not satisfied within timeout.");
            }

            await Task.Delay(5).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Asserts that no walk loop is still running, by letting every started walk drain and then
    /// counting how often the supporter is polled while the walker should be idle. A stranded loop
    /// re-reads <see cref="IAttackable.IsAlive"/> through ShouldWalkerStop on every single pass, so
    /// it racks up hundreds of thousands of reads in this window; a finished walker reads none.
    /// </summary>
    /// <param name="supporter">The supporter which counts the reads.</param>
    private static async Task AssertNoLoopKeepsPollingAsync(TestWalkSupporter supporter)
    {
        await Task.Delay(500).ConfigureAwait(false);

        var readsBefore = supporter.IsAliveReadCount;
        await Task.Delay(200).ConfigureAwait(false);
        var readsDuringIdleWindow = supporter.IsAliveReadCount - readsBefore;

        Assert.That(readsDuringIdleWindow, Is.LessThan(10));
    }

    private static Memory<WalkingStep> CreateSteps()
    {
        var steps = new WalkingStep[4];
        var current = StartPoint;
        for (var i = 0; i < steps.Length; i++)
        {
            var next = new Point((byte)(current.X + 1), current.Y);
            steps[i] = new WalkingStep(current, next, Direction.East);
            current = next;
        }

        return steps;
    }

    /// <summary>
    /// A minimal walk supporter which counts how often the walker asked whether it is still alive.
    /// <see cref="Walker"/> only ever touches <see cref="ILocateable.Position"/> and, through
    /// <see cref="LocateableExtensions.IsActive"/>, <see cref="IAttackable.IsAlive"/> and
    /// <see cref="IAttackable.IsTeleporting"/> - everything else the two interfaces carry is left to
    /// the mock's defaults.
    /// </summary>
    private sealed class TestWalkSupporter
    {
        private readonly Mock<ISupportWalk> _mock = new();
        private int _isAliveReadCount;

        public TestWalkSupporter()
        {
            this._mock.SetupProperty(s => s.Position, StartPoint);

            var attackable = this._mock.As<IAttackable>();
            attackable.SetupGet(a => a.IsTeleporting).Returns(false);
            attackable.SetupGet(a => a.IsAlive).Returns(() =>
            {
                Interlocked.Increment(ref this._isAliveReadCount);
                return true;
            });
        }

        /// <summary>
        /// Gets the supporter to hand to the <see cref="Walker"/>.
        /// </summary>
        public ISupportWalk Object => this._mock.Object;

        /// <summary>
        /// Gets the number of times <see cref="IAttackable.IsAlive"/> has been read.
        /// </summary>
        public int IsAliveReadCount => Volatile.Read(ref this._isAliveReadCount);
    }

    private sealed class RecordingWalkSupporter
    {
        private readonly Mock<ISupportWalk> _mock = new();
        private readonly List<Point> _positions = [];
        private readonly List<Direction> _rotations = [];
        private readonly Lock _recordLock = new();
        private Point _position = StartPoint;
        private Direction _rotation;

        public RecordingWalkSupporter()
        {
            this._mock.SetupGet(s => s.Position).Returns(() => this._position);
            this._mock.SetupSet(s => s.Position = It.IsAny<Point>()).Callback<Point>(value =>
            {
                this._position = value;
                lock (this._recordLock)
                {
                    this._positions.Add(value);
                }

                this.OnPositionChanged?.Invoke(value);
            });

            var attackable = this._mock.As<IAttackable>();
            attackable.SetupGet(a => a.IsTeleporting).Returns(false);
            attackable.SetupGet(a => a.IsAlive).Returns(true);

            var rotatable = this._mock.As<IRotatable>();
            rotatable.SetupGet(r => r.Rotation).Returns(() => this._rotation);
            rotatable.SetupSet(r => r.Rotation = It.IsAny<Direction>()).Callback<Direction>(value =>
            {
                this._rotation = value;
                lock (this._recordLock)
                {
                    this._rotations.Add(value);
                }
            });
        }

        public ISupportWalk Object => this._mock.Object;

        public Point Position => this._position;

        public Action<Point>? OnPositionChanged { get; set; }

        public Point[] RecordedPositions
        {
            get
            {
                lock (this._recordLock)
                {
                    return [.. this._positions];
                }
            }
        }

        public Direction[] RecordedRotations
        {
            get
            {
                lock (this._recordLock)
                {
                    return [.. this._rotations];
                }
            }
        }
    }
}

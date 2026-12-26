// <copyright file="MovementHandlerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests.Offline;

using System.Reflection;
using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MuHelper;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView.MuHelper;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Tests for <see cref="MovementHandler"/>.
/// </summary>
[TestFixture]
public class MovementHandlerTests
{
    private IGameContext _gameContext = null!;

    /// <summary>
    /// Sets up a fresh game context before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        this._gameContext = GameContextTestHelper.CreateGameContext();
    }

    /// <summary>
    /// Tests that <see cref="MovementHandler.RegroupAsync"/> does nothing when within range.
    /// </summary>
    [Test]
    public async ValueTask RegroupAsync_DoesNothingWhenWithinRangeAsync()
    {
        // Arrange
        var origin = new Point(100, 100);
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);
        player.Position = new Point(100, 101); // Within RegroupDistanceThreshold (1)

        var config = new MuHelperSettings
        {
            ReturnToOriginalPosition = true,
            HuntingRange = 5,
        };

        player.HuntingOrigin = origin;
        var handler = new MovementHandler(player, config);

        // Act
        var result = await handler.RegroupAsync().ConfigureAwait(false);

        // Assert
        Assert.That(result, Is.True);
        Assert.That(player.IsWalking, Is.False);
    }

    /// <summary>
    /// Tests that paths longer than 16 steps use the 16th step as the walk target instead of the full destination.
    /// </summary>
    [Test]
    public async ValueTask WalkToAsync_LongPath_UsesSixteenthStepAsWalkTargetAsync()
    {
        // Arrange
        var player = await this.CreateOfflinePlayerAsync().ConfigureAwait(false);
        var start = new Point(100, 100);
        var distantTarget = new Point(115, 115);
        player.Position = start;

        // Build an S-curve inside the 16x16 ScopedGridNetwork window [100..115, 100..115]
        // so the shortest path exceeds 16 steps while remaining within ScopedGridNetwork bounds.
        var aiGrid = player.CurrentMap!.Terrain.AIgrid;
        for (byte x = 100; x <= 114; x++)
        {
            aiGrid[x, 105] = 0;
        }

        for (byte x = 101; x <= 115; x++)
        {
            aiGrid[x, 110] = 0;
        }

        var referenceFinder = new PathFinder(new ScopedGridNetwork());
        var expectedNodes = new PathResultNode[16];
        var fullLength = referenceFinder.FindPathPrefix(start, distantTarget, aiGrid, false, expectedNodes);
        Assert.That(fullLength, Is.GreaterThan(16));

        var handler = new MovementHandler(player, null);

        // Act
        var started = await handler.WalkToAsync(distantTarget).ConfigureAwait(false);

        // Assert
        Assert.That(started, Is.True);
        Assert.That(player.IsWalking, Is.True);
        Assert.That(player.WalkTarget, Is.EqualTo(expectedNodes[15].Point));
        Assert.That(player.WalkTarget, Is.Not.EqualTo(distantTarget));
        await player.StopWalkingAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that the pathfinder pool lease is returned before awaiting <see cref="Player.WalkToAsync"/>.
    /// </summary>
    [Test]
    public async ValueTask WalkToAsync_ReleasesPathFinderLeaseBeforeAwaitingWalkAsync()
    {
        // Arrange
        using var innerPool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var trackingPool = new TrackingPathFinderPool(innerPool);
        var wrappedContext = GameContextPoolProxy.Wrap(this._gameContext, trackingPool);
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(wrappedContext).ConfigureAwait(false);
        var observer = await PlayerTestHelper.CreatePlayerAsync(this._gameContext).ConfigureAwait(false);
        player.Position = new Point(100, 100);
        await player.CurrentMap!.AddAsync(player).ConfigureAwait(false);
        await player.AddObserverAsync(observer).ConfigureAwait(false);

        var moveObserved = false;
        var activeLeasesDuringWalk = -1;
        var reacquiredLeaseDuringWalk = false;

        var movePlugIn = Mock.Get(observer.ViewPlugIns.GetPlugIn<IObjectMovedPlugIn>()!);
        movePlugIn
            .Setup(p => p.ObjectMovedAsync(player, MoveType.Walk))
            .Returns(async () =>
            {
                moveObserved = true;
                activeLeasesDuringWalk = trackingPool.ActiveLeaseCount;
                var lease = await trackingPool.GetAsync().AsTask().WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false);
                reacquiredLeaseDuringWalk = true;
                trackingPool.Return(lease);
            });

        var handler = new MovementHandler(player, null);

        // Act
        var started = await handler.WalkToAsync(new Point(110, 100)).ConfigureAwait(false);

        // Assert
        Assert.That(started, Is.True);
        Assert.That(moveObserved, Is.True);
        Assert.That(activeLeasesDuringWalk, Is.EqualTo(0));
        Assert.That(reacquiredLeaseDuringWalk, Is.True);
        Assert.That(trackingPool.ActiveLeaseCount, Is.EqualTo(0));
        await player.StopWalkingAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that concurrent movement while waiting on the pathfinder pool aborts the walk without overwriting position.
    /// </summary>
    [Test]
    public async ValueTask WalkToAsync_PositionChangesDuringPoolCheckout_AbortsWalkAsync()
    {
        // Arrange
        using var innerPool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var trackingPool = new TrackingPathFinderPool(innerPool);
        var wrappedContext = GameContextPoolProxy.Wrap(this._gameContext, trackingPool);
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(wrappedContext).ConfigureAwait(false);
        player.Position = new Point(100, 100);
        var handler = new MovementHandler(player, null);

        var heldLease = await trackingPool.GetAsync().ConfigureAwait(false);

        // Act
        var walkTask = handler.WalkToAsync(new Point(110, 100)).AsTask();
        Assert.That(walkTask.IsCompleted, Is.False);

        var movedPosition = new Point(150, 150);
        player.Position = movedPosition;
        trackingPool.Return(heldLease);

        var started = await walkTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Assert
        Assert.That(started, Is.False);
        Assert.That(player.Position, Is.EqualTo(movedPosition));
        Assert.That(player.IsWalking, Is.False);
        Assert.That(trackingPool.ActiveLeaseCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Tests that starting a walk while waiting on the pathfinder pool causes the pending call to abort.
    /// </summary>
    [Test]
    public async ValueTask WalkToAsync_PlayerStartsWalkingDuringPoolCheckout_AbortsWalkAsync()
    {
        // Arrange
        using var innerPool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var trackingPool = new TrackingPathFinderPool(innerPool);
        var wrappedContext = GameContextPoolProxy.Wrap(this._gameContext, trackingPool);
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(wrappedContext).ConfigureAwait(false);
        player.Position = new Point(100, 100);
        var handler = new MovementHandler(player, null);

        var heldLease = await trackingPool.GetAsync().ConfigureAwait(false);

        // Act
        var walkTask = handler.WalkToAsync(new Point(110, 100)).AsTask();
        Assert.That(walkTask.IsCompleted, Is.False);

        var existingStep = new WalkingStep(new Point(100, 100), new Point(100, 101), Direction.South);
        await player.WalkToAsync(new Point(100, 101), new[] { existingStep }).ConfigureAwait(false);
        trackingPool.Return(heldLease);

        var started = await walkTask.WaitAsync(TimeSpan.FromSeconds(5)).ConfigureAwait(false);

        // Assert
        Assert.That(started, Is.False);
        Assert.That(player.WalkTarget, Is.EqualTo(new Point(100, 101)));
        Assert.That(trackingPool.ActiveLeaseCount, Is.EqualTo(0));
        await player.StopWalkingAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Tests that already being at the target returns false and releases the pool lease.
    /// </summary>
    [Test]
    public async ValueTask WalkToAsync_AlreadyAtTarget_ReturnsFalseAndReleasesLeaseAsync()
    {
        // Arrange
        using var innerPool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var trackingPool = new TrackingPathFinderPool(innerPool);
        var wrappedContext = GameContextPoolProxy.Wrap(this._gameContext, trackingPool);
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(wrappedContext).ConfigureAwait(false);
        player.Position = new Point(100, 100);
        var handler = new MovementHandler(player, null);

        // Act
        var started = await handler.WalkToAsync(new Point(100, 100)).ConfigureAwait(false);

        // Assert
        Assert.That(started, Is.False);
        Assert.That(player.IsWalking, Is.False);
        Assert.That(trackingPool.ActiveLeaseCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Tests that an unreachable target returns false and releases the pool lease.
    /// </summary>
    [Test]
    public async ValueTask WalkToAsync_UnreachableTarget_ReturnsFalseAndReleasesLeaseAsync()
    {
        // Arrange
        using var innerPool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 1);
        var trackingPool = new TrackingPathFinderPool(innerPool);
        var wrappedContext = GameContextPoolProxy.Wrap(this._gameContext, trackingPool);
        var player = await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(wrappedContext).ConfigureAwait(false);
        player.Position = new Point(100, 100);

        var target = new Point(105, 100);
        player.CurrentMap!.Terrain.AIgrid[target.X, target.Y] = 0;
        var handler = new MovementHandler(player, null);

        // Act
        var started = await handler.WalkToAsync(target).ConfigureAwait(false);

        // Assert
        Assert.That(started, Is.False);
        Assert.That(player.IsWalking, Is.False);
        Assert.That(trackingPool.ActiveLeaseCount, Is.EqualTo(0));
    }

    private async ValueTask<OfflinePlayer> CreateOfflinePlayerAsync()
    {
        return await PlayerTestHelper.CreateOfflineLevelingPlayerAsync(this._gameContext).ConfigureAwait(false);
    }

    private sealed class TrackingPathFinderPool : IObjectPool<PathFinder>
    {
        private readonly IObjectPool<PathFinder> _inner;
        private int _activeLeaseCount;

        public TrackingPathFinderPool(IObjectPool<PathFinder> inner)
        {
            this._inner = inner;
        }

        public int ActiveLeaseCount => Volatile.Read(ref this._activeLeaseCount);

        public async ValueTask<PathFinder> GetAsync(CancellationToken cancellationToken = default)
        {
            var item = await this._inner.GetAsync(cancellationToken).ConfigureAwait(false);
            Interlocked.Increment(ref this._activeLeaseCount);
            return item;
        }

        public void Return(PathFinder obj)
        {
            Interlocked.Decrement(ref this._activeLeaseCount);
            this._inner.Return(obj);
        }

        public void Dispose()
        {
            this._inner.Dispose();
        }
    }

    private class GameContextPoolProxy : DispatchProxy
    {
        private IGameContext _inner = null!;
        private IObjectPool<PathFinder> _pool = null!;

        public static IGameContext Wrap(IGameContext inner, IObjectPool<PathFinder> pool)
        {
            var proxy = Create<IGameContext, GameContextPoolProxy>();
            var typed = (GameContextPoolProxy)(object)proxy;
            typed._inner = inner;
            typed._pool = pool;
            return proxy;
        }

        protected override object? Invoke(MethodInfo? targetMethod, object?[]? args)
        {
            if (targetMethod?.Name == $"get_{nameof(IGameContext.PathFinderPool)}")
            {
                return this._pool;
            }

            return targetMethod!.Invoke(this._inner, args);
        }
    }
}

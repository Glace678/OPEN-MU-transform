// <copyright file="ObserverToWorldAdapterTest.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

using Nito.AsyncEx;

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Tests for the <see cref="ObserverToWorldViewAdapter"/>.
/// </summary>
[TestFixture]
public class ObserverToWorldAdapterTest
{
    /// <summary>
    /// Tests if a <see cref="ILocateable"/> is only reported once to the <see cref="INewNpcsInScopePlugIn"/> when it's already known to it.
    /// </summary>
    [Test]
    public async ValueTask LocateableAddedAlreadyExistsAsync()
    {
        var worldObserver = new Mock<IWorldObserver>();
        var view = new Mock<INewNpcsInScopePlugIn>();
        var viewPlugIns = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
        viewPlugIns.Setup(v => v.GetPlugIn<INewNpcsInScopePlugIn>()).Returns(view.Object);
        worldObserver.Setup(o => o.ViewPlugIns).Returns(viewPlugIns.Object);
        var adapter = new ObserverToWorldViewAdapter(worldObserver.Object, 12);
        var map = new GameMap(new DataModel.Configuration.GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
        var nonPlayer = new NonPlayerCharacter(new DataModel.Configuration.MonsterSpawnArea(), new DataModel.Configuration.MonsterDefinition(), map)
        {
            Position = new Point(128, 128),
        };
        await map.AddAsync(nonPlayer).ConfigureAwait(false);
        await adapter.LocateableAddedAsync(nonPlayer).ConfigureAwait(false);
        adapter.ObservingBuckets.Add(nonPlayer.NewBucket!);
        nonPlayer.OldBucket = nonPlayer.NewBucket; // oldbucket would be set, if it got moved on the map

        await adapter.LocateableAddedAsync(nonPlayer).ConfigureAwait(false);
        view.Verify(v => v.NewNpcsInScopeAsync(It.Is<IEnumerable<NonPlayerCharacter>>(arg => arg.Contains(nonPlayer)), true), Times.Once);
    }

    /// <summary>
    /// Tests if a <see cref="ILocateable"/> is not reported as out of scope to the view plugins when its new bucket is still observed.
    /// </summary>
    [Test]
    public async ValueTask LocateableNotOutOfScopeWhenMovedToObservedBucketAsync()
    {
        var worldObserver = new Mock<IWorldObserver>();
        var view1 = new Mock<INewNpcsInScopePlugIn>();
        var view2 = new Mock<IObjectsOutOfScopePlugIn>();
        var view3 = new Mock<IObjectMovedPlugIn>();
        var viewPlugIns = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
        viewPlugIns.Setup(v => v.GetPlugIn<INewNpcsInScopePlugIn>()).Returns(view1.Object);
        viewPlugIns.Setup(v => v.GetPlugIn<IObjectsOutOfScopePlugIn>()).Returns(view2.Object);
        viewPlugIns.Setup(v => v.GetPlugIn<IObjectMovedPlugIn>()).Returns(view3.Object);
        worldObserver.Setup(o => o.ViewPlugIns).Returns(viewPlugIns.Object);
        var adapter = new ObserverToWorldViewAdapter(worldObserver.Object, 12);
        var map = new GameMap(new DataModel.Configuration.GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
        var nonPlayer1 = new NonPlayerCharacter(new DataModel.Configuration.MonsterSpawnArea(), new DataModel.Configuration.MonsterDefinition(), map)
        {
            Position = new Point(128, 128),
        };
        await map.AddAsync(nonPlayer1).ConfigureAwait(false);
        var nonPlayer2 = new NonPlayerCharacter(new DataModel.Configuration.MonsterSpawnArea(), new DataModel.Configuration.MonsterDefinition(), map)
        {
            Position = new Point(100, 128),
        };
        await map.AddAsync(nonPlayer2).ConfigureAwait(false);
        adapter.ObservingBuckets.Add(nonPlayer1.NewBucket!);
        adapter.ObservingBuckets.Add(nonPlayer2.NewBucket!);

        await adapter.LocateableAddedAsync(nonPlayer1).ConfigureAwait(false);
        await adapter.LocateableAddedAsync(nonPlayer2).ConfigureAwait(false);

        await map.MoveAsync(nonPlayer1, nonPlayer2.Position, new AsyncLock(), MoveType.Instant).ConfigureAwait(false);

        view1.Verify(v => v.NewNpcsInScopeAsync(It.Is<IEnumerable<NonPlayerCharacter>>(arg => arg.Contains(nonPlayer1)), true), Times.Once);
        view1.Verify(v => v.NewNpcsInScopeAsync(It.Is<IEnumerable<NonPlayerCharacter>>(arg => arg.Contains(nonPlayer2)), true), Times.Once);
        view2.Verify(v => v.ObjectsOutOfScopeAsync(It.IsAny<IEnumerable<IIdentifiable>>()), Times.Never);
        view3.Verify(v => v.ObjectMovedAsync(It.Is<ILocateable>(arg => arg == nonPlayer1), MoveType.Instant), Times.Once);
    }

    /// <summary>
    /// Verifies that a disposed target throwing <see cref="ObjectDisposedException"/> during departure
    /// does not prevent remaining targets from unsubscribing or abort wire publication.
    /// </summary>
    [Test]
    public async ValueTask LocateablesOutOfScopeContinuesPastDisposedTargetAsync()
    {
        var (viewer, adapter, _, outOfScopeView) = CreateAdapterWithViews();
        var publishedOutOfScope = new List<IIdentifiable>();
        outOfScopeView
            .Setup(v => v.ObjectsOutOfScopeAsync(It.IsAny<IEnumerable<IIdentifiable>>()))
            .Callback<IEnumerable<IIdentifiable>>(items => publishedOutOfScope.AddRange(items))
            .Returns(ValueTask.CompletedTask);

        var map = new GameMap(new DataModel.Configuration.GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
        var disposedTarget = new FaultingObservableNpc(map, new Point(128, 128));
        var survivor1 = CreateNpc(map, new Point(129, 128));
        var survivor2 = CreateNpc(map, new Point(130, 128));

        await adapter.NewLocateablesInScopeAsync([disposedTarget, survivor1, survivor2]).ConfigureAwait(false);
        Assert.That(survivor1.Observers.Contains(viewer), Is.True);
        Assert.That(survivor2.Observers.Contains(viewer), Is.True);

        disposedTarget.RemoveException = new ObjectDisposedException(nameof(disposedTarget));

        await adapter.LocateablesOutOfScopeAsync([disposedTarget, survivor1, survivor2]).ConfigureAwait(false);

        Assert.That(survivor1.Observers.Contains(viewer), Is.False);
        Assert.That(survivor2.Observers.Contains(viewer), Is.False);
        outOfScopeView.Verify(v => v.ObjectsOutOfScopeAsync(It.IsAny<IEnumerable<IIdentifiable>>()), Times.Once);
        Assert.That(publishedOutOfScope, Does.Contain(survivor1));
        Assert.That(publishedOutOfScope, Does.Contain(survivor2));
    }

    /// <summary>
    /// Verifies that a target throwing <see cref="ObjectDisposedException"/> during arrival
    /// is pruned and does not prevent surviving targets from subscribing and publishing.
    /// </summary>
    [Test]
    public async ValueTask NewLocateablesInScopeContinuesPastDisposedTargetAsync()
    {
        var (viewer, adapter, newNpcsView, outOfScopeView) = CreateAdapterWithViews();
        var publishedArrivals = new List<NonPlayerCharacter>();
        newNpcsView
            .Setup(v => v.NewNpcsInScopeAsync(It.IsAny<IEnumerable<NonPlayerCharacter>>(), false))
            .Callback<IEnumerable<NonPlayerCharacter>, bool>((items, _) => publishedArrivals.AddRange(items))
            .Returns(ValueTask.CompletedTask);

        var map = new GameMap(new DataModel.Configuration.GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
        var disposedTarget = new FaultingObservableNpc(map, new Point(128, 128))
        {
            AddException = new ObjectDisposedException("disposedTarget"),
        };
        var survivor1 = CreateNpc(map, new Point(129, 128));
        var survivor2 = CreateNpc(map, new Point(130, 128));

        await adapter.NewLocateablesInScopeAsync([disposedTarget, survivor1, survivor2]).ConfigureAwait(false);

        Assert.That(survivor1.Observers.Contains(viewer), Is.True);
        Assert.That(survivor2.Observers.Contains(viewer), Is.True);
        newNpcsView.Verify(v => v.NewNpcsInScopeAsync(It.IsAny<IEnumerable<NonPlayerCharacter>>(), false), Times.Once);
        Assert.That(publishedArrivals, Is.EqualTo(new[] { survivor1, survivor2 }));

        // Because the disposed arrival was pruned from _observingObjects, a later departure is a no-op.
        await adapter.LocateablesOutOfScopeAsync([disposedTarget]).ConfigureAwait(false);
        Assert.That(disposedTarget.RemoveCalls, Is.EqualTo(0));
        outOfScopeView.Verify(v => v.ObjectsOutOfScopeAsync(It.IsAny<IEnumerable<IIdentifiable>>()), Times.Never);
    }

    /// <summary>
    /// Verifies that non-disposal exceptions in <see cref="IObservable"/> callbacks still propagate.
    /// </summary>
    [Test]
    public void NonDisposalExceptionStillPropagatesFromSyncEdges()
    {
        var (_, adapter, _, _) = CreateAdapterWithViews();
        var map = new GameMap(new DataModel.Configuration.GameMapDefinition(), TimeSpan.FromSeconds(10), 8);
        var faultingTarget = new FaultingObservableNpc(map, new Point(128, 128))
        {
            AddException = new InvalidOperationException("unexpected failure"),
        };

        Assert.ThrowsAsync<InvalidOperationException>(
            async () => await adapter.NewLocateablesInScopeAsync([faultingTarget]).ConfigureAwait(false));
    }

    private static (
        IWorldObserver Viewer,
        ObserverToWorldViewAdapter Adapter,
        Mock<INewNpcsInScopePlugIn> NewNpcsView,
        Mock<IObjectsOutOfScopePlugIn> OutOfScopeView) CreateAdapterWithViews()
    {
        var worldObserver = new Mock<IWorldObserver>();
        var newNpcsView = new Mock<INewNpcsInScopePlugIn>();
        var outOfScopeView = new Mock<IObjectsOutOfScopePlugIn>();
        var viewPlugIns = new Mock<ICustomPlugInContainer<IViewPlugIn>>();
        viewPlugIns.Setup(v => v.GetPlugIn<INewNpcsInScopePlugIn>()).Returns(newNpcsView.Object);
        viewPlugIns.Setup(v => v.GetPlugIn<IObjectsOutOfScopePlugIn>()).Returns(outOfScopeView.Object);
        worldObserver.Setup(o => o.ViewPlugIns).Returns(viewPlugIns.Object);
        var adapter = new ObserverToWorldViewAdapter(worldObserver.Object, 12);
        return (worldObserver.Object, adapter, newNpcsView, outOfScopeView);
    }

    private static NonPlayerCharacter CreateNpc(GameMap map, Point position)
        => new(new DataModel.Configuration.MonsterSpawnArea(), new DataModel.Configuration.MonsterDefinition(), map)
        {
            Position = position,
        };

    private sealed class FaultingObservableNpc : NonPlayerCharacter, IObservable
    {
        public FaultingObservableNpc(GameMap map, Point position)
            : base(new DataModel.Configuration.MonsterSpawnArea(), new DataModel.Configuration.MonsterDefinition(), map)
        {
            this.Position = position;
        }

        public Exception? AddException { get; set; }

        public Exception? RemoveException { get; set; }

        public int RemoveCalls { get; private set; }

        ValueTask IObservable.AddObserverAsync(IWorldObserver observer)
        {
            if (this.AddException is { } ex)
            {
                throw ex;
            }

            return base.AddObserverAsync(observer);
        }

        ValueTask IObservable.RemoveObserverAsync(IWorldObserver observer)
        {
            this.RemoveCalls++;
            if (this.RemoveException is { } ex)
            {
                throw ex;
            }

            return base.RemoveObserverAsync(observer);
        }
    }
}
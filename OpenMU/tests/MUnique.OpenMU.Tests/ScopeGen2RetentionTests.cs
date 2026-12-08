// <copyright file="ScopeGen2RetentionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Runtime.CompilerServices;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameServer.RemoteView.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence.InMemory;

/// <summary>
/// Verifies Gen2 retention fixes across <see cref="PathFinderPoolingPolicy"/>, cross-thread <see cref="ScopeScratch{T}"/>,
/// and lock-free <see cref="MagicEffectsList.VisibleEffects"/> snapshots.
/// </summary>
[TestFixture]
public sealed class ScopeGen2RetentionTests
{
    /// <summary>
    /// Verifies returning a <see cref="PathFinder"/> to <see cref="LimitedObjectPool{T}"/> clears its internal
    /// terrain grid reference so closed mini-game map grids can be garbage-collected instead of pinned in Gen2.
    /// </summary>
    [Test]
    public async Task ReturningPathFinderToPoolReleasesTerrainGridReferenceAsync()
    {
        using var pool = new LimitedObjectPool<PathFinder>(new PathFinderPoolingPolicy(), 2);
        var weakGrid = await RunTransientMapSearchAndReturnFinderAsync(pool).ConfigureAwait(false);

        for (var i = 0; i < 3 && weakGrid.IsAlive; i++)
        {
            GC.Collect(2, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
        }

        Assert.That(weakGrid.IsAlive, Is.False);
    }

    /// <summary>
    /// Verifies <see cref="ScopeScratch{T}"/> reuses buffers across thread-pool worker hops while bounding total
    /// pooled buffers and dropping oversized capacities.
    /// </summary>
    [Test]
    public async Task ScopeScratchReusesBuffersAcrossThreadSwitchesAndBoundsPoolAsync()
    {
        var rented = ScopeScratch<int>.Rent();
        rented.Add(42);
        await Task.Run(rented.Dispose).ConfigureAwait(false);

        using (var reused = ScopeScratch<int>.Rent())
        {
            Assert.That(reused, Is.Empty);
        }

        var burst = new ScopeScratch<string>[96];
        for (var i = 0; i < burst.Length; i++)
        {
            burst[i] = ScopeScratch<string>.Rent();
            burst[i].Add("entry");
        }

        await Parallel.ForEachAsync(
            burst,
            (buffer, _) =>
            {
                buffer.Dispose();
                return ValueTask.CompletedTask;
            }).ConfigureAwait(false);

        Assert.That(ScopeScratch<string>.PooledCount, Is.LessThanOrEqualTo(64));

        var oversized = ScopeScratch<byte>.Rent();
        oversized.Capacity = 4096;
        var beforeOversizedDispose = ScopeScratch<byte>.PooledCount;
        oversized.Dispose();
        Assert.That(ScopeScratch<byte>.PooledCount, Is.EqualTo(beforeOversizedDispose));
    }

    /// <summary>
    /// Verifies <see cref="MagicEffectsList.VisibleEffects"/> returns a zero-allocation immutable snapshot across
    /// repeated reads and updates atomically when effects are added or cleared.
    /// </summary>
    [Test]
    public async Task MagicEffectsListVisibleEffectsReturnsImmutableZeroLockSnapshotAsync()
    {
        var provider = new InMemoryPersistenceContextProvider();
        using var context = provider.CreateNewContext();
        var visibleDef = context.CreateNew<MagicEffectDefinition>();
        visibleDef.Number = 10;
        visibleDef.InformObservers = true;

        var hiddenDef = context.CreateNew<MagicEffectDefinition>();
        hiddenDef.Number = 11;
        hiddenDef.InformObservers = false;

        var gameContext = GameContextTestHelper.CreateGameContext();
        await using var player = new TestEffectPlayer(gameContext);
        await using var effects = new MagicEffectsList(player);

        var emptyFirst = effects.VisibleEffects;
        var emptySecond = effects.VisibleEffects;
        Assert.That(emptyFirst, Is.SameAs(emptySecond));
        Assert.That(emptyFirst, Is.Empty);

        await effects.AddEffectAsync(new MagicEffect(TimeSpan.FromMinutes(5), visibleDef)).ConfigureAwait(false);
        await effects.AddEffectAsync(new MagicEffect(TimeSpan.FromMinutes(5), hiddenDef)).ConfigureAwait(false);

        var populatedFirst = effects.VisibleEffects;
        var populatedSecond = effects.VisibleEffects;
        Assert.Multiple(() =>
        {
            Assert.That(populatedFirst, Is.SameAs(populatedSecond));
            Assert.That(populatedFirst, Has.Count.EqualTo(1));
            Assert.That(populatedFirst[0].Id, Is.EqualTo(10));
        });

        await effects.ClearAllEffectsAsync().ConfigureAwait(false);
        Assert.That(effects.VisibleEffects, Is.Empty);
        (gameContext as IDisposable)?.Dispose();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<WeakReference> RunTransientMapSearchAndReturnFinderAsync(
        LimitedObjectPool<PathFinder> pool)
    {
        var transientTerrain = new byte[256, 256];
        for (var x = 0; x < 64; x++)
        {
            for (var y = 0; y < 64; y++)
            {
                transientTerrain[x, y] = 1;
            }
        }

        var finder = await pool.GetAsync().ConfigureAwait(false);
        try
        {
            var path = finder.FindPath(new Point(2, 2), new Point(25, 20), transientTerrain, true);
            Assert.That(path, Is.Not.Null);
        }
        finally
        {
            pool.Return(finder);
        }

        return new WeakReference(transientTerrain);
    }

    private sealed class TestEffectPlayer(IGameContext gameContext) : Player(gameContext)
    {
        protected override MUnique.OpenMU.PlugIns.ICustomPlugInContainer<MUnique.OpenMU.GameLogic.Views.IViewPlugIn>
            CreateViewPlugInContainer() => new MockViewPlugInContainer();
    }
}

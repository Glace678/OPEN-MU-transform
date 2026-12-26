// <copyright file="FeaturePlugInContainerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.ComponentModel.DataAnnotations;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence.InMemory;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// Deterministic unit tests for <see cref="FeaturePlugInContainer"/> disposal and garbage collection.
/// </summary>
[TestFixture]
public class FeaturePlugInContainerTests
{
    /// <summary>
    /// Verifies that disposing <see cref="FeaturePlugInContainer"/> detaches from <see cref="PlugInManager"/>
    /// and clears effective plugins.
    /// </summary>
    [Test]
    public void DisposeDetachesFromPlugInManagerAndClearsEffectivePlugIns()
    {
        var manager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        manager.RegisterPlugIn<IFeaturePlugIn, TestFeaturePlugIn>();
        var container = new FeaturePlugInContainer(manager);

        Assert.That(container.GetPlugIn<TestFeaturePlugIn>(), Is.Not.Null);

        container.Dispose();

        Assert.That(container.GetPlugIn<TestFeaturePlugIn>(), Is.Null);

        manager.DeactivatePlugIn<TestFeaturePlugIn>();
        manager.ActivatePlugIn<TestFeaturePlugIn>();
        Assert.That(container.GetPlugIn<TestFeaturePlugIn>(), Is.Null);
    }

    /// <summary>
    /// Verifies that <see cref="FeaturePlugInContainer"/> becomes eligible for garbage collection
    /// after <see cref="AsyncDisposable.DisposeAsync"/> even while the shared <see cref="PlugInManager"/> stays rooted.
    /// </summary>
    [Test]
    public async ValueTask FeaturePlugInContainerIsCollectedAfterGameContextDisposeAsync()
    {
        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        plugInManager.RegisterPlugIn<IFeaturePlugIn, TestFeaturePlugIn>();

        var weakRef = await CreateAndDisposeContextAsync(plugInManager).ConfigureAwait(false);

        for (var i = 0; i < 10 && IsAlive(weakRef); i++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
        }

        Assert.That(IsAlive(weakRef), Is.False);
        GC.KeepAlive(plugInManager);
    }

    /// <summary>
    /// Verifies that <see cref="FeaturePlugInContainer"/> is also disposed and collectable
    /// if the <see cref="GameContext"/> constructor throws after creating <see cref="GameContext.FeaturePlugIns"/>.
    /// </summary>
    [Test]
    public void FeaturePlugInContainerIsCollectedWhenGameContextConstructorFails()
    {
        var plugInManager = new PlugInManager(null, new NullLoggerFactory(), null, null);
        plugInManager.RegisterPlugIn<IFeaturePlugIn, TestFeaturePlugIn>();

        var weakRef = CreateFailingContextAndCaptureContainer(plugInManager);

        for (var i = 0; i < 10 && IsAlive(weakRef); i++)
        {
            GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
            GC.WaitForPendingFinalizers();
        }

        Assert.That(IsAlive(weakRef), Is.False);
        GC.KeepAlive(plugInManager);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static bool IsAlive(WeakReference<FeaturePlugInContainer> weakRef) => weakRef.TryGetTarget(out _);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static async Task<WeakReference<FeaturePlugInContainer>> CreateAndDisposeContextAsync(
        PlugInManager plugInManager)
    {
        var context = CreateGameContext(plugInManager, new ConfigurationChangeMediator());
        var weakRef = new WeakReference<FeaturePlugInContainer>(context.FeaturePlugIns);
        await context.DisposeAsync().ConfigureAwait(false);
        return weakRef;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference<FeaturePlugInContainer> CreateFailingContextAndCaptureContainer(
        PlugInManager plugInManager)
    {
        var mediator = new ThrowingConfigurationChangeMediator();
        Assert.Throws<InvalidOperationException>(() => _ = CreateGameContext(plugInManager, mediator));
        return mediator.CapturedContainer
            ?? throw new InvalidOperationException("Expected FeaturePlugInContainer to be captured.");
    }

    private static GameContext CreateGameContext(
        PlugInManager plugInManager,
        IConfigurationChangeMediator mediator)
    {
        var contextProvider = new InMemoryPersistenceContextProvider();
        var persistenceContext = contextProvider.CreateNewContext();
        var gameConfig = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameConfiguration>();
        var mapDef = persistenceContext.CreateNew<MUnique.OpenMU.Persistence.BasicModel.GameMapDefinition>();
        mapDef.Number = 0;
        mapDef.TerrainData = new byte[ushort.MaxValue + 3];
        gameConfig.Maps.Add(mapDef);
        gameConfig.MaximumPartySize = 5;
        gameConfig.RecoveryInterval = int.MaxValue;
        gameConfig.MaximumInventoryMoney = int.MaxValue;
        gameConfig.ItemDropDuration = TimeSpan.FromMinutes(1);

        var mapInitializer = new MapInitializer(
            gameConfig,
            new NullLogger<MapInitializer>(),
            NullDropGenerator.Instance,
            null);
        return new GameContext(
            gameConfig,
            contextProvider,
            mapInitializer,
            new NullLoggerFactory(),
            plugInManager,
            NullDropGenerator.Instance,
            mediator);
    }

    private sealed class ThrowingConfigurationChangeMediator : IConfigurationChangeMediator
    {
        public WeakReference<FeaturePlugInContainer>? CapturedContainer { get; private set; }

        public IDisposable RegisterObject<TConfig, T>(
            TConfig config,
            T obj,
            Func<Action, TConfig, T, ValueTask>? onChange = null,
            Func<TConfig, T, ValueTask>? onDelete = null)
            where T : class
            where TConfig : class
        {
            if (obj is GameContext gameContext)
            {
                this.CapturedContainer = new WeakReference<FeaturePlugInContainer>(gameContext.FeaturePlugIns);
            }

            throw new InvalidOperationException("Simulated registration failure.");
        }

        public IDisposable RegisterForNew<TConfig, T>(T obj, Func<TConfig, T, ValueTask> onNewConfig)
        {
            throw new InvalidOperationException("Simulated registration failure.");
        }
    }

    /// <summary>
    /// A test feature plugin used to verify container registration and disposal.
    /// </summary>
    [PlugIn]
    [Display(Name = "Test Feature PlugIn")]
    [Guid("9D1F4B2A-6C8E-4A31-8E2D-5B7C9F1A2E44")]
    public sealed class TestFeaturePlugIn : IFeaturePlugIn
    {
    }
}

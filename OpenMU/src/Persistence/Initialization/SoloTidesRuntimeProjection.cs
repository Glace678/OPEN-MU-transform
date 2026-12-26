// <copyright file="SoloTidesRuntimeProjection.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization;

using System.Collections;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence.Initialization.Updates;

/// <summary>Builds a campaign in the process-owned configuration cache, after all normal persisted upgrades.
/// Its object factory has no connection, repository, Attach or Save implementation.</summary>
public static class SoloTidesRuntimeProjection
{
    private sealed class ProjectionState
    {
        public readonly SemaphoreSlim Gate = new(1, 1);
        public bool Complete;
        public bool Started;
    }

    private static readonly ConditionalWeakTable<GameConfiguration, ProjectionState> States = new();

    /// <summary>Persisted Solo modes predate the overlay. Silently switching such a database off cannot recover values.</summary>
    public static void RejectLegacySolo(GameConfiguration configuration)
    {
        if (SoloBalance.IsEnabled(configuration) || SoloTides.IsEnabled(configuration))
            throw new InvalidOperationException("This database contains an older, permanently converted Solo configuration. Restore verified original Season 6 configuration rows first; do not reset character or account data.");
    }

    /// <summary>Stages a pristine campaign in the detached graph returned by the configuration repository.</summary>
    public static async Task InstallAsync(GameConfiguration configuration)
    {
        var state = States.GetValue(configuration, static _ => new ProjectionState());
        await state.Gate.WaitAsync().ConfigureAwait(false);
        try
        {
            if (state.Complete) return;
            if (state.Started) throw new InvalidOperationException("SoloTides projection was interrupted. Restart with a fresh configuration cache; no projected changes were persisted.");
            state.Started = true;
            await BuildAsync(configuration).ConfigureAwait(false);
            state.Complete = true;
        }
        finally
        {
            state.Gate.Release();
        }
    }

    private static async Task BuildAsync(GameConfiguration configuration)
    {
        BalanceV1.ValidateProfileMarkers(configuration);
        if (SoloBalance.IsEnabled(configuration) || SoloTides.IsEnabled(configuration) || BalanceV1.IsEnabled(configuration))
        {
            throw new InvalidOperationException("Cannot reconstruct a pristine Season 6 configuration from an already converted database. Restore the original configuration from a verified backup; no campaign changes were written.");
        }

        using var factory = new DetachedFactory(configuration.GetType().Assembly);
        // Protect objects removed by the projection as well as new/referenced rows in the finished view.
        ProjectedConfiguration.Freeze(configuration);
        new SoloBalanceInitializer(factory, configuration).Initialize();
        await new SoloCombatBalanceSeason6UpdatePlugIn().ApplyUpdateAsync(factory, configuration).ConfigureAwait(false);
        if (!SoloTidesInitializer.TryInstall(factory, configuration))
            throw new InvalidOperationException("The detached SoloTides projection could not be installed.");
        ProjectedConfiguration.Freeze(configuration);
    }

    private sealed class DetachedFactory(Assembly modelAssembly) : IContext
    {
        public bool HasChanges => false;
        public T CreateNew<T>(params object?[] args) where T : class => (T)this.CreateNew(typeof(T), args);
        public object CreateNew(Type type, params object?[] args)
        {
            var value = modelAssembly.CreateNew(type, args);
            if (value is MUnique.OpenMU.Persistence.IIdentifiable { Id: var id } entity && id == Guid.Empty)
                entity.Id = Guid.NewGuid();
            return value;
        }

        // The initializer has already removed the old value from its owning collection.
        public ValueTask<bool> DeleteAsync<T>(T obj, CancellationToken cancellationToken = default) where T : class => ValueTask.FromResult(true);
        public bool IsSupporting(Type type) => false;
        public void Dispose() { }
        public bool Detach(object obj) => throw new NotSupportedException();
        public void Attach(object obj) => throw new NotSupportedException();
        public IDisposable SuspendChangeNotifications() => throw new NotSupportedException();
        public ValueTask<bool> SaveChangesAsync(CancellationToken cancellationToken = default) => throw new NotSupportedException();
        public Task<T?> GetByIdAsync<T>(Guid id, CancellationToken cancellationToken = default) where T : class => throw new NotSupportedException();
        public Task<object?> GetByIdAsync(Guid id, Type type, CancellationToken cancellationToken = default) => throw new NotSupportedException();
        public ValueTask<IEnumerable<T>> GetAsync<T>(CancellationToken cancellationToken = default) where T : class => throw new NotSupportedException();
        public ValueTask<IEnumerable> GetAsync(Type type, CancellationToken cancellationToken = default) => throw new NotSupportedException();
    }
}

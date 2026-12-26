// <copyright file="GameServerDefinitionRepository.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.EntityFramework;

using System.Collections;
using System.Threading;
using Microsoft.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore.ChangeTracking;
using Microsoft.EntityFrameworkCore.Metadata;
using Microsoft.Extensions.Logging;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// Repository for the <see cref="GameServerDefinition"/>.
/// It sets the <see cref="EntityDataContext.CurrentGameConfiguration"/> before loading other dependent data which tries to load the configured maps of a server.
/// </summary>
internal class GameServerDefinitionRepository : CachingGenericRepository<GameServerDefinition>
{
    /// <summary>
    /// Initializes a new instance of the <see cref="GameServerDefinitionRepository" /> class.
    /// </summary>
    /// <param name="repositoryProvider">The repository provider.</param>
    /// <param name="loggerFactory">The logger factory.</param>
    public GameServerDefinitionRepository(IContextAwareRepositoryProvider repositoryProvider, ILoggerFactory loggerFactory)
        : base(repositoryProvider, loggerFactory)
    {
    }

    /// <inheritdoc />
    protected override async ValueTask LoadDependentDataAsync(object obj, DbContext currentContext, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();

        if (obj is GameServerDefinition definition)
        {
            await this.LoadDependentDataAsync(new[] { definition }, currentContext, cancellationToken)
                .ConfigureAwait(false);
        }
    }

    /// <inheritdoc />
    protected override async ValueTask LoadDependentDataAsync(
        IEnumerable loadedObjects,
        DbContext currentContext,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();

        var autoDetect = currentContext.ChangeTracker.AutoDetectChangesEnabled;
        currentContext.ChangeTracker.AutoDetectChangesEnabled = false;
        try
        {
            var definitions = new System.Collections.Generic.List<GameServerDefinition>();
            var entries = new System.Collections.Generic.List<EntityEntry>();
            foreach (var obj in loadedObjects)
            {
                if (obj is GameServerDefinition definition)
                {
                    definitions.Add(definition);
                    entries.Add(currentContext.Entry(definition));
                }
            }

            if (definitions.Count == 0)
            {
                return;
            }

            await this.LoadCollectionsBatchAsync(entries, currentContext, cancellationToken).ConfigureAwait(false);

            var gameConfigsById = await this.LoadGameConfigurationsBatchAsync(definitions, cancellationToken)
                .ConfigureAwait(false);
            await this.LoadServerConfigurationsByGameConfigGroupAsync(
                definitions, gameConfigsById, currentContext, cancellationToken).ConfigureAwait(false);
        }
        finally
        {
            currentContext.ChangeTracker.AutoDetectChangesEnabled = autoDetect;
        }
    }

    private static async ValueTask<Dictionary<Guid, GameServerConfiguration>> LoadServerConfigurationsAsync(
        IRepository repository,
        IReadOnlyList<Guid> serverConfigIds,
        CancellationToken cancellationToken)
    {
        var loaded = new Dictionary<Guid, GameServerConfiguration>(serverConfigIds.Count);
        if (repository is ILoadByProperty batchRepository)
        {
            var batch = await batchRepository.GetByIdsAsync(serverConfigIds, cancellationToken).ConfigureAwait(false);
            foreach (var (id, entity) in batch)
            {
                if (entity is GameServerConfiguration serverConfig)
                {
                    loaded[id] = serverConfig;
                }
            }

            return loaded;
        }

        foreach (var id in serverConfigIds)
        {
            if (await repository.GetByIdAsync(id, cancellationToken).ConfigureAwait(false)
                is GameServerConfiguration serverConfig)
            {
                loaded[id] = serverConfig;
            }
        }

        return loaded;
    }

    private async ValueTask<Dictionary<Guid, GameConfiguration>> LoadGameConfigurationsBatchAsync(
        IReadOnlyList<GameServerDefinition> definitions,
        CancellationToken cancellationToken)
    {
        var gameConfigIds = definitions
            .Where(d => d.GameConfigurationId.HasValue)
            .Select(d => d.GameConfigurationId!.Value)
            .Distinct()
            .ToList();

        var loaded = new Dictionary<Guid, GameConfiguration>(gameConfigIds.Count);
        if (gameConfigIds.Count == 0)
        {
            return loaded;
        }

        var repository = this.RepositoryProvider.GetRepository(typeof(GameConfiguration))!;
        if (repository is ILoadByProperty batchRepository)
        {
            var batch = await batchRepository.GetByIdsAsync(gameConfigIds, cancellationToken).ConfigureAwait(false);
            foreach (var (id, entity) in batch)
            {
                if (entity is GameConfiguration config)
                {
                    loaded[id] = config;
                }
            }
        }
        else
        {
            foreach (var id in gameConfigIds)
            {
                if (await repository.GetByIdAsync(id, cancellationToken).ConfigureAwait(false)
                    is GameConfiguration config)
                {
                    loaded[id] = config;
                }
            }
        }

        foreach (var definition in definitions)
        {
            if (definition.GameConfigurationId is { } configId && loaded.TryGetValue(configId, out var config))
            {
                definition.RawGameConfiguration = config;
            }
        }

        return loaded;
    }

    private async ValueTask LoadServerConfigurationsByGameConfigGroupAsync(
        IReadOnlyList<GameServerDefinition> definitions,
        IReadOnlyDictionary<Guid, GameConfiguration> gameConfigsById,
        DbContext currentContext,
        CancellationToken cancellationToken)
    {
        var serverConfigRepository = this.RepositoryProvider.GetRepository(typeof(GameServerConfiguration))!;
        var groups = definitions.GroupBy(d => d.GameConfigurationId);

        foreach (var group in groups)
        {
            if (group.Key is { } configId
                && gameConfigsById.TryGetValue(configId, out var gameConfig)
                && currentContext is EntityDataContext entityDataContext)
            {
                entityDataContext.CurrentGameConfiguration = gameConfig;
            }

            var groupDefinitions = group.ToList();
            var serverConfigIds = groupDefinitions
                .Where(d => d.ServerConfigurationId.HasValue)
                .Select(d => d.ServerConfigurationId!.Value)
                .Distinct()
                .ToList();

            if (serverConfigIds.Count == 0)
            {
                continue;
            }

            var serverConfigsById = await LoadServerConfigurationsAsync(
                serverConfigRepository, serverConfigIds, cancellationToken).ConfigureAwait(false);

            foreach (var definition in groupDefinitions)
            {
                if (definition.ServerConfigurationId is { } serverConfigId
                    && serverConfigsById.TryGetValue(serverConfigId, out var serverConfig))
                {
                    definition.ServerConfiguration = serverConfig;
                }
            }
        }
    }
}
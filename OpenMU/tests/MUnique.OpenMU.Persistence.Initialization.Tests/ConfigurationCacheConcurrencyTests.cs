// <copyright file="ConfigurationCacheConcurrencyTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Persistence.Initialization.Tests;

using System.Collections.Concurrent;
using System.Threading;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Persistence.EntityFramework;
using MUnique.OpenMU.Persistence.EntityFramework.Json;
using MUnique.OpenMU.Persistence.EntityFramework.Model;

/// <summary>
/// Regression and concurrency tests for <see cref="ConfigurationTypeRepository{T}"/>,
/// <see cref="CachingRepositoryProvider"/>, and <see cref="CacheAwareRepositoryProvider"/>.
/// </summary>
[TestFixture]
[NonParallelizable]
internal class ConfigurationCacheConcurrencyTests
{
    /// <summary>
    /// Clears the static reference resolver before each test.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        ConfigurationIdReferenceResolver.Instance.Clear();
    }

    /// <summary>
    /// Clears the static reference resolver after each test.
    /// </summary>
    [TearDown]
    public void TearDown()
    {
        ConfigurationIdReferenceResolver.Instance.Clear();
    }

    /// <summary>
    /// Verifies that <see cref="CacheAwareRepositoryProvider.ResetCache"/> evicts stale entries
    /// from <see cref="ConfigurationIdReferenceResolver.Instance"/> and allows re-warming.
    /// </summary>
    [Test]
    public async Task ResetCacheEvictsConfigurationIdReferenceResolverEntriesAsync()
    {
        var skill = new Skill { Id = Guid.NewGuid(), Name = "Energy Ball", Number = 17 };
        var config = new GameConfiguration { Id = Guid.NewGuid() };
        config.RawSkills.Add(skill);

        var provider = new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null);
        using var dbContext = new EntityDataContext { CurrentGameConfiguration = config };
        using var scope = CreateContextScope(provider, dbContext);

        provider.EnsureCachesForCurrentGameConfiguration();
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(skill.Id.ToString()),
            Is.SameAs(skill));

        provider.ResetCache();
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(skill.Id.ToString()),
            Is.Null);

        var reloaded = await provider.GetRepository<Skill>()!.GetByIdAsync(skill.Id).ConfigureAwait(false);
        Assert.That(reloaded, Is.SameAs(skill));
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(skill.Id.ToString()),
            Is.SameAs(skill));
    }

    /// <summary>
    /// Verifies that <see cref="ConfigurationTypeRepository{T}.DeleteAsync(Guid)"/> evicts
    /// the deleted entity from both the inner cache and <see cref="ConfigurationIdReferenceResolver.Instance"/>.
    /// </summary>
    [Test]
    public async Task DeleteAsyncEvictsCacheAndReferenceResolverAsync()
    {
        var skillToDelete = new Skill { Id = Guid.NewGuid(), Name = "Delete Me", Number = 101 };
        var skillToKeep = new Skill { Id = Guid.NewGuid(), Name = "Keep Me", Number = 102 };
        var config = new GameConfiguration { Id = Guid.NewGuid() };
        config.RawSkills.Add(skillToDelete);
        config.RawSkills.Add(skillToKeep);

        var provider = new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null);
        using var dbContext = new EntityDataContext { CurrentGameConfiguration = config };
        using var scope = CreateContextScope(provider, dbContext);

        var repository = provider.GetRepository<Skill>()!;
        Assert.That(await repository.GetByIdAsync(skillToDelete.Id).ConfigureAwait(false), Is.SameAs(skillToDelete));
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(skillToDelete.Id.ToString()),
            Is.SameAs(skillToDelete));

        var deleted = await repository.DeleteAsync(skillToDelete.Id).ConfigureAwait(false);

        Assert.That(deleted, Is.True);
        Assert.That(config.RawSkills, Does.Not.Contain(skillToDelete));
        Assert.That(await repository.GetByIdAsync(skillToDelete.Id).ConfigureAwait(false), Is.Null);
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(skillToDelete.Id.ToString()),
            Is.Null);
        Assert.That(await repository.GetByIdAsync(skillToKeep.Id).ConfigureAwait(false), Is.SameAs(skillToKeep));
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(skillToKeep.Id.ToString()),
            Is.SameAs(skillToKeep));
    }

    /// <summary>
    /// Verifies that deleting a projected <see cref="IncreasableItemOption"/> removes it from its owning
    /// <see cref="GameConfiguration"/> option definitions, cache, and reference resolver.
    /// </summary>
    [Test]
    public async Task DeleteIncreasableItemOptionRemovesFromGameConfigurationAsync()
    {
        var optionToDelete = new IncreasableItemOption { Id = Guid.NewGuid(), Number = 1 };
        var optionToKeep = new IncreasableItemOption { Id = Guid.NewGuid(), Number = 2 };
        var optionDefinitionA = new ItemOptionDefinition { Id = Guid.NewGuid(), Name = "OptA" };
        optionDefinitionA.RawPossibleOptions.Add(optionToDelete);
        optionDefinitionA.RawPossibleOptions.Add(optionToKeep);
        var optionDefinitionB = new ItemOptionDefinition { Id = Guid.NewGuid(), Name = "OptB" };
        optionDefinitionB.RawPossibleOptions.Add(optionToDelete);

        var config = new GameConfiguration { Id = Guid.NewGuid() };
        config.RawItemOptions.Add(optionDefinitionA);
        config.RawItemOptions.Add(optionDefinitionB);

        var provider = new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null);
        using var dbContext = new EntityDataContext { CurrentGameConfiguration = config };
        using var scope = CreateContextScope(provider, dbContext);

        var repository = provider.GetRepository<IncreasableItemOption>()!;
        Assert.That(await repository.GetByIdAsync(optionToDelete.Id).ConfigureAwait(false), Is.SameAs(optionToDelete));

        var deleted = await repository.DeleteAsync(optionToDelete).ConfigureAwait(false);

        Assert.That(deleted, Is.True);
        Assert.That(optionDefinitionA.RawPossibleOptions, Does.Not.Contain(optionToDelete));
        Assert.That(optionDefinitionB.RawPossibleOptions, Does.Not.Contain(optionToDelete));
        Assert.That(optionDefinitionA.RawPossibleOptions, Does.Contain(optionToKeep));
        Assert.That(await repository.GetByIdAsync(optionToDelete.Id).ConfigureAwait(false), Is.Null);
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(optionToDelete.Id.ToString()),
            Is.Null);
    }

    /// <summary>
    /// Verifies that deleting a projected merchant <see cref="Item"/> removes it from its owning
    /// <see cref="GameConfiguration"/> monster merchant store, cache, and reference resolver.
    /// </summary>
    [Test]
    public async Task DeleteMerchantItemRemovesFromGameConfigurationAsync()
    {
        var itemToDelete = new Item { Id = Guid.NewGuid(), ItemSlot = 0 };
        var itemToKeep = new Item { Id = Guid.NewGuid(), ItemSlot = 1 };
        var merchantStore = new ItemStorage { Id = Guid.NewGuid() };
        merchantStore.RawItems.Add(itemToDelete);
        merchantStore.RawItems.Add(itemToKeep);

        var monsterWithoutStore = new MonsterDefinition { Id = Guid.NewGuid(), Designation = "Spider" };
        var merchantMonster = new MonsterDefinition
        {
            Id = Guid.NewGuid(),
            Designation = "Hanzo",
            RawMerchantStore = merchantStore,
        };

        var config = new GameConfiguration { Id = Guid.NewGuid() };
        config.RawMonsters.Add(monsterWithoutStore);
        config.RawMonsters.Add(merchantMonster);

        var provider = new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null);
        using var dbContext = new EntityDataContext { CurrentGameConfiguration = config };
        using var scope = CreateContextScope(provider, dbContext);

        var repository = provider.GetRepository<Item>()!;
        Assert.That(await repository.GetByIdAsync(itemToDelete.Id).ConfigureAwait(false), Is.SameAs(itemToDelete));

        var deleted = await repository.DeleteAsync(itemToDelete).ConfigureAwait(false);

        Assert.That(deleted, Is.True);
        Assert.That(merchantStore.RawItems, Does.Not.Contain(itemToDelete));
        Assert.That(merchantStore.RawItems, Does.Contain(itemToKeep));
        Assert.That(await repository.GetByIdAsync(itemToDelete.Id).ConfigureAwait(false), Is.Null);
        Assert.That(
            ConfigurationIdReferenceResolver.Instance.ResolveReference(itemToDelete.Id.ToString()),
            Is.Null);
    }

    /// <summary>
    /// Runs parallel reads, cached instance updates, deletes, and cache resets without data race exceptions.
    /// </summary>
    [Test]
    public async Task ConcurrentReadsUpdatesDeletesAndResetCacheDoNotThrowAsync()
    {
        const int skillCount = 200;
        const int readerCount = 4;
        var config = new GameConfiguration { Id = Guid.NewGuid() };
        var skillIds = new Guid[skillCount];
        for (int i = 0; i < skillCount; i++)
        {
            var skill = new Skill { Id = Guid.NewGuid(), Name = $"Skill_{i}", Number = (short)(i + 1) };
            config.RawSkills.Add(skill);
            skillIds[i] = skill.Id;
        }

        var provider = new CacheAwareRepositoryProvider(NullLoggerFactory.Instance, null);
        var errors = new ConcurrentQueue<Exception>();
        using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(1.5));

        var tasks = new List<Task>(readerCount + 3);
        for (int r = 0; r < readerCount; r++)
        {
            var readerOffset = r;
            tasks.Add(Task.Run(() => RunReaderLoopAsync(provider, config, skillIds, readerOffset, errors, cts.Token)));
        }

        tasks.Add(Task.Run(() => RunUpdaterLoopAsync(provider, skillIds, errors, cts.Token)));
        tasks.Add(Task.Run(() => RunDeleterLoopAsync(provider, config, skillIds, errors, cts.Token)));
        tasks.Add(Task.Run(() => RunResetLoop(provider, errors, cts.Token)));

        await Task.WhenAll(tasks).ConfigureAwait(false);
        Assert.That(errors, Is.Empty);
    }

    private static IDisposable CreateContextScope(CacheAwareRepositoryProvider provider, EntityDataContext dbContext)
    {
        var context = new CachingEntityFrameworkContext(
            dbContext,
            provider,
            isOwner: false,
            changeListener: null,
            NullLogger<CachingEntityFrameworkContext>.Instance);
        var stackScope = provider.ContextStack.UseContext(context);
        return new CompositeDisposable(stackScope, context);
    }

    private static async Task RunReaderLoopAsync(
        CacheAwareRepositoryProvider provider,
        GameConfiguration config,
        Guid[] skillIds,
        int readerOffset,
        ConcurrentQueue<Exception> errors,
        CancellationToken cancellationToken)
    {
        try
        {
            using var dbContext = new EntityDataContext { CurrentGameConfiguration = config };
            using var scope = CreateContextScope(provider, dbContext);
            int index = readerOffset;
            while (!cancellationToken.IsCancellationRequested)
            {
                var repository = provider.GetRepository<Skill>()!;
                await repository.GetByIdAsync(skillIds[index % skillIds.Length]).ConfigureAwait(false);
                index++;
            }
        }
        catch (OperationCanceledException)
        {
            // Expected when the stress window ends.
        }
        catch (Exception ex)
        {
            errors.Enqueue(ex);
        }
    }

    private static async Task RunUpdaterLoopAsync(
        CacheAwareRepositoryProvider provider,
        Guid[] skillIds,
        ConcurrentQueue<Exception> errors,
        CancellationToken cancellationToken)
    {
        try
        {
            int iteration = 0;
            while (!cancellationToken.IsCancellationRequested)
            {
                var idx = iteration % skillIds.Length;
                var updated = new Skill
                {
                    Id = skillIds[idx],
                    Name = $"Skill_{idx}_v{iteration}",
                    Number = (short)(idx + 1),
                };
                await provider.UpdateCachedInstanceAsync(updated).ConfigureAwait(false);
                iteration++;
            }
        }
        catch (OperationCanceledException)
        {
            // Expected when the stress window ends.
        }
        catch (Exception ex)
        {
            errors.Enqueue(ex);
        }
    }

    private static async Task RunDeleterLoopAsync(
        CacheAwareRepositoryProvider provider,
        GameConfiguration config,
        Guid[] skillIds,
        ConcurrentQueue<Exception> errors,
        CancellationToken cancellationToken)
    {
        try
        {
            using var dbContext = new EntityDataContext { CurrentGameConfiguration = config };
            using var scope = CreateContextScope(provider, dbContext);
            for (int i = 0; i < skillIds.Length / 2 && !cancellationToken.IsCancellationRequested; i++)
            {
                var repository = provider.GetRepository<Skill>()!;
                await repository.DeleteAsync(skillIds[i]).ConfigureAwait(false);
                await Task.Delay(5, cancellationToken).ConfigureAwait(false);
            }
        }
        catch (OperationCanceledException)
        {
            // Expected when the stress window ends.
        }
        catch (Exception ex)
        {
            errors.Enqueue(ex);
        }
    }

    private static void RunResetLoop(
        CacheAwareRepositoryProvider provider,
        ConcurrentQueue<Exception> errors,
        CancellationToken cancellationToken)
    {
        try
        {
            while (!cancellationToken.IsCancellationRequested)
            {
                provider.ResetCache();
                Thread.Sleep(15);
            }
        }
        catch (OperationCanceledException)
        {
            // Expected when the stress window ends.
        }
        catch (Exception ex)
        {
            errors.Enqueue(ex);
        }
    }

    private sealed class CompositeDisposable(IDisposable first, IDisposable second) : IDisposable
    {
        public void Dispose()
        {
            first.Dispose();
            second.Dispose();
        }
    }
}

// <copyright file="ConfigurationChangeMediatorTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Collections;
using System.Reflection;
using System.Threading;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.BasicModel;

/// <summary>
/// Tests for <see cref="ConfigurationChangeMediator"/> registration lifecycle and shell eviction.
/// </summary>
[TestFixture]
public class ConfigurationChangeMediatorTests
{
    /// <summary>
    /// Verifies that disposing the last subscriber evicts the empty <c>ChangeRegistration</c> shell.
    /// </summary>
    [Test]
    public async Task DisposeLastChangeRegistration_EvictsEmptyShellFromRegistrationsAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var area = new MonsterSpawnArea { Id = Guid.NewGuid() };
        var firstCalls = 0;
        var secondCalls = 0;

        var first = mediator.RegisterObject(area, new object(), (_, _, _) =>
        {
            firstCalls++;
            return ValueTask.CompletedTask;
        });
        var second = mediator.RegisterObject(area, new object(), (_, _, _) =>
        {
            secondCalls++;
            return ValueTask.CompletedTask;
        });

        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(1));

        first.Dispose();
        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(1));

        await mediator.HandleConfigurationChangedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
        Assert.That(firstCalls, Is.EqualTo(0));
        Assert.That(secondCalls, Is.EqualTo(1));

        second.Dispose();
        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(0));

        await mediator.HandleConfigurationChangedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
        Assert.That(secondCalls, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies that disposing the last subscriber evicts the empty <c>CreateRegistration</c> shell.
    /// </summary>
    [Test]
    public async Task DisposeLastCreateRegistration_EvictsEmptyShellFromCreateRegistrationsAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var area = new MonsterSpawnArea { Id = Guid.NewGuid() };
        var firstCalls = 0;
        var secondCalls = 0;

        var first = mediator.RegisterForNew<MonsterSpawnArea, object>(new object(), (_, _) =>
        {
            firstCalls++;
            return ValueTask.CompletedTask;
        });
        var second = mediator.RegisterForNew<MonsterSpawnArea, object>(new object(), (_, _) =>
        {
            secondCalls++;
            return ValueTask.CompletedTask;
        });

        Assert.That(GetDictionaryCount(mediator, "_createRegistrations"), Is.EqualTo(1));

        first.Dispose();
        Assert.That(GetDictionaryCount(mediator, "_createRegistrations"), Is.EqualTo(1));

        await mediator.HandleConfigurationAddedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
        Assert.That(firstCalls, Is.EqualTo(0));
        Assert.That(secondCalls, Is.EqualTo(1));

        second.Dispose();
        Assert.That(GetDictionaryCount(mediator, "_createRegistrations"), Is.EqualTo(0));

        await mediator.HandleConfigurationAddedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
        Assert.That(secondCalls, Is.EqualTo(1));
    }

    /// <summary>
    /// Verifies that calling the callback's unregister action evicts the shell and stays idempotent with Dispose.
    /// </summary>
    [Test]
    public async Task UnregisterActionInOnChangeCallback_EvictsShellAndIsIdempotentWithDisposeAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var area = new MonsterSpawnArea { Id = Guid.NewGuid() };
        var calls = 0;

        var registration = mediator.RegisterObject(area, new object(), (unregister, _, _) =>
        {
            calls++;
            unregister();
            return ValueTask.CompletedTask;
        });

        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(1));

        await mediator.HandleConfigurationChangedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
        Assert.That(calls, Is.EqualTo(1));
        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(0));

        Assert.DoesNotThrow(() => registration.Dispose());
        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies thread safety of shell eviction against concurrent RegisterObject and RegisterForNew calls.
    /// </summary>
    [Test]
    public async Task ConcurrentRegisterAndDispose_SameKey_NeverLosesActiveSubscribersOrLeaksShellsAsync()
    {
        var mediator = new ConfigurationChangeMediator();
        var area = new MonsterSpawnArea { Id = Guid.NewGuid() };
        const int workerCount = 8;
        const int iterationsPerWorker = 400;
        using var startGate = new ManualResetEventSlim(false);

        var workers = Enumerable.Range(0, workerCount).Select(_ => Task.Run(() =>
        {
            startGate.Wait();
            for (int i = 0; i < iterationsPerWorker; i++)
            {
                using var changeReg = mediator.RegisterObject(area, new object(), (_, _, _) => ValueTask.CompletedTask);
                using var createReg = mediator.RegisterForNew<MonsterSpawnArea, object>(
                    new object(),
                    (_, _) => ValueTask.CompletedTask);
            }
        })).ToArray();

        var changeHits = 0;
        var createHits = 0;
        var survivorChange = mediator.RegisterObject(area, new object(), (_, _, _) =>
        {
            Interlocked.Increment(ref changeHits);
            return ValueTask.CompletedTask;
        });
        var survivorCreate = mediator.RegisterForNew<MonsterSpawnArea, object>(new object(), (_, _) =>
        {
            Interlocked.Increment(ref createHits);
            return ValueTask.CompletedTask;
        });

        startGate.Set();
        await Task.WhenAll(workers);

        await mediator.HandleConfigurationChangedAsync(typeof(MonsterSpawnArea), area.GetId(), area);
        await mediator.HandleConfigurationAddedAsync(typeof(MonsterSpawnArea), area.GetId(), area);

        Assert.That(changeHits, Is.EqualTo(1));
        Assert.That(createHits, Is.EqualTo(1));
        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(1));
        Assert.That(GetDictionaryCount(mediator, "_createRegistrations"), Is.EqualTo(1));

        survivorChange.Dispose();
        survivorCreate.Dispose();

        Assert.That(GetDictionaryCount(mediator, "_registrations"), Is.EqualTo(0));
        Assert.That(GetDictionaryCount(mediator, "_createRegistrations"), Is.EqualTo(0));
    }

    private static int GetDictionaryCount(ConfigurationChangeMediator mediator, string fieldName)
    {
        var field = typeof(ConfigurationChangeMediator).GetField(fieldName, BindingFlags.Instance | BindingFlags.NonPublic);
        Assert.That(field, Is.Not.Null, $"Expected private field {fieldName} to exist.");
        var dictionary = field!.GetValue(mediator) as ICollection;
        Assert.That(dictionary, Is.Not.Null, $"Expected {fieldName} to be a collection.");
        return dictionary!.Count;
    }
}

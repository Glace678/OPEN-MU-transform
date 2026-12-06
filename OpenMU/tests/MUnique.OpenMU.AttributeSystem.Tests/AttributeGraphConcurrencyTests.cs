// <copyright file="AttributeGraphConcurrencyTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 16 个真实专用线程同时开始，每个线程 20 万轮，最终还要核对稳定值，而不仅是未抛异常。
namespace MUnique.OpenMU.AttributeSystem.Tests;

using System.Threading;

/// <summary>Mixed readers and expiry writers sharing one live graph.</summary>
[TestFixture]
public class AttributeGraphConcurrencyTests
{
    private const int WorkerPairs = 8;
    private const int Rounds = 200_000;
    private const int CombatValues = WorkerPairs * 4;

    /// <summary>Checks bounded values throughout contention and exact values after quiescence.</summary>
    /// <returns>The wait for all dedicated threads.</returns>
    [Test]
    public async Task BuffExpiryAndConcurrentCombatReadsConverge()
    {
        var stats = Enumerable.Range(0, WorkerPairs).Select(i => new StatAttribute(Definition(i), 0)).ToArray();
        var combat = Enumerable.Range(WorkerPairs, CombatValues).Select(Definition).ToArray();
        var targets = combat.Take(WorkerPairs).ToArray();
        var edges = CombatRelationships(stats, combat);
        var system = new AttributeSystem(stats, [], edges);
        Assert.That(combat.All(key => key.Identity.Slot >= 0), Is.True, "Stress must exercise dense-slot reads.");
        using var ready = new CountdownEvent(WorkerPairs * 2);
        using var start = new ManualResetEventSlim();
        var workers = new List<Task>();
        for (var i = 0; i < WorkerPairs; i++)
        {
            var worker = i;
            workers.Add(StartWorker(() => Write(system, stats[worker], targets, worker), start, ready));
            workers.Add(StartWorker(() => Read(system, combat), start, ready));
        }

        var allReady = ready.Wait(TimeSpan.FromSeconds(30));
        start.Set();
        Assert.That(allReady, Is.True);
        await Task.WhenAll(workers).WaitAsync(TimeSpan.FromMinutes(6)).ConfigureAwait(false);

        for (var i = 0; i < targets.Length; i++)
        {
            Assert.That(system[targets[i]], Is.EqualTo((Rounds - 1) & 63));
            Assert.That(system.GetComposableAttribute(targets[i])!.Elements.Count(), Is.EqualTo(1));
        }

        Assert.That(combat.All(key => system[key] == ((Rounds - 1) & 63)), Is.True);
        TestContext.Out.WriteLine($"8 readers + 8 writers x {Rounds}; {8L * Rounds * CombatValues} combat reads.");
    }

    private static List<AttributeRelationship> CombatRelationships(StatAttribute[] stats, AttributeDefinition[] combat)
    {
        var edges = new List<AttributeRelationship>();
        for (var i = 0; i < WorkerPairs; i++)
        {
            edges.Add(new AttributeRelationship(combat[i], 1, stats[i].Definition));
        }

        // Each higher combat tier mixes its own lane with a neighbor (32 outputs and multiple diamonds).
        for (var i = WorkerPairs; i < combat.Length; i++)
        {
            var parent = i - WorkerPairs;
            var previousTier = (parent / WorkerPairs) * WorkerPairs;
            var neighbor = previousTier + ((parent + 1) % WorkerPairs);
            edges.Add(new AttributeRelationship(combat[i], 0.5f, combat[parent]));
            edges.Add(new AttributeRelationship(combat[i], 0.5f, combat[neighbor]));
        }

        return edges;
    }

    private static AttributeDefinition Definition(int i) => new(new Guid(i, 0, 0, new byte[8]), $"stat {i}", "");

    private static Task StartWorker(Action body, ManualResetEventSlim start, CountdownEvent ready)
    {
        return Task.Factory.StartNew(
            () =>
            {
                ready.Signal();
                start.Wait();
                body();
            },
            CancellationToken.None,
            TaskCreationOptions.LongRunning,
            TaskScheduler.Default);
    }

    private static void Write(AttributeSystem system, StatAttribute stat, AttributeDefinition[] targets, int id)
    {
        var buff = new SimpleElement(id + 1, AggregateType.AddRaw);
        for (var i = 0; i < Rounds; i++)
        {
            var target = targets[(i + id) % targets.Length];
            system.AddElement(buff, target);
            stat.Value = i & 63;
            system.RemoveElement(buff, target);
        }
    }

    private static void Read(AttributeSystem system, AttributeDefinition[] targets)
    {
        for (var i = 0; i < Rounds; i++)
        {
            foreach (var target in targets)
            {
                var value = system[target];
                if (!float.IsFinite(value) || value < 0 || value > 99)
                {
                    throw new InvalidOperationException($"Torn combat value {value} in round {i}.");
                }
            }
        }
    }
}

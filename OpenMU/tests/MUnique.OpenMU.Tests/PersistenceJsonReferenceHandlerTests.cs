// <copyright file="PersistenceJsonReferenceHandlerTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.IO;
using System.Runtime.CompilerServices;
using System.Text.Json;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.Persistence.BasicModel;
using MUnique.OpenMU.Persistence.Json;

/// <summary>
/// Regression tests for per-load async-local scoping of <see cref="IdReferenceHandler"/>.
/// </summary>
[TestFixture]
public class PersistenceJsonReferenceHandlerTests
{
    /// <summary>
    /// Verifies that calling <see cref="IdReferenceHandler.CreateResolver"/> repeatedly
    /// outside an active scope returns a fresh resolver each time.
    /// </summary>
    [Test]
    public void CreateResolverConstructsDistinctInstancesPerCall()
    {
        var handler = new IdReferenceHandler();

        var first = handler.CreateResolver();
        var second = handler.CreateResolver();

        Assert.That(first, Is.Not.Null);
        Assert.That(second, Is.Not.Null);
        Assert.That(ReferenceEquals(first, second), Is.False);
        Assert.That(ReferenceEquals(handler.Current, second), Is.True);
    }

    /// <summary>
    /// Verifies sequential deserializations through a shared <see cref="IdReferenceHandler"/>
    /// return distinct object graphs with identical contents, intact circular references,
    /// and a cleared <see cref="IIdReferenceHandler.Current"/> slot afterward.
    /// </summary>
    [Test]
    public void SequentialDeserializationsReturnDistinctGraphsWithIntactCircularReferences()
    {
        var jsonBytes = CreateCircularConfigurationJson(out var configId, out var mapId, out var gateId);
        var handler = new IdReferenceHandler();
        var deserializer = new JsonObjectDeserializer();

        var first = DeserializeConfiguration(deserializer, handler, jsonBytes);
        Assert.That(handler.Current, Is.Null);

        var second = DeserializeConfiguration(deserializer, handler, jsonBytes);
        Assert.That(handler.Current, Is.Null);

        Assert.That(first, Is.Not.Null);
        Assert.That(second, Is.Not.Null);
        Assert.That(ReferenceEquals(first, second), Is.False);
        Assert.That(first!.Id, Is.EqualTo(configId));
        Assert.That(second!.Id, Is.EqualTo(configId));

        var firstMap = first.Maps.Single();
        var secondMap = second.Maps.Single();
        Assert.That(ReferenceEquals(firstMap, secondMap), Is.False);
        Assert.That(((IIdentifiable)firstMap).Id, Is.EqualTo(mapId));
        Assert.That(((IIdentifiable)secondMap).Id, Is.EqualTo(mapId));
        Assert.That(firstMap.Number, Is.EqualTo(secondMap.Number));

        // Circular references must stay intact within each isolated graph.
        Assert.That(ReferenceEquals(firstMap, firstMap.SafezoneMap), Is.True);
        Assert.That(ReferenceEquals(secondMap, secondMap.SafezoneMap), Is.True);
        Assert.That(ReferenceEquals(firstMap, firstMap.ExitGates.Single().Map), Is.True);
        Assert.That(ReferenceEquals(secondMap, secondMap.ExitGates.Single().Map), Is.True);
        Assert.That(((IIdentifiable)firstMap.ExitGates.Single()).Id, Is.EqualTo(gateId));
        Assert.That(((IIdentifiable)secondMap.ExitGates.Single()).Id, Is.EqualTo(gateId));
    }

    /// <summary>
    /// Verifies concurrent async deserializations sharing one <see cref="IdReferenceHandler"/>
    /// experience no exceptions, no cross-thread aliasing, and intact circular references.
    /// </summary>
    [Test]
    public async Task ConcurrentDeserializationsOnSharedHandlerAreIsolatedAsync()
    {
        const int workerCount = 16;
        var jsonBytes = CreateCircularConfigurationJson(out var configId, out var mapId, out _);
        var handler = new IdReferenceHandler();
        var deserializer = new JsonObjectDeserializer();
        var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);

        var tasks = Enumerable.Range(0, workerCount)
            .Select(_ => Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                var loaded = DeserializeConfiguration(deserializer, handler, jsonBytes);
                Assert.That(handler.Current, Is.Null);
                return loaded!;
            }))
            .ToArray();

        startGate.SetResult();
        var results = await Task.WhenAll(tasks).ConfigureAwait(false);

        var uniqueConfigs = new HashSet<object>(ReferenceEqualityComparer.Instance);
        var uniqueMaps = new HashSet<object>(ReferenceEqualityComparer.Instance);
        foreach (var cfg in results)
        {
            Assert.That(cfg.Id, Is.EqualTo(configId));
            Assert.That(uniqueConfigs.Add(cfg), Is.True, "Cross-task GameConfiguration aliasing detected.");

            var map = cfg.Maps.Single();
            Assert.That(((IIdentifiable)map).Id, Is.EqualTo(mapId));
            Assert.That(uniqueMaps.Add(map), Is.True, "Cross-task GameMapDefinition aliasing detected.");
            Assert.That(ReferenceEquals(map, map.SafezoneMap), Is.True);
            Assert.That(ReferenceEquals(map, map.ExitGates.Single().Map), Is.True);
        }

        Assert.That(handler.Current, Is.Null);
    }

    /// <summary>
    /// Verifies that <see cref="IIdReferenceHandler.Current"/> is cleared even when deserialization throws.
    /// </summary>
    [Test]
    public void DeserializationFailureStillClearsCurrentResolver()
    {
        var handler = new IdReferenceHandler();
        var deserializer = new JsonObjectDeserializer();
        var invalidJson = Encoding.UTF8.GetBytes("{\"$id\":\"00000000-0000-0000-0000-000000000001\",\"Maps\":[");

        using var stream = new MemoryStream(invalidJson);
        Assert.Throws<JsonException>(() => deserializer.Deserialize<GameConfiguration>(stream, handler));
        Assert.That(handler.Current, Is.Null);
    }

    /// <summary>
    /// Verifies that after a deserialization finishes, the shared <see cref="IdReferenceHandler"/>
    /// does not retain references to the deserialized object graph.
    /// </summary>
    [Test]
    public void CompletedResolverGraphIsEligibleForGarbageCollection()
    {
        var jsonBytes = CreateCircularConfigurationJson(out _, out _, out _);
        var handler = new IdReferenceHandler();
        var deserializer = new JsonObjectDeserializer();

        var weakGraphRef = DeserializeAndReturnWeakReference(deserializer, handler, jsonBytes);

        for (var i = 0; i < 3 && weakGraphRef.IsAlive; i++)
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();
        }

        Assert.That(handler.Current, Is.Null);
        Assert.That(weakGraphRef.IsAlive, Is.False, "IdReferenceHandler retained a completed object graph.");
        GC.KeepAlive(handler);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference DeserializeAndReturnWeakReference(
        JsonObjectDeserializer deserializer,
        IdReferenceHandler handler,
        byte[] jsonBytes)
    {
        var config = DeserializeConfiguration(deserializer, handler, jsonBytes);
        Assert.That(config, Is.Not.Null);
        return new WeakReference(config);
    }

    private static GameConfiguration? DeserializeConfiguration(
        JsonObjectDeserializer deserializer,
        IdReferenceHandler handler,
        byte[] jsonBytes)
    {
        using var stream = new MemoryStream(jsonBytes);
        return deserializer.Deserialize<GameConfiguration>(stream, handler);
    }

    private static byte[] CreateCircularConfigurationJson(out Guid configId, out Guid mapId, out Guid gateId)
    {
        configId = Guid.NewGuid();
        mapId = Guid.NewGuid();
        gateId = Guid.NewGuid();
        var json =
            $$"""
            {
              "$id": "{{configId}}",
              "MaximumLevel": 400,
              "Maps": [
                {
                  "$id": "{{mapId}}",
                  "Number": 0,
                  "SafezoneMap": { "$ref": "{{mapId}}" },
                  "ExitGates": [
                    {
                      "$id": "{{gateId}}",
                      "X1": 10,
                      "Y1": 20,
                      "X2": 30,
                      "Y2": 40,
                      "Map": { "$ref": "{{mapId}}" }
                    }
                  ]
                }
              ]
            }
            """;
        return Encoding.UTF8.GetBytes(json);
    }
}

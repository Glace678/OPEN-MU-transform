// Verifies ObjectMovedPlugIn and ObjectMovedPlugInExtended walk wire parity, fixed-seed oracle replay,
// ScopeWriteFence stale-recipient suppression, and opt-in walk fanout allocation/latency benchmarking.
namespace MUnique.OpenMU.Tests;

using System.Buffers.Binary;
using System.Diagnostics;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.GameServer.RemoteView.World;
using MUnique.OpenMU.Network.PlugIns;
using MUnique.OpenMU.Pathfinding;
using Nito.AsyncEx;

[TestFixture]
public sealed class ObjectMovedWalkTests
{
    private static readonly Direction[] ValidDirections =
    [
        Direction.West, Direction.SouthWest, Direction.South, Direction.SouthEast,
        Direction.East, Direction.NorthEast, Direction.North, Direction.NorthWest,
    ];

    [TestCase(0, false)]
    [TestCase(0, true)]
    [TestCase(1, true)]
    [TestCase(2, true)]
    [TestCase(3, true)]
    [TestCase(5, true)]
    public async Task StandardWalkPacketsMatchWireOracleAsync(int stepCount, bool sendDirections)
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(20, 20), capture: true);
        sink.Take();
        var plugin = new ObjectMovedPlugIn(viewer) { SendWalkDirections = sendDirections };
        var steps = BuildDirections(stepCount, seed: 100 + stepCount);
        var walker = new StubWalker(
            id: 0x0456,
            position: new(21, 22),
            walkTarget: new(25, 27),
            rotation: Direction.SouthEast,
            directions: steps);

        await plugin.ObjectMovedAsync(walker, MoveType.Walk);
        var actual = sink.Take();
        var expected = EncodeStandardWalk(
            headerCode: 0xD4,
            objectId: walker.Id,
            target: walker.WalkTarget,
            rotation: sendDirections && stepCount > 0 ? steps[^1] : walker.Rotation,
            steps: sendDirections && stepCount > 0 ? steps[..^1] : []);

        Assert.That(actual, Is.EqualTo(expected));
    }

    [TestCase(0, ClientLanguage.English, (byte)0x10)]
    [TestCase(6, ClientLanguage.English, (byte)0xD4)]
    [TestCase(6, ClientLanguage.Korean, (byte)0xD3)]
    [TestCase(6, ClientLanguage.Japanese, (byte)0x1D)]
    public async Task WalkHeaderCodeMatchesClientVersionAsync(byte season, ClientLanguage language, byte expectedCode)
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(20, 20), capture: true);
        var versioned = new RemotePlayer(scene.Game, sink, new(season, 3, language));
        sink.Take();
        var plugin = new ObjectMovedPlugIn(versioned);
        var walker = new StubWalker(0x0123, new(10, 12), new(14, 16), Direction.North, []);

        await plugin.ObjectMovedAsync(walker, MoveType.Walk);
        var actual = sink.Take();
        var expected = EncodeStandardWalk(expectedCode, walker.Id, walker.WalkTarget, walker.Rotation, []);
        Assert.That(actual, Is.EqualTo(expected));
    }

    [TestCase(0, false)]
    [TestCase(0, true)]
    [TestCase(1, true)]
    [TestCase(2, true)]
    [TestCase(3, true)]
    [TestCase(5, true)]
    public async Task ExtendedWalkPacketsMatchWireOracleAsync(int stepCount, bool sendDirections)
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(20, 20), capture: true, majorVersion: 106);
        sink.Take();
        var plugin = new ObjectMovedPlugInExtended(viewer) { SendWalkDirections = sendDirections };
        var steps = BuildDirections(stepCount, seed: 200 + stepCount);
        var walker = new StubWalker(
            id: 0x0789,
            position: new(31, 32),
            walkTarget: new(36, 39),
            rotation: Direction.NorthWest,
            directions: steps);

        await plugin.ObjectMovedAsync(walker, MoveType.Walk);
        var actual = sink.Take();
        var expected = EncodeExtendedWalk(
            headerCode: 0xD4,
            objectId: walker.Id,
            source: walker.Position,
            target: walker.WalkTarget,
            rotation: sendDirections && stepCount > 0 ? steps[^1] : walker.Rotation,
            steps: sendDirections && stepCount > 0 ? steps[..^1] : []);

        Assert.That(actual, Is.EqualTo(expected));
    }

    [TestCase(false)]
    [TestCase(true)]
    public async Task FixedSeedOracleReplayProducesIdenticalWalkBytesAsync(bool extended)
    {
        var scene = new ScopeFanoutScene();
        byte major = extended ? (byte)106 : (byte)6;
        var (viewer, sink) = await scene.PlayerAsync(new(20, 20), capture: true, majorVersion: major);
        sink.Take();
        ObjectMovedPlugIn plugin = extended ? new ObjectMovedPlugInExtended(viewer) : new ObjectMovedPlugIn(viewer);
        var rng = new Random(20260402);

        for (int i = 0; i < 200; i++)
        {
            bool sendDirections = (i & 1) == 0;
            plugin.SendWalkDirections = sendDirections;
            int rawLength = rng.Next(0, 10);
            var directions = new Direction[rawLength];
            for (int d = 0; d < rawLength; d++)
            {
                directions[d] = ValidDirections[rng.Next(ValidDirections.Length)];
            }

            var source = new Point((byte)rng.Next(1, 250), (byte)rng.Next(1, 250));
            var target = new Point((byte)rng.Next(1, 250), (byte)rng.Next(1, 250));
            var rotation = ValidDirections[rng.Next(ValidDirections.Length)];
            var walker = new StubWalker((ushort)(0x0100 + i), source, target, rotation, directions);

            await plugin.ObjectMovedAsync(walker, MoveType.Walk);
            var actual = sink.Take();
            var finalRotation = sendDirections && rawLength > 0 ? directions[^1] : rotation;
            var payloadSteps = sendDirections && rawLength > 0 ? directions[..^1] : [];
            var expected = extended
                ? EncodeExtendedWalk(0xD4, walker.Id, source, target, finalRotation, payloadSteps)
                : EncodeStandardWalk(0xD4, walker.Id, target, finalRotation, payloadSteps);

            Assert.That(actual, Is.EqualTo(expected), $"Mismatch at replay step {i} (extended={extended}).");
        }
    }

    [TestCase(false)]
    [TestCase(true)]
    public async Task StaleRecipientSuppressesQueuedWalkFrameAsync(bool extended)
    {
        var scene = new ScopeFanoutScene();
        byte major = extended ? (byte)106 : (byte)6;
        var (viewer, sink) = await scene.PlayerAsync(new(15, 40), capture: true, majorVersion: major);
        var (other, otherSink) = await scene.PlayerAsync(new(16, 40), capture: true, majorVersion: major);
        sink.Take();
        otherSink.Take();

        ObjectMovedPlugIn viewerPlugin = extended
            ? new ObjectMovedPlugInExtended(viewer)
            : new ObjectMovedPlugIn(viewer);
        ObjectMovedPlugIn otherPlugin = extended
            ? new ObjectMovedPlugInExtended(other)
            : new ObjectMovedPlugIn(other);
        var walker = new StubWalker(0x0456, new(16, 40), new(17, 40), Direction.East, []);
        Assert.That(ScopeMailbox.TryGet(viewer, out var mailbox), Is.True);
        var fence = new ScopeWriteFence(viewer, mailbox!, scene.Map, origin: null, binding: 0, mailbox!.Generation);
        var otherMap = new GameMap(new GameMapDefinition(), TimeSpan.FromHours(1), 8);

        var outputGuard = await sink.OutputLock.LockAsync();
        Task queuedWalk;
        using (fence.Enter())
        {
            queuedWalk = viewerPlugin.ObjectMovedAsync(walker, MoveType.Walk).AsTask();
            // Switch viewer's map before OutputLock releases so ScopeViewCalls.StaleRecipient becomes `viewer`.
            viewer.SetCurrentMapSilently(otherMap);
            Assert.That(ScopeViewCalls.StaleRecipient, Is.SameAs(viewer));
            // A different recipient connection must not be suppressed by viewer's stale fence.
            await otherPlugin.ObjectMovedAsync(walker, MoveType.Walk);
        }

        outputGuard.Dispose();
        await queuedWalk.WaitAsync(TimeSpan.FromSeconds(10));

        Assert.That(sink.Take(), Is.Empty,
            "Queued walk frame must be suppressed when ScopeViewCalls.StaleRecipient matches the connection.");
        Assert.That(otherSink.Take(), Is.Not.Empty,
            "An unrelated recipient connection must still receive its walk frame.");
    }

    [Test]
    public async Task WalkFanoutBenchmarkAsync()
    {
        if (Environment.GetEnvironmentVariable("OPENMU_WALK_BENCH") != "1")
        {
            Assert.Ignore("Run in an otherwise idle testhost with OPENMU_WALK_BENCH=1.");
        }

        await RunWalkFanoutSampleAsync(extended: false);
        await RunWalkFanoutSampleAsync(extended: true);
    }

    private static async Task RunWalkFanoutSampleAsync(bool extended)
    {
        const int recipients = 500;
        const int steps = 1000;
        var scene = new ScopeFanoutScene();
        byte major = extended ? (byte)106 : (byte)6;
        var (viewer, _) = await scene.PlayerAsync(new(20, 20), capture: false, majorVersion: major);
        var plugins = new ObjectMovedPlugIn[recipients];
        for (int i = 0; i < recipients; i++)
        {
            var sink = new ScopeFanoutScene.SinkConnection(capture: false);
            var remote = new RemotePlayer(scene.Game, sink, new(major, 3, ClientLanguage.English));
            plugins[i] = extended ? new ObjectMovedPlugInExtended(remote) : new ObjectMovedPlugIn(remote);
        }

        var walker = new StubWalker(0x0321, new(20, 20), new(22, 22), Direction.South, []);
        for (int w = 0; w < 20; w++)
        {
            await BroadcastWalkOnceAsync(plugins, walker);
        }

        GC.Collect(2, GCCollectionMode.Forced, true);
        GC.WaitForPendingFinalizers();
        GC.Collect(2, GCCollectionMode.Forced, true);
        var beforeGen2 = GC.GetGCMemoryInfo().GenerationInfo[2];
        long retainedBefore = beforeGen2.SizeAfterBytes - beforeGen2.FragmentationAfterBytes;
        int g0Before = GC.CollectionCount(0);
        int g1Before = GC.CollectionCount(1);
        int g2Before = GC.CollectionCount(2);

        var stepMicros = new double[steps];
        long allocBefore = GC.GetTotalAllocatedBytes(true);
        long totalStart = Stopwatch.GetTimestamp();
        for (int s = 0; s < steps; s++)
        {
            long t0 = Stopwatch.GetTimestamp();
            await BroadcastWalkOnceAsync(plugins, walker);
            stepMicros[s] = Stopwatch.GetElapsedTime(t0).TotalMicroseconds;
        }

        var totalElapsed = Stopwatch.GetElapsedTime(totalStart);
        long allocBytes = GC.GetTotalAllocatedBytes(true) - allocBefore;
        int g0 = GC.CollectionCount(0) - g0Before;
        int g1 = GC.CollectionCount(1) - g1Before;
        int g2 = GC.CollectionCount(2) - g2Before;
        GC.Collect(2, GCCollectionMode.Forced, true);
        var afterGen2 = GC.GetGCMemoryInfo().GenerationInfo[2];
        long retainedAfter = afterGen2.SizeAfterBytes - afterGen2.FragmentationAfterBytes;
        GC.KeepAlive(viewer);
        GC.KeepAlive(plugins);

        Array.Sort(stepMicros);
        double p50 = Percentile(stepMicros, 0.50);
        double p95 = Percentile(stepMicros, 0.95);
        double p99 = Percentile(stepMicros, 0.99);
        long totalCalls = (long)steps * recipients;
        TestContext.Progress.WriteLine(
            $"WALK_BENCH extended={extended} steps={steps} recipients={recipients} calls={totalCalls} " +
            $"elapsedMs={totalElapsed.TotalMilliseconds:F2} p50Us={p50:F2} p95Us={p95:F2} p99Us={p99:F2} " +
            $"alloc={allocBytes} bytesPerCall={(double)allocBytes / totalCalls:F2} " +
            $"gc0={g0} gc1={g1} gc2={g2} retainedDelta={retainedAfter - retainedBefore}");
    }

    private static async ValueTask BroadcastWalkOnceAsync(ObjectMovedPlugIn[] plugins, StubWalker walker)
    {
        for (int i = 0; i < plugins.Length; i++)
        {
            await plugins[i].ObjectMovedAsync(walker, MoveType.Walk).ConfigureAwait(false);
        }
    }

    private static double Percentile(double[] sorted, double ratio)
    {
        int index = Math.Clamp((int)Math.Ceiling(sorted.Length * ratio) - 1, 0, sorted.Length - 1);
        return sorted[index];
    }

    private static Direction[] BuildDirections(int count, int seed)
    {
        var rng = new Random(seed);
        var result = new Direction[count];
        for (int i = 0; i < count; i++)
        {
            result[i] = ValidDirections[rng.Next(ValidDirections.Length)];
        }

        return result;
    }

    private static byte[] EncodeStandardWalk(
        byte headerCode, ushort objectId, Point target, Direction rotation, ReadOnlySpan<Direction> steps)
    {
        int stepsSize = steps.Length == 0 ? 0 : (steps.Length / 2) + 2;
        var bytes = new byte[8 + stepsSize];
        bytes[0] = 0xC1;
        bytes[1] = (byte)bytes.Length;
        bytes[2] = headerCode;
        BinaryPrimitives.WriteUInt16BigEndian(bytes.AsSpan(3), objectId);
        bytes[5] = target.X;
        bytes[6] = target.Y;
        bytes[7] = (byte)((rotation.ToPacketByte() << 4) | (steps.Length & 0x0F));
        WriteReferenceSteps(bytes.AsSpan(8), steps, stepsSize);
        return bytes;
    }

    private static byte[] EncodeExtendedWalk(
        byte headerCode, ushort objectId, Point source, Point target, Direction rotation, ReadOnlySpan<Direction> steps)
    {
        int stepsSize = steps.Length == 0 ? 0 : (steps.Length / 2) + 2;
        var bytes = new byte[10 + stepsSize];
        bytes[0] = 0xC1;
        bytes[1] = (byte)bytes.Length;
        bytes[2] = headerCode;
        BinaryPrimitives.WriteUInt16BigEndian(bytes.AsSpan(3), objectId);
        bytes[5] = source.X;
        bytes[6] = source.Y;
        bytes[7] = target.X;
        bytes[8] = target.Y;
        bytes[9] = (byte)((rotation.ToPacketByte() << 4) | (steps.Length & 0x0F));
        WriteReferenceSteps(bytes.AsSpan(10), steps, stepsSize);
        return bytes;
    }

    private static void WriteReferenceSteps(Span<byte> stepData, ReadOnlySpan<Direction> steps, int stepsSize)
    {
        if (steps.IsEmpty)
        {
            return;
        }

        stepData[0] = (byte)((steps[0].ToPacketByte() << 4) | stepsSize);
        for (int i = 0; i < stepsSize - 1; i += 2)
        {
            int index = 1 + (i / 2);
            byte first = steps[i].ToPacketByte();
            byte second = steps.Length > i + 1 ? steps[i + 1].ToPacketByte() : (byte)0;
            stepData[index] = (byte)((first << 4) | second);
        }
    }

    private sealed class StubWalker(
        ushort id, Point position, Point walkTarget, Direction rotation, Direction[] directions)
        : ILocateable, IRotatable, ISupportWalk
    {
        public ushort Id { get; } = id;

        public GameMap? CurrentMap => null;

        public Point Position { get; set; } = position;

        public Direction Rotation { get; set; } = rotation;

        public bool CanWalkOnSafezone => true;

        public bool IsWalking => true;

        public TimeSpan StepDelay => TimeSpan.Zero;

        public Point WalkTarget { get; } = walkTarget;

        public ValueTask<int> GetStepsAsync(Memory<WalkingStep> steps) => ValueTask.FromResult(0);

        public ValueTask<int> GetDirectionsAsync(Memory<Direction> target)
        {
            directions.AsSpan().CopyTo(target.Span);
            return ValueTask.FromResult(directions.Length);
        }

        public ValueTask StopWalkingAsync() => ValueTask.CompletedTask;
    }
}

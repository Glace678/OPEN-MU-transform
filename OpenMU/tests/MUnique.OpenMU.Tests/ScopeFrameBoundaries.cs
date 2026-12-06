// Exercise one-pass inputs and the exact C1/C2 count transitions using a real Season 6 memory connection.
namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.RemoteView;
using MUnique.OpenMU.GameServer.RemoteView.World;
using MUnique.OpenMU.Network.Packets.ServerToClient;
using Nito.AsyncEx;

[TestFixture]
public sealed class ScopeFrameBoundaries
{
    [Test]
    public async Task SeasonSixSplitsAt125And255WithoutDroppingIdsAsync()
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(40, 40), true);
        sink.Take();
        var ids = Enumerable.Range(1, 511).Select(i => new Id((ushort)i)).ToArray();
        await new ObjectsOutOfScopePlugIn(viewer).ObjectsOutOfScopeAsync(Once<IIdentifiable>(ids));
        var left = ScopeWireContractTests.Split(sink.Take());
        Assert.That(left.Select(f => (int)f[3]), Is.EqualTo(new[] { 125, 125, 125, 125, 11 }));
        var restored = new List<ushort>();
        foreach (var bytes in left)
        {
            var frame = (MapObjectOutOfScopeRef)bytes.AsSpan();
            for (int i = 0; i < frame.ObjectCount; i++)
            {
                restored.Add(frame[i].Id);
            }
        }

        Assert.That(restored, Is.EqualTo(ids.Select(i => i.Value)));
        var monster = await scene.MonsterAsync(new(70, 40));
        await new NewNpcsInScopePlugIn(viewer).NewNpcsInScopeAsync(Once(Enumerable.Repeat(monster, 511)));
        var npcFrames = ScopeWireContractTests.Split(sink.Take());
        Assert.That(npcFrames.Select(x => (int)x[4]), Is.EqualTo(new[] { 255, 255, 1 }));
        Assert.That(npcFrames.All(x => x.Length == 5 + 10 * x[4]), Is.True);

        await new NewPlayersInScopePlugIn(viewer).NewPlayersInScopeAsync(Once(Enumerable.Repeat(viewer, 256)));
        var people = ScopeWireContractTests.Split(sink.Take());
        Assert.That(people.Select(x => (int)x[4]), Is.EqualTo(new[] { 255, 1 }));
        Assert.That(people.All(x => x.Length == 5 + 36 * x[4]), Is.True);
    }

    [TestCase((byte)6, 18, 2)]
    [TestCase((byte)106, 27, 1)]
    public async Task TransformedRowsRespectProtocolWidthAsync(byte major, int previewBytes, int expectedPerFrame)
    {
        var scene = new ScopeFanoutScene();
        var (viewer, sink) = await scene.PlayerAsync(new(15, 40), true, major);
        var (subject, _) = await scene.PlayerAsync(new(16, 40));
        var serializer = viewer.ViewPlugIns.GetPlugIn<IAppearanceSerializer>()!;
        Assert.That(serializer.NeededSpace, Is.EqualTo(previewBytes));
        subject.Attributes!.AddElement(new SimpleElement(42, AggregateType.AddRaw), Stats.TransformationSkin);
        Assert.That(subject.Attributes[Stats.TransformationSkin], Is.EqualTo(42));
        sink.Take();
        var view = viewer.ViewPlugIns.GetPlugIn<INewPlayersInScopePlugIn>()!;
        await view.NewPlayersInScopeAsync([subject, subject]);
        var frames = ScopeWireContractTests.Split(sink.Take());
        Assert.That(frames.Count, Is.EqualTo(2 / expectedPerFrame));
        byte[] expectedAppearance = new byte[previewBytes];
        serializer.WriteAppearanceData(expectedAppearance, subject.AppearanceData, false);
        int width = AddTransformedCharactersToScopeRef.CharacterDataRef.GetRequiredSize(0) + previewBytes - 18;
        foreach (var bytes in frames)
        {
            Assert.That(bytes[3], Is.EqualTo(AddTransformedCharactersToScopeRef.Code));
            Assert.That(bytes[4], Is.EqualTo(expectedPerFrame));
            Assert.That(bytes.Length, Is.EqualTo(5 + expectedPerFrame * width));
            for (int i = 0; i < expectedPerFrame; i++)
            {
                var record = bytes.AsSpan(5 + i * width, width);
                var row = new AddTransformedCharactersToScopeRef.CharacterDataRef(record);
                Assert.That(row.Skin, Is.EqualTo(42));
                var actual = record.Slice(width - previewBytes - 1, previewBytes);
                Assert.That(actual.ToArray(), Is.EqualTo(expectedAppearance));
                Assert.That(record[^1], Is.Zero);
            }
        }
    }

    [Test]
    public async Task TeleportIntoViewEmitsOneEnterNotAnotherRefreshAsync()
    {
        var scene = new ScopeFanoutScene();
        var (_, sink) = await scene.PlayerAsync(new(15, 40), true);
        var (mover, _) = await scene.PlayerAsync(new(30, 40));
        sink.Take();
        await scene.Map.MoveAsync(mover, new(15, 40), new AsyncLock(), MoveType.Teleport);
        var frames = ScopeWireContractTests.Split(sink.Take());
        Assert.That(frames.Count(f => f[0] == 0xC2 && f[3] == AddCharactersToScopeRef.Code), Is.EqualTo(1));
    }

    private static IEnumerable<T> Once<T>(IEnumerable<T> values)
    {
        int enumerations = 0;
        return Iterate();

        IEnumerable<T> Iterate()
        {
            if (++enumerations != 1)
            {
                throw new InvalidOperationException("A single-pass scope source was enumerated twice.");
            }

            foreach (var value in values)
            {
                yield return value;
            }
        }
    }

    private sealed record Id(ushort Value) : IIdentifiable
    {
        ushort IIdentifiable.Id => this.Value;
    }
}

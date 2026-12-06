// Exercise one-pass inputs and the exact C1/C2 count transitions using a real Season 6 memory connection.
namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.World;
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

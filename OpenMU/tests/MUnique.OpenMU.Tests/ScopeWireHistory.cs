// The stationary witness sees no map-reset packet. Every entity id must alternate add/leave until teardown.
namespace MUnique.OpenMU.Tests;

using System.Buffers.Binary;
using MUnique.OpenMU.Network.Packets.ServerToClient;

internal static class ScopeWireHistory
{
    internal static void AssertBalanced(byte[] wire)
    {
        var known = new HashSet<ushort>();
        int adds = 0;
        int leaves = 0;
        foreach (var frame in ScopeWireContractTests.Split(wire))
        {
            if (frame[0] == 0xC1 && frame[2] == ObjectGotKilledRef.Code)
            {
                var kill = (ObjectGotKilledRef)frame.AsSpan();
                Assert.That(known.Remove(kill.KilledId), Is.True, $"Death before enter {kill.KilledId}");
                leaves++;
            }
            else if (frame[0] == 0xC1 && frame[2] == MapObjectOutOfScopeRef.Code)
            {
                var outFrame = (MapObjectOutOfScopeRef)frame.AsSpan();
                for (int i = 0; i < outFrame.ObjectCount; i++)
                {
                    Assert.That(known.Remove(outFrame[i].Id), Is.True, $"Out of sequence leave {outFrame[i].Id}");
                    leaves++;
                }
            }
            else if (frame[0] == 0xC2
                && (frame[3] == AddCharactersToScopeRef.Code || frame[3] == AddNpcsToScopeRef.Code))
            {
                var records = frame.AsSpan(5);
                for (int i = 0; i < frame[4]; i++)
                {
                    ushort id = (ushort)(BinaryPrimitives.ReadUInt16BigEndian(records) & 0x7FFF);
                    Assert.That(known.Add(id), Is.True, $"Repeated enter {id}");
                    int size = frame[3] == AddNpcsToScopeRef.Code ? 10 : 36 + records[35];
                    records = records[size..];
                    adds++;
                }
            }
        }

        Assert.That(known, Is.Empty);
        Assert.That(adds, Is.GreaterThan(1000));
        TestContext.Progress.WriteLine($"SCOPE_ORDER distinctTransitions={adds + leaves} adds={adds} leaves={leaves}");
    }
}

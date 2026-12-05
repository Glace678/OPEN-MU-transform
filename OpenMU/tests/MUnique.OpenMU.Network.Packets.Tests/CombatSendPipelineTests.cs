// <copyright file="CombatSendPipelineTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Network.Packets.Tests;

using System.Buffers;
using System.Diagnostics;
using System.IO.Pipelines;
using Microsoft.Extensions.Logging.Abstractions;
using MUnique.OpenMU.Network.Packets.ServerToClient;

[TestFixture]
public class CombatSendPipelineTests
{
    // The baseline is the previous generated encoder, including the captured
    // per-call writer delegate. Both arms use real Connection + ExtendedPipeWriter.
    private static async ValueTask Legacy(Connection c, ushort target, ushort amount)
    {
        int Write()
        {
            var span = c.Output.GetSpan(ObjectHitRef.Length)[..ObjectHitRef.Length];
            span.Clear();
            var p = new ObjectHitRef(span);
            p.HeaderCode = 0x11;
            p.ObjectId = target;
            p.HealthDamage = amount;
            p.Kind = DamageKind.CriticalBlue;
            p.IsRageFighterStreakHit = false;
            p.IsRageFighterStreakFinalHit = false;
            p.IsDoubleDamage = true;
            p.IsTripleDamage = false;
            p.ShieldDamage = 5;
            return p.Header.Length;
        }

        await c.SendAsync(Write).ConfigureAwait(false);
    }

    [Test]
    public void ThirtyTwoTargetDamageBurstsAreByteIdenticalAndAllocateLess()
    {
        (long Bytes, ulong Digest) Measure(bool old)
        {
            var pipe = new DuplexPipe(new PipeOptions(pauseWriterThreshold: 0, resumeWriterThreshold: 0));
            using var c = new Connection(pipe, null, null, NullLogger<Connection>.Instance);
            var timings = new List<double>(1200);
            ulong hash = 14695981039346656037UL;
            long before = 0;
            for (int i = -100; i < 1200; ++i)
            {
                if (i == 0) before = GC.GetAllocatedBytesForCurrentThread();
                var t = Stopwatch.GetTimestamp();
                for (ushort j = 0; j < 32; ++j)
                {
                    var send = old ? Legacy(c, j, (ushort)(j + 100)) :
                        c.SendObjectHitAsync(0x11, j, (ushort)(j + 100), DamageKind.CriticalBlue, false, false, true, false, 5);
                    // Pause threshold is disabled only in this synchronous
                    // microbenchmark; the production writer still honors pressure.
                    if (!send.IsCompletedSuccessfully) throw new InvalidOperationException("Unexpected suspension");
                    send.GetAwaiter().GetResult();
                }

                if (!pipe.SendPipe.Reader.TryRead(out var read) || read.Buffer.Length != 32L * ObjectHitRef.Length)
                    throw new InvalidOperationException("Incomplete burst");
                foreach (var segment in read.Buffer)
                    foreach (var b in segment.Span) hash = unchecked((hash ^ b) * 1099511628211UL);
                pipe.SendPipe.Reader.AdvanceTo(read.Buffer.End);
                if (i >= 0) timings.Add(Stopwatch.GetElapsedTime(t).TotalMicroseconds);
            }

            var allocations = GC.GetAllocatedBytesForCurrentThread() - before;
            timings.Sort();
            TestContext.Out.WriteLine(FormattableString.Invariant($"combat baseline={old} bursts=1200 packets=38400 bytes_per_packet={allocations / 38400.0:F2} packets_s={38400e6 / timings.Sum():F0} p99_us={timings[1187]:F3} p999_us={timings[1198]:F3}"));
            return (allocations, hash);
        }

        var baseline = Measure(true);
        var candidate = Measure(false);
        Assert.That(candidate.Digest, Is.EqualTo(baseline.Digest));
        Assert.That(candidate.Bytes, Is.LessThan(baseline.Bytes));
    }
}

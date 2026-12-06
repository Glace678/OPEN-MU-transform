// 精确对比原 main 和候选。只对两边使用相同工作负载的热区计时，分配及 GC 按轮单独记录。
namespace AttributeProof;

using System.Diagnostics;
using NewScenario = Current.Scenario;
using OldScenario = Legacy.Scenario;

internal static class Program
{
    private const int Groups = 500_000;
    private const int Keys = 13;
    private const int Iterations = 1_000_000;
    private const int Pairs = 11;
    private const int Seed = 0x5EED123;

    public static int Main()
    {
        var speedup = Benchmark();
        CheckCascadeAndOperators();
        Differential();
        NewScenario.VerifyBoundedFallback();
        Console.WriteLine("1,500 distinct keys and their GUID aliases survive registry overflow.");
        return speedup >= 3.5 ? 0 : 2;
    }

    private static void CheckCascadeAndOperators()
    {
        var before = new OldScenario().ObserveCascade();
        var after = new NewScenario().ObserveCascade();
        Console.WriteLine($"Six roots: legacy {before}; batched {after}.");
        if (before.Events <= 1 || before.Evaluations <= 1 || after.Events != 1 || after.Evaluations != 1)
        {
            throw new InvalidOperationException("Cascade amplification did not converge to one evaluation and event.");
        }

        if (BitConverter.SingleToUInt32Bits(before.Value) != BitConverter.SingleToUInt32Bits(after.Value))
        {
            throw new InvalidOperationException("Cascade result changed.");
        }

        var expected = OldScenario.FormulaCorners();
        if (!expected.SequenceEqual(NewScenario.FormulaCorners()))
        {
            throw new InvalidOperationException("Legacy/current operator corner cases differ.");
        }

        Console.WriteLine($"{expected.Length} multi-input/operator corner cases match bit-for-bit.");
    }

    private static double Benchmark()
    {
        var old = new OldScenario();
        var current = new NewScenario();
        Func<int, double> before = old.ReadMixed;
        Func<int, double> after = current.ReadMixed;
        for (var i = 0; i < 8; i++)
        {
            _ = before(100_000);
            _ = after(100_000);
        }

        var oldMs = new double[Pairs];
        var newMs = new double[Pairs];
        for (var i = 0; i < Pairs; i++)
        {
            var first = Measure((i & 1) == 0 ? before : after);
            var second = Measure((i & 1) == 0 ? after : before);
            var (legacy, candidate) = (i & 1) == 0 ? (first, second) : (second, first);
            if (legacy.Sum != candidate.Sum || candidate.Bytes != 0 || candidate.Gen0 != 0)
            {
                throw new InvalidOperationException($"Checksum/allocation/Gen0 mismatch: {legacy}; {candidate}");
            }

            oldMs[i] = legacy.Ms;
            newMs[i] = candidate.Ms;
            Console.WriteLine($"Pair {i + 1}: baseline {legacy}, candidate {candidate}");
        }

        Array.Sort(oldMs);
        Array.Sort(newMs);
        var median = Pairs / 2;
        var speedup = oldMs[median] / newMs[median];
        Console.WriteLine($"Median: {oldMs[median]:F3} -> {newMs[median]:F3} ms; speedup {speedup:F3}x.");
        return speedup;
    }

    private static Sample Measure(Func<int, double> read)
    {
        var gen = GC.CollectionCount(0);
        var allocated = GC.GetAllocatedBytesForCurrentThread();
        var start = Stopwatch.GetTimestamp();
        var sum = read(Iterations);
        var elapsed = Stopwatch.GetElapsedTime(start).TotalMilliseconds;
        return new(elapsed, GC.GetAllocatedBytesForCurrentThread() - allocated, GC.CollectionCount(0) - gen, sum);
    }

    private static void Differential()
    {
        var random = new Random(Seed);
        var old = new OldScenario();
        var current = new NewScenario();
        var builds = 0;
        var mutations = 0;
        for (var state = 0; state < Groups; state++)
        {
            using (state % 2 == 0 ? current.Begin() : null)
            {
                var commands = random.Next(1, 5);
                for (var n = 0; n < commands; n++)
                {
                    var code = random.Next(256);
                    var slot = random.Next(12);
                    var index = random.Next(13);
                    var value = (random.Next(-4000, 8000) + 0.1f) / 127f;
                    old.Apply(code, slot, index, value);
                    current.Apply(code, slot, index, value);
                    builds += code == 0 ? 1 : 0;
                    mutations++;
                }
            }

            CheckState(state, old, current);
        }

        Console.WriteLine($"Seed {Seed}; {Groups} states; {mutations} commands; {builds} rebuilds;");
        Console.WriteLine($"{Groups * Keys} bit-exact float comparisons; zero mismatches.");
    }

    private static void CheckState(int state, OldScenario old, NewScenario current)
    {
        for (var i = 0; i < Keys; i++)
        {
            var expected = BitConverter.SingleToInt32Bits(old.Read(i));
            var actual = BitConverter.SingleToInt32Bits(current.Read(i));
            if (expected != actual)
            {
                throw new InvalidOperationException($"State {state}, key {i}: {expected:X8} != {actual:X8}.");
            }
        }
    }

    private readonly record struct Sample(double Ms, long Bytes, int Gen0, double Sum);
}

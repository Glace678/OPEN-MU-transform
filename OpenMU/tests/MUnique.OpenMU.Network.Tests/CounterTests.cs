// <copyright file="CounterTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Network.Tests;

using System.Threading;

/// <summary>
/// Tests for <see cref="Counter"/>.
/// </summary>
[TestFixture]
public class CounterTests
{
    /// <summary>
    /// Tests that the default counter starts at 0 and wraps around from 255 back to 0.
    /// </summary>
    [Test]
    public void DefaultCounterWrapsFrom255To0()
    {
        var counter = new Counter();
        Assert.That(counter.Count, Is.EqualTo(0));

        for (int expected = 0; expected <= 255; expected++)
        {
            Assert.That(counter.Count, Is.EqualTo(expected));
            counter.Increase();
        }

        Assert.That(counter.Count, Is.EqualTo(0));
    }

    /// <summary>
    /// Tests that constructing a counter with min greater than max throws <see cref="ArgumentException"/>.
    /// </summary>
    [Test]
    public void ConstructorThrowsWhenMinGreaterThanMax()
    {
        Assert.That(() => new Counter(10, 5), Throws.ArgumentException);
    }

    /// <summary>
    /// Tests that a counter where min equals max stays at min across increases and resets.
    /// </summary>
    [Test]
    public void MinEqualsMaxStaysAtMin()
    {
        var counter = new Counter(7, 7);
        Assert.That(counter.Count, Is.EqualTo(7));

        for (int i = 0; i < 5; i++)
        {
            counter.Increase();
            Assert.That(counter.Count, Is.EqualTo(7));
        }

        counter.Count = 42;
        Assert.That(counter.Count, Is.EqualTo(42));
        counter.Increase();
        Assert.That(counter.Count, Is.EqualTo(7));

        counter.Count = -10;
        counter.Increase();
        Assert.That(counter.Count, Is.EqualTo(7));
    }

    /// <summary>
    /// Tests that out-of-range manual <see cref="Counter.Count"/> assignments snap back to min on <see cref="Counter.Increase"/>.
    /// </summary>
    /// <param name="outOfRangeValue">The manual out-of-range value.</param>
    [TestCase(-1)]
    [TestCase(0)]
    [TestCase(9)]
    [TestCase(20)]
    [TestCase(21)]
    [TestCase(int.MinValue)]
    [TestCase(int.MaxValue)]
    public void OutOfRangeManualCountSnapsToMinOnIncrease(int outOfRangeValue)
    {
        var counter = new Counter(10, 20);
        counter.Count = outOfRangeValue;
        Assert.That(counter.Count, Is.EqualTo(outOfRangeValue));

        counter.Increase();
        Assert.That(counter.Count, Is.EqualTo(10));

        counter.Increase();
        Assert.That(counter.Count, Is.EqualTo(11));
    }

    /// <summary>
    /// Tests that <see cref="Counter.Reset"/> sets the count back to the minimum value.
    /// </summary>
    [Test]
    public void ResetSetsCountToMin()
    {
        var counter = new Counter(5, 15);
        counter.Increase();
        counter.Increase();
        Assert.That(counter.Count, Is.EqualTo(7));

        counter.Reset();
        Assert.That(counter.Count, Is.EqualTo(5));
    }

    /// <summary>
    /// Tests that concurrent <see cref="Counter.Increase"/> calls preserve wrap-around semantics without losing updates.
    /// </summary>
    [Test]
    public void ConcurrentIncreasePreservesExactWrapAround()
    {
        const byte min = 1;
        const byte max = 50;
        const int range = max - min + 1;
        const int threadCount = 8;
        const int incrementsPerThread = 25_000;

        var counter = new Counter(min, max);
        using var startGate = new ManualResetEventSlim(false);
        var outOfRangeObserved = 0;

        var threads = new Thread[threadCount];
        for (int i = 0; i < threadCount; i++)
        {
            threads[i] = new Thread(() =>
            {
                startGate.Wait();
                for (int step = 0; step < incrementsPerThread; step++)
                {
                    counter.Increase();
                    var observed = counter.Count;
                    if (observed < min || observed > max)
                    {
                        Interlocked.Exchange(ref outOfRangeObserved, 1);
                    }
                }
            });
            threads[i].Start();
        }

        startGate.Set();
        foreach (var thread in threads)
        {
            thread.Join();
        }

        var expectedFinalCount = min + ((threadCount * incrementsPerThread) % range);
        Assert.That(outOfRangeObserved, Is.EqualTo(0));
        Assert.That(counter.Count, Is.EqualTo(expectedFinalCount));
    }
}

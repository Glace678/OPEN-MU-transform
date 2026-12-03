// <copyright file="SoloTidesPopulationTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.GameLogic;

/// <summary>Tests bounded nonlinear scaling and population churn without real timers or load assumptions.</summary>
[TestFixture]
public class SoloTidesPopulationTests
{
    /// <summary>The domain has an interior peak and only helps when the same map is busy.</summary>
    [Test]
    public void RespawnBudgetAcrossPopulationDomain()
    {
        var baseline = TimeSpan.FromSeconds(45);
        var peak = Enumerable.Range(1, 500).MaxBy(n => SoloTidesPopulation.Tide(n));
        Assert.That(peak, Is.EqualTo(22));
        Assert.That(SoloTidesPopulation.Tide(1), Is.Zero);
        Assert.That(SoloTidesPopulation.Tide(500), Is.Zero);

        for (var online = 1; online <= 500; online++)
        {
            var tide = SoloTidesPopulation.Tide(online);
            Assert.That(tide, Is.InRange(0, 1), $"online: {online}");
            Assert.That(SoloTidesPopulation.ScaleRespawn(baseline, online, 1), Is.EqualTo(baseline));

            for (var local = 2; local <= online; local++)
            {
                var delay = SoloTidesPopulation.ScaleRespawn(baseline, online, local);
                Assert.That(delay.TotalSeconds, Is.InRange(45 * 0.75, 45));
            }
        }

        Assert.That(SoloTidesPopulation.ScaleRespawn(baseline, 22, 22),
            Is.LessThan(SoloTidesPopulation.ScaleRespawn(baseline, 499, 22)));
        Assert.That(SoloTidesPopulation.ScaleRespawn(baseline, 500, 500), Is.LessThan(baseline));
        Assert.That(SoloTidesPopulation.ScaleRespawn(TimeSpan.FromSeconds(7), 22, 22).TotalSeconds, Is.EqualTo(7));
        Assert.That(SoloTidesPopulation.ScaleRespawn(TimeSpan.FromSeconds(9), 22, 22).TotalSeconds, Is.EqualTo(8));
    }

    /// <summary>Checks sampling cadence, deduplication, transient churn, and crowded and isolated maps.</summary>
    [Test]
    public void SamplerKeepsPendingDelayFrozenAndIndependentOfOtherMaps()
    {
        var clock = new ManualTimeProvider();
        var route = Guid.NewGuid();
        var remoteRoute = Guid.NewGuid();
        var baseline = TimeSpan.FromSeconds(45);
        var roster = new List<(string, Guid)> { ("solo", route), ("SOLO", route) };
        var scans = 0;
        var sampler = new SoloTidesPopulation(clock, () =>
        {
            scans++;
            return roster;
        });

        clock.Advance(30);
        sampler.Sample();
        Assert.That(sampler.GetRespawnDelay(baseline, route), Is.EqualTo(baseline));
        for (var i = 0; i < 499; i++)
        {
            roster.Add(($"remote{i}", remoteRoute));
        }

        clock.Advance(30);
        sampler.Sample();
        Assert.That(sampler.GetRespawnDelay(baseline, route), Is.EqualTo(baseline));
        Assert.That(sampler.GetLocalTide(route), Is.Zero);
        roster.RemoveAll(p => p.Item2 == remoteRoute);
        for (var i = 0; i < 21; i++)
        {
            roster.Add(($"local{i}", route));
        }

        clock.Advance(29);
        sampler.Sample();
        Assert.That(scans, Is.EqualTo(2));
        Assert.That(sampler.GetRespawnDelay(baseline, route), Is.EqualTo(baseline));
        clock.Advance(1);
        sampler.Sample();
        var alreadyScheduled = sampler.GetRespawnDelay(baseline, route);
        Assert.That(alreadyScheduled, Is.LessThan(baseline));
        Assert.That(sampler.GetRespawnDelay(baseline, remoteRoute), Is.EqualTo(baseline));
        Assert.That(sampler.GetLocalTide(route), Is.GreaterThan(0));
        Assert.That(sampler.GetLocalTide(remoteRoute), Is.Zero);

        roster.RemoveRange(2, 21);
        clock.Advance(30);
        sampler.Sample();
        Assert.That(scans, Is.EqualTo(4));
        Assert.That(sampler.GetRespawnDelay(baseline, route), Is.EqualTo(baseline));
        Assert.That(alreadyScheduled, Is.LessThan(baseline));
    }

    /// <summary>A single player keeps the solo amount and a crowded party shares one budget.</summary>
    [Test]
    public void SharedZenScalesWithoutMultiplyingPayouts()
    {
        for (var n = 1; n <= 500; n++)
        {
            var tide = SoloTidesPopulation.Tide(n);
            Assert.That(SoloTidesPopulation.GetSharedZenPool(50, 1, tide), Is.EqualTo(50));
            for (var members = 2; members <= 5; members++)
            {
                var pool = SoloTidesPopulation.GetSharedZenPool(50, members, tide);
                Assert.That(pool, Is.GreaterThanOrEqualTo(50).And.LessThan(members * 50));
            }
        }

        Assert.That(SoloTidesPopulation.GetSharedZenPool(100, 5, SoloTidesPopulation.Tide(22)),
            Is.GreaterThan(SoloTidesPopulation.GetSharedZenPool(100, 5, SoloTidesPopulation.Tide(500))));
        Assert.That(SoloTidesPopulation.GetSharedZenPool(uint.MaxValue, 5, 1), Is.EqualTo(uint.MaxValue));
    }

    private sealed class ManualTimeProvider : TimeProvider
    {
        private long _timestamp;

        public override long TimestampFrequency => TimeSpan.TicksPerSecond;

        public override long GetTimestamp() => this._timestamp;

        internal void Advance(int seconds) => this._timestamp += TimeSpan.FromSeconds(seconds).Ticks;
    }
}

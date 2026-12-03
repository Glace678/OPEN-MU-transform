// <copyright file="SoloTidesPopulation.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Threading;

/// <summary>
/// Per-game-server population sample. Its immutable snapshots adjust respawn and the budget
/// of locally shared rewards, never the current health or damage of an existing fight.
/// </summary>
internal sealed class SoloTidesPopulation
{
    private static readonly TimeSpan SampleInterval = TimeSpan.FromSeconds(30);
    private static readonly TimeSpan MinimumScaledRespawn = TimeSpan.FromSeconds(8);

    private readonly object _sync = new();
    private readonly TimeProvider _clock;
    private readonly Func<IEnumerable<(string Account, Guid Map)>> _readRoster;
    private Snapshot _current = new(1, 1, new Dictionary<Guid, MapPresence>());
    private long _sampledAt;

    internal SoloTidesPopulation(TimeProvider clock, Func<IEnumerable<(string Account, Guid Map)>> readRoster)
    {
        this._clock = clock;
        this._readRoster = readRoster;
        this._sampledAt = clock.GetTimestamp();
    }

    /// <summary>Returns the bounded, non-monotonic world tide with its peak near 22 players.</summary>
    internal static double Tide(double population)
    {
        var n = double.IsFinite(population) ? Math.Clamp(population, 1, 500) : 1;
        var u = Math.Log(n) / Math.Log(500);
        var x = u * (1 - u);
        return 16 * x * x;
    }

    /// <summary>Calculates the spawn delay from one already captured sample.</summary>
    internal static TimeSpan ScaleRespawn(TimeSpan baseline, double world, double local)
    {
        if (baseline <= MinimumScaledRespawn || local <= 1 || !double.IsFinite(local))
        {
            return baseline;
        }

        var localPressure = LocalPressure(local);
        // Some relief remains for a genuinely full map, but the mid-population crest is stronger.
        var ticksSaved = (long)(baseline.Ticks * (0.10 + (0.15 * Tide(world))) * localPressure);
        return TimeSpan.FromTicks(Math.Max(MinimumScaledRespawn.Ticks, baseline.Ticks - ticksSaved));
    }

    /// <summary>Samples entered characters at most once per 30 seconds, even on overlapping ticks.</summary>
    internal void Sample()
    {
        lock (this._sync)
        {
            var now = this._clock.GetTimestamp();
            var elapsed = this._clock.GetElapsedTime(this._sampledAt, now);
            if (elapsed < SampleInterval)
            {
                return;
            }

            // The same logged-in account is counted once, including during a map handoff.
            var mapByAccount = new Dictionary<string, Guid>(StringComparer.OrdinalIgnoreCase);
            foreach (var (account, map) in this._readRoster())
            {
                if (string.IsNullOrWhiteSpace(account) || map == Guid.Empty)
                {
                    continue;
                }

                if (!mapByAccount.TryGetValue(account, out var existing) || map.CompareTo(existing) < 0)
                {
                    mapByAccount[account] = map;
                }
            }

            var rawMaps = new Dictionary<Guid, int>();
            foreach (var map in mapByAccount.Values)
            {
                rawMaps[map] = rawMaps.GetValueOrDefault(map) + 1;
            }

            var rawWorld = Math.Clamp(mapByAccount.Count, 1, 500);
            var amount = 1 - Math.Pow(0.5, Math.Min(elapsed.TotalSeconds, 120) / 60);
            var before = Volatile.Read(ref this._current);
            var maps = new Dictionary<Guid, MapPresence>(rawMaps.Count);
            foreach (var (map, actual) in rawMaps)
            {
                var raw = Math.Clamp(actual, 1, 500);
                var prior = before.Maps.TryGetValue(map, out var previous) ? previous.Smoothed : 1;
                maps.Add(map, new MapPresence(raw, raw == 1 ? 1 : prior + ((raw - prior) * amount)));
            }

            // Reaching solo mode on an observed sample restores solo timing immediately.
            var world = rawWorld == 1 ? 1 : before.Smoothed + ((rawWorld - before.Smoothed) * amount);
            Volatile.Write(ref this._current, new Snapshot(rawWorld, world, maps));
            this._sampledAt = now;
        }
    }

    /// <summary>Reads the nonlinear tide associated with the current smoothed world count.</summary>
    internal double GetWorldTide() => Tide(Volatile.Read(ref this._current).Smoothed);

    /// <summary>Limits a shared reward to the population pressure of the actual map of the kill.</summary>
    internal double GetLocalTide(Guid map)
    {
        var sample = Volatile.Read(ref this._current);
        return sample.Raw > 1 && sample.Maps.TryGetValue(map, out var presence) && presence.Raw > 1
            ? Tide(sample.Smoothed) * LocalPressure(presence.Smoothed)
            : 0;
    }

    /// <summary>Scales one monetary pool, not one full payout per nearby player.</summary>
    internal static uint GetSharedZenPool(uint baseline, int eligible, double localTide)
    {
        var extra = Math.Clamp(eligible, 1, 5) - 1;
        if (extra == 0 || baseline == 0)
        {
            return baseline;
        }

        var tide = double.IsFinite(localTide) ? Math.Clamp(localTide, 0, 1) : 0;
        var pool = baseline * (1 + (extra * (0.12 + (0.10 * tide))));
        return (uint)Math.Min(uint.MaxValue, Math.Floor(pool));
    }

    /// <summary>Reads the immutable published snapshot once, without enumerating players or acquiring a lock.</summary>
    internal TimeSpan GetRespawnDelay(TimeSpan baseline, Guid map)
    {
        var sample = Volatile.Read(ref this._current);
        return sample.Raw > 1
            && sample.Maps.TryGetValue(map, out var presence)
            && presence.Raw > 1
            ? ScaleRespawn(baseline, sample.Smoothed, presence.Smoothed)
            : baseline;
    }

    private static double LocalPressure(double local) => 1 - Math.Exp(-(Math.Clamp(local, 1, 500) - 1) / 7);

    private readonly record struct MapPresence(int Raw, double Smoothed);

    private sealed record Snapshot(int Raw, double Smoothed, IReadOnlyDictionary<Guid, MapPresence> Maps);
}

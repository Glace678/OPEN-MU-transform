// <copyright file="LoginThrottle.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic;

using System.Collections.Concurrent;
using System.Threading;

/// <summary>
/// Process-global brute-force throttle for sensitive account-gated actions (vault pin,
/// security code, and login attempts).
/// </summary>
/// <remarks>
/// The state is keyed by account login name or IP so that a client disconnect/reconnect within the
/// same server process no longer resets the failure counter — previously the counter lived on
/// the per-session <see cref="Player"/> object, so dropping the connection and logging back in
/// gave an attacker a fresh set of attempts.
/// <para>
/// Operations synchronize per key via a per-entry lock instead of a process-global lock, so
/// unrelated accounts do not contend. Expired lockouts and stale idle failure records are pruned
/// lazily in <see cref="IsLockedOut"/> and reclaimed in bounded single-flight sweeps so memory
/// remains bounded under key churn.
/// </para>
/// </remarks>
public static class LoginThrottle
{
    /// <summary>
    /// Key-count threshold above which new-key insertions also trigger periodic high-watermark sweeps.
    /// </summary>
    internal const int EvictionHighWatermark = 4096;

    /// <summary>
    /// Idle duration after which a non-locked failure counter is considered stale and eligible for eviction.
    /// </summary>
    internal static readonly TimeSpan IdleEntryExpiration = TimeSpan.FromMinutes(15);

    /// <summary>
    /// Minimum clock interval between periodic eviction sweeps.
    /// </summary>
    internal static readonly TimeSpan SweepInterval = TimeSpan.FromMinutes(5);

    private static readonly ConcurrentDictionary<string, ThrottleState> States = new(StringComparer.Ordinal);
    private static int _approximateCount;
    private static long _lastSweepUtcTicks;
    private static int _newKeysSinceLastSweep;
    private static int _sweepInProgress;

    /// <summary>
    /// Gets the current number of tracked throttle keys (for testing and diagnostics).
    /// </summary>
    internal static int TrackedKeyCount => States.Count;

    /// <summary>
    /// Returns whether the given key is currently inside an active lockout window.
    /// </summary>
    /// <param name="key">The throttle key (namespaced account login name).</param>
    /// <param name="now">The current UTC time.</param>
    /// <returns><c>true</c> if attempts for the key are currently rejected.</returns>
    public static bool IsLockedOut(string key, DateTime now)
    {
        if (States.TryGetValue(key, out var state))
        {
            lock (state)
            {
                if (!state.IsRemoved)
                {
                    if (state.LockoutUntil is { } until && now < until)
                    {
                        return true;
                    }

                    if (IsExpiredLocked(state, now))
                    {
                        RemoveLocked(key, state);
                    }
                }
            }
        }

        MaybeSweepExpired(now, addedNewKey: false);
        return false;
    }

    /// <summary>
    /// Registers a failed attempt: increments the counter and, when the maximum is reached,
    /// starts a lockout window and resets the counter.
    /// </summary>
    /// <param name="key">The throttle key (namespaced account login name).</param>
    /// <param name="now">The current UTC time.</param>
    /// <param name="maxFailedAttempts">The number of failures that triggers a lockout.</param>
    /// <param name="lockoutDuration">The lockout duration after the threshold is reached.</param>
    public static void RegisterFailure(string key, DateTime now, int maxFailedAttempts, TimeSpan lockoutDuration)
    {
        var addedNewKey = false;
        while (true)
        {
            if (!States.TryGetValue(key, out var state))
            {
                var created = CreateInitialState(now, maxFailedAttempts, lockoutDuration);
                if (States.TryAdd(key, created))
                {
                    Interlocked.Increment(ref _approximateCount);
                    addedNewKey = true;
                    break;
                }

                continue;
            }

            lock (state)
            {
                if (state.IsRemoved)
                {
                    continue;
                }

                AdvanceLocked(state, now, maxFailedAttempts, lockoutDuration);
                break;
            }
        }

        MaybeSweepExpired(now, addedNewKey);
    }

    /// <summary>
    /// Resets the throttle state for a key after a successful verification.
    /// </summary>
    /// <param name="key">The throttle key (namespaced account login name).</param>
    public static void Reset(string key)
    {
        if (!States.TryGetValue(key, out var state))
        {
            return;
        }

        lock (state)
        {
            if (!state.IsRemoved)
            {
                RemoveLocked(key, state);
            }
        }
    }

    /// <summary>
    /// Clears all tracked throttle state and sweep counters for deterministic unit tests.
    /// </summary>
    internal static void ClearForTesting()
    {
        States.Clear();
        Volatile.Write(ref _approximateCount, 0);
        Volatile.Write(ref _lastSweepUtcTicks, 0);
        Volatile.Write(ref _newKeysSinceLastSweep, 0);
    }

    private static ThrottleState CreateInitialState(DateTime now, int maxFailedAttempts, TimeSpan lockoutDuration)
    {
        var state = new ThrottleState { LastActivityUtc = now };
        if (maxFailedAttempts <= 1)
        {
            state.LockoutUntil = now.Add(lockoutDuration);
        }
        else
        {
            state.FailCount = 1;
        }

        return state;
    }

    private static void AdvanceLocked(
        ThrottleState state,
        DateTime now,
        int maxFailedAttempts,
        TimeSpan lockoutDuration)
    {
        if (state.LockoutUntil is { } until && now >= until)
        {
            state.LockoutUntil = null;
        }

        if (state.LockoutUntil is null && now - state.LastActivityUtc >= IdleEntryExpiration)
        {
            state.FailCount = 0;
        }

        state.LastActivityUtc = now;
        state.FailCount++;
        if (state.FailCount >= maxFailedAttempts)
        {
            state.LockoutUntil = now.Add(lockoutDuration);
            state.FailCount = 0;
        }
    }

    private static bool IsExpiredLocked(ThrottleState state, DateTime now)
    {
        if (state.LockoutUntil is { } until)
        {
            if (now < until)
            {
                return false;
            }

            return state.FailCount == 0 || now - state.LastActivityUtc >= IdleEntryExpiration;
        }

        return now - state.LastActivityUtc >= IdleEntryExpiration;
    }

    private static void RemoveLocked(string key, ThrottleState state)
    {
        state.IsRemoved = true;
        if (States.TryRemove(new KeyValuePair<string, ThrottleState>(key, state)))
        {
            Interlocked.Decrement(ref _approximateCount);
        }
    }

    private static void MaybeSweepExpired(DateTime now, bool addedNewKey)
    {
        var approxCount = Volatile.Read(ref _approximateCount);
        if (approxCount <= 0)
        {
            return;
        }

        var nowTicks = now.Ticks;
        var lastSweepTicks = Volatile.Read(ref _lastSweepUtcTicks);
        if (lastSweepTicks == 0)
        {
            Interlocked.CompareExchange(ref _lastSweepUtcTicks, nowTicks, 0);
            return;
        }

        var timeDue = Math.Abs(nowTicks - lastSweepTicks) >= SweepInterval.Ticks;
        var watermarkDue = false;
        if (!timeDue && addedNewKey && approxCount >= EvictionHighWatermark)
        {
            var newKeys = Interlocked.Increment(ref _newKeysSinceLastSweep);
            var cadence = Math.Max(EvictionHighWatermark, approxCount / 2);
            watermarkDue = newKeys >= cadence;
        }

        if (!timeDue && !watermarkDue)
        {
            return;
        }

        if (Interlocked.CompareExchange(ref _sweepInProgress, 1, 0) != 0)
        {
            return;
        }

        try
        {
            Volatile.Write(ref _lastSweepUtcTicks, nowTicks);
            Volatile.Write(ref _newKeysSinceLastSweep, 0);
            foreach (var entry in States)
            {
                var state = entry.Value;
                lock (state)
                {
                    if (!state.IsRemoved && IsExpiredLocked(state, now))
                    {
                        RemoveLocked(entry.Key, state);
                    }
                }
            }
        }
        finally
        {
            Volatile.Write(ref _sweepInProgress, 0);
        }
    }

    private sealed class ThrottleState
    {
        public int FailCount { get; set; }

        public DateTime? LockoutUntil { get; set; }

        public DateTime LastActivityUtc { get; set; }

        public bool IsRemoved { get; set; }
    }
}

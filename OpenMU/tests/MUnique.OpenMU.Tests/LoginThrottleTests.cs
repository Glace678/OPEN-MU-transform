// <copyright file="LoginThrottleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using MUnique.OpenMU.GameLogic;
using NUnit.Framework;

/// <summary>
/// Regression tests for <see cref="LoginThrottle"/> covering lockout thresholds,
/// lazy expired-key eviction, bounded key retention under high cardinality, and
/// multi-threaded concurrency safety.
/// </summary>
[TestFixture]
[NonParallelizable]
public class LoginThrottleTests
{
    private static readonly DateTime BaseTime = new(2026, 1, 1, 0, 0, 0, DateTimeKind.Utc);
    private static readonly TimeSpan LockoutDuration = TimeSpan.FromSeconds(60);

    /// <summary>
    /// Clears static throttle state before each test for deterministic counts.
    /// </summary>
    [SetUp]
    public void SetUp()
    {
        LoginThrottle.ClearForTesting();
    }

    /// <summary>
    /// Clears static throttle state after each test so state does not leak to other fixtures.
    /// </summary>
    [TearDown]
    public void TearDown()
    {
        LoginThrottle.ClearForTesting();
    }

    /// <summary>
    /// Verifies that lockout engages on the exact failure threshold and lazily evicts the key
    /// once the lockout window expires.
    /// </summary>
    [Test]
    public void IsLockedOutLazilyEvictsExpiredLockout()
    {
        const string key = "login:alice:127.0.0.1";
        for (var i = 0; i < 4; i++)
        {
            LoginThrottle.RegisterFailure(key, BaseTime, maxFailedAttempts: 5, LockoutDuration);
            Assert.That(LoginThrottle.IsLockedOut(key, BaseTime), Is.False);
        }

        LoginThrottle.RegisterFailure(key, BaseTime, maxFailedAttempts: 5, LockoutDuration);
        Assert.That(LoginThrottle.IsLockedOut(key, BaseTime.AddSeconds(59)), Is.True);
        Assert.That(LoginThrottle.TrackedKeyCount, Is.EqualTo(1));

        // Checking at or after expiry returns false and lazily removes the expired entry.
        Assert.That(LoginThrottle.IsLockedOut(key, BaseTime.AddSeconds(60)), Is.False);
        Assert.That(LoginThrottle.TrackedKeyCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that stale idle failure records (below the lockout threshold) are pruned once
    /// they exceed <see cref="LoginThrottle.IdleEntryExpiration"/>.
    /// </summary>
    [Test]
    public void StaleIdleFailureRecordIsEvictedAfterIdleExpiration()
    {
        const string key = "vault:bob";
        LoginThrottle.RegisterFailure(key, BaseTime, maxFailedAttempts: 5, LockoutDuration);
        Assert.That(LoginThrottle.TrackedKeyCount, Is.EqualTo(1));

        var afterIdle = BaseTime.Add(LoginThrottle.IdleEntryExpiration);
        Assert.That(LoginThrottle.IsLockedOut(key, afterIdle), Is.False);
        Assert.That(LoginThrottle.TrackedKeyCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that 50,000 unique failed keys are reclaimed after advancing time by 1 hour,
    /// keeping memory bounded instead of retaining all expired keys indefinitely.
    /// </summary>
    [Test]
    public void FiftyThousandExpiredKeysAreReclaimedAfterOneHour()
    {
        const int keyCount = 50_000;
        for (var i = 0; i < keyCount; i++)
        {
            var key = $"login:user_{i}:10.0.{(i >> 8) & 0xFF}.{i & 0xFF}";
            LoginThrottle.RegisterFailure(key, BaseTime, maxFailedAttempts: 1, LockoutDuration);
        }

        Assert.That(LoginThrottle.TrackedKeyCount, Is.EqualTo(keyCount));

        // A single check at +1h triggers the periodic sweep and reclaims all expired lockouts.
        var afterOneHour = BaseTime.AddHours(1);
        Assert.That(LoginThrottle.IsLockedOut("login:probe:127.0.0.1", afterOneHour), Is.False);
        Assert.That(LoginThrottle.TrackedKeyCount, Is.EqualTo(0));
    }

    /// <summary>
    /// Verifies that concurrent <see cref="LoginThrottle.RegisterFailure"/> calls on the same key
    /// never lose failure increments across threads.
    /// </summary>
    [Test]
    public async Task ConcurrentRegisterFailureOnSameKeyDoesNotLoseIncrementsAsync()
    {
        const string key = "login:contended:127.0.0.1";
        const int threadCount = 8;
        const int failuresPerThread = 25;
        const int totalFailures = threadCount * failuresPerThread;

        var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var tasks = new Task[threadCount];
        for (var t = 0; t < threadCount; t++)
        {
            tasks[t] = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                for (var i = 0; i < failuresPerThread; i++)
                {
                    LoginThrottle.RegisterFailure(key, BaseTime, maxFailedAttempts: totalFailures, LockoutDuration);
                }
            });
        }

        startGate.SetResult();
        await Task.WhenAll(tasks).ConfigureAwait(false);

        // If even a single increment were lost, FailCount would be < totalFailures and lockout would not trigger.
        Assert.That(LoginThrottle.IsLockedOut(key, BaseTime.AddSeconds(1)), Is.True);
    }

    /// <summary>
    /// Verifies that concurrent lazy pruning in <see cref="LoginThrottle.IsLockedOut"/> cannot remove
    /// a newly activated lockout written by a concurrent <see cref="LoginThrottle.RegisterFailure"/>.
    /// </summary>
    [Test]
    public async Task ConcurrentLazyPruneAndReLockPreservesActiveLockoutAsync()
    {
        const string key = "login:race:127.0.0.1";
        var expiredAt = BaseTime.AddSeconds(60);
        var relockTime = BaseTime.AddSeconds(61);

        for (var round = 0; round < 50; round++)
        {
            LoginThrottle.Reset(key);
            LoginThrottle.RegisterFailure(key, BaseTime, maxFailedAttempts: 1, LockoutDuration);

            var startGate = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var reader = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                LoginThrottle.IsLockedOut(key, expiredAt);
            });
            var writer = Task.Run(async () =>
            {
                await startGate.Task.ConfigureAwait(false);
                LoginThrottle.RegisterFailure(key, relockTime, maxFailedAttempts: 1, LockoutDuration);
            });

            startGate.SetResult();
            await Task.WhenAll(reader, writer).ConfigureAwait(false);

            Assert.That(
                LoginThrottle.IsLockedOut(key, relockTime.AddSeconds(1)),
                Is.True,
                $"Active lockout lost on round {round}");
        }
    }
}

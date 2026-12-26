// <copyright file="ServerSecurityHardeningTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Logging.Abstractions;
using Moq;
using NUnit.Framework;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Configuration.Items;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlugIns.PeriodicTasks;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Tests covering Milestone 2 security and anti-cheat hardening fixes.
/// </summary>
[TestFixture]
public class ServerSecurityHardeningTests
{
    /// <summary>
    /// Tests that SkillHitValidator rejects hits with missing animation.
    /// </summary>
    [Test]
    public void SkillHitValidator_MissingAnimation_RejectsHit()
    {
        var validator = new SkillHitValidator(NullLogger.Instance);
        var (isValid, _) = validator.IsHitValid(9, 1, 1);
        Assert.That(isValid, Is.False, "Hit without prior animation must be rejected.");
    }

    /// <summary>
    /// Tests that SkillHitValidator accepts a registered animation and matching hit.
    /// </summary>
    [Test]
    public void SkillHitValidator_ValidAnimationAndHit_AcceptsHit()
    {
        var validator = new SkillHitValidator(NullLogger.Instance);
        var regOk = validator.TryRegisterAnimation(9, 1);
        Assert.That(regOk, Is.True);

        var (isValid, increaseCounter) = validator.IsHitValid(9, 1, 2);
        Assert.That(isValid, Is.True, "Matching hit should be valid.");
        Assert.That(increaseCounter, Is.True);
    }

    /// <summary>
    /// Tests that SkillHitValidator rejects hits with wrong skill id.
    /// </summary>
    [Test]
    public void SkillHitValidator_WrongSkillId_RejectsHit()
    {
        var validator = new SkillHitValidator(NullLogger.Instance);
        validator.TryRegisterAnimation(9, 1);

        var (isValid, _) = validator.IsHitValid(8, 1, 1);
        Assert.That(isValid, Is.False, "Hit with mismatched skill id must be rejected.");
    }

    /// <summary>
    /// Tests that SkillHitValidator rejects out-of-sync hit counters.
    /// </summary>
    [Test]
    public void SkillHitValidator_CounterOutOfSync_RejectsHit()
    {
        var validator = new SkillHitValidator(NullLogger.Instance);
        validator.TryRegisterAnimation(9, 1);

        var (isValid, _) = validator.IsHitValid(9, 1, 5);
        Assert.That(isValid, Is.False, "Hit with out-of-sync hit counter must be rejected.");
    }

    /// <summary>
    /// Tests that SkillHitValidator rejects counter exceeding maximum value.
    /// </summary>
    [Test]
    public void SkillHitValidator_CounterOutOfRange_RejectsHit()
    {
        var validator = new SkillHitValidator(NullLogger.Instance);
        var (isValid, _) = validator.IsHitValid(9, 255, 255);
        Assert.That(isValid, Is.False, "Out of range counters must be safely rejected.");
    }

    /// <summary>
    /// Tests that ItemPriceCalculator calculates packed jewels without 32-bit integer overflow.
    /// </summary>
    [Test]
    public void ItemPriceCalculator_PackedJewels_CalculatesWithoutOverflow()
    {
        var calculator = new ItemPriceCalculator();

        var itemDefinitionMock = new Mock<ItemDefinition>();
        itemDefinitionMock.SetupAllProperties();
        var itemDefinition = itemDefinitionMock.Object;
        itemDefinition.Group = 12;
        itemDefinition.Number = 136; // PackedLife

        var itemMock = new Mock<Item>();
        itemMock.SetupAllProperties();
        itemMock.Setup(i => i.ItemOptions).Returns(new List<ItemOptionLink>());
        itemMock.Setup(i => i.ItemSetGroups).Returns(new List<ItemOfItemSet>());
        var item = itemMock.Object;
        item.Definition = itemDefinition;
        item.Level = 4; // 5 * 2,950 * 10 = 147,500L

        var price = calculator.CalculateFinalBuyingPrice(item);
        Assert.That(price, Is.EqualTo(147_500L), "Packed life price must match deflated jewel price calculation.");
    }

    /// <summary>
    /// Tests that HappyHourPlugIn does not stack duplicate attribute multipliers on repeat world entries.
    /// </summary>
    [Test]
    public async Task HappyHourPlugIn_DoesNotDuplicateMultiplierAsync()
    {
        var plugin = new HappyHourPlugIn();
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var initialRate = player.Attributes![Stats.ExperienceRate];

        // Simulate transition CharacterSelection -> EnteredWorld
        await plugin.PlayerStateChangedAsync(player, PlayerState.CharacterSelection, PlayerState.EnteredWorld).ConfigureAwait(false);
        var rate1 = player.Attributes[Stats.ExperienceRate];

        // Simulate returning to CharacterSelection
        await plugin.PlayerStateChangedAsync(player, PlayerState.EnteredWorld, PlayerState.CharacterSelection).ConfigureAwait(false);
        var rateAfterLeave = player.Attributes[Stats.ExperienceRate];
        Assert.That(rateAfterLeave, Is.EqualTo(initialRate), "Multiplier should be removed when leaving EnteredWorld.");

        // Simulate entering world again
        await plugin.PlayerStateChangedAsync(player, PlayerState.CharacterSelection, PlayerState.EnteredWorld).ConfigureAwait(false);
        var rate2 = player.Attributes[Stats.ExperienceRate];

        Assert.That(rate2, Is.EqualTo(rate1), "Multiplier must not stack or duplicate upon re-entering world.");
    }

    /// <summary>
    /// Tests that SkillHitValidator accepts a hit at the exact 10-second boundary and rejects hits past 10 seconds.
    /// </summary>
    [Test]
    public void SkillHitValidator_TenSecondWindow_AcceptsBoundaryAndRejectsStale()
    {
        var timeProvider = new ManualVirtualTimeProvider();
        var validator = new SkillHitValidator(NullLogger.Instance, timeProvider);

        Assert.That(validator.TryRegisterAnimation(9, 1), Is.True);

        timeProvider.Advance(TimeSpan.FromSeconds(10));
        var (atBoundaryValid, atBoundaryIncrease) = validator.IsHitValid(9, 1, 2);
        Assert.That(atBoundaryValid, Is.True, "Hit at exact 10-second boundary should remain valid.");
        Assert.That(atBoundaryIncrease, Is.True);
        validator.IncreaseCounterAfterHit();

        timeProvider.Advance(TimeSpan.FromMilliseconds(1));
        var (pastBoundaryValid, pastBoundaryIncrease) = validator.IsHitValid(9, 1, 3);
        Assert.That(pastBoundaryValid, Is.False, "Hit past 10 seconds must be rejected as stale.");
        Assert.That(pastBoundaryIncrease, Is.True);
    }

    /// <summary>
    /// Tests that SkillHitValidator uses monotonic elapsed time for the 1-second fast-hit cooldown,
    /// including when the fake monotonic clock starts at tick zero.
    /// </summary>
    [Test]
    public void SkillHitValidator_FastHitCooldown_RespectsOneSecondThresholdIncludingTickZero()
    {
        var clock = new SkewableMonotonicTimeProvider(initialTimestamp: 0);
        var logger = new CapturingLogger();
        var validator = new SkillHitValidator(logger, clock);

        Assert.That(validator.TryRegisterAnimation(9, 1), Is.True);

        // First hit at slot 2 starts from an uninitialized HitEntry (HasTimestamp == false) at tick 0.
        var (firstValid, _) = validator.IsHitValid(9, 1, 2);
        Assert.That(firstValid, Is.True);
        Assert.That(logger.DebugMessages, Is.Empty, "Uninitialized hit slot must not trigger fast-hit check.");
        validator.IncreaseCounterAfterHit();

        // Advance counter around the ring (3..50) back to animation slot 1 and hit slot 2 within 1 second.
        AdvanceHitRingToAnimationSlotOne(validator);
        Assert.That(validator.TryRegisterAnimation(9, 1), Is.True);
        clock.AdvanceMonotonic(TimeSpan.FromSeconds(1));

        var (fastHitValid, fastHitIncrease) = validator.IsHitValid(9, 1, 2);
        Assert.That(fastHitValid, Is.True);
        Assert.That(fastHitIncrease, Is.True);
        Assert.That(
            logger.DebugMessages,
            Has.Some.Contains("Hits are too fast"),
            "Hit reusing a slot within 1 second (even from tick 0) must trigger the fast-hit branch.");
        validator.IncreaseCounterAfterHit();

        // Advance counter around the ring again, then step past 1 second before reusing slot 2.
        AdvanceHitRingToAnimationSlotOne(validator);
        Assert.That(validator.TryRegisterAnimation(9, 1), Is.True);
        clock.AdvanceMonotonic(TimeSpan.FromMilliseconds(1001));
        logger.DebugMessages.Clear();

        var (normalHitValid, normalHitIncrease) = validator.IsHitValid(9, 1, 2);
        Assert.That(normalHitValid, Is.True);
        Assert.That(normalHitIncrease, Is.True);
        Assert.That(
            logger.DebugMessages,
            Is.Empty,
            "Hit reusing a slot after more than 1 second must not trigger the fast-hit branch.");
    }

    /// <summary>
    /// Tests that SkillHitValidator resists forward and backward UTC wall-clock jumps.
    /// </summary>
    [Test]
    public void SkillHitValidator_WallClockJumps_ResistsForwardAndBackwardSkew()
    {
        var clock = new SkewableMonotonicTimeProvider(initialTimestamp: 10_000);
        var validator = new SkillHitValidator(NullLogger.Instance, clock);

        Assert.That(validator.TryRegisterAnimation(9, 1), Is.True);

        // Forward UTC jump (+60s) with only 2s monotonic elapsed must NOT falsely reject a valid hit.
        clock.JumpUtcWallClock(TimeSpan.FromSeconds(60));
        clock.AdvanceMonotonic(TimeSpan.FromSeconds(2));
        var (afterForwardJumpValid, _) = validator.IsHitValid(9, 1, 2);
        Assert.That(afterForwardJumpValid, Is.True, "Forward UTC wall-clock jump must not reject a valid hit.");
        validator.IncreaseCounterAfterHit();

        // Backward UTC jump (-120s) with 11s total monotonic elapsed must STILL reject the stale hit.
        clock.JumpUtcWallClock(TimeSpan.FromSeconds(-120));
        clock.AdvanceMonotonic(TimeSpan.FromSeconds(9));
        var (afterBackwardJumpValid, afterBackwardJumpIncrease) = validator.IsHitValid(9, 1, 3);
        Assert.That(afterBackwardJumpValid, Is.False, "Backward UTC wall-clock jump must not admit a stale hit.");
        Assert.That(afterBackwardJumpIncrease, Is.True);
    }

    /// <summary>
    /// Tests that Player.SkillHitValidator receives Player.TimeProvider for deterministic timing.
    /// </summary>
    [Test]
    public void Player_SkillHitValidator_UsesPlayerTimeProvider()
    {
        var timeProvider = new ManualVirtualTimeProvider();
        var persistenceProviderMock = new Mock<IPersistenceContextProvider>();
        persistenceProviderMock
            .Setup(p => p.CreateNewPlayerContext(It.IsAny<GameConfiguration>()))
            .Returns(new Mock<IPlayerContext>().Object);
        var gameContextMock = new Mock<IGameContext>();
        gameContextMock.SetupGet(c => c.LoggerFactory).Returns(NullLoggerFactory.Instance);
        gameContextMock.SetupGet(c => c.PersistenceContextProvider).Returns(persistenceProviderMock.Object);
        gameContextMock.SetupGet(c => c.Configuration).Returns(new GameConfiguration());
        var player = new Player(gameContextMock.Object, timeProvider);

        Assert.That(player.SkillHitValidator.TryRegisterAnimation(9, 1), Is.True);
        timeProvider.Advance(TimeSpan.FromSeconds(11));

        var (isValid, increaseCounter) = player.SkillHitValidator.IsHitValid(9, 1, 2);
        Assert.That(isValid, Is.False, "Player.SkillHitValidator must use Player.TimeProvider.");
        Assert.That(increaseCounter, Is.True);
    }

    private static void AdvanceHitRingToAnimationSlotOne(SkillHitValidator validator)
    {
        for (byte hitCounter = 3; hitCounter <= 50; hitCounter++)
        {
            var (valid, _) = validator.IsHitValid(9, 1, hitCounter);
            Assert.That(valid, Is.True);
            validator.IncreaseCounterAfterHit();
        }
    }

    private sealed class SkewableMonotonicTimeProvider : TimeProvider
    {
        private DateTimeOffset _utcNow = new(2026, 8, 1, 0, 0, 0, TimeSpan.Zero);
        private long _timestamp;

        public SkewableMonotonicTimeProvider(long initialTimestamp)
        {
            this._timestamp = initialTimestamp;
        }

        public override long TimestampFrequency => TimeSpan.TicksPerSecond;

        public override DateTimeOffset GetUtcNow() => this._utcNow;

        public override long GetTimestamp() => this._timestamp;

        public void AdvanceMonotonic(TimeSpan delta)
        {
            this._timestamp += delta.Ticks;
        }

        public void JumpUtcWallClock(TimeSpan delta)
        {
            this._utcNow += delta;
        }
    }

    private sealed class CapturingLogger : ILogger
    {
        public List<string> DebugMessages { get; } = new();

        public IDisposable? BeginScope<TState>(TState state)
            where TState : notnull => null;

        public bool IsEnabled(LogLevel logLevel) => true;

        public void Log<TState>(
            LogLevel logLevel,
            EventId eventId,
            TState state,
            Exception? exception,
            Func<TState, Exception?, string> formatter)
        {
            if (logLevel == LogLevel.Debug)
            {
                this.DebugMessages.Add(formatter(state, exception));
            }
        }
    }
}

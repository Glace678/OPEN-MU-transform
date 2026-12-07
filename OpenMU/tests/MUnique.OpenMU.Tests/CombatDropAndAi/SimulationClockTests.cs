// <copyright file="SimulationClockTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Check virtual time at the actual scheduling and combo-window entry points.
// Entry: NUnit exact boundary checks.
// Collaborators: BotFeaturePlugIn, ComboStateMachine and one in-memory game context.
// Invariant: No sleeps, persisted live accounts or wall-clock dependency.

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Bots;

/// <summary>Check virtual time at the actual scheduling and combo-window entry points.</summary>
[TestFixture]
public class SimulationClockTests
{
    /// <summary>Verify the inclusive final millisecond and the next millisecond's reset.</summary>
    [Test]
    public async Task ComboUsesInjectedClockAtExactBoundaryAsync()
    {
        var initialSkill = new Skill { Number = 41 };
        var finishSkill = new Skill { Number = 42 };
        var steps = new List<SkillComboStep>
        {
            new() { Skill = initialSkill, Order = 1 },
            new() { Skill = finishSkill, Order = 2, IsFinalStep = true },
        };
        var definition = new Mock<SkillComboDefinition>();
        definition.SetupAllProperties();
        definition.Setup(combo => combo.Steps).Returns(steps);
        definition.Object.MaximumCompletionTime = TimeSpan.FromMilliseconds(2000);
        var clock = new SteppedClock();
        var state = ComboStateMachine.Create(definition.Object, clock);

        Assert.That(await state.RegisterSkillAsync(initialSkill).ConfigureAwait(false), Is.False);
        clock.Advance(2000);
        Assert.That(await state.RegisterSkillAsync(finishSkill).ConfigureAwait(false), Is.True);
        Assert.That(await state.RegisterSkillAsync(initialSkill).ConfigureAwait(false), Is.False);
        clock.Advance(2001);
        Assert.That(await state.RegisterSkillAsync(finishSkill).ConfigureAwait(false), Is.False);
        Assert.That(state.CurrentState, Is.SameAs(state.InitialState));
    }

    /// <summary>Attempt a purge only after startup delay; an unsaved flag backs off by one minute.</summary>
    [Test]
    public async Task BotSchedulerUsesVirtualStartupAndRetryDeadlineAsync()
    {
        await using var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var context = (GameContext)player.GameContext;
        var clock = new SteppedClock();
        var plugin = new BotFeaturePlugIn(clock)
        {
            Configuration = new BotConfiguration { Enabled = false, PurgeBots = true },
        };

        await plugin.ExecuteTaskAsync(context).ConfigureAwait(false);
        await AssertClockReadsAsync(plugin, context, clock, 14_999, 1).ConfigureAwait(false);
        await AssertClockReadsAsync(plugin, context, clock, 1, 2).ConfigureAwait(false);
        await AssertClockReadsAsync(plugin, context, clock, 59_999, 1).ConfigureAwait(false);
        await AssertClockReadsAsync(plugin, context, clock, 1, 2).ConfigureAwait(false);
        Assert.That(plugin.Configuration.PurgeBots, Is.True);
    }

    private static async ValueTask AssertClockReadsAsync(
        BotFeaturePlugIn plugin,
        GameContext context,
        SteppedClock clock,
        int elapsedMilliseconds,
        int expectedReads)
    {
        clock.Advance(elapsedMilliseconds);
        var start = clock.ReadCount;
        await plugin.ExecuteTaskAsync(context).ConfigureAwait(false);
        Assert.That(clock.ReadCount - start, Is.EqualTo(expectedReads));
    }

    private sealed class SteppedClock : TimeProvider
    {
        private DateTimeOffset _now = DateTimeOffset.UnixEpoch;

        public int ReadCount { get; private set; }

        public override DateTimeOffset GetUtcNow()
        {
            this.ReadCount++;
            return this._now;
        }

        internal void Advance(int milliseconds) => this._now = this._now.AddMilliseconds(milliseconds);
    }
}

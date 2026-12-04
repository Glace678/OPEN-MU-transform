// <copyright file="MiniGameOpeningStateRequestTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.MiniGames;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns.PeriodicTasks;

/// <summary>
/// Tests the countdown reported to the mini-game opening screen.
/// </summary>
[TestFixture]
public class MiniGameOpeningStateRequestTests
{
    /// <summary>
    /// Uses the nearest daily start, including the next day and an exact start time.
    /// </summary>
    /// <param name="hour">Current UTC hour.</param>
    /// <param name="minute">Current UTC minute.</param>
    /// <param name="expectedMinutes">The expected countdown in minutes.</param>
    [TestCase(23, 50, 145)]
    [TestCase(5, 0, 180)]
    [TestCase(21, 0, 0)]
    public async ValueTask OpeningStateReportsNextTimetableEntryAsync(int hour, int minute, int expectedMinutes)
    {
        using var plugIn = CreatePlugIn(hour, minute, [new(8, 0), new(21, 0), new(2, 15)]);
        var player = await CreatePlayerForOpeningRequestAsync(plugIn).ConfigureAwait(false);

        await AssertOpeningStateAsync(player, TimeSpan.FromMinutes(expectedMinutes)).ConfigureAwait(false);
    }

    /// <summary>
    /// Midnight is a valid entry, but it must not be used as a fallback for an empty timetable.
    /// </summary>
    [Test]
    public async ValueTask OpeningStateOnlyCountsDownToMidnightWhenScheduledAsync()
    {
        using var plugIn = CreatePlugIn(23, 50, []);
        var player = await CreatePlayerForOpeningRequestAsync(plugIn).ConfigureAwait(false);
        await AssertOpeningStateAsync(player, null).ConfigureAwait(false);

        plugIn.Configuration!.Timetable = [new(14, 0), TimeOnly.MinValue];
        await AssertOpeningStateAsync(player, TimeSpan.FromMinutes(10)).ConfigureAwait(false);
        plugIn.Configuration = null;
        await AssertOpeningStateAsync(player, null).ConfigureAwait(false);
    }

    /// <summary>
    /// Once the scheduler is preparing a game, the configured preparation delay takes precedence.
    /// </summary>
    [Test]
    public async ValueTask PreparedGameReportsPreparationDelayAsync()
    {
        using var plugIn = CreatePlugIn(5, 0, [new(8, 0)]);
        var player = await CreatePlayerForOpeningRequestAsync(plugIn).ConfigureAwait(false);
        var gameContext = (GameContext)player.GameContext;
        plugIn.ForceStart(gameContext);
        await plugIn.ExecuteTaskAsync(gameContext).ConfigureAwait(false);

        await AssertOpeningStateAsync(player, plugIn.Configuration!.PreStartMessageDelay).ConfigureAwait(false);
    }

    private static BloodCastleStartPlugIn CreatePlugIn(int hour, int minute, IList<TimeOnly> timetable) =>
        new()
        {
            Clock = new FixedClock(new DateTimeOffset(2026, 12, 4, hour, minute, 0, TimeSpan.Zero)),
            Configuration = new BloodCastleStartConfiguration
            {
                PreStartMessageDelay = TimeSpan.FromSeconds(30),
                Timetable = timetable,
            },
        };

    private static async ValueTask<Player> CreatePlayerForOpeningRequestAsync(BloodCastleStartPlugIn plugIn)
    {
        var context = (GameContext)GameContextTestHelper.CreateGameContext();
        context.StopPeriodicTasks();
        context.Configuration.MiniGameDefinitions.Add(new Persistence.BasicModel.MiniGameDefinition
        {
            Type = MiniGameType.BloodCastle,
            GameLevel = 1,
        });
        context.PlugInManager.DeactivatePlugIn<BloodCastleStartPlugIn>();
        context.PlugInManager.RegisterPlugInAtPlugInPoint<IPeriodicMiniGameStartPlugIn>(plugIn);
        Assert.That(context.PlugInManager.GetStrategy<MiniGameType, IPeriodicMiniGameStartPlugIn>(MiniGameType.BloodCastle), Is.SameAs(plugIn));
        return await PlayerTestHelper.CreatePlayerAsync(context).ConfigureAwait(false);
    }

    private static async Task AssertOpeningStateAsync(Player player, TimeSpan? duration)
    {
        var view = Mock.Get(player.ViewPlugIns.GetPlugIn<IShowMiniGameOpeningStatePlugIn>()!);
        await new MiniGameOpeningStateRequestAction().HandleRequestAsync(player, MiniGameType.BloodCastle, 1).ConfigureAwait(false);

        Assert.That(view.Invocations, Has.Count.EqualTo(1));
        view.Verify(p => p.ShowOpeningStateAsync(MiniGameType.BloodCastle, duration, 0), Times.Once);
        view.Invocations.Clear();
    }

    private sealed class FixedClock(DateTimeOffset utcNow) : TimeProvider
    {
        public override DateTimeOffset GetUtcNow() => utcNow;
    }
}

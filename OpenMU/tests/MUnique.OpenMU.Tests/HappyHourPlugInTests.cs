// <copyright file="HappyHourPlugInTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using Moq;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.PlugIns.PeriodicTasks;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Interfaces;

/// <summary>
/// Tests the Happy Hour rates and messages across ordinary player interactions.
/// </summary>
[TestFixture]
public class HappyHourPlugInTests
{
    /// <summary>
    /// Closing an NPC window restores both rates without stacking them or announcing the event again.
    /// </summary>
    [Test]
    public async ValueTask ClosingNpcDialogRestoresBothRatesAsync()
    {
        using var plugIn = CreatePlugIn();
        var context = CreateGameContext();
        var player = await StartHappyHourAndEnterWorldAsync(plugIn, context).ConfigureAwait(false);
        var messages = Mock.Get(player.ViewPlugIns.GetPlugIn<IShowMessagePlugIn>()!);
        AssertRates(player, 2);
        messages.Verify(view => view.ShowMessageAsync("Happy Hour!", MessageType.GoldenCenter), Times.Once);

        var npc = CreateNpc(player);
        for (var visit = 0; visit < 2; visit++)
        {
            await new TalkNpcAction().TalkToNpcAsync(player, npc).ConfigureAwait(false);
            Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.NpcDialogOpened));
            AssertRates(player, 1);

            await new CloseNpcDialogAction().CloseNpcDialogAsync(player).ConfigureAwait(false);
            Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
            AssertRates(player, 2);
        }

        messages.Verify(view => view.ShowMessageAsync("Happy Hour!", MessageType.GoldenCenter), Times.Once);
        await context.PlugInManager.GetPlugInPoint<IPlayerStateChangedPlugIn>()!
            .PlayerStateChangedAsync(player, PlayerState.NpcDialogOpened, PlayerState.EnteredWorld).ConfigureAwait(false);
        AssertRates(player, 2);
        await player.PlayerState.TryAdvanceToAsync(PlayerState.Disconnected).ConfigureAwait(false);
        AssertRates(player, 1);
    }

    /// <summary>
    /// Closing a dialog after the event has ended does not bring the rate bonus back.
    /// </summary>
    [Test]
    public async ValueTask ClosingNpcDialogAfterHappyHourLeavesBothRatesNeutralAsync()
    {
        using var plugIn = CreatePlugIn();
        var context = CreateGameContext();
        var player = await StartHappyHourAndEnterWorldAsync(plugIn, context).ConfigureAwait(false);
        AssertRates(player, 2);

        await new TalkNpcAction().TalkToNpcAsync(player, CreateNpc(player)).ConfigureAwait(false);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.NpcDialogOpened));

        await plugIn.ExecuteTaskAsync(context).ConfigureAwait(false);
        await new CloseNpcDialogAction().CloseNpcDialogAsync(player).ConfigureAwait(false);
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.EnteredWorld));
        AssertRates(player, 1);

        // The neutral per-context element must still be ready for the next event.
        plugIn.ForceStart(context);
        await plugIn.ExecuteTaskAsync(context).ConfigureAwait(false);
        await plugIn.ExecuteTaskAsync(context).ConfigureAwait(false);
        AssertRates(player, 2);
        await plugIn.ExecuteTaskAsync(context).ConfigureAwait(false);
        AssertRates(player, 1);
    }

    private static GameContext CreateGameContext()
    {
        var context = (GameContext)GameContextTestHelper.CreateGameContext();
        context.StopPeriodicTasks();
        context.PlugInManager.DeactivatePlugIn<HappyHourPlugIn>();
        return context;
    }

    private static HappyHourPlugIn CreatePlugIn() => new()
    {
        Configuration = new HappyHourConfiguration
        {
            ExperienceMultiplier = 2,
            PreStartMessageDelay = TimeSpan.Zero,
            TaskDuration = TimeSpan.Zero,
            StartMessage = "Happy Hour!",
        },
    };

    private static async ValueTask<Player> StartHappyHourAndEnterWorldAsync(HappyHourPlugIn plugIn, GameContext context)
    {
        context.PlugInManager.RegisterPlugInAtPlugInPoint<IPlayerStateChangedPlugIn>(plugIn);
        plugIn.ForceStart(context);
        await plugIn.ExecuteTaskAsync(context).ConfigureAwait(false);
        await plugIn.ExecuteTaskAsync(context).ConfigureAwait(false);

        var player = await PlayerTestHelper.CreatePlayerAsync(context).ConfigureAwait(false);
        player.Attributes!.AddElement(new SimpleElement(1, AggregateType.AddRaw), Stats.ExperienceRate);
        player.Attributes.AddElement(new SimpleElement(1, AggregateType.AddRaw), Stats.MasterExperienceRate);
        return player;
    }

    private static NonPlayerCharacter CreateNpc(Player player) =>
        new(new MonsterSpawnArea(), new Persistence.BasicModel.MonsterDefinition { NpcWindow = NpcWindow.Merchant }, player.CurrentMap!)
        {
            Position = player.Position,
        };

    private static void AssertRates(Player player, float rate)
    {
        Assert.That(player.Attributes![Stats.ExperienceRate], Is.EqualTo(rate), "normal experience");
        Assert.That(player.Attributes[Stats.MasterExperienceRate], Is.EqualTo(rate), "master experience");
    }
}

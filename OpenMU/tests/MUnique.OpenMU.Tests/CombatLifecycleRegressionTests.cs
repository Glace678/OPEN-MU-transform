// <copyright file="CombatLifecycleRegressionTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.Tests;

using System.Reflection;
using System.Threading;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.GameServer.Narrative;

/// <summary>Checks loop bounds and ownership of delayed combat work without live network clients.</summary>
[TestFixture]
public class CombatLifecycleRegressionTests
{
    /// <summary>Only the first ordinary hit can start reflection; existing critical/double flags retain eligibility.</summary>
    [TestCase(DamageAttributes.Undefined, true)]
    [TestCase(DamageAttributes.Critical, true)]
    [TestCase(DamageAttributes.Double, true)]
    [TestCase(DamageAttributes.Poison, false)]
    [TestCase(DamageAttributes.Reflected, false)]
    [TestCase(DamageAttributes.Critical | DamageAttributes.Reflected, false)]
    public void ReflectionEligibility(DamageAttributes attributes, bool expected)
        => Assert.That(Player.CanReflectDamage(attributes), Is.EqualTo(expected));

    /// <summary>Malformed class cycles terminate, while a real ancestor's combo definition is still selected.</summary>
    [TestCase(false)]
    [TestCase(true)]
    public async Task ComboTraversalIsBoundedAsync(bool hasCombo)
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var current = new CharacterClass();
        player.SelectedCharacter!.CharacterClass = current;
        var previous = new CharacterClass { NextGenerationClass = current };
        var combo = hasCombo ? new SkillComboDefinition() : null;
        previous.ComboDefinition = combo;
        current.NextGenerationClass = previous;
        Mock.Get(player.GameContext.Configuration).SetupGet(config => config.CharacterClasses)
            .Returns(new List<CharacterClass> { current, previous });
        var method = typeof(Player).GetMethod("DetermineComboDefinition", BindingFlags.Instance | BindingFlags.NonPublic)!;
        Assert.That(method.Invoke(player, null), Is.SameAs(combo));
    }

    /// <summary>The real story reward boundary holds the same money lock as player purchases.</summary>
    [Test]
    public async Task StoryRewardsUseThePlayerMoneyLockAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var moneyGate = typeof(Player).GetField("_moneyLock", BindingFlags.Instance | BindingFlags.NonPublic)!
            .GetValue(player)!;
        using var started = new ManualResetEventSlim();
        var result = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        var worker = new Thread(() =>
        {
            started.Set();
            try { result.SetResult(StoryPacketHandlerPlugIn.TryGrantStoryMoney(player, 500)); }
            catch (Exception error) { result.SetException(error); }
        }) { IsBackground = true };
        bool blocked;
        lock (moneyGate)
        {
            worker.Start();
            Assert.That(started.Wait(TimeSpan.FromSeconds(2)), Is.True);
            SpinWait.SpinUntil(() => result.Task.IsCompleted
                || (worker.ThreadState & ThreadState.WaitSleepJoin) != 0, TimeSpan.FromSeconds(2));
            blocked = !result.Task.IsCompleted && (worker.ThreadState & ThreadState.WaitSleepJoin) != 0;
        }
        Assert.That(await result.Task.WaitAsync(TimeSpan.FromSeconds(2)).ConfigureAwait(false), Is.True);
        Assert.That(blocked, Is.True, "The reward must wait at the player-owned money gate.");
        Assert.That(player.SelectedCharacter!.Inventory!.Money, Is.EqualTo(500));
        Assert.That(StoryPacketHandlerPlugIn.TryGrantStoryMoney(player, int.MaxValue), Is.False);
        Assert.That(player.SelectedCharacter.Inventory.Money, Is.EqualTo(500));
    }

    /// <summary>Teardown during the awaited death view cannot invalidate a later field dereference.</summary>
    [Test]
    public async Task ClearingRespawnDuringDeathNotificationDoesNotThrowAsync()
    {
        var player = await PlayerTestHelper.CreatePlayerAsync().ConfigureAwait(false);
        var view = Mock.Get(player.ViewPlugIns.GetPlugIn<IObjectGotKilledPlugIn>()!);
        view.Setup(plugin => plugin.ObjectGotKilledAsync(It.IsAny<IAttackable>(), It.IsAny<IAttacker>()))
            .Returns(() =>
            {
                player.ClearRespawnAfterDeathToken();
                return ValueTask.CompletedTask;
            });
        await player.KillInstantlyAsync().ConfigureAwait(false);
        player.ClearRespawnAfterDeathToken();
        Assert.That(player.PlayerState.CurrentState, Is.EqualTo(PlayerState.Dead));
        Assert.That(player.IsAlive, Is.False);
    }
}

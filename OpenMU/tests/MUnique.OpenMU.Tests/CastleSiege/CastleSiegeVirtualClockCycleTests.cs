// <copyright file="CastleSiegeVirtualClockCycleTests.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
namespace MUnique.OpenMU.Tests.CastleSiege;

using System.Diagnostics;
using Moq;
using MUnique.OpenMU.DataModel.Configuration;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.CastleSiege.Actions;
using MUnique.OpenMU.GameLogic.CastleSiege.NPC;
using MUnique.OpenMU.GameLogic.Properties;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.CastleSiege;
using MUnique.OpenMU.Pathfinding;

[TestFixture]
[NonParallelizable]
public class CastleSiegeVirtualClockCycleTests
{
    [Test]
    public async Task WeeklyCycleWithRealSiegeEffectsAsync()
    {
        var cold = await PlayWeekAsync();
        var warm = await PlayWeekAsync();
        Assert.That(warm.Trace, Is.EqualTo(cold.Trace));
        TestContext.WriteLine($"Cold simulation: {cold.Elapsed.TotalMilliseconds:F1} ms");
        TestContext.WriteLine($"Warm simulation: {warm.Elapsed.TotalMilliseconds:F1} ms");
        Assert.That(warm.Elapsed, Is.LessThan(TimeSpan.FromSeconds(2)));
    }

    private static async Task<(TimeSpan Elapsed, string[] Trace)> PlayWeekAsync()
    {
        var r = await VirtualSiegeRealm.CreateAsync();
        var start = r.Clock.GetUtcNow();
        await r.PlugIn.ExecuteTaskAsync(r.Server);
        var ctx = r.Siege;
        var owner = await r.PlayerAsync(1, "OwnerGM", 92, true);
        var crown = await r.PlayerAsync(2, "Attacker", 60, true);
        var left = await r.PlayerAsync(2, "SwitchOne", 70);
        var right = await r.PlayerAsync(2, "SwitchTwo", 80);
        var elapsed = Stopwatch.StartNew();
        await r.StepToAsync(start.AddDays(1));
        var north = await ctx.AddRegistrationAsync(r.GuildId(2), "North");
        var south = await ctx.AddRegistrationAsync(r.GuildId(3), "South");
        await r.StepToAsync(start.AddDays(2));
        await r.StepToAsync(start.AddDays(3));
        await ctx.IncrementMarksAsync(north);
        await ctx.IncrementMarksAsync(south);
        await ctx.IncrementMarksAsync(north);
        await r.StepToAsync(start.AddDays(4));
        await r.StepToAsync(start.AddDays(5));
        Assert.That(ctx.FinalGuildList.Keys, Is.EquivalentTo(new uint[] { 1, 2 }));
        await r.StepToAsync(start.AddHours(162));
        Assert.That(ctx.ActiveNpcs.Count(n => n.SpawnedInstance is not null), Is.EqualTo(5));
        await RepairAndCollectTaxesAsync(r, owner, left);
        await r.StepToAsync(start.AddHours(163).AddMinutes(30));
        foreach (var minutes in new[] { 5, 4, 3, 2, 1 })
        {
            await r.StepToAsync(start.AddHours(164).AddMinutes(-minutes));
        }

        VerifyCountdown(ctx, owner);
        await r.StepToAsync(start.AddHours(164));
        await CaptureWithInterruptionAsync(r, crown, left, right);
        await r.StepToAsync(start.AddHours(166));
        Assert.That(ctx.SiegeData.OwnerGuildId, Is.EqualTo(r.GuildId(2)));
        Assert.That(ctx.RewardedParticipantIds, Is.Not.Empty);
        Assert.That(ctx.ScoredGuildIds.ContainsKey(r.GuildId(2)), Is.True);
        var rewarded = ctx.RewardedParticipantIds.Keys.ToArray();
        var scoreUpdates = r.Guilds.Invocations.Count(i => i.Method.Name == "IncreaseGuildScoreAsync");
        await CastleSiegeParticipantTracker.AwardRewardsAsync(ctx);
        await r.TickAsync(1000);
        Assert.That(ctx.RewardedParticipantIds.Keys, Is.EquivalentTo(rewarded));
        Assert.That(r.Guilds.Invocations.Count(i => i.Method.Name == "IncreaseGuildScoreAsync"),
            Is.EqualTo(scoreUpdates));
        await r.StepToAsync(start.AddDays(7));
        var expected = VirtualSiegeRealm.Week.Select(w => (w.State, start.AddHours(w.Hours).UtcDateTime));
        Assert.That(r.PlugIn.Transitions.Select(t => (t.Phase, t.Utc)), Is.EqualTo(expected));
        elapsed.Stop();
        var durations = VirtualSiegeRealm.Week.Zip(VirtualSiegeRealm.Week.Skip(1),
            (from, to) => TimeSpan.FromHours(to.Hours - from.Hours));
        Assert.That(r.PlugIn.Transitions.SkipLast(1).Select(t => t.Remaining), Is.EqualTo(durations));
        TestContext.WriteLine($"Seven virtual days in {elapsed.Elapsed.TotalMilliseconds:F1} ms");
        foreach (var t in r.PlugIn.Transitions)
        {
            TestContext.WriteLine($"{t.Utc:O} {t.Phase} remaining={t.Remaining}");
        }

        await ctx.NpcController.DespawnAllAsync();
        Assert.That(r.Clock.ActiveTimers, Is.Zero);
        var trace = r.PlugIn.Transitions.Select(t => $"{t.Utc:O}/{t.Phase}/{t.Remaining}").ToArray();
        return (elapsed.Elapsed, trace);
    }

    [Test]
    public async Task ConcurrentReadersCannotInvalidateRosterSnapshotsAsync()
    {
        var r = await VirtualSiegeRealm.CreateAsync();
        await r.PlugIn.ExecuteTaskAsync(r.Server);
        var roster = r.Siege.ActiveNpcs;
        var marker = new CastleSiegeNpcRuntime();
        using var captured = roster.GetEnumerator();
        roster.Add(marker);
        while (captured.MoveNext())
        {
            Assert.That(captured.Current, Is.Not.SameAs(marker));
        }

        roster.Remove(marker);
        var readers = Enumerable.Range(0, 4).Select(_ => Task.Run(async () =>
        {
            for (var i = 0; i < 2500; i++)
            {
                foreach (var npc in roster)
                {
                    ArgumentNullException.ThrowIfNull(npc);
                }

                if (i % 32 == 0)
                {
                    await Task.Yield();
                }
            }
        })).ToList();
        readers.Add(Task.Run(() =>
        {
            for (var i = 0; i < 2500; i++)
            {
                roster.Add(marker);
                roster.Remove(marker);
            }
        }));
        await Task.WhenAll(readers);
        Assert.That(roster.Any(n => ReferenceEquals(n, marker)), Is.False);
    }

    private static void VerifyCountdown(CastleSiegeContext ctx, Player owner)
    {
        int[] expected = [30, 5, 4, 3, 2, 1];
        Assert.That(ctx.SentReadyCountdownMinutes, Is.EquivalentTo(expected));
        var view = Mock.Get(owner.ViewPlugIns.GetPlugIn<IShowMessagePlugIn>()!);
        var template = PlayerMessage.ResourceManager.GetString("CastleSiegeStartsInFormat", owner.Culture)!;
        var messages = view.Invocations.Select(i => (string)i.Arguments[0]).ToList();
        foreach (var minutes in expected)
        {
            Assert.That(messages.Count(m => m == string.Format(template, minutes)), Is.EqualTo(1));
        }
    }

    private static async Task CaptureWithInterruptionAsync(VirtualSiegeRealm r, Player crown, Player left, Player right)
    {
        var ctx = r.Siege;
        await r.TickAsync(1000);
        Assert.That(ctx.SwitchUsers, Is.EqualTo(new[] { left, right }));
        Assert.That(ctx.CrownUser, Is.SameAs(crown));
        Assert.That(ctx.CrownAccumulatedTime.TotalMilliseconds, Is.EqualTo(1000));
        await right.MoveAsync(new Point(86, 60));
        await r.TickAsync(1000);
        Assert.That(ctx.PreviousCrownUser, Is.Null);
        Assert.That(ctx.CrownAccumulatedTime.TotalMilliseconds, Is.EqualTo(1000));
        await right.MoveAsync(new Point(80, 60));
        await r.TickAsync(1000);
        Assert.That(ctx.CrownAccumulatedTime.TotalMilliseconds, Is.EqualTo(2000));
        await r.TickAsync(1000);
        Assert.That(ctx.MiddleOwnerGuildId, Is.EqualTo(2));
        Assert.That(ctx.GetPlayerJoinSide(crown), Is.EqualTo(CastleSiegeJoinSide.Defense));
    }

    private static async Task RepairAndCollectTaxesAsync(VirtualSiegeRealm r, Player owner, Player outsider)
    {
        var ctx = r.Siege;
        var number = (uint)CastleSiegeGate.MonsterNumber;
        var gate = (CastleSiegeGate)ctx.NpcController.FindDefenseStructure(number, 1)!.SpawnedInstance!;
        owner.Money = 5000;
        Assert.That(await CastleSiegeNpcUpgradeAction.UpgradeAsync(owner, ctx, number, 1,
            CastleSiegeUpgradeType.Defense, 1), Is.EqualTo(CastleSiegeNpcOperationResult.Success));
        gate.Health = gate.MaximumHealth - 30;
        Assert.That(await CastleSiegeNpcRepairAction.RepairAsync(owner, ctx, number, 1),
            Is.EqualTo(CastleSiegeNpcOperationResult.Success));
        Assert.That(gate.Health, Is.EqualTo(gate.MaximumHealth));
        ctx.SiegeData.TaxStore = 2;
        outsider.Money = 1000;
        Assert.That(await new CastleSiegeTaxProvider().TryPayStoreCostAsync(outsider, 100, ctx), Is.True);
        Assert.That(outsider.Money, Is.EqualTo(898));
        await ctx.SaveOwnerAsync();
        using var db = r.Server.PersistenceContextProvider.CreateNewTypedContext(
            typeof(CastleSiegeData), false, r.Server.Configuration);
        var data = (await db.GetAsync<CastleSiegeData>()).Single();
        Assert.That(data.TaxStore, Is.EqualTo(2));
        Assert.That(data.TributeMoney, Is.EqualTo(2L));
        var restoredGate = data.NpcStates.Single(n => n.MonsterNumber == number && n.InstanceId == 1);
        Assert.That(restoredGate.DefenseLevel, Is.EqualTo(1));
        Assert.That(restoredGate.CurrentHp, Is.EqualTo(gate.MaximumHealth));
    }
}

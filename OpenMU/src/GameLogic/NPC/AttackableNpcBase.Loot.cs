// <copyright file="AttackableNpcBase.Loot.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// Purpose: Settle NPC defeat, experience, drops and money.
// Entry: OnDeathAsync and delayed item drops.
// Collaborators: Player, Party and IDropGenerator.
// Invariant: Visible drops and Zen are associated with the original kill.
namespace MUnique.OpenMU.GameLogic.NPC;

using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.Views.World;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;
using MUnique.OpenMU.PlugIns;

/// <summary>Settle NPC defeat, experience, drops and money.</summary>
public abstract partial class AttackableNpcBase
{
    /// <summary>
    /// Sums experience shares using 64-bit arithmetic clamped to <c>[0, int.MaxValue]</c> so high-rate
    /// party totals never wrap negative before Zen drop calculation.
    /// </summary>
    /// <param name="experienceShares">The experience shares awarded for the kill.</param>
    /// <returns>The saturated total experience in <c>[0, int.MaxValue]</c>.</returns>
    internal static int SumClampedExperience(IReadOnlyList<ExperienceShare> experienceShares)
    {
        long totalExperience = 0;
        for (var i = 0; i < experienceShares.Count; i++)
        {
            totalExperience += experienceShares[i].Experience;
        }

        return (int)Math.Clamp(totalExperience, 0L, int.MaxValue);
    }

    /// <summary>
    /// Called when this instance died.
    /// </summary>
    /// <param name="attacker">The attacker which killed this instance.</param>
    protected virtual async ValueTask OnDeathAsync(IAttacker attacker)
    {
        await this.ForEachWorldObserverAsync<IObjectGotKilledPlugIn>(p => p.ObjectGotKilledAsync(this, attacker), true)
            .ConfigureAwait(false);

        if (this.GetHitNotificationTarget(attacker) is not { } player)
        {
            return;
        }

        var characterAtKill = player.SelectedCharacter;
        var experienceShares = player.Party is { } party
            ? await party.DistributeExperienceAfterKillAsync(this, player).ConfigureAwait(false)
            : [new ExperienceShare(player, await player.AddExpAfterKillAsync(this).ConfigureAwait(false))];
        if (attacker == player)
        {
            await player.AfterKilledMonsterAsync().ConfigureAwait(false);
        }

        if (player.GameContext.PlugInManager.GetPlugInPoint<IAttackableGotKilledPlugIn>() is { } plugInPoint)
        {
            await plugInPoint.AttackableGotKilledAsync(this, attacker).ConfigureAwait(false);
        }

        if (this.IsSummonedMonster || player.SelectedCharacter is not { } selectedCharacter)
        {
            return;
        }

        if (selectedCharacter.State > HeroState.Normal)
        {
            selectedCharacter.StateRemainingSeconds -= (int)this.Attributes[Stats.Level];
        }

        var campaignZen = this.CampaignZen;
        if (campaignZen > 0 && ReferenceEquals(characterAtKill, selectedCharacter)
            && player.CurrentMap == this.CurrentMap)
        {
            this.PayCampaignZen(player, campaignZen, experienceShares);
        }

        var snapshot = this.CaptureKillLootSnapshot(player, experienceShares, campaignZen);
        _ = this.DropItemDelayedAsync(player, experienceShares, snapshot); // don't wait for completion.
    }

    /// <summary>
    /// Waits for the visual delay between monster death and loot appearing on the ground.
    /// </summary>
    /// <returns>A task that completes when the drop delay has elapsed.</returns>
    protected virtual ValueTask WaitForDropDelayAsync() => new(Task.Delay(1000));

    private static IReadOnlyList<object> SnapshotOwners(Player killer)
    {
        var partyMembers = killer.Party?.PartyList;
        if (partyMembers is not { Count: > 0 })
        {
            return [killer];
        }

        var owners = new object[partyMembers.Count];
        for (var i = 0; i < partyMembers.Count; i++)
        {
            owners[i] = partyMembers[i];
        }

        return owners;
    }

    private KillLootSnapshot CaptureKillLootSnapshot(
        Player killer,
        IReadOnlyList<ExperienceShare> experienceShares,
        uint campaignZen)
    {
        return new KillLootSnapshot(
            this.Position,
            this.CurrentMap,
            SnapshotOwners(killer),
            SumClampedExperience(experienceShares),
            campaignZen);
    }

    private void PayCampaignZen(Player player, uint campaignZen, IReadOnlyList<ExperienceShare> experienceShares)
    {
        if (player.Party is not { } lootParty)
        {
            _ = MoneyDistribution.TryPayExact(player, campaignZen);
            return;
        }

        var eligible = new List<ExperienceShare>(experienceShares.Count);
        foreach (var share in experienceShares)
        {
            if (lootParty.IsEligibleForMoney(share.Player, player))
            {
                eligible.Add(share);
            }
        }

        var tide = (player.GameContext as GameContext)?.GetSoloTidesLocalTide(this.CurrentMap.Id) ?? 0;
        var pool = SoloTidesPopulation.GetSharedZenPool(campaignZen, eligible.Count, tide);
        var shares = MoneyDistribution.CreateShares(pool, eligible);
        _ = MoneyDistribution.TryPayExactShares(shares, recipient => lootParty.IsEligibleForMoney(recipient, player));
    }

    private async ValueTask HandleMoneyDropAsync(
        uint amount,
        Player killer,
        IReadOnlyList<ExperienceShare> experienceShares,
        KillLootSnapshot snapshot)
    {
        // Each player gets the part of the money which matches the experience they gained from the kill,
        // so that money follows the same distribution as the experience it is derived from.
        var shares = MoneyDistribution.CreateShares(amount, experienceShares);

        // We don't drop money in Devil Square, etc.
        var shouldDropMoney = killer.GameContext.Configuration.ShouldDropMoney && killer.CurrentMiniGame is null;
        if (!shouldDropMoney)
        {
            if (killer.Party is { } party)
            {
                await party.DistributeMoneyAfterKillAsync(this, killer, shares).ConfigureAwait(false);
            }
            else
            {
                _ = MoneyDistribution.TryPay(killer, amount);
            }

            return;
        }

        var droppedMoney = new DroppedMoney(amount, snapshot.DeathPosition, snapshot.DeathMap, shares);
        await snapshot.DeathMap.AddAsync(droppedMoney).ConfigureAwait(false);
    }

    private async ValueTask DropItemAsync(
        IReadOnlyList<ExperienceShare> experienceShares,
        Player killer,
        KillLootSnapshot snapshot)
    {
        var (generatedItems, droppedMoney) = await this._dropGenerator.GenerateItemDropsAsync(
            this.Definition,
            snapshot.TotalExperience,
            killer,
            snapshot.DeathMap.Definition).ConfigureAwait(false);
        if (snapshot.CampaignZen > 0)
        {
            // The kill already paid the stable Zen pool. Preserve all item and quest rolls.
            droppedMoney = null;
        }
        else if (droppedMoney > 0)
        {
            await this.HandleMoneyDropAsync(droppedMoney.Value, killer, experienceShares, snapshot)
                .ConfigureAwait(false);
        }

        var firstItem = !droppedMoney.HasValue;
        foreach (var item in generatedItems)
        {
            Point dropCoordinates;
            if (firstItem)
            {
                dropCoordinates = snapshot.DeathPosition;
                firstItem = false;
            }
            else
            {
                dropCoordinates = snapshot.DeathMap.Terrain.GetRandomCoordinate(
                    snapshot.DeathPosition,
                    MaximumDropDistance);
            }

            var droppedItem = new DroppedItem(item, dropCoordinates, snapshot.DeathMap, null, snapshot.Owners);
            await snapshot.DeathMap.AddAsync(droppedItem).ConfigureAwait(false);
        }
    }

    private async ValueTask DropItemDelayedAsync(
        Player player,
        IReadOnlyList<ExperienceShare> experienceShares,
        KillLootSnapshot snapshot)
    {
        try
        {
            await this.WaitForDropDelayAsync().ConfigureAwait(false);
            await this.DropItemAsync(experienceShares, player, snapshot).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogDebug(ex, "Dropping an item failed after killing '{this}': {ex}", this, ex);
        }
    }

    private readonly record struct KillLootSnapshot(
        Point DeathPosition,
        GameMap DeathMap,
        IReadOnlyList<object> Owners,
        int TotalExperience,
        uint CampaignZen);
}

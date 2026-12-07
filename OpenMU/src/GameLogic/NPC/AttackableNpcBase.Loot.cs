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

        _ = this.DropItemDelayedAsync(player, experienceShares); // don't wait for completion.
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
        IReadOnlyList<ExperienceShare> experienceShares)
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

        var droppedMoney = new DroppedMoney(amount, this.Position, this.CurrentMap, shares);
        await this.CurrentMap.AddAsync(droppedMoney).ConfigureAwait(false);
    }

    private async ValueTask DropItemAsync(IReadOnlyList<ExperienceShare> experienceShares, Player killer)
    {
        var exp = 0;
        foreach (var share in experienceShares)
        {
            exp += share.Experience;
        }

        var (generatedItems, droppedMoney) = await this._dropGenerator.GenerateItemDropsAsync(
            this.Definition,
            exp,
            killer).ConfigureAwait(false);
        if (this.CampaignZen > 0)
        {
            // The kill already paid the stable Zen pool. Preserve all item and quest rolls.
            droppedMoney = null;
        }
        else if (droppedMoney > 0)
        {
            await this.HandleMoneyDropAsync(droppedMoney.Value, killer, experienceShares).ConfigureAwait(false);
        }

        var firstItem = !droppedMoney.HasValue;
        foreach (var item in generatedItems)
        {
            Point dropCoordinates;
            if (firstItem)
            {
                dropCoordinates = this.Position;
                firstItem = false;
            }
            else
            {
                dropCoordinates = this.CurrentMap.Terrain.GetRandomCoordinate(this.Position, MaximumDropDistance);
            }

            var owners = killer.Party?.PartyList.AsEnumerable() ?? killer.GetAsEnumerable();
            var droppedItem = new DroppedItem(item, dropCoordinates, this.CurrentMap, null, owners);
            await this.CurrentMap.AddAsync(droppedItem).ConfigureAwait(false);
        }
    }

    private async ValueTask DropItemDelayedAsync(Player player, IReadOnlyList<ExperienceShare> experienceShares)
    {
        try
        {
            await Task.Delay(1000).ConfigureAwait(false);
            await this.DropItemAsync(experienceShares, player).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogDebug(ex, "Dropping an item failed after killing '{this}': {ex}", this, ex);
        }
    }
}

// <copyright file="Party.Economy.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>
// Purpose: Share experience, currency and quest drops.
// Entry points: Party kill-reward distribution.
// Collaborators: Combat reward calculators and nearby party members.
// Invariant: Rates and rounding remain unchanged.

namespace MUnique.OpenMU.GameLogic;

using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

/// <content>
/// Contains this class's focused domain operations.
/// </content>
public sealed partial class Party
{
    /// <summary>
    /// Distributes experience to nearby party members after a kill.
    /// </summary>
    /// <param name="killedObject">The object that was killed.</param>
    /// <param name="killer">The killer who is a party member.</param>
    /// <returns>The experience which each party member gained, with all experience rates applied.</returns>
    public async ValueTask<IReadOnlyList<ExperienceShare>> DistributeExperienceAfterKillAsync(
        IAttackable killedObject, IObservable killer)
    {
        using var l = await this._distributionLock.LockAsync();
        try
        {
            return await this.InternalDistributeExperienceAfterKillAsync(killedObject, killer).ConfigureAwait(false);
        }
        finally
        {
            this._distributionList.Clear();
        }
    }

    /// <summary>
    /// Distributes money to nearby party members after a kill.
    /// </summary>
    /// <param name="killed">The object that was killed.</param>
    /// <param name="killer">The killer who is a party member.</param>
    /// <param name="shares">The part of the money which is reserved for each party member.</param>
    public ValueTask DistributeMoneyAfterKillAsync(
        IAttackable killed, IPartyMember killer, IReadOnlyList<MoneyShare> shares)
    {
        // No lock is taken here: unlike the experience distribution, this no longer touches the shared
        // _distributionList, and paying out the pre-computed shares is consistent with the lock-free
        // pick up path in DroppedMoney.
        this._logger.LogDebug("Distributing money after killing {name}", killed.GetName());
        _ = MoneyDistribution.TryPayShares(shares, player => this.IsEligibleForMoney(player, killer));
        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Gets drop item groups from nearby party members' active quests.
    /// </summary>
    /// <param name="killer">The party member who made the kill.</param>
    /// <returns>A list of drop item groups from nearby party members' active quests.</returns>
    public async ValueTask<IList<DropItemGroup>> GetQuestDropItemGroupsAsync(IPartyMember killer)
    {
        using var l = await this._distributionLock.LockAsync();
        try
        {
            using (await killer.ObserverLock.ReaderLockAsync().ConfigureAwait(false))
            {
                this._distributionList.AddRange(
                    this._partyMembers.OfType<Player>()
                        .Where(p => p.CurrentMap == killer.CurrentMap
                                    && !p.IsAtSafezone()
                                    && p.IsAlive
                                    && (p == killer || killer.Observers.Contains(p))));
            }

            if (this._distributionList.Count == 0)
            {
                return [];
            }

            var result = this._distributionList
                .SelectMany(m => m.SelectedCharacter?.GetQuestDropItemGroups() ?? [])
                .ToList();

            return result.Count == 0 ? [] : result;
        }
        finally
        {
            this._distributionList.Clear();
        }
    }

    /// <summary>
    /// Determines whether the player may receive a part of a money drop of the party.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="killer">The killer who is a party member.</param>
    /// <returns><c>True</c>, if the player may receive money; Otherwise, <c>false</c>.</returns>
    internal bool IsEligibleForMoney(Player player, IPartyMember killer)
    {
        return this._partyMembers.Contains(player)
               && player.CurrentMap == killer.CurrentMap
               && !player.IsAtSafezone()
               && player.Attributes is { };
    }

    private static float CalculatePartyExperiencePerLevel(List<Player> recipients, IAttackable killed)
    {
        var memberCount = recipients.Count;
        if (memberCount == 0)
        {
            return 0f;
        }

        var game = recipients[0].GameContext;
        if (killed is NPC.Monster { StarterBudget: not null } or NPC.Monster { WorldBudget: not null })
        {
            var starterTotalLevel = recipients.Sum(p => Math.Max(1d, p.Attributes![Stats.Level]));
            if (SoloTidesStarterExperience.TryGetBaseReward(
                    killed, starterTotalLevel / memberCount, game, out var starterBase))
            {
                var tide = killed.CurrentMap is { } map && game is GameContext liveGame
                    ? liveGame.GetSoloTidesLocalTide(map.Id)
                    : 0;
                var pool = SoloTidesStarterExperience.GetPartyPoolMultiplier(memberCount, tide);
                var mapRate = killed.CurrentMap?.Definition.ExpMultiplier ?? 1;
                var weighted = (starterBase * pool * mapRate) / starterTotalLevel;
                return double.IsFinite(weighted) ? (float)Math.Clamp(weighted, 0, int.MaxValue) : 0;
            }
        }

        if (BalanceV1.IsEnabled(game.Configuration))
        {
            var totalRank = recipients.Sum(player => BalanceV1.GetCombatRank(
                player.Attributes![Stats.Level], player.Attributes[Stats.MasterLevel]));
            if (!double.IsFinite(totalRank) || totalRank <= 0)
            {
                return 0f;
            }

            var baseReward = killed.CalculateBaseExperience(
                totalRank / memberCount, recipients[0].GameContext.Configuration);
            var encounterMultiplier = 1 + (BalanceV1.PartyExperiencePerExtraMember * (memberCount - 1));
            var mapMultiplier = killed.CurrentMap?.Definition.ExpMultiplier ?? 1;
            var firstAttributes = recipients[0].Attributes!;
            var reward = CalculateTotalExperience(
                baseReward * encounterMultiplier * mapMultiplier,
                firstAttributes[Stats.RandomExperienceMinMultiplier],
                firstAttributes[Stats.RandomExperienceMaxMultiplier]);
            var perRank = reward / totalRank;
            if (!double.IsFinite(perRank))
            {
                return 0f;
            }

            var floatPerRank = (float)perRank;
            return float.IsFinite(floatPerRank) ? floatPerRank : 0f;
        }

        var totalLevel = recipients.Sum(p => (int)p.Attributes![Stats.TotalLevel]);
        if (totalLevel <= 0)
        {
            return 0f;
        }

        var averageLevel = totalLevel / memberCount;
        var baseExperience = killed.CalculateBaseExperience(averageLevel);

        var partyBonusMultiplier = Math.Pow(1.05, memberCount - 1);
        var mapExperienceMultiplier = killed.CurrentMap?.Definition.ExpMultiplier ?? 1;
        var totalBaseExperience = baseExperience * memberCount * partyBonusMultiplier * mapExperienceMultiplier;

        var attributes = recipients[0].Attributes!;
        var randomMinMultiplier = attributes[Stats.RandomExperienceMinMultiplier];
        var randomMaxMultiplier = attributes[Stats.RandomExperienceMaxMultiplier];
        var totalExperience = CalculateTotalExperience(totalBaseExperience, randomMinMultiplier, randomMaxMultiplier);

        var perLevel = (float)totalExperience / totalLevel;
        return float.IsFinite(perLevel) ? perLevel : 0f;
    }

    private static int CalculateTotalExperience(
        double totalBaseExperience, float randomMinMultiplier, float randomMaxMultiplier)
    {
        if (randomMinMultiplier <= 0 || randomMaxMultiplier <= 0)
        {
            return ClampExperienceToInt(totalBaseExperience);
        }

        var minimumExperience = ClampExperienceToInt(totalBaseExperience * randomMinMultiplier);
        var maximumExperience = ClampExperienceToInt(totalBaseExperience * randomMaxMultiplier);
        if (minimumExperience < maximumExperience)
        {
            return Rand.NextInt(minimumExperience, maximumExperience);
        }

        return ClampExperienceToInt(totalBaseExperience);
    }

    private static int ClampExperienceToInt(double experience)
    {
        return double.IsFinite(experience) ? (int)Math.Clamp(experience, 0, int.MaxValue) : 0;
    }

    private static async ValueTask<int> AwardExperienceAsync(
        Player player, float perLevel, IAttackable killed, int eligibleMembers)
    {
        var attributes = player.Attributes!;
        var isAtMaxLevel = (short)attributes[Stats.Level] == player.GameContext.Configuration.MaximumLevel;
        var isMasterClass = player.SelectedCharacter?.CharacterClass?.IsMasterClass ?? false;
        var balanceV1Enabled = BalanceV1.IsEnabled(player.GameContext.Configuration);
        var playerRank = (float)BalanceV1.GetCombatRank(attributes[Stats.Level], attributes[Stats.MasterLevel]);

        if (isAtMaxLevel && isMasterClass)
        {
            int exp;
            if (SoloTidesStarterExperience.TryGetMasterReward(
                killed,
                attributes[Stats.MasterLevel],
                player.GameContext,
                out var baseReward))
            {
                var map = killed.CurrentMap;
                var tide = map is not null && player.GameContext is GameContext context
                    ? context.GetSoloTidesLocalTide(map.Id)
                    : 0;
                var pool = SoloTidesStarterExperience.GetPartyPoolMultiplier(eligibleMembers, tide);
                var raw = baseReward * pool * (map?.Definition.ExpMultiplier ?? 1) / Math.Max(1, eligibleMembers)
                    * player.GameContext.MasterExperienceRate
                    * (attributes[Stats.MasterExperienceRate] + attributes[Stats.BonusExperienceRate]);
                exp = double.IsFinite(raw) ? (int)Math.Clamp(raw, 0, int.MaxValue) : 0;
            }
            else
            {
                var raw = (double)perLevel
                    * (balanceV1Enabled ? playerRank : attributes[Stats.TotalLevel])
                    * player.GameContext.MasterExperienceRate
                    * (attributes[Stats.MasterExperienceRate] + attributes[Stats.BonusExperienceRate]);
                exp = double.IsFinite(raw) ? (int)Math.Clamp(raw, 0, int.MaxValue) : 0;
            }

            await player.AddMasterExperienceAsync(exp, killed).ConfigureAwait(false);
            return exp;
        }

        var rawNormalExperience = (double)perLevel
            * (balanceV1Enabled ? playerRank : attributes[Stats.Level])
            * player.GameContext.ExperienceRate
            * (attributes[Stats.ExperienceRate] + attributes[Stats.BonusExperienceRate]);
        var normalExperience = double.IsFinite(rawNormalExperience)
            ? (int)Math.Clamp(rawNormalExperience, 0, int.MaxValue)
            : 0;

        if (!isAtMaxLevel)
        {
            await player.AddExperienceAsync(normalExperience, killed).ConfigureAwait(false);
        }

        // At the maximum level without the master quest no experience is awarded, but the amount is
        // still returned: the money drop is derived from it, and a solo kill returns it as well
        // (see Player.AddExpAfterKillAsync), so such a member must not end up without any money.
        return normalExperience;
    }

    private static bool IsAtEncounter(Player member, IAttackable killedObject) =>
        member.SelectedCharacter is not null
        && member.IsAlive
        && killedObject.CurrentMap is { } map
        && ReferenceEquals(member.CurrentMap, map)
        && !member.IsAtSafezone();

    private bool IsCampaignRecipientEligible(
        Player member, IAttackable killedObject, Dictionary<Player, Character>? characters) =>
        characters is null
        || (ReferenceEquals(characters[member], member.SelectedCharacter)
            && IsAtEncounter(member, killedObject)
            && ReferenceEquals(member.Party, this));

    private int CountEligibleCampaignMembers(
        int startIndex, int awardedCount, IAttackable killedObject, Dictionary<Player, Character> characters)
    {
        var count = awardedCount;
        for (var j = startIndex; j < this._distributionList.Count; j++)
        {
            if (this.IsCampaignRecipientEligible(this._distributionList[j], killedObject, characters))
            {
                count++;
            }
        }

        return count;
    }

    private async ValueTask<IReadOnlyList<ExperienceShare>> InternalDistributeExperienceAfterKillAsync(
        IAttackable killedObject, IObservable killer)
    {
        if (killedObject.IsSummonedMonster)
        {
            return [];
        }

        // A character may be visible briefly at an old camp while it returns to town or
        // changes zones. Do not increase (or divide) the campaign pool for that session.
        var campaign = killer is Player attacker && SoloTides.IsEnabled(attacker.GameContext.Configuration);
        Dictionary<Player, Character>? characters = campaign ? new() : null;

        using (await killer.ObserverLock.ReaderLockAsync().ConfigureAwait(false))
        {
            foreach (var member in this._partyMembers.OfType<Player>())
            {
                if (member.Attributes is null || (member != killer && !killer.Observers.Contains(member))
                    || (campaign && !IsAtEncounter(member, killedObject)))
                {
                    continue;
                }

                this._distributionList.Add(member);
                characters?.Add(member, member.SelectedCharacter!);
            }
        }

        if (characters is not null)
        {
            this._distributionList.RemoveAll(
                player => !this.IsCampaignRecipientEligible(player, killedObject, characters));
        }

        if (this._distributionList.Count == 0)
        {
            return [];
        }

        var perLevel = CalculatePartyExperiencePerLevel(this._distributionList, killedObject);

        // The shares are copied into their own list, because _distributionList is reused and cleared by the caller.
        var shares = new List<ExperienceShare>(this._distributionList.Count);
        for (var i = 0; i < this._distributionList.Count; i++)
        {
            var player = this._distributionList[i];
            if (!this.IsCampaignRecipientEligible(player, killedObject, characters))
            {
                continue;
            }

            var eligibleMembers = characters is not null
                ? this.CountEligibleCampaignMembers(i, shares.Count, killedObject, characters)
                : this._distributionList.Count;
            var experience = await AwardExperienceAsync(player, perLevel, killedObject, eligibleMembers)
                .ConfigureAwait(false);
            shares.Add(new ExperienceShare(player, experience));
        }

        return shares;
    }
}

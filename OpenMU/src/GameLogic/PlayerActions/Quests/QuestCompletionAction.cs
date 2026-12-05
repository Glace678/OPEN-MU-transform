// <copyright file="QuestCompletionAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Quests;

using MUnique.OpenMU.AttributeSystem;
using MUnique.OpenMU.DataModel.Configuration.Quests;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.Views.Character;
using MUnique.OpenMU.GameLogic.Views.Inventory;
using MUnique.OpenMU.GameLogic.Views.Quest;
using MUnique.OpenMU.Persistence;

/// <summary>
/// A player action which implements the completion of a quest.
/// </summary>
public class QuestCompletionAction
{
    /// <summary>
    /// Tries to completes the quest of the given group and number for the specified player.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="group">The group.</param>
    /// <param name="number">The number.</param>
    public async ValueTask CompleteQuestAsync(Player player, short group, short number)
    {
        using var loggerScope = player.Logger.BeginScope(this.GetType());
        await player.RunPersistenceExclusiveAsync(async () =>
        {
            var questState = player.GetQuestState(group, number);
            var activeQuest = questState?.ActiveQuest;
            if (activeQuest is null)
            {
                player.Logger.LogDebug("Failed, no active quest");
                return;
            }

            foreach (var requiredItem in activeQuest.RequiredItems)
            {
                var requiredLevel = requiredItem.DropItemGroup?.ItemLevel;
                var itemCount = player.Inventory?.Items
                    .Where(i => i.ItemSlot > InventoryConstants.LastEquippableItemSlotIndex
                                && Equals(i.Definition, requiredItem.Item)
                                && (requiredLevel is null || requiredLevel == i.Level))
                    .Sum(i => i.IsStackable() ? Math.Max(1, (int)i.Durability) : 1) ?? 0;

                if (requiredItem.MinimumNumber <= itemCount)
                {
                    continue;
                }

                player.Logger.LogDebug("Failed, required item not found: {0}", requiredItem.Item!.GetNameForLevel(requiredLevel ?? 0));
                return;
            }

            foreach (var requiredKills in activeQuest.RequiredMonsterKills)
            {
                var currentKillCount = questState!.RequirementStates.FirstOrDefault(r => object.Equals(r.Requirement,
                    requiredKills))?.KillCount ?? 0;
                if (currentKillCount >= requiredKills.MinimumNumber)
                {
                    continue;
                }

                player.Logger.LogDebug("Failed, required kills of monster {0}: {1}/{2};",
                    requiredKills.Monster?.Designation, currentKillCount, requiredKills.MinimumNumber);
                return;
            }

            if (activeQuest.RequiresClientAction && !questState!.ClientActionPerformed)
            {
                player.Logger.LogDebug("Failed, client action not performed.");
                return;
            }

            foreach (var requiredItem in activeQuest.RequiredItems)
            {
                var requiredLevel = requiredItem.DropItemGroup?.ItemLevel;
                var remainingToConsume = (int)requiredItem.MinimumNumber;
                var matchingItems = player.Inventory!.Items
                    .Where(item => item.ItemSlot > InventoryConstants.LastEquippableItemSlotIndex
                                   && Equals(item.Definition, requiredItem.Item)
                                   && (requiredLevel is null || requiredLevel == item.Level))
                    .ToList();

                foreach (var item in matchingItems)
                {
                    if (remainingToConsume <= 0)
                    {
                        break;
                    }

                    if (item.IsStackable() && item.Durability > remainingToConsume)
                    {
                        item.Durability -= (byte)remainingToConsume;
                        remainingToConsume = 0;
                        await player.InvokeViewPlugInAsync<IItemDurabilityChangedPlugIn>(
                            p => p.ItemDurabilityChangedAsync(item, false)).ConfigureAwait(false);
                        break;
                    }

                    remainingToConsume -= item.IsStackable() ? Math.Max(1, (int)item.Durability) : 1;
                    await player.DestroyInventoryItemAsync(item).ConfigureAwait(false);
                }
            }

            // Keep the highest finished number of the group as progress marker; the earlier ones stay
            // finished by the group's ascending number chain (see QuestCompletionRules).
            if (questState!.LastFinishedQuest is not { } previousFinishedQuest
                || previousFinishedQuest.Number <= activeQuest.Number)
            {
                questState!.LastFinishedQuest = activeQuest;
            }
            await questState.ClearAsync(player.PersistenceContext).ConfigureAwait(false);

            foreach (var reward in activeQuest.Rewards)
            {
                await AddRewardAsync(player, reward, activeQuest).ConfigureAwait(false);
            }

            await player.InvokeViewPlugInAsync<IQuestCompletionResponsePlugIn>(p => p.QuestCompletedAsync(activeQuest))
                .ConfigureAwait(false);
        }).ConfigureAwait(false);
    }

    private static async ValueTask AddRewardAsync(Player player, QuestReward reward, QuestDefinition quest)
    {
        switch (reward.RewardType)
        {
            case QuestRewardType.Attribute when reward.AttributeReward == Stats.PointsPerLevelUp
                && SoloTides.IsEnabled(player.GameContext.Configuration):
                var campaignPoints = SoloTidesContentEconomy.QuestPerLevelPerk(quest, reward.Value);
                player.SelectedCharacter!.LevelUpPoints += campaignPoints;
                await player.InvokeViewPlugInAsync<ILegacyQuestRewardPlugIn>(
                    p => p.ShowAsync(player, QuestRewardType.LevelUpPoints, campaignPoints, null)).ConfigureAwait(false);
                break;
            case QuestRewardType.Attribute:
                var attribute = player.SelectedCharacter!.Attributes.FirstOrDefault(a => object.Equals(a.Definition,
                    reward.AttributeReward));
                if (attribute is null)
                {
                    attribute = player.PersistenceContext.CreateNew<StatAttribute>(reward.AttributeReward, 0);
                    player.SelectedCharacter.Attributes.Add(attribute);
                }

                attribute.Value += reward.Value;

                // Compensate level-up points when doing a quest at a later level.
                if (attribute.Definition == Stats.PointsPerLevelUp)
                {
                    var playerLevel = (int)player.Attributes![Stats.Level];
                    player.SelectedCharacter.LevelUpPoints += (playerLevel - quest.MinimumCharacterLevel) * reward.Value;
                }

                await player.InvokeViewPlugInAsync<ILegacyQuestRewardPlugIn>(p => p.ShowAsync(player,
                    QuestRewardType.Attribute, reward.Value, attribute.Definition)).ConfigureAwait(false);
                break;
            case QuestRewardType.Item:
                var item = new TemporaryItem();
                item.AssignValues(reward.ItemReward ?? throw new InvalidOperationException(
                    $"Reward {reward.GetId()} is defined as item reward, but has no item assigned"));
                var slot = player.Inventory!.CheckInvSpace(item);
                if (slot >= 0 && await player.Inventory.AddItemAsync((byte)slot, item).ConfigureAwait(false))
                {
                    var rewardItem = player.Inventory.GetItem((byte)slot)!;
                    await player.InvokeViewPlugInAsync<IItemAppearPlugIn>(p => p.ItemAppearAsync(rewardItem)).ConfigureAwait(false);
                }
                else if (player.CurrentMap is { } currentMap)
                {
                    await currentMap.AddAsync(new DroppedItem(item, player.Position, currentMap, player,
                        player.GetAsEnumerable())).ConfigureAwait(false);
                }

                break;
            case QuestRewardType.LevelUpPoints:
                player.SelectedCharacter!.LevelUpPoints += reward.Value;
                await player.InvokeViewPlugInAsync<ILegacyQuestRewardPlugIn>(p => p.ShowAsync(player,
                    QuestRewardType.LevelUpPoints, reward.Value, null)).ConfigureAwait(false);
                break;
            case QuestRewardType.CharacterEvolutionFirstToSecond:
                player.SelectedCharacter!.CharacterClass = player.SelectedCharacter.CharacterClass?.NextGenerationClass
                                                           ?? throw new InvalidOperationException(
                                                               $"Current character class has no next generation");
                await player.ForEachWorldObserverAsync<ILegacyQuestRewardPlugIn>(
                    p => p.ShowAsync(
                        player,
                        QuestRewardType.CharacterEvolutionFirstToSecond,
                        reward.Value,
                        null),
                    true).ConfigureAwait(false);
                break;
            case QuestRewardType.CharacterEvolutionSecondToThird:
                player.SelectedCharacter!.CharacterClass = player.SelectedCharacter.CharacterClass?.NextGenerationClass
                                                           ?? throw new InvalidOperationException(
                                                               $"Current character class has no next generation");
                await player.ForEachWorldObserverAsync<ILegacyQuestRewardPlugIn>(
                    p => p.ShowAsync(
                        player,
                        QuestRewardType.CharacterEvolutionSecondToThird,
                        reward.Value,
                        null),
                    true).ConfigureAwait(false);
                await player.InvokeViewPlugInAsync<IUpdateMasterStatsPlugIn>(p => p.SendMasterStatsAsync()).ConfigureAwait(false);
                break;
            case QuestRewardType.Experience:
                var experience = SoloTides.IsEnabled(player.GameContext.Configuration)
                    ? SoloTidesContentEconomy.QuestExperience(quest, reward.Value, player.GameContext.ExperienceTable)
                    : reward.Value;
                await player.AddExperienceAsync(experience, null).ConfigureAwait(false);
                break;
            case QuestRewardType.Money:
                var money = SoloTides.IsEnabled(player.GameContext.Configuration)
                    ? SoloTidesContentEconomy.QuestMoney(quest, reward.Value)
                    : reward.Value;
                if (money != 0 && !player.TryAddMoney(money) && money > 0 && player.CurrentMap is { } moneyMap)
                {
                    await moneyMap.AddAsync(new DroppedMoney((uint)money, player.Position, moneyMap)).ConfigureAwait(false);
                }

                await player.InvokeViewPlugInAsync<IUpdateMoneyPlugIn>(p => p.UpdateMoneyAsync()).ConfigureAwait(false);
                break;
            case QuestRewardType.GensAttribution:
                // not yet implemented.
                break;
            case QuestRewardType.Skill:
                if (reward.SkillReward is not { } skill)
                {
                    player.Logger.LogError("Reward has no skill defined.");
                    return;
                }

                if (player.SkillList is not { } skillList)
                {
                    player.Logger.LogError("Can't reward the skill; SkillList is null.");
                    return;
                }

                if (!skillList.ContainsSkill(skill.Number.ToUnsigned()))
                {
                    await skillList.AddLearnedSkillAsync(skill).ConfigureAwait(false);
                }
                else
                {
                    player.Logger.LogWarning($"Skill {skill} is already learned.");
                }

                break;
            default:
                player.Logger.LogWarning("Unknown reward type: {0}", reward.RewardType);
                break;
        }
    }
}

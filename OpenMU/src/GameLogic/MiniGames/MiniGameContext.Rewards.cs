// <copyright file="MiniGameContext.Rewards.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 活动排名、分数、奖励资格和实际派发。
// 入口：GiveRewardsAndGetBonusScoreAsync、SaveRankingAsync。
// 协作：共享 MiniGameContext.cs 持有的状态和依赖。
// 奖励计算保留排名和队伍边界，保存仍使用原上下文。

namespace MUnique.OpenMU.GameLogic.MiniGames;

using System.Collections.Concurrent;
using System.Diagnostics;
using System.Threading;
using MUnique.OpenMU.DataModel.Statistics;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.PlayerActions.MiniGames;
using MUnique.OpenMU.GameLogic.PlugIns;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;
using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;
using Nito.AsyncEx;

public partial class MiniGameContext
{
    /// <summary>
    /// Shows the achieved score to the player.
    /// </summary>
    /// <param name="player">The player to which it should be shown.</param>
    protected internal virtual ValueTask ShowScoreAsync(Player player)
    {
        // can be overwritten
        return ValueTask.CompletedTask;
    }

    /// <summary>
    /// Saves the ranking of this game.
    /// </summary>
    /// <param name="scoreEntries">The entries of the ranking.</param>
    protected async ValueTask SaveRankingAsync(IEnumerable<(int Rank, Character Character, int Score)> scoreEntries)
    {
        if (!this.Definition.SaveRankingStatistics || this._rankingWritten)
        {
            return;
        }

        try
        {
            this._rankingWritten = true;
            using var context = this._gameContext.PersistenceContextProvider.CreateNewTypedContext(
                typeof(MiniGameRankingEntry), false, this._gameContext.Configuration);
            var instanceId = GuidV7.NewGuid();
            var timestamp = this.Clock.GetUtcNow().UtcDateTime;
            foreach (var score in scoreEntries)
            {
                var entry = context.CreateNew<MiniGameRankingEntry>();
                entry.GameInstanceId = instanceId;
                entry.Rank = score.Rank;
                entry.Score = score.Score;
                entry.Character = score.Character;
                entry.MiniGame = this.Definition;
                entry.Timestamp = timestamp;

                // Rank alone does not imply victory; a dead Chaos Castle finisher may still rank first.
            }

            if (!await context.SaveChangesAsync().ConfigureAwait(false))
            {
                this.Logger.LogWarning(
                    "{context}: Mini game ranking SaveChangesAsync returned false for instance {instanceId}.", this,
                    instanceId);
            }
        }
        catch (Exception ex)
        {
            this.Logger.LogError(ex, "{context}: Error while saving mini game ranking: {ex}", this, ex);
        }
    }

    /// <summary>
    /// Shows a golden center-screen message to all players in the mini game.
    /// </summary>
    /// <param name="message">
    /// The localized message template to be shown. The template will be translated
    /// using each player's culture before formatting.
    /// </param>
    /// <param name="args">
    /// Optional format arguments which will be applied to the translated message
    /// using <see cref="string.Format(string,object[])"/>.
    /// </param>
    protected async ValueTask ShowGoldenMessageAsync(LocalizedString message, params object?[] args)
    {
        if (string.IsNullOrEmpty(message.Value))
        {
            return;
        }

        await this.ForEachPlayerAsync(player => player.InvokeViewPlugInAsync<IShowMessagePlugIn>(p =>
                message.GetTranslation(player.Culture) is { Length: > 0 } translation
                    ? p.ShowMessageAsync(string.Format(translation, args), MessageType.GoldenCenter)
                    : ValueTask.CompletedTask)
            .AsTask()).ConfigureAwait(false);
    }

    /// <summary>
    /// Shows a golden center-screen message to all players in the mini game.
    /// </summary>
    /// <param name="messageKey">
    /// The key to a localized message template to be shown.
    /// The template will be translated using each player's culture before formatting.
    /// </param>
    /// <param name="args">
    /// Optional format arguments which will be applied to the translated message
    /// using <see cref="string.Format(string,object[])"/>.
    /// </param>
    protected async ValueTask ShowGoldenMessageAsync(string messageKey, params object?[] args)
    {
        await this.ForEachPlayerAsync(player => player.ShowLocalizedGoldenMessageAsync(messageKey, args).AsTask())
            .ConfigureAwait(false);
    }

    private async ValueTask GiveItemRewardAsync(Player player, MiniGameReward reward, bool drop = false)
    {
        if (reward.ItemReward is null)
        {
            this.Logger.LogWarning("{context}: Item reward is not set in {reward}", this, reward.GetId());
            return;
        }

        for (int i = 0; i < reward.RewardAmount; i++)
        {
            if (reward.ItemReward.Chance < 1
                && reward.ItemReward.Chance != 0 // If we don't add a chance (legacy), we assume that it's 1.
                && !Rand.NextRandomBool(reward.ItemReward.Chance))
            {
                this.Logger.LogDebug(
                    "{context}: No item has been generated by reward {reward} for player {player}"
                + " due to missed chance ({reward.ItemReward.Chance}).",
                this, reward.GetId(), player, reward.ItemReward.Chance);
                continue;
            }

            var item = this._gameContext.DropGenerator.GenerateItemDrop(reward.ItemReward);
            if (item is null)
            {
                this.Logger.LogDebug("{context}: No item has been generated by reward {reward} for player {player}.",
                    this, reward.GetId(), player);
                return;
            }

            var shouldDrop = drop || !(player.Inventory is not null && await player.Inventory.AddItemAsync(item)
                .ConfigureAwait(false));
            if (shouldDrop)
            {
                this.Logger.LogDebug(
                    "{context}: Reward {item} for {player} has been dropped by players coordinates {position}.", this,
                    item, player, player.Position);
                var droppedItem = new DroppedItem(item, player.RandomPosition, this.Map, player, player.GetAsEnumerable(
                    ));
                await this.Map.AddAsync(droppedItem).ConfigureAwait(false);
            }
        }
    }

    private bool DoesRewardApply(Player player, int playerRank, MiniGameReward reward)
    {
        if (reward.Rank is not null && reward.Rank != playerRank)
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.Alive) && (!player.IsAlive
            || player.CurrentMap != this.Map))
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.Dead) && (player.IsAlive
            && player.CurrentMap == this.Map))
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.WinnerExists) && this.Winner is null)
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.WinnerNotExists) && this.Winner is not null)
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.Winner) && this.Winner != player)
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.Loser)
            && (this.Winner == player || (player.Party == this.Winner?.Party && player.Party is not null)))
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.WinningParty)
            && (this.Winner?.Party is null || this.Winner.Party != player.Party))
        {
            return false;
        }

        if (reward.RequiredSuccess.HasFlag(MiniGameSuccessFlags.WinnerOrInWinningParty)
            && (this.Winner?.Party is null || this.Winner.Party != player.Party)
            && this.Winner != player)
        {
            return false;
        }

        if (reward.RequiredKill is { } requiredKill
            && (!this._rewardRelatedKills.TryGetValue(requiredKill, out var killed)
                || !killed))
        {
            return false;
        }

        return true;
    }
}

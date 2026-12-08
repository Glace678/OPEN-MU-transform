// <copyright file="LetterSendAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Messenger;

using MUnique.OpenMU.GameLogic.Views;
using MUnique.OpenMU.GameLogic.Views.Messenger;
using MUnique.OpenMU.Interfaces;
using MUnique.OpenMU.Persistence;

/// <summary>
/// Action to send a letter to another player.
/// </summary>
public class LetterSendAction
{
    /// <summary>
    /// Sends the letter.
    /// </summary>
    /// <param name="player">The player.</param>
    /// <param name="receiver">The receiver.</param>
    /// <param name="message">The message.</param>
    /// <param name="title">The title.</param>
    /// <param name="rotation">The rotation.</param>
    /// <param name="animation">The animation.</param>
    /// <param name="letterId">The client side letter id.</param>
    public async ValueTask SendLetterAsync(
        Player player,
        string receiver,
        string message,
        string title,
        byte rotation,
        byte animation,
        uint letterId)
    {
        var executed = await player.TryRunPersistenceExclusiveAsync(
            () => this.SendLetterCoreAsync(player, receiver, message, title, rotation, animation, letterId))
            .ConfigureAwait(false);
        if (!executed)
        {
            player.Logger.LogWarning("Rejected nested out-of-order letter send for {Player}.", player);
            await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                p => p.LetterSendResultAsync(LetterSendSuccess.TryAgain, letterId)).ConfigureAwait(false);
        }
    }

    private async ValueTask SendLetterCoreAsync(
        Player player,
        string receiver,
        string message,
        string title,
        byte rotation,
        byte animation,
        uint letterId)
    {
        using var loggerScope = player.Logger.BeginScope(this.GetType());
        var sendPrice = player.GameContext.Configuration.LetterSendPrice;
        if (player.Money < sendPrice)
        {
            await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoneyToSendLetter))
                .ConfigureAwait(false);
            await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                p => p.LetterSendResultAsync(LetterSendSuccess.NotEnoughMoney, letterId)).ConfigureAwait(false);
            return;
        }

        if (player.SelectedCharacter is null)
        {
            await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                p => p.LetterSendResultAsync(LetterSendSuccess.TryAgain, letterId)).ConfigureAwait(false);
            return;
        }

        LetterHeader? letter;
        var feeCharged = false;
        var letterCommitted = false;
        try
        {
            if (sendPrice > 0)
            {
                if (!player.TryRemoveMoney((int)sendPrice))
                {
                    await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.NotEnoughMoneyToSendLetter))
                        .ConfigureAwait(false);
                    await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                        p => p.LetterSendResultAsync(LetterSendSuccess.NotEnoughMoney, letterId))
                        .ConfigureAwait(false);
                    return;
                }

                feeCharged = true;
            }

            using (var context = player.GameContext.PersistenceContextProvider.CreateNewPlayerContext(
                player.GameContext.Configuration))
            {
                letter = this.CreateLetter(context, player, receiver, message, title, rotation, animation);
                if (!await context.CanSaveLetterAsync(letter).ConfigureAwait(false))
                {
                    if (feeCharged)
                    {
                        player.TryAddMoney((int)sendPrice);
                        feeCharged = false;
                    }

                    await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                        p => p.LetterSendResultAsync(LetterSendSuccess.ReceiverNotExists, letterId))
                        .ConfigureAwait(false);
                    return;
                }

                if (!await context.SaveChangesAsync().ConfigureAwait(false))
                {
                    if (feeCharged)
                    {
                        player.TryAddMoney((int)sendPrice);
                        feeCharged = false;
                    }

                    await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                        p => p.LetterSendResultAsync(LetterSendSuccess.TryAgain, letterId)).ConfigureAwait(false);
                    await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.ErrorDuringSendingLetter))
                        .ConfigureAwait(false);
                    return;
                }

                letterCommitted = true;
            }

            if (feeCharged)
            {
                player.IsEconomyPersistencePending = true;
            }

            await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                p => p.LetterSendResultAsync(LetterSendSuccess.Success, letterId)).ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            player.Logger.LogError(ex, "Unexpected error when trying to send a letter");
            if (!letterCommitted)
            {
                if (feeCharged)
                {
                    player.TryAddMoney((int)sendPrice);
                }

                await player.InvokeViewPlugInAsync<ILetterSendResultPlugIn>(
                    p => p.LetterSendResultAsync(LetterSendSuccess.TryAgain, letterId)).ConfigureAwait(false);
                await player.ShowLocalizedBlueMessageAsync(nameof(PlayerMessage.ErrorDuringSendingLetter))
                    .ConfigureAwait(false);
            }

            return;
        }

        // Forward to the recipient only AFTER releasing the sender's persistence scope so an in-process
        // recipient delivery (which enters the recipient's persistence scope) never inverts lock order.
        if ((player.GameContext as IGameServerContext)?.FriendServer is { } friendServer)
        {
            var committedLetter = letter;
            await PlayerPersistence.RunAfterReleaseAsync(() => friendServer.ForwardLetterAsync(committedLetter))
                .ConfigureAwait(false);
        }
    }

    private LetterHeader CreateLetter(
        IContext context,
        Player player,
        string receiver,
        string message,
        string title,
        byte rotation,
        byte animation)
    {
        var letterHeader = context.CreateNew<LetterHeader>();
        letterHeader.LetterDate = DateTime.UtcNow;
        letterHeader.SenderName = player.SelectedCharacter!.Name;
        letterHeader.ReceiverName = receiver;
        letterHeader.Subject = title;

        var letterBody = context.CreateNew<LetterBody>();
        letterBody.Header = letterHeader;
        letterBody.Message = message;
        letterBody.SenderAppearance = context.CreateNew<AppearanceData>();
        letterBody.SenderAppearance.CharacterClass = player.AppearanceData.CharacterClass;
        player.AppearanceData.EquippedItems
            .Select(i => i.MakePersistent(context, player.GameContext.Configuration))
            .ForEach(letterBody.SenderAppearance.EquippedItems.Add);
        letterBody.Rotation = rotation;
        letterBody.Animation = animation;
        return letterHeader;
    }
}

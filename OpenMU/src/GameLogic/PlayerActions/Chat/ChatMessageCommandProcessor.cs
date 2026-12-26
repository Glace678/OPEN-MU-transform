// <copyright file="ChatMessageCommandProcessor.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.Chat;

using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;

/// <summary>
/// A chat message processor which handles chat commands.
/// </summary>
public class ChatMessageCommandProcessor : IChatMessageProcessor
{
    /// <inheritdoc />
    public async ValueTask ProcessMessageAsync(Player sender, (string Message, string PlayerName) content)
    {
        var commandKey = content.Message.Split(' ').First();
        var commandHandler = sender.GameContext.PlugInManager.GetStrategy<IChatCommandPlugIn>(commandKey);
        if (commandHandler is null)
        {
            return;
        }

        if (sender.SelectedCharacter!.CharacterStatus is CharacterStatus.Banned
            || sender.SelectedCharacter.CharacterStatus < commandHandler.MinCharacterStatusRequirement)
        {
            sender.Logger.LogWarning($"{sender.Name} is trying to execute {commandKey} command without meeting the requirements");
            return;
        }

        if (sender.Account?.ChatBanUntil is { } chatBanUntil && chatBanUntil > DateTime.UtcNow)
        {
            // A chat ban blocks the command channel as well, not only normal chat messages.
            sender.Logger.LogWarning($"{sender.Name} is trying to execute {commandKey} command while being chat banned.");
            return;
        }

        if (commandHandler is ICoordinatesCommandParticipants)
        {
            await commandHandler.HandleCommandAsync(sender, content.Message).ConfigureAwait(false);
            return;
        }

        await RunSerializedCommandAsync(sender, commandHandler, content.Message).ConfigureAwait(false);
    }

    private static async ValueTask RunSerializedCommandAsync(
        Player sender, IChatCommandPlugIn commandHandler, string message)
    {
        while (true)
        {
            var expected = sender.TradingPartner;
            async ValueTask<bool> DispatchIfCurrentAsync()
            {
                if (!ReferenceEquals(sender.TradingPartner, expected))
                {
                    return false;
                }

                await commandHandler.HandleCommandAsync(sender, message).ConfigureAwait(false);
                return true;
            }

            var handled = expected is Player partner
                ? await sender.RunWithParticipantAsync(partner, DispatchIfCurrentAsync).ConfigureAwait(false)
                : await sender.RunPersistenceExclusiveAsync(DispatchIfCurrentAsync).ConfigureAwait(false);
            if (handled)
            {
                return;
            }
        }
    }
}
// <copyright file="GuildDisconnectChatCommandPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;

using System.Runtime.InteropServices;
using MUnique.OpenMU.GameLogic.PlugIns.ChatCommands.Arguments;
using MUnique.OpenMU.PlugIns;

/// <summary>
/// A chat command plugin which handles gm disconnect commands.
/// </summary>
[Guid("F23262E6-0D7C-4B9C-8CD5-7E44AF4EE469")]
[PlugIn]
[Display(
    Name = nameof(PlugInResources.GuildDisconnectChatCommandPlugIn_Name),
    Description = nameof(PlugInResources.GuildDisconnectChatCommandPlugIn_Description),
    ResourceType = typeof(PlugInResources))]
[ChatCommandHelp(Command, typeof(GuildDisconnectChatCommandArgs), CharacterStatus.GameMaster)]
public class GuildDisconnectChatCommandPlugIn : ChatCommandPlugInBase<GuildDisconnectChatCommandArgs>
{
    private const string Command = "/guilddisconnect";

    /// <inheritdoc />
    public override string Key => Command;

    /// <inheritdoc/>
    public override CharacterStatus MinCharacterStatusRequirement => CharacterStatus.GameMaster;

    /// <inheritdoc />
    protected override async ValueTask DoHandleCommandAsync(
        Player gameMaster,
        GuildDisconnectChatCommandArgs arguments)
    {
        var guildId = await this.GetGuildIdByNameAsync(gameMaster, arguments.GuildName!).ConfigureAwait(false);
        if (guildId is null || gameMaster.GameContext is not IGameServerContext gameServerContext)
        {
            return;
        }

        await PlayerPersistence.RunAfterReleaseAsync(async () =>
        {
            await gameServerContext.ForEachGuildPlayerAsync(guildId.Value, async guildPlayer =>
            {
                var disconnectedPlayerName = guildPlayer.Name;
                await guildPlayer.DisconnectAsync().ConfigureAwait(false);
                if (!disconnectedPlayerName.Equals(gameMaster.Name, StringComparison.Ordinal))
                {
                    await gameMaster.ShowLocalizedBlueMessageAsync(
                        nameof(PlayerMessage.GuildDisconnectResult),
                        this.Key,
                        disconnectedPlayerName).ConfigureAwait(false);
                }
            }).ConfigureAwait(false);
        }).ConfigureAwait(false);
    }
}

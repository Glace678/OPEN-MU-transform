// <copyright file="ICoordinatesCommandParticipants.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlugIns.ChatCommands;

/// <summary>
/// Marks a chat command plugin that coordinates participant persistence scopes itself,
/// bypassing sender persistence lock wrapping in <see cref="PlayerActions.Chat.ChatMessageCommandProcessor"/>.
/// </summary>
public interface ICoordinatesCommandParticipants
{
}

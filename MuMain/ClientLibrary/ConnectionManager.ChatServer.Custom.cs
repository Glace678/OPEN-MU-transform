// <copyright file="ConnectionManager.ChatServer.Custom.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ChatServer;
using MUnique.OpenMU.Network.Xor;

/// <summary>
/// Extension methods to start writing messages of this namespace on a <see cref="IConnection"/>.
/// </summary>
public partial class ConnectionManager
{
    private const int TokenOffset = 6;
    private const int MessageOffset = 5;

    private static readonly Xor3Encryptor TokenEncryptor = new(TokenOffset);
    private static readonly Xor3Encryptor MessageEncryptor = new(MessageOffset);

    /// <summary>
    /// Sends a <see cref="Authenticate" /> to this connection.
    /// </summary>
    /// <param name="handle">The handle of the connection.</param>
    /// <param name="roomId">The room id.</param>
    /// <param name="token">The token to authenticate the client.</param>
    /// <remarks>
    /// The client authenticates after connecting.
    /// The server admits the client to the requested room only if the token matches.
    /// </remarks>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_SendAuthenticateExt")]
    public static void SendAuthenticateExt(int handle, ushort @roomId, uint token)
    {
        if (!Connections.TryGetValue(handle, out var connection))
        {
            return;
        }

        try
        {
            connection.CreateAndSend(
                (roomId: @roomId, token),
                static (pipeWriter, state) =>
                {
                    var length = AuthenticateRef.Length;
                    var packet = new AuthenticateRef(pipeWriter.GetSpan(length)[..length]);
                    packet.RoomId = state.roomId;

                    var tokenString = state.token.ToString();

                    // Token is fixed-width; clear pooled tail before the variable-length decimal
                    // write so a short token cannot leak stale buffer bytes (XOR-encrypted and sent).
                    packet.Token.Clear();
                    Encoding.UTF8.GetBytes(tokenString, packet.Token);
                    TokenEncryptor.Encrypt(packet);

                    return length;
                });
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to send authenticate request: {ex.Message}");
        }
    }

    /// <summary>
    /// Sends a <see cref="ChatMessage" /> to this connection.
    /// </summary>
    /// <param name="handle">The handle of the connection.</param>
    /// <param name="senderIndex">The sender index.</param>
    /// <param name="message">The message. It's "encrypted" with the 3-byte XOR key (FC CF AB).</param>
    /// <remarks>
    /// The server forwards messages from other clients in the same room.
    /// Causes reaction on client side: The client will show the message.
    /// </remarks>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_SendChatMessageExt")]
    public static void SendChatMessageExt(int handle, byte @senderIndex, IntPtr @message)
    {
        if (!Connections.TryGetValue(handle, out var connection))
        {
            return;
        }

        try
        {
            connection.CreateAndSend(
                (senderIndex: @senderIndex, message: @message),
                static (pipeWriter, state) =>
                {
                    var messageString = NativeInterop.PtrToWideString(state.message) ?? string.Empty;
                    var messageLength = Encoding.UTF8.GetByteCount(messageString);

                    const int MaximumChatMessageBytes = 250;
                    if (messageLength is <= 0 or > MaximumChatMessageBytes)
                    {
                        throw new ArgumentOutOfRangeException(
                            nameof(message),
                            $"The chat message must contain 1 to {MaximumChatMessageBytes} UTF-8 bytes.");
                    }

                    var length = ChatMessageRef.GetRequiredSize(messageLength);
                    var packet = new ChatMessageRef(pipeWriter.GetSpan(length)[..length]);
                    packet.SenderIndex = state.senderIndex;
                    packet.MessageLength = (byte)messageLength;
                    Encoding.UTF8.GetBytes(messageString, packet.Message);
                    MessageEncryptor.Encrypt(packet);

                    return length;
                });
        }
        catch (Exception ex)
        {
            Debug.WriteLine($"Failed to send chat message: {ex.Message}");
        }
    }
}

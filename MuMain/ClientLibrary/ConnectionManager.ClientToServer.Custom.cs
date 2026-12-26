// <copyright file="ConnectionManager.ClientToServer.Custom.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.Client.Library;

using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using MUnique.OpenMU.Network;
using MUnique.OpenMU.Network.Packets.ClientToServer;
using MUnique.OpenMU.Network.Xor;

/// <summary>
/// Extension methods to start writing messages of this namespace on a <see cref="IConnection"/>.
/// </summary>
public unsafe partial class ConnectionManager
{
    private const int MaximumChatMessageBytes = byte.MaxValue - 14;

    private static readonly Xor3Encryptor Xor3Encryptor = new(0);

    /// <summary>
    /// Sends a <see cref="LoginLongPassword" /> to this connection.
    /// </summary>
    /// <param name="handle">The handle of the connection.</param>
    /// <param name="username">The user name, "encrypted" with Xor3.</param>
    /// <param name="password">The password, "encrypted" with Xor3.</param>
    /// <param name="tickCount">The tick count.</param>
    /// <param name="clientVersion">The client version.</param>
    /// <param name="clientSerial">The client serial.</param>
    /// <remarks>
    /// Is sent by the client when: The player tries to log into the game.
    /// Causes reaction on server side: The server is authenticating the sent login name and password. If it's correct, the state of the player is proceeding to be logged in.
    /// </remarks>
    [UnmanagedCallersOnly(EntryPoint = "ConnectionManager_SendLogin")]
    public static void SendLogin(int handle, IntPtr username, IntPtr password, uint @tickCount, byte* @clientVersion, byte* @clientSerial)
    {
        if (!Connections.TryGetValue(handle, out var connection))
        {
            return;
        }

        try
        {
            var usernameStr = NativeInterop.PtrToWideString(@username);
            var passwordStr = NativeInterop.PtrToWideString(@password);

            if (usernameStr is null)
            {
                throw new ArgumentNullException(nameof(username));
            }

            if (passwordStr is null)
            {
                throw new ArgumentNullException(nameof(password));
            }

            // PLAT-4: the wire fields hold 10/20 UTF-8 bytes (not wchar counts),
            // so a CJK/accented name or anything longer cannot be sent. The old
            // code let GetBytes throw inside the CreateAndSend lambda and the
            // empty catch swallowed it, so clicking Login did nothing at all.
            // Validate up front (same pattern as SendChatMessageExt) and report.
            const int MaximumUsernameBytes = 10;
            const int MaximumPasswordBytes = 20;

            ValidateLoginField(usernameStr, nameof(username), MaximumUsernameBytes);
            ValidateLoginField(passwordStr, nameof(password), MaximumPasswordBytes);

            connection.CreateAndSend(
                (
                    usernameStr,
                    passwordStr,
                    tickCount: @tickCount,
                    clientVersion: (nint)@clientVersion,
                    clientSerial: (nint)@clientSerial),
                static (pipeWriter, state) =>
                {
                    // PLAT-4 / credential hygiene: zero the fixed stack buffers before
                    // filling them. GetBytes writes exactly the UTF-8 bytes for the string
                    // and leaves the tail untouched; without Clear() the tail would carry
                    // stale stack bytes into the encrypted login packet.
                    Span<byte> usernameBytes = stackalloc byte[MaximumUsernameBytes];
                    Span<byte> passwordBytes = stackalloc byte[MaximumPasswordBytes];
                    usernameBytes.Clear();
                    passwordBytes.Clear();
                    Encoding.UTF8.GetBytes(state.usernameStr, usernameBytes);
                    Encoding.UTF8.GetBytes(state.passwordStr, passwordBytes);
                    Xor3Encryptor.Encrypt(usernameBytes);
                    Xor3Encryptor.Encrypt(passwordBytes);

                    var length = LoginLongPasswordRef.Length;
                    var packet = new LoginLongPasswordRef(pipeWriter.GetSpan(length)[..length]);
                    usernameBytes.CopyTo(packet.Username);
                    passwordBytes.CopyTo(packet.Password);
                    packet.TickCount = state.tickCount;

                    // clientVersion / clientSerial are raw native byte pointers. Guard the
                    // null pointer and the length: building a Span from a null pointer or a
                    // shorter-than-declared field would otherwise throw (and get swallowed).
                    if (state.clientVersion == 0 || state.clientSerial == 0)
                    {
                        throw new ArgumentNullException("clientVersion/clientSerial must not be null.");
                    }

                    packet.ClientVersion.Clear();
                    new Span<byte>((byte*)state.clientVersion, packet.ClientVersion.Length)
                        .CopyTo(packet.ClientVersion);
                    packet.ClientSerial.Clear();
                    new Span<byte>((byte*)state.clientSerial, packet.ClientSerial.Length)
                        .CopyTo(packet.ClientSerial);

                    return length;
                });
        }
        catch (Exception ex)
        {
            // PLAT-4: at minimum record why the login packet never went out.
            Debug.WriteLine($"Failed to send login request: {ex.Message}");
        }

        // The argument name doubles as the field label, so the exception message
        // wording is identical for both callers.
        static void ValidateLoginField(string value, string argumentName, int maximumBytes)
        {
            var byteCount = Encoding.UTF8.GetByteCount(value);
            if (byteCount <= 0 || byteCount > maximumBytes)
            {
                throw new ArgumentOutOfRangeException(
                    argumentName,
                    $"The login {argumentName} must contain 1 to {maximumBytes} UTF-8 bytes.");
            }
        }
    }

    /// <summary>
    /// Cuts a chat message at a complete UTF-16 character boundary so the encoded packet stays
    /// within what a single C1 packet can carry. The input box limits wide characters, but a
    /// multi-byte character consumes several bytes of the wire budget.
    /// </summary>
    private static string LimitChatMessage(string message)
    {
        if (string.IsNullOrEmpty(message))
        {
            return string.Empty;
        }

        var builder = new StringBuilder(message.Length);
        var usedBytes = 0;
        for (var i = 0; i < message.Length; i++)
        {
            var isSurrogatePair = char.IsHighSurrogate(message[i])
                && i + 1 < message.Length
                && char.IsLowSurrogate(message[i + 1]);
            var codePoint = isSurrogatePair ? message.Substring(i, 2) : message[i].ToString();
            var byteCount = Encoding.UTF8.GetByteCount(codePoint);
            if (usedBytes + byteCount > MaximumChatMessageBytes)
            {
                break;
            }

            builder.Append(codePoint);
            usedBytes += byteCount;
            if (isSurrogatePair)
            {
                i++;
            }
        }

        return builder.ToString();
    }
}

// <copyright file="OfflineSessionLease.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Offline;

/// <summary>
/// Identifies a specific generation of an <see cref="OfflinePlayer"/> session bound to a normalized account key.
/// </summary>
/// <param name="NormalizedAccountKey">The normalized account key.</param>
/// <param name="Generation">The strictly monotonic session generation token.</param>
/// <param name="Player">The offline player instance owning this lease.</param>
internal sealed record OfflineSessionLease(string NormalizedAccountKey, long Generation, OfflinePlayer Player)
{
    /// <summary>
    /// Normalizes an account login name so concurrent operations with different casing or outer whitespace
    /// serialize through the exact same per-account transition gate.
    /// </summary>
    /// <param name="loginName">The raw account login name.</param>
    /// <returns>The canonical normalized account key.</returns>
    public static string NormalizeAccountKey(string loginName)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(loginName);
        return loginName.Trim().ToUpperInvariant();
    }
}

/// <summary>
/// Represents an exclusive, non-reentrant execution scope held on a per-account transition gate.
/// </summary>
internal interface IAccountTransitionScope
{
    /// <summary>
    /// Gets the normalized account key protected by this scope.
    /// </summary>
    string NormalizedAccountKey { get; }

    /// <summary>
    /// Gets the currently active and fully initialized offline player for this account, if any.
    /// </summary>
    OfflinePlayer? ActivePlayer { get; }

    /// <summary>
    /// Stops, persists, removes, and disposes the active offline session inside the currently held account gate.
    /// </summary>
    /// <returns><c>true</c> if an active session existed and was stopped; otherwise <c>false</c>.</returns>
    ValueTask<bool> StopActiveAsync();
}

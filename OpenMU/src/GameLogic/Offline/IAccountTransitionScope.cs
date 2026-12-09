// <copyright file="IAccountTransitionScope.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Offline;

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

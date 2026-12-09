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
internal sealed record OfflineSessionLease(string NormalizedAccountKey, long Generation, OfflinePlayer Player);

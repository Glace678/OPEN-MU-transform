// <copyright file="IObjectMovedPlugIn.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// A newly visible teleport already has a scope row; legacy observers retain their original callback.
namespace MUnique.OpenMU.GameLogic.Views.World;

/// <summary>
/// Interface of a view whose implementation informs about moved objects.
/// </summary>
public interface IObjectMovedPlugIn : IViewPlugIn
{
    /// <summary>
    /// An object moved on the map.
    /// </summary>
    /// <param name="movedObject">The moved object.</param>
    /// <param name="moveType">Type of the move.</param>
    ValueTask ObjectMovedAsync(ILocateable movedObject, MoveType moveType);

    /// <summary>Delivers presentation after an enter row has already shown this teleport.</summary>
    ValueTask EnteredByTeleportAsync(ILocateable movedObject) => this.ObjectMovedAsync(movedObject, MoveType.Teleport);
}

// <copyright file="CloseStoreAction.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.PlayerActions.PlayerStore;

using MUnique.OpenMU.GameLogic.Views.PlayerShop;

/// <summary>
/// Action to close the own player store.
/// </summary>
public class CloseStoreAction
{
    /// <summary>
    /// Closes the store of the player.
    /// </summary>
    /// <param name="player">The player.</param>
    public async ValueTask CloseStoreAsync(Player player)
    {
        if (player.ShopStorage is null)
        {
            return;
        }

        var executed = await player.TryRunPersistenceExclusiveAsync(
            () => CloseStoreCoreAsync(player)).ConfigureAwait(false);
        if (!executed)
        {
            PlayerPersistence.DeferAfterRelease(() => this.CloseStoreAsync(player));
        }
    }

    private static async ValueTask CloseStoreCoreAsync(Player player)
    {
        if (player.ShopStorage is not { } shopStorage)
        {
            return;
        }

        using (await shopStorage.StoreLock.LockAsync().ConfigureAwait(false))
        {
            shopStorage.StoreOpen = false;
        }

        await player.ForEachWorldObserverAsync<IPlayerShopClosedPlugIn>(
            plugin => plugin.PlayerShopClosedAsync(player),
            true).ConfigureAwait(false);
    }
}

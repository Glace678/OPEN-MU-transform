// <copyright file="BotNavigator.Services.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

// 分部导读
// 补给、商店、祝福和自动升级行程。
// 入口：TryShoppingAsync、TryBuffTripAsync。
// 协作：共享 BotNavigator.cs 持有的状态和依赖。
// UTC 检查管理商店和祝福冷却。

namespace MUnique.OpenMU.GameLogic.Bots;

using System.Collections.Concurrent;
using System.Diagnostics.CodeAnalysis;
using System.Threading;
using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.Attributes;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.Pathfinding;
using MUnique.OpenMU.Persistence;

internal sealed partial class BotNavigator
{
    /// <summary>
    /// Returns the time of the next supply check, spread around <see cref="ShoppingCooldown"/> so that bots
    /// which just shopped together don't queue up at the merchant together again.
    /// </summary>
    /// <param name="nowUtc">The current UTC timestamp.</param>
    /// <returns>The time of the next supply check.</returns>
    private static DateTime NextShoppingCheckUtc(DateTime nowUtc)
    {
        var spread = 1 + (((Rand.NextDouble() * 2) - 1) * ShoppingSpread);
        return nowUtc + (ShoppingCooldown * spread);
    }

    /// <summary>
    /// Returns the time of the next buff consideration, spread around <see cref="BuffCooldown"/> so that bots
    /// which just went to the buff NPC together don't line up there again.
    /// </summary>
    /// <param name="nowUtc">The current UTC timestamp.</param>
    /// <returns>The time of the next buff consideration.</returns>
    private static DateTime NextBuffCheckUtc(DateTime nowUtc)
    {
        var spread = 1 + (((Rand.NextDouble() * 2) - 1) * BuffSpread);
        return nowUtc + (BuffCooldown * spread);
    }

    /// <summary>
    /// Drives a shopping trip: when the backpack fills up or potions run low, the bot heads to a town
    /// merchant (warping to the map's safezone first when out in the field, like using a town portal),
    /// walks up to it and trades - selling junk loot and restocking potions with Zen.
    /// </summary>
    /// <returns>True, if the shopping trip consumed this tick.</returns>
    internal async ValueTask<bool> TryShoppingAsync(GameMap map, bool inSafezone, CancellationToken cancellationToken)
    {
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return false;
        }

        if (this._shoppingTarget is { } target)
        {
            return await this.TryAdvanceShoppingTripAsync(map, target, cancellationToken).ConfigureAwait(false);
        }

        if (this.UtcNow() < this._nextShoppingCheckUtc)
        {
            return false;
        }

        this._nextShoppingCheckUtc = this.UtcNow() + ShoppingCheckInterval;
        if (!BotShoppingHandler.NeedsShopping(this._player))
        {
            return false;
        }

        if (BotShoppingHandler.FindMerchantPosition(this._player, map) is not { } merchantPosition)
        {
            // No merchant lives on this map at all (the Dungeon has no town). Shopping here would
            // starve the bot's logistics for as long as it stays - no potion restock, no selling, a
            // slowly silting backpack. Like a player pulling a town scroll, it warps to its class
            // hometown and shops there; the better-map logic takes it back hunting afterward.
            if (this.TryGetHomeEscapeGate(out var homeGate, out var homeMap, out _))
            {
                this.ResetNavigationState(null);
                this.ResetWarpScanBackoff();
                this._lastWarpUtc = this.UtcNow();
                this._nextShoppingCheckUtc = this.UtcNow(); // start the trip on the new map right away
                this._player.Logger.LogDebug(
                    "Bot '{Name}' warps home to {Map} for a shopping trip - no merchant on its map.", this._player.Name,
                    homeMap.Name);
                await this._player.WarpToAsync(homeGate).ConfigureAwait(false);
                return true;
            }

            this._nextShoppingCheckUtc = NextShoppingCheckUtc(this.UtcNow());
            return false;
        }

        await this.TryWarpIntoTownAsync(map, inSafezone).ConfigureAwait(false);
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return true;
        }

        this._navigationMap = map;
        this._shoppingTarget = merchantPosition;
        this._player.IsOnShoppingTrip = true;
        this._player.Logger.LogDebug("Bot '{Name}' heads to the merchant for a shopping trip.", this._player.Name);
        return true;
    }

    private async ValueTask<bool> TryAdvanceShoppingTripAsync(
        GameMap map, Point target, CancellationToken cancellationToken)
    {
        if (!ReferenceEquals(this._player.CurrentMap, map) || !ReferenceEquals(this._navigationMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return false;
        }

        if (this._player.GetDistanceTo(target) > MerchantTalkRange)
        {
            if (!await this.TravelTowardAsync(map, target, cancellationToken).ConfigureAwait(false))
            {
                if (!ReferenceEquals(this._player.CurrentMap, map))
                {
                    this.ResetNavigationState(this._player.CurrentMap);
                    return true;
                }

                // No way to the merchant from here - give up this trip and don't retry every
                // check interval (an unreachable merchant stays unreachable for a while; a bot
                // retrying twice a minute wastes its hunting time on futile marches).
                this._player.Logger.LogDebug(
                    "Bot '{Name}' gives up its shopping trip: no route to the merchant at {Target}.",
                    this._player.Name, target);
                this._shoppingTarget = null;
                this._player.IsOnShoppingTrip = false;
                this._nextShoppingCheckUtc = NextShoppingCheckUtc(this.UtcNow());
            }

            return true;
        }

        // The trade itself runs in the MU Helper tick, not here: selling and buying mutate the
        // inventory and the Zen of a character whose combat tick may be running at this very moment
        // (the open NPC dialog only holds off the NEXT tick) - and both write through the same,
        // not-thread-safe persistence context. The same rule as for every other bot-initiated mutation,
        // see PendingBotActions. The jewels are spent right after the trade, in the same tick.
        this._player.PendingBotActions.Enqueue(() => this.TradeAndUpgradeAsync(map, target));

        var nowUtc = this.UtcNow();
        this._shoppingTarget = null;
        this._player.IsOnShoppingTrip = false;
        this._nextShoppingCheckUtc = NextShoppingCheckUtc(nowUtc);
        this._lastMoveUtc = nowUtc; // standing at the shop is not "stuck"
        return true;
    }

    /// <summary>
    /// The trade at the merchant, as it runs inside the MU Helper tick: sell the junk, restock the
    /// potions and - still standing safely at the shop with the dialog closed - spend a few of the
    /// looted jewels on the own gear, the player-like moment for it (see <see cref="BotJewelHandler"/>).
    /// </summary>
    internal async ValueTask TradeAndUpgradeAsync(GameMap map, Point merchantPosition)
    {
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            return;
        }

        if (await BotShoppingHandler.TryTradeAsync(this._player, map, merchantPosition).ConfigureAwait(false))
        {
            if (!ReferenceEquals(this._player.CurrentMap, map))
            {
                return;
            }

            await BotJewelHandler.TryUpgradeGearAsync(this._player).ConfigureAwait(false);
        }
    }

    /// <summary>
    /// Drives a buff trip: when the server has a dialog NPC offering a buff the bot qualifies for (the
    /// Elf Soldier grants fresh characters a defense and a damage buff, but exists only in Season Six
    /// data), the bot heads to it - warping to the map's safezone first when out in the field, like
    /// using a town portal - walks up to it and claims the buff like a real player would. Without data
    /// to configure the NPC the check simply never fires, so this is a no-op on earlier seasons.
    /// </summary>
    /// <param name="map">The current map.</param>
    /// <param name="inSafezone">Indicates whether the bot currently is in the safezone of the map.</param>
    /// <param name="cancellationToken">The token which aborts the travel wait on shutdown.</param>
    /// <returns>True, if the buff trip consumed this tick.</returns>
    internal async ValueTask<bool> TryBuffTripAsync(GameMap map, bool inSafezone, CancellationToken cancellationToken)
    {
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return false;
        }

        if (this._buffTarget is { } target)
        {
            return await this.TryAdvanceBuffTripAsync(map, target, cancellationToken).ConfigureAwait(false);
        }

        if (this.UtcNow() < this._nextBuffCheckUtc)
        {
            return false;
        }

        this._nextBuffCheckUtc = this.UtcNow() + BuffCheckInterval;
        if (BotBuffHandler.TryGetApplicableBuff(this._player) is null)
        {
            // No buff dialog NPC configured (data without an Elf Soldier) or the bot does not qualify
            // (already buffed, or outside the buff's level range): a no-op on such servers.
            return false;
        }

        if (BotBuffHandler.FindBuffNpcPosition(this._player, map) is not { } buffNpcPosition)
        {
            // No buff NPC lives on this map at all. Like a player pulling a town scroll, the bot warps
            // to its class hometown, where the buff is offered; the better-map logic takes it back
            // hunting afterward.
            if (this.TryGetHomeEscapeGate(out var homeGate, out var homeMap, out _))
            {
                this.ResetNavigationState(null);
                this.ResetWarpScanBackoff();
                this._lastWarpUtc = this.UtcNow();
                this._nextBuffCheckUtc = this.UtcNow(); // start the trip on the new map right away
                this._player.Logger.LogDebug("Bot '{Name}' warps home to {Map} for its buff - no buff NPC on its map.",
                    this._player.Name, homeMap.Name);
                await this._player.WarpToAsync(homeGate).ConfigureAwait(false);
                return true;
            }

            this._nextBuffCheckUtc = NextBuffCheckUtc(this.UtcNow());
            return false;
        }

        await this.TryWarpIntoTownAsync(map, inSafezone).ConfigureAwait(false);
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return true;
        }

        this._navigationMap = map;
        this._buffTarget = buffNpcPosition;
        this._player.IsOnBuffTrip = true;
        this._player.Logger.LogDebug("Bot '{Name}' heads to the buff NPC for its free buff.", this._player.Name);
        return true;
    }

    private async ValueTask<bool> TryAdvanceBuffTripAsync(
        GameMap map, Point target, CancellationToken cancellationToken)
    {
        if (!ReferenceEquals(this._player.CurrentMap, map) || !ReferenceEquals(this._navigationMap, map))
        {
            this.ResetNavigationState(this._player.CurrentMap);
            return false;
        }

        if (this._player.GetDistanceTo(target) > MerchantTalkRange)
        {
            if (!await this.TravelTowardAsync(map, target, cancellationToken).ConfigureAwait(false))
            {
                if (!ReferenceEquals(this._player.CurrentMap, map))
                {
                    this.ResetNavigationState(this._player.CurrentMap);
                    return true;
                }

                // No way to the buff NPC from here - give up this trip and don't retry every
                // check interval: an unreachable NPC stays unreachable for a while, and a bot
                // retrying twice a minute wastes its hunting time on futile marches.
                this._player.Logger.LogDebug(
                    "Bot '{Name}' gives up its buff trip: no route to the buff NPC at {Target}.", this._player.Name,
                    target);
                this._buffTarget = null;
                this._player.IsOnBuffTrip = false;
                this._nextBuffCheckUtc = NextBuffCheckUtc(this.UtcNow());
            }

            return true;
        }

        // The dialog itself runs in the MU Helper tick, not here: it pauses the combat AI on the
        // next tick and applies the effect to the character, a player-state mutation which must run
        // where all other bot mutations run (see PendingBotActions).
        this._player.PendingBotActions.Enqueue(() => this.ClaimBuffAsync(map, target));

        var nowUtc = this.UtcNow();
        this._buffTarget = null;
        this._player.IsOnBuffTrip = false;
        this._nextBuffCheckUtc = NextBuffCheckUtc(nowUtc);
        this._lastMoveUtc = nowUtc; // standing at the buff NPC is not "stuck"
        return true;
    }

    /// <summary>
    /// Claims the buff at the buff NPC, as it runs inside the MU Helper tick: open the dialog, request
    /// the buff, close the dialog - the player-like visit, see <see cref="BotBuffHandler.TryRequestBuffAsync"/>.
    /// </summary>
    /// <param name="map">The current map.</param>
    /// <param name="buffNpcPosition">The position of the buff NPC.</param>
    internal async ValueTask ClaimBuffAsync(GameMap map, Point buffNpcPosition)
    {
        if (!ReferenceEquals(this._player.CurrentMap, map))
        {
            return;
        }

        await BotBuffHandler.TryRequestBuffAsync(this._player, map, buffNpcPosition).ConfigureAwait(false);
    }

    /// <summary>
    /// Ensures the bot keeps a stack of healing and a stack of mana potions in its inventory. Creates the
    /// stacks the first time (covering bots generated before they were granted) and refills them once they
    /// run low, so the bot never goes without a way to heal or to keep casting.
    /// </summary>
    private async ValueTask EnsurePotionsAsync()
    {
        await this.EnsurePotionStackAsync(HealPotionNumber).ConfigureAwait(false);
        await this.EnsurePotionStackAsync(ManaPotionNumber).ConfigureAwait(false);
        await this.EnsureAmmunitionAsync().ConfigureAwait(false);
    }

    /// <summary>
    /// Keeps an archer's ammunition topped up. With the starter bow the offline attack path does not
    /// consume arrows, but an upgraded bow can carry an ammunition consumption rate - without this the
    /// bot would eventually shoot its quiver empty and its bow skills would stop working.
    /// </summary>
    private async ValueTask EnsureAmmunitionAsync()
    {
        if (this._player.Inventory is not { } inventory)
        {
            return;
        }

        if (inventory.EquippedAmmunitionItem is { } ammo)
        {
            if (ammo.Durability < HealPotionRefillBelow && ammo.Definition is { } ammoDefinition)
            {
                ammo.Durability = Math.Max((byte)1, ammoDefinition.Durability);
            }

            return;
        }

        // Ammo ran out completely (an empty stack gets destroyed): if a bow is equipped, put a fresh
        // stack of arrows into the other hand.
        var bow = inventory.EquippedItems.FirstOrDefault(i =>
            i.Definition is { Group: 4, IsAmmunition: false });
        if (bow is null)
        {
            return;
        }

        var arrows = this._player.GameContext.Configuration.Items
            .FirstOrDefault(d => d.Group == 4 && d.Number == 15);
        if (arrows is null)
        {
            return;
        }

        var item = this._player.PersistenceContext.CreateNew<Item>();
        item.Definition = arrows;
        item.Durability = Math.Max((byte)1, arrows.Durability);
        var targetSlot = bow.ItemSlot == InventoryConstants.RightHandSlot
            ? InventoryConstants.LeftHandSlot
            : InventoryConstants.RightHandSlot;
        if (!await inventory.AddItemAsync(targetSlot, item).ConfigureAwait(false))
        {
            await this._player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false);
        }
    }

    private async ValueTask EnsurePotionStackAsync(int potionNumber)
    {
        if (this._player.Inventory is not { } inventory
            || this._player.GameContext.Configuration.Items
                .FirstOrDefault(d => d.Group == HealPotionGroup && d.Number == potionNumber) is not { } definition)
        {
            return;
        }

        var potions = inventory.Items
            .Where(i => i.Definition?.Group == HealPotionGroup && i.Definition.Number == potionNumber)
            .ToList();
        var charges = potions.Sum(p => (int)p.Durability);
        if (charges >= HealPotionRefillBelow)
        {
            return;
        }

        // Only ever up to the emergency amount, never a full stack: a Large Healing Potion holds 255
        // charges, four times what a bot stocks at a merchant, so handing out whole stacks here made the
        // fallback the bot's normal potion supply and the shopping trip never had a reason to restock.
        var stackSize = Math.Min(Math.Max((byte)1, definition.Durability), (byte)EmergencyPotionCharges);
        foreach (var potion in potions.Where(p => p.Durability < stackSize))
        {
            charges += (int)(stackSize - potion.Durability);
            potion.Durability = stackSize;
            if (charges >= EmergencyPotionCharges)
            {
                return;
            }
        }

        while (charges < EmergencyPotionCharges)
        {
            var item = this._player.PersistenceContext.CreateNew<Item>();
            item.Definition = definition;
            item.Durability = stackSize;
            if (!await inventory.AddItemAsync(item).ConfigureAwait(false))
            {
                // Backpack full - drop the throw-away item again; what is stocked has to do.
                await this._player.PersistenceContext.DeleteAsync(item).ConfigureAwait(false);
                return;
            }

            charges += stackSize;
        }
    }

    private async ValueTask TryWarpIntoTownAsync(GameMap map, bool inSafezone)
    {
        // Town NPCs are easier to reach after warping to the safezone.
        if (inSafezone)
        {
            return;
        }

        var townGate = map.Definition.ExitGates.Where(gate => gate.IsSpawnGate).SelectRandom();
        if (townGate is null)
        {
            return;
        }

        this.ResetNavigationState(map);
        await this._player.WarpToAsync(townGate).ConfigureAwait(false);
    }
}

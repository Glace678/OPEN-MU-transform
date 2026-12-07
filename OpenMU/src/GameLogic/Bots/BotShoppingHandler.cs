// <copyright file="BotShoppingHandler.cs" company="MUnique">
// Licensed under the MIT License. See LICENSE file in the project root for full license information.
// </copyright>

namespace MUnique.OpenMU.GameLogic.Bots;

using MUnique.OpenMU.DataModel.Entities;
using MUnique.OpenMU.GameLogic.CastleSiege;
using MUnique.OpenMU.GameLogic.NPC;
using MUnique.OpenMU.GameLogic.Offline;
using MUnique.OpenMU.GameLogic.PlayerActions;
using MUnique.OpenMU.GameLogic.PlayerActions.Items;
using MUnique.OpenMU.Pathfinding;

/// <summary>
/// Lets a bot trade with town merchants like a real player: when the backpack silts up or the potions
/// run low, the bot visits a merchant, sells its junk loot for Zen, repairs its gear and buys refills
/// with it - closing the economic loop (materializing supplies out of thin air stays only as an
/// emergency fallback, see the low threshold in <see cref="BotNavigator"/>). The trade uses the regular
/// player actions (<see cref="TalkNpcAction"/>, <see cref="SellItemToNpcAction"/>,
/// <see cref="BuyNpcItemAction"/>, <see cref="ItemRepairAction"/>), and while the dialog is open the
/// player state pauses the combat AI - the bot visibly "shops".
/// </summary>
internal static partial class BotShoppingHandler
{
    /// <summary>Start a shopping trip when fewer free backpack slots than this remain.</summary>
    private const int FreeSlotPressure = 20;

    /// <summary>Go restocking once a potion kind holds less than this share of the target stock.</summary>
    private const int PotionLowThresholdPercent = 66;

    /// <summary>Maximum purchases per potion kind per trip - a safety bound, the stock target is the real limit.</summary>
    private const int MaxPurchasesPerKind = 20;

    /// <summary>Maximum jewels bought per trip: a player buys one now and then, not a hoard at once.</summary>
    private const int MaxJewelPurchasesPerTrip = 3;

    /// <summary>Zen the bot keeps in reserve - it stops buying rather than spend its last coin.</summary>
    private const int MinZenReserve = 10000;

    /// <summary>
    /// Zen below which a trip for potions alone is pointless - the cheapest healing item a stock
    /// merchant sells still costs more than this, so the bot would walk there and buy nothing.
    /// </summary>
    private const int MinPotionMoney = 1000;

    /// <summary>
    /// Zen a bot keeps back before it spends anything on jewels. Jewels are a luxury next to potions and
    /// repairs, which keep the bot alive and fighting, so it only buys them out of real surplus.
    /// </summary>
    private const int JewelPurchaseReserve = 10_000_000;

    private static readonly TalkNpcAction TalkAction = new();
    private static readonly SellItemToNpcAction SellAction = new();
    private static readonly BuyNpcItemAction BuyAction = new();
    private static readonly ItemRepairAction RepairAction = new();
    private static readonly CloseNpcDialogAction CloseAction = new();
    private static readonly ItemPriceCalculator PriceCalculator = new();
    private static readonly CastleSiegeTaxProvider TaxProvider = new();

    /// <summary>
    /// Determines whether the bot should go shopping: the backpack is filling up with sellable junk,
    /// or a potion stack is running low (and there is Zen to restock with).
    /// </summary>
    /// <param name="player">The bot player.</param>
    public static bool NeedsShopping(OfflinePlayer player)
    {
        if (player.Inventory is not { } inventory)
        {
            return false;
        }

        if (IsUnderSlotPressure(inventory) && GetSellableJunk(player, inventory).Count > 0)
        {
            return true;
        }

        // A potion trip needs something to pay with: Zen, or loot to turn into Zen once it is there.
        // A broke bot buys nothing, so the trigger still stands when it gets back - and it sets off
        // again, and again, and never hunts, which is the only way it could have earned the money.
        // The emergency refill (see BotNavigator) keeps it alive meanwhile, at a stock deliberately
        // below this target - which is exactly what made the loop permanent rather than occasional.
        if (GetLowPotionKinds(player).Any()
            && (player.Money >= MinPotionMoney || GetSellableJunk(player, inventory).Count > 0))
        {
            return true;
        }

        // Both remaining triggers exist because a merchant trip is the ONLY moment a bot can turn its
        // loot into anything: selling and jewel spending both happen there. A filling backpack alone is
        // not enough of a trigger - it is exactly what the rest of this class stops happening, so a
        // tidy bot would sit on a hoard it can neither sell nor spend, forever.
        return BotJewelHandler.HasSurplus(player)
               || BotJewelHandler.HasPendingUpgrade(player);
    }

    /// <summary>
    /// Finds the position of a merchant NPC on the map, preferring the one which sells what the bot
    /// needs right now. The search runs over the map's LIVE objects, not the spawn configuration:
    /// wandering merchants exist in the configuration but are only spawned now and then (their spawn
    /// trigger is not automatic) - a bot walking to a configured but unspawned merchant would wait at an
    /// empty spot and give up its trip, forever.
    /// </summary>
    /// <param name="player">The bot player, whose current needs rank the merchants.</param>
    /// <param name="map">The game map.</param>
    public static Point? FindMerchantPosition(OfflinePlayer player, GameMap map)
    {
        // Snapshot live merchants instead of searching the configured (and possibly unspawned) set.
        var candidates = map.GetNpcsInRange(new Point(128, 128), 256);
        var requiresPotions = GetLowPotionKinds(player).Any();
        var hasPotionVendor = false;
        var bestScore = int.MinValue;
        Point? best = null;
        for (var index = 0; index < candidates.Count; index++)
        {
            var candidate = candidates[index];
            if (candidate.Definition is not { ObjectKind: NpcObjectKind.PassiveNpc, MerchantStore.Items.Count: > 0 })
            {
                continue;
            }

            var store = candidate.Definition.MerchantStore!;
            hasPotionVendor |= requiresPotions && !hasPotionVendor && SellsPotions(store);
            var score = ScoreMerchant(player, store);
            if (best is null || score > bestScore)
            {
                best = candidate.Position;
                bestScore = score;
            }
        }

        return requiresPotions && !hasPotionVendor ? null : best;
    }

    /// <summary>
    /// Performs the actual trade with the merchant standing near the given position: opens the dialog,
    /// sells the junk loot, repairs the gear, buys refills and closes the dialog again.
    /// </summary>
    /// <param name="player">The bot player.</param>
    /// <param name="map">The game map.</param>
    /// <param name="merchantPosition">The position of the merchant.</param>
    /// <returns>True, if a merchant was found and the trade ran; false if no merchant is there.</returns>
    public static async ValueTask<bool> TryTradeAsync(OfflinePlayer player, GameMap map, Point merchantPosition)
    {
        var merchant = map.GetNpcsInRange(merchantPosition, 4)
            .FirstOrDefault(n => n.Definition is { ObjectKind: NpcObjectKind.PassiveNpc, MerchantStore.Items.Count: > 0 });
        if (merchant is null || player.Inventory is not { } inventory)
        {
            // Kept as a diagnostic: this exact case (a configured but unspawned merchant) hid the
            // wandering-merchant bug for a long time. At Debug it stays out of the default log but
            // surfaces the moment bot logging is turned up.
            player.Logger.LogDebug("Bot '{Name}' found no merchant near {Position} and gives up the trip.", player.Name, merchantPosition);
            return false;
        }

        await TalkAction.TalkToNpcAsync(player, merchant).ConfigureAwait(false);
        if (player.OpenedNpc is null)
        {
            player.Logger.LogDebug("Bot '{Name}' could not open the dialog of '{Merchant}'.", player.Name, merchant.Definition.Designation);
            return false;
        }

        try
        {
            // Repairing first is not cosmetic: it is the one purchase the bot always makes, and for a
            // bot sitting at the money limit the Zen it spends is the only headroom its sales will
            // have. Selling first meant every sale was refused and the junk was destroyed instead,
            // while the repair a moment later freed enough room to have sold a good part of it.
            var repaired = await RepairGearAsync(player).ConfigureAwait(false);
            var (sold, unsold) = await SellJunkAsync(player, inventory).ConfigureAwait(false);

            var store = player.OpenedNpc.Definition.MerchantStore;
            var boughtPotions = store is null ? 0 : await BuyPotionsAsync(player, store).ConfigureAwait(false);
            var boughtJewels = store is null ? 0 : await BuyJewelsAsync(player, store).ConfigureAwait(false);

            // Only now, with every purchase of this visit paid for, is it settled how much room the
            // money limit really leaves: each Zen spent above buys back the chance to sell one more
            // piece instead of destroying it.
            var (soldLate, discarded) = await ClearUnsoldAsync(player, inventory, unsold).ConfigureAwait(false);
            sold += soldLate;

            // Logged even for a 0/0 visit: at Debug this is the bot's per-trip audit trail, telling
            // "went and had nothing to do" apart from a silently failed trip. Every counter reports
            // what REALLY happened - a sale which the money limit refused is not a sale.
            player.Logger.LogDebug(
                "Bot '{Name}' traded with '{Merchant}': sold {Sold} item(s), discarded {Discarded}, repaired {Repaired}, bought {Potions} potion stack(s) and {Jewels} jewel(s), {Money} zen left.",
                player.Name,
                merchant.Definition.Designation,
                sold,
                discarded,
                repaired,
                boughtPotions,
                boughtJewels,
                player.Money);
        }
        finally
        {
            await CloseAction.CloseNpcDialogAsync(player).ConfigureAwait(false);
        }

        return true;
    }

    /// <summary>
    /// Collects the backpack items the bot has no use for. Not its potions, not the jewels within its
    /// working stock, and not a piece it would put on - but everything else goes, treasures included.
    /// Unlike a player, a bot cannot trade an excellent piece away, so hoarding one only silts up the
    /// backpack until the loot pickup stops entirely.
    /// </summary>
    private static List<Item> GetSellableJunk(OfflinePlayer player, IStorage inventory)
    {
        var stockLimit = BotJewelHandler.GetStockLimit(player);
        var keptJewels = new Dictionary<ItemIdentifier, int>();
        var junk = new List<Item>();

        foreach (var item in inventory.Items)
        {
            if (item.ItemSlot < InventoryConstants.EquippableSlotsCount
                || item.Definition is not { } definition
                || definition.IsAmmunition)
            {
                continue; // equipped, or an archer's arrows - selling those would disarm the bow.
            }

            var identifier = new ItemIdentifier(definition.Number, definition.Group);
            if (HealingHandler.HealthPotionPriority.Contains(identifier)
                || HealingHandler.ManaPotionPriority.Contains(identifier))
            {
                continue; // the survival kit the offline AI drinks from.
            }

            if (BotJewelHandler.UsableJewels.Contains(identifier))
            {
                // Keep the working stock and sell the surplus, counting per kind while walking the
                // backpack: asking "is the stock full?" for each jewel on its own would answer yes for
                // every one of fifteen Souls at a limit of ten, and the bot would end up with none.
                var kept = keptJewels.GetValueOrDefault(identifier);
                if (kept < stockLimit)
                {
                    keptJewels[identifier] = kept + 1;
                    continue;
                }

                junk.Add(item);
                continue;
            }

            // Whatever the bot would wear stays: selling a piece it picked up as an upgrade one tick
            // before it puts it on is pure loss.
            if (!BotEquipmentHandler.IsUpgradeFor(player, item))
            {
                junk.Add(item);
            }
        }

        return junk;
    }

    /// <summary>
    /// Sells the junk, most valuable piece first, so that a bot which is close to the money limit still
    /// captures as much of its loot as fits. What the limit refuses is handed back to the caller: it is
    /// offered once more after the purchases of this visit have freed some room.
    /// </summary>
    private static async ValueTask<(int Sold, List<Item> Unsold)> SellJunkAsync(OfflinePlayer player, IStorage inventory)
    {
        var junk = GetSellableJunk(player, inventory)
            .Select(i => (Item: i, Price: PriceCalculator.CalculateNpcSalePrice(i, player.GameContext.Configuration)))
            .OrderByDescending(x => x.Price)
            .ToList();

        var sold = 0;
        var unsold = new List<Item>();
        foreach (var (item, _) in junk)
        {
            if (await SellAction.SellItemAsync(player, item.ItemSlot).ConfigureAwait(false))
            {
                sold++;
            }
            else
            {
                unsold.Add(item);
            }
        }

        return (sold, unsold);
    }

    /// <summary>
    /// Deals with what the money limit refused earlier. The purchases in between have spent Zen, so a
    /// second attempt sells whatever now fits. Only what is still refused is destroyed - there is no
    /// other way out of the backpack for it (a bot cannot trade, and dropping upgraded or excellent gear
    /// is something no player can do either), and a wedged bot is worse.
    /// Gear is only destroyed under slot pressure: a full wallet alone is no reason to burn loot, and it
    /// may well be sellable again next visit. Jewel surplus is not given that benefit of the doubt - a
    /// kind the bot cannot use at all, or the part above its stock limit, has no use to it whatsoever,
    /// and waiting for slot pressure just parks it in the backpack for hours.
    /// </summary>
    private static async ValueTask<(int Sold, int Discarded)> ClearUnsoldAsync(OfflinePlayer player, IStorage inventory, List<Item> unsold)
    {
        if (unsold.Count == 0)
        {
            return (0, 0);
        }

        var maximumMoney = player.GameContext.Configuration.MaximumInventoryMoney;
        var underPressure = IsUnderSlotPressure(inventory);
        var sold = 0;
        var discarded = 0;
        foreach (var item in unsold)
        {
            if (await SellAction.SellItemAsync(player, item.ItemSlot).ConfigureAwait(false))
            {
                sold++;
                continue;
            }

            // A refusal due to the money limit is the only case where destroying is an acceptable
            // way out. Items which a merchant refuses because they are bound or not sellable at all
            // (quest items, for example) must never be destroyed, no matter how full the backpack is.
            if (!IsSellableToMerchant(item))
            {
                continue;
            }

            if (underPressure || IsDeadWeight(item))
            {
                await player.DestroyInventoryItemAsync(item).ConfigureAwait(false);
                discarded++;
            }
        }

        if (discarded > 0)
        {
            player.Logger.LogDebug(
                "Bot '{Name}' destroyed {Count} item(s) it could not sell: its money is at the maximum of {Maximum}.",
                player.Name,
                discarded,
                maximumMoney);
        }

        return (sold, discarded);
    }

    /// <summary>
    /// Determines whether a merchant would accept the item in principle. It mirrors the checks of
    /// <see cref="SellItemToNpcAction"/>; only such items may ever be destroyed after a failed sale,
    /// because for them the only remaining reason of the refusal is the money limit.
    /// </summary>
    private static bool IsSellableToMerchant(Item item)
    {
        return item.Definition is { IsSellableToNpc: true, IsBoundToCharacter: false };
    }

    /// <summary>
    /// Ranks a merchant by what the bot needs right now: the one which sells its potions wins while they
    /// run low, otherwise a jewel seller is worth the walk. Without this a bot with a full potion stock
    /// still always walked to the potion girl, past the merchant which had what it actually wanted.
    /// </summary>
    private static int ScoreMerchant(OfflinePlayer player, ItemStorage store)
    {
        var needsPotions = GetLowPotionKinds(player).Any();
        var sellsPotions = SellsPotions(store);
        var sellsJewels = BotJewelHandler.UsableJewels
            .Any(identifier => store.Items.Any(i => Matches(i, identifier)));

        var score = 0;
        if (sellsPotions)
        {
            score += needsPotions ? 2 : 1;
        }

        if (sellsJewels)
        {
            score += needsPotions ? 1 : 2;
        }

        return score;
    }

    /// <summary>
    /// A jewel which reached the junk list: either a kind the bot can never spend, or the part of a
    /// usable kind above its stock limit. Unlike a piece of gear it has no second life - the bot cannot
    /// wear it, craft with it or trade it - so when the money limit refuses the sale there is nothing
    /// left to wait for.
    /// </summary>
    private static bool IsDeadWeight(Item item)
    {
        if (item.Definition is not { } definition)
        {
            return false;
        }

        var identifier = new ItemIdentifier(definition.Number, definition.Group);
        return BotJewelHandler.UsableJewels.Contains(identifier)
               || BotJewelHandler.UnusableJewels.Contains(identifier);
    }

    private static bool SellsPotions(ItemStorage store)
        => HealingHandler.HealthPotionPriority.Concat(HealingHandler.ManaPotionPriority)
            .Any(identifier => store.Items.Any(i => Matches(i, identifier)));

    private static bool Matches(Item item, ItemIdentifier identifier)
        => item.Definition is { } definition && identifier == new ItemIdentifier(definition.Number, definition.Group);

    private static bool IsUnderSlotPressure(IStorage inventory)
        => inventory.FreeSlots.Count() < FreeSlotPressure;
}

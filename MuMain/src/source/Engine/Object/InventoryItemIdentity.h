// Purpose: share one predicate for Divine Archangel weapon item IDs.
// Callers: item eligibility rules and inventory display.
// Inputs are inventory item IDs, not render model IDs.
// Invariant: accept the same five server item IDs on each call path.
// IDs come from the item catalog, with no unit conversion.

#pragma once

#include "Core/Globals/_enum.h"

inline bool IsDivineArchangelWeaponItem(int itemType)
{
    return itemType == ITEM_DIVINE_SWORD_OF_ARCHANGEL || itemType == ITEM_DIVINE_CB_OF_ARCHANGEL ||
           itemType == ITEM_DIVINE_STAFF_OF_ARCHANGEL || itemType == ITEM_DIVINE_STICK_OF_ARCHANGEL ||
           itemType == ITEM_DIVINE_SCEPTER_OF_ARCHANGEL;
}

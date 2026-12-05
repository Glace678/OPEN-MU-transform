// Purpose: classify and validate inventory operations using legacy item IDs and flags.
// Entry points: IsTradeBan, IsStoreBan, IsDropBan, IsSellingBan and IsRepairBan.
// Dependencies: inventory item data, catalog attributes and existing feature macros.
// Invariant: preserve flag combinations, server item IDs and early exclusion rules.
// Item types are catalog IDs; only GetItemDisplayName formats a UI string.

#include "stdafx.h"
#include "Engine/Object/InventoryItemIdentity.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "I18N/All.h"
#include "UI/NewUI/NewUISystem.h"

extern int BuyCost;

bool IsPartChargeItem(ITEM* pItem)
{
    if ((pItem->Type >= ITEM_HELPER + 46 && pItem->Type <= ITEM_HELPER + 48) || (pItem->Type == ITEM_POTION + 54) ||
        (pItem->Type >= ITEM_POTION + 58 && pItem->Type <= ITEM_POTION + 62) ||
        (pItem->Type >= ITEM_POTION + 145 && pItem->Type <= ITEM_POTION + 150) ||
        (pItem->Type >= ITEM_HELPER + 125 && pItem->Type <= ITEM_HELPER + 127) || pItem->Type == ITEM_POTION + 53 ||
        (pItem->Type >= ITEM_HELPER + 43 && pItem->Type <= ITEM_HELPER + 45) ||
        (pItem->Type >= ITEM_POTION + 70 && pItem->Type <= ITEM_POTION + 71) ||
        (pItem->Type >= ITEM_POTION + 72 && pItem->Type <= ITEM_POTION + 77) || (pItem->Type == ITEM_HELPER + 59) ||
        (pItem->Type >= ITEM_HELPER + 54 && pItem->Type <= ITEM_HELPER + 58) ||
        (pItem->Type >= ITEM_POTION + 78 && pItem->Type <= ITEM_POTION + 82) || (pItem->Type == ITEM_HELPER + 60) ||
        (pItem->Type == ITEM_HELPER + 61) || (pItem->Type == ITEM_POTION + 91) ||
        (pItem->Type >= ITEM_POTION + 92 && pItem->Type <= ITEM_POTION + 93) || (pItem->Type == ITEM_POTION + 95) ||
        (pItem->Type == ITEM_POTION + 94) || (pItem->Type >= ITEM_HELPER + 62 && pItem->Type <= ITEM_HELPER + 63) ||
        (pItem->Type >= ITEM_POTION + 97 && pItem->Type <= ITEM_POTION + 98) || (pItem->Type == ITEM_POTION + 96) ||
        (pItem->Type == ITEM_DEMON || pItem->Type == ITEM_SPIRIT_OF_GUARDIAN) || (pItem->Type == ITEM_HELPER + 69) ||
        (pItem->Type == ITEM_HELPER + 70) || pItem->Type == ITEM_HELPER + 81 || pItem->Type == ITEM_HELPER + 82 ||
        pItem->Type == ITEM_HELPER + 93 || pItem->Type == ITEM_HELPER + 94 || pItem->Type == ITEM_HELPER + 107 ||
        pItem->Type == ITEM_HELPER + 104 || pItem->Type == ITEM_HELPER + 105 || pItem->Type == ITEM_HELPER + 103 ||
        pItem->Type == ITEM_POTION + 133 || pItem->Type == ITEM_HELPER + 109 || pItem->Type == ITEM_HELPER + 110 ||
        pItem->Type == ITEM_HELPER + 111 || pItem->Type == ITEM_HELPER + 112 || pItem->Type == ITEM_HELPER + 113 ||
        pItem->Type == ITEM_HELPER + 114 || pItem->Type == ITEM_HELPER + 115 || pItem->Type == ITEM_POTION + 112 ||
        pItem->Type == ITEM_POTION + 113 || pItem->Type == ITEM_POTION + 120 || pItem->Type == ITEM_POTION + 123 ||
        pItem->Type == ITEM_POTION + 124 || pItem->Type == ITEM_POTION + 134 || pItem->Type == ITEM_POTION + 135 ||
        pItem->Type == ITEM_POTION + 136 || pItem->Type == ITEM_POTION + 137 || pItem->Type == ITEM_POTION + 138 ||
        pItem->Type == ITEM_POTION + 139 || pItem->Type == ITEM_WING + 130 || pItem->Type == ITEM_WING + 131 ||
        pItem->Type == ITEM_WING + 132 || pItem->Type == ITEM_WING + 133 || pItem->Type == ITEM_WING + 134 ||
        pItem->Type == ITEM_WING + 135 || pItem->Type == ITEM_HELPER + 116 || pItem->Type == ITEM_PET_UNICORN ||
        pItem->Type == ITEM_HELPER + 124 || pItem->Type == ITEM_POTION + 114 || pItem->Type == ITEM_POTION + 115 ||
        pItem->Type == ITEM_POTION + 116 || pItem->Type == ITEM_POTION + 117 || pItem->Type == ITEM_POTION + 118 ||
        pItem->Type == ITEM_POTION + 119 || pItem->Type == ITEM_POTION + 126 || pItem->Type == ITEM_POTION + 127 ||
        pItem->Type == ITEM_POTION + 128 || pItem->Type == ITEM_POTION + 129 || pItem->Type == ITEM_POTION + 130 ||
        pItem->Type == ITEM_POTION + 131 || pItem->Type == ITEM_POTION + 132 || pItem->Type == ITEM_HELPER + 121 ||
        pItem->Type == ITEM_POTION + 140)
    {
        return true;
    }

    return false;
}

bool IsHighValueItem(ITEM* pItem)
{
    int iLevel = pItem->Level;

    if (pItem->Type == ITEM_HORN_OF_DINORANT || pItem->Type == ITEM_JEWEL_OF_BLESS ||
        pItem->Type == ITEM_JEWEL_OF_SOUL || pItem->Type == ITEM_JEWEL_OF_LIFE ||
        pItem->Type == ITEM_JEWEL_OF_CREATION || pItem->Type == ITEM_JEWEL_OF_CHAOS ||
        pItem->Type == ITEM_JEWEL_OF_GUARDIAN || pItem->Type == ITEM_PACKED_JEWEL_OF_BLESS ||
        pItem->Type == ITEM_PACKED_JEWEL_OF_SOUL ||
        (pItem->Type >= ITEM_WING && pItem->Type <= ITEM_WINGS_OF_DARKNESS) || pItem->Type == ITEM_DARK_HORSE_ITEM ||
        pItem->Type == ITEM_DARK_RAVEN_ITEM || pItem->Type == ITEM_CAPE_OF_LORD ||
        (pItem->Type >= ITEM_WING_OF_STORM && pItem->Type <= ITEM_WING_OF_DIMENSION) ||
        pItem->AncientDiscriminator > 0 || IsDivineArchangelWeaponItem(pItem->Type) ||
        pItem->Type == ITEM_LOCHS_FEATHER || pItem->Type == ITEM_FRUITS || pItem->Type == ITEM_WEAPON_OF_ARCHANGEL ||
        pItem->Type == ITEM_SPIRIT || (pItem->Type >= ITEM_GEMSTONE && pItem->Type <= ITEM_HIGHER_REFINE_STONE) ||
        (iLevel > 6 && pItem->Type < ITEM_WING) || pItem->ExcellentFlags > 0 ||
        (pItem->Type >= ITEM_CLAW_OF_BEAST && pItem->Type <= ITEM_HORN_OF_FENRIR) ||
        pItem->Type == ITEM_FLAME_OF_CONDOR || pItem->Type == ITEM_FEATHER_OF_CONDOR ||
        pItem->Type == ITEM_POTION + 121 || pItem->Type == ITEM_POTION + 122 || pItem->Type == ITEM_WING + 130 ||
        pItem->Type == ITEM_WING + 131 || pItem->Type == ITEM_WING + 132 || pItem->Type == ITEM_WING + 133 ||
        pItem->Type == ITEM_WING + 134 || pItem->Type == ITEM_WING + 135 || pItem->Type == ITEM_PET_PANDA ||
        pItem->Type == ITEM_PANDA_TRANSFORMATION_RING || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING ||
        pItem->Type == ITEM_PET_SKELETON || pItem->Type == ITEM_DEMON || pItem->Type == ITEM_SPIRIT_OF_GUARDIAN ||
        pItem->Type == ITEM_HELPER + 109 || pItem->Type == ITEM_HELPER + 110 || pItem->Type == ITEM_HELPER + 111 ||
        pItem->Type == ITEM_HELPER + 112 || pItem->Type == ITEM_HELPER + 113 || pItem->Type == ITEM_HELPER + 114 ||
        pItem->Type == ITEM_HELPER + 115 || pItem->Type == ITEM_POTION + 112 || pItem->Type == ITEM_POTION + 113 ||
        (pItem->Type == ITEM_WIZARDS_RING && iLevel == 0)
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (g_pMyInventory->IsInvenItem(pItem->Type) && pItem->Durability == 255)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (pItem->Type >= ITEM_CAPE_OF_FIGHTER && pItem->Type <= ITEM_CAPE_OF_OVERRULE)
#ifdef KJH_FIX_SELL_LUCKYITEM
        || (Check_ItemAction(pItem, eITEM_SELL) && pItem->Durability > 0)
#endif  // KJH_FIX_SELL_LUCKYITEM
        || (COMGEM::isCompiledGem(pItem)))
    {
        if (true == pItem->bPeriodItem && false == pItem->bExpiredPeriod)
        {
            return false;
        }
        else if (pItem->Type == ITEM_PET_PANDA || pItem->Type == ITEM_PANDA_TRANSFORMATION_RING ||
                 pItem->Type == ITEM_DEMON || pItem->Type == ITEM_SPIRIT_OF_GUARDIAN ||
                 pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING || pItem->Type == ITEM_PET_SKELETON)
        {
            if (true == pItem->bPeriodItem && true == pItem->bExpiredPeriod)
            {
                return true;
            }
            else
                return false;
        }
        return true;
    }

    return false;
}

bool IsPersonalShopBan(ITEM* pItem)
{
    if (pItem == NULL)
    {
        return false;
    }

#if defined(KJH_FIX_PERSONALSHOP_BAN_CASHITEM) || defined(KJH_ADD_PERIOD_ITEM_SYSTEM)
    if (pItem->bPeriodItem)
    {
        return true;
    }
#endif  // KJH_FIX_PERSONALSHOP_BAN_CASHITEM

    if (!pItem->bPeriodItem && (pItem->Type == ITEM_DEMON || pItem->Type == ITEM_SPIRIT_OF_GUARDIAN ||
                                pItem->Type == ITEM_PET_PANDA || pItem->Type == ITEM_PANDA_TRANSFORMATION_RING ||
                                pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING || pItem->Type == ITEM_PET_SKELETON
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
                                || (g_pMyInventory != nullptr && g_pMyInventory->IsInvenItem(pItem->Type) &&
                                    pItem->Durability == 255)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
                                || (pItem->Type == ITEM_WIZARDS_RING && pItem->Level == 0)))
    {
        return false;
    }

    if (pItem->Type == ITEM_MOONSTONE_PENDANT
        || pItem->Type == ITEM_ELITE_TRANSFER_SKELETON_RING
        || (pItem->Type == ITEM_POTION + 21 && pItem->Level != 3)
        || (pItem->Type >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && pItem->Type <= ITEM_SOUL_SHARD_OF_WIZARD)
        || pItem->Type == ITEM_WEAPON_OF_ARCHANGEL
        || (pItem->Type == ITEM_BOX_OF_LUCK && pItem->Level == 13)
        || (pItem->Type >= ITEM_HELPER + 43 && pItem->Type <= ITEM_HELPER + 45)
        || (pItem->Type == ITEM_WIZARDS_RING && pItem->Level != 0)
        || pItem->Type == ITEM_FLAME_OF_DEATH_BEAM_KNIGHT
        || pItem->Type == ITEM_HORN_OF_HELL_MAINE
        || pItem->Type == ITEM_FEATHER_OF_DARK_PHOENIX
        || pItem->Type == ITEM_EYE_OF_ABYSSAL
        || IsPartChargeItem(pItem)
        || pItem->Type == ITEM_HELPER + 97
        || pItem->Type == ITEM_HELPER + 98
        || pItem->Type == ITEM_POTION + 91
        || pItem->Type == ITEM_HELPER + 99
        || pItem->Type == ITEM_PET_PANDA
        || pItem->Type == ITEM_PANDA_TRANSFORMATION_RING
        || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING
        || pItem->Type == ITEM_PET_SKELETON
        || (pItem->Type == ITEM_POTION + 96)
        || pItem->Type == ITEM_HELPER + 109
        || pItem->Type == ITEM_HELPER + 110
        || pItem->Type == ITEM_HELPER + 111
        || pItem->Type == ITEM_HELPER + 112
        || pItem->Type == ITEM_HELPER + 113
        || pItem->Type == ITEM_HELPER + 114
        || pItem->Type == ITEM_HELPER + 115
#ifdef LDK_MOD_INGAMESHOP_WIZARD_RING_PERSONALSHOPBAN
        || (pItem->Type == ITEM_WIZARDS_RING && (pItem->Level == 0))
#endif  //LDK_MOD_INGAMESHOP_WIZARD_RING_PERSONALSHOPBAN
#ifdef ASG_ADD_TIME_LIMIT_QUEST_ITEM
        || (pItem->Type >= ITEM_POTION + 151 && pItem->Type <= ITEM_POTION + 156)
#endif  // ASG_ADD_TIME_LIMIT_QUEST_ITEM
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (g_pMyInventory != nullptr && g_pMyInventory->IsInvenItem(pItem->Type))
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        )
    {
        return true;
    }
    if (Check_ItemAction(pItem, eITEM_PERSONALSHOP))	return true;

    return false;
}

bool IsTradeBan(ITEM* pItem)
{
    if (pItem->Type == ITEM_MOONSTONE_PENDANT || pItem->Type == ITEM_ELITE_TRANSFER_SKELETON_RING ||
        (pItem->Type == ITEM_POTION + 21 && pItem->Level != 3) ||
        (pItem->Type >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && pItem->Type <= ITEM_SOUL_SHARD_OF_WIZARD) ||
        pItem->Type == ITEM_WEAPON_OF_ARCHANGEL || (pItem->Type == ITEM_BOX_OF_LUCK && pItem->Level == 13) ||
        (pItem->Type >= ITEM_HELPER + 43 && pItem->Type <= ITEM_HELPER + 45) ||
        (pItem->Type == ITEM_WIZARDS_RING && pItem->Level != 0) || pItem->Type == ITEM_POTION + 64 ||
        pItem->Type == ITEM_FLAME_OF_DEATH_BEAM_KNIGHT || pItem->Type == ITEM_HORN_OF_HELL_MAINE ||
        pItem->Type == ITEM_FEATHER_OF_DARK_PHOENIX || pItem->Type == ITEM_EYE_OF_ABYSSAL || IsPartChargeItem(pItem) ||
        pItem->Type == ITEM_HELPER + 97 || pItem->Type == ITEM_HELPER + 98 || pItem->Type == ITEM_POTION + 91 ||
        pItem->Type == ITEM_HELPER + 99 || pItem->Type == ITEM_PET_PANDA ||
        pItem->Type == ITEM_PANDA_TRANSFORMATION_RING || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING ||
        pItem->Type == ITEM_PET_SKELETON
#ifdef ASG_ADD_TIME_LIMIT_QUEST_ITEM
        || (pItem->Type >= ITEM_POTION + 151 && pItem->Type <= ITEM_POTION + 156)
#endif  // ASG_ADD_TIME_LIMIT_QUEST_ITEM
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || g_pMyInventory->IsInvenItem(pItem->Type)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    )
    {
        return true;
    }

    if (pItem->Type == ITEM_GM_GIFT)
    {
        if (g_isCharacterBuff((&Hero->Object), eBuff_GMEffect) || (Hero->CtlCode == CTLCODE_20OPERATOR) ||
            (Hero->CtlCode == CTLCODE_08OPERATOR))
            return false;
        else
            return true;
    }
    if (Check_ItemAction(pItem, eITEM_TRADE))
        return true;

    return false;
}

bool IsStoreBan(ITEM* pItem)
{
    if ((pItem->Type >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && pItem->Type <= ITEM_SOUL_SHARD_OF_WIZARD) ||
        (pItem->Type == ITEM_POTION + 21 && pItem->Level != 3) || pItem->Type == ITEM_WEAPON_OF_ARCHANGEL ||
        (pItem->Type == ITEM_BOX_OF_LUCK && pItem->Level == 13) ||
        (pItem->Type >= ITEM_HELPER + 43 && pItem->Type <= ITEM_HELPER + 45) || pItem->Type == ITEM_HELPER + 93 ||
        pItem->Type == ITEM_HELPER + 94 || (pItem->Type == ITEM_WIZARDS_RING && pItem->Level != 0) ||
        pItem->Type == ITEM_FLAME_OF_DEATH_BEAM_KNIGHT || pItem->Type == ITEM_HORN_OF_HELL_MAINE ||
        pItem->Type == ITEM_FEATHER_OF_DARK_PHOENIX || pItem->Type == ITEM_EYE_OF_ABYSSAL ||
        (pItem->Type == ITEM_HELPER + 70 && pItem->Durability == 1)
#ifdef ASG_ADD_TIME_LIMIT_QUEST_ITEM
        || (pItem->Type >= ITEM_POTION + 151 && pItem->Type <= ITEM_POTION + 156)
#endif  // ASG_ADD_TIME_LIMIT_QUEST_ITEM
#ifdef KJH_ADD_PERIOD_ITEM_SYSTEM
        || (pItem->bPeriodItem == true)
#endif  // KJH_ADD_PERIOD_ITEM_SYSTEM
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (g_pMyInventory->IsInvenItem(pItem->Type) && pItem->Durability == 254)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    )
    {
        return true;
    }

    if (Check_ItemAction(pItem, eITEM_STORE))
        return true;

    return false;
}

sItemAct Set_ItemActOption(int _nIndex, int _nOption)
{
    sItemAct sItem = {};
    // eITEM_PERSONALSHOP = 개인상점, eITEM_STORE = 창고, eITEM_TRADE = 거래, eITEM_DROP = 버리기, eITEM_SELL = 판매, eITEM_REPAIR = 수리
    constexpr int nItemOption[2][eITEM_END] = {
        {0, 1, 1, 0, 0, 0},
        {0, 0, 0, 0, 1, 0},
    };

    sItem.s_nItemIndex = _nIndex;
    if (_nOption < 0 || _nOption >= static_cast<int>(std::size(nItemOption)))
    {
        return sItem;
    }

    for (int i = 0; i < eITEM_END; i++)
    {
        sItem.s_bType[i] = (nItemOption[_nOption][i] != 0);
    }
    return sItem;
}

bool Check_ItemAction(ITEM* _pItem, ITEMSETOPTION _eAction, bool _bType)
{
    std::vector<sItemAct>           sItem;
    std::vector<sItemAct>::iterator li;
    int                             i = 0;

    // Restricted ITEM_HELPER special items starting at local index 135.
    for (i = 0; i < RESTRICTED_SPECIAL_MISC_COUNT; i++)
    {
        sItem.push_back(
            Set_ItemActOption(ITEM_HELPER + RESTRICTED_SPECIAL_MISC_START_INDEX + i, ITEM_ACTION_BLOCK_STORAGE_TRADE));
    }
    // Restricted ITEM_POTION special jewels starting at local index 160.
    for (i = 0; i < RESTRICTED_SPECIAL_JEWEL_COUNT; i++)
    {
        sItem.push_back(
            Set_ItemActOption(ITEM_POTION + RESTRICTED_SPECIAL_JEWEL_START_INDEX + i, ITEM_ACTION_BLOCK_STORAGE_TRADE));
    }
    for (i = 0; i < LUCKY_SET_ARMOR_COUNT; i++)
    {
        sItem.push_back(Set_ItemActOption(ITEM_ARMOR + LUCKY_SET_ARMOR_START_INDEX + i, ITEM_ACTION_BLOCK_SELL_ONLY));
        sItem.push_back(Set_ItemActOption(ITEM_HELM + LUCKY_SET_ARMOR_START_INDEX + i, ITEM_ACTION_BLOCK_SELL_ONLY));
        sItem.push_back(Set_ItemActOption(ITEM_BOOTS + LUCKY_SET_ARMOR_START_INDEX + i, ITEM_ACTION_BLOCK_SELL_ONLY));
        sItem.push_back(Set_ItemActOption(ITEM_GLOVES + LUCKY_SET_ARMOR_START_INDEX + i, ITEM_ACTION_BLOCK_SELL_ONLY));
        sItem.push_back(Set_ItemActOption(ITEM_PANTS + LUCKY_SET_ARMOR_START_INDEX + i, ITEM_ACTION_BLOCK_SELL_ONLY));
    }

    for (li = sItem.begin(); li != sItem.end(); li++)
    {
        if (li->s_nItemIndex == _pItem->Type)
        {
            _bType = (li->s_bType[_eAction]) ^ (!_bType);
            return _bType;
        }
    }

    // 등록되지 않은 아이템은 무시.
    return false;
}

bool Check_LuckyItem(int _nIndex, int _nType)
{
    int nItemTabIndex = (_nIndex + _nType) % MAX_ITEM_INDEX;

    if (_nIndex < ITEM_HELM || _nIndex > ITEM_WING)
        return false;
    if (nItemTabIndex >= LUCKY_SET_ARMOR_START_INDEX &&
        nItemTabIndex < LUCKY_SET_ARMOR_START_INDEX + LUCKY_SET_ARMOR_COUNT)
        return true;

    return false;
}

bool IsLuckySetItem(int iType)
{
    int iItemIndex = iType % MAX_ITEM_INDEX;

#ifdef LEM_FIX_SELL_LUCKYITEM_BOOTS_POPUP
    if ((iType >= ITEM_HELM && iType <= ITEM_WING)
#else   // LEM_FIX_SELL_LUCKYITEM_BOOTS_POPUP
    if ((iType >= ITEM_HELM && iType <= ITEM_BOOTS)
#endif  // LEM_FIX_SELL_LUCKYITEM_BOOTS_POPUP
        &&
        (iItemIndex >= LUCKY_SET_ARMOR_START_INDEX && iItemIndex < LUCKY_SET_ARMOR_START_INDEX + LUCKY_SET_ARMOR_COUNT))
    {
        return true;
    }

    return false;
}

bool IsDropBan(ITEM* pItem)
{
    if ((!pItem->bPeriodItem) &&
        (pItem->Type == ITEM_POTION + 96 || pItem->Type == ITEM_POTION + 54 || pItem->Type == ITEM_DEMON ||
         pItem->Type == ITEM_SPIRIT_OF_GUARDIAN || pItem->Type == ITEM_PET_PANDA ||
         pItem->Type == ITEM_PANDA_TRANSFORMATION_RING || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING ||
         pItem->Type == ITEM_PET_SKELETON || (pItem->Type == ITEM_WIZARDS_RING && pItem->Level == 0)))
    {
        return false;
    }

    if (true == false || pItem->Type == ITEM_POTION + 123 || pItem->Type == ITEM_POTION + 124)
    {
        return false;
    }

    if ((pItem->Type >= ITEM_SCROLL_OF_EMPEROR_RING_OF_HONOR && pItem->Type <= ITEM_SOUL_SHARD_OF_WIZARD) ||
        (pItem->Type >= ITEM_FLAME_OF_DEATH_BEAM_KNIGHT && pItem->Type <= ITEM_EYE_OF_ABYSSAL) ||
        IsPartChargeItem(pItem) ||
        ((pItem->Type >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN) && (pItem->Type <= ITEM_TYPE_CHARM_MIXWING + EWS_END)) ||
        pItem->Type == ITEM_HELPER + 97 || pItem->Type == ITEM_HELPER + 98 || pItem->Type == ITEM_POTION + 91 ||
        pItem->Type == ITEM_HELPER + 99 || pItem->Type == ITEM_PET_PANDA ||
        pItem->Type == ITEM_PANDA_TRANSFORMATION_RING || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING ||
        pItem->Type == ITEM_PET_SKELETON || pItem->Type == ITEM_POTION + 121 || pItem->Type == ITEM_POTION + 122
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || g_pMyInventory->IsInvenItem(pItem->Type)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    )
    {
        return true;
    }

    if (Check_ItemAction(pItem, eITEM_DROP))
        return true;

    return false;
}

bool IsSellingBan(ITEM* pItem)
{
    int Level = pItem->Level;

    if (true == false || pItem->Type == ITEM_POTION + 112 || pItem->Type == ITEM_POTION + 113 ||
        pItem->Type == ITEM_POTION + 121 || pItem->Type == ITEM_POTION + 122 || pItem->Type == ITEM_POTION + 123 ||
        pItem->Type == ITEM_POTION + 124 || pItem->Type == ITEM_WING + 130 || pItem->Type == ITEM_WING + 131 ||
        pItem->Type == ITEM_WING + 132 || pItem->Type == ITEM_WING + 133 || pItem->Type == ITEM_WING + 134 ||
        pItem->Type == ITEM_WING + 135 || pItem->Type == ITEM_PET_PANDA ||
        pItem->Type == ITEM_PANDA_TRANSFORMATION_RING || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING ||
        pItem->Type == ITEM_PET_SKELETON || pItem->Type == ITEM_DEMON || pItem->Type == ITEM_SPIRIT_OF_GUARDIAN ||
        pItem->Type == ITEM_HELPER + 109 || pItem->Type == ITEM_HELPER + 110 || pItem->Type == ITEM_HELPER + 111 ||
        pItem->Type == ITEM_HELPER + 112 || pItem->Type == ITEM_HELPER + 113 || pItem->Type == ITEM_HELPER + 114 ||
        pItem->Type == ITEM_HELPER + 115
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (g_pMyInventory->IsInvenItem(pItem->Type) && pItem->Durability != 254)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || ((pItem->Type == ITEM_WIZARDS_RING) && (Level == 0)) || (pItem->Type == ITEM_PET_UNICORN) ||
        (pItem->Type == ITEM_HELPER + 107))
    {
        if (true == pItem->bPeriodItem && true == pItem->bExpiredPeriod)
        {
            return false;
        }
        return true;
    }

    if (pItem->Type == ITEM_BOX_OF_LUCK || (pItem->Type == ITEM_POTION + 21 && Level == 1) ||
        ((pItem->bPeriodItem == true) && (pItem->bExpiredPeriod == false) && (pItem->Type == ITEM_WIZARDS_RING) &&
         (Level == 0)) ||
        (pItem->Type == ITEM_WIZARDS_RING && (Level == 1 || Level == 2)) || pItem->Type == ITEM_WEAPON_OF_ARCHANGEL ||
        (pItem->Type == ITEM_POTION + 20 && Level >= 1 && Level <= 5) || IsPartChargeItem(pItem) ||
        ((pItem->Type >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN) && (pItem->Type <= ITEM_TYPE_CHARM_MIXWING + EWS_END)) ||
        pItem->Type == ITEM_PET_PANDA || pItem->Type == ITEM_PANDA_TRANSFORMATION_RING ||
        pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING || pItem->Type == ITEM_PET_SKELETON
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (g_pMyInventory->IsInvenItem(pItem->Type))
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || (pItem->Type == ITEM_PET_UNICORN) || (pItem->Type == ITEM_HELPER + 107)
#ifdef KJH_FIX_SELL_LUCKYITEM
        || ((IsLuckySetItem(pItem->Type) == true) && (pItem->Durability > 0))
#endif  // KJH_FIX_SELL_LUCKYITEM
    )
    {
        return true;
    }

    if (Check_ItemAction(pItem, eITEM_SELL))
        return true;

    return false;
}

bool IsRepairBan(ITEM* pItem)
{
    if (g_ChangeRingMgr->CheckRepair(pItem->Type) == true)
    {
        return true;
    }
    if (IsPartChargeItem(pItem) == true ||
        ((pItem->Type >= ITEM_TYPE_CHARM_MIXWING + EWS_BEGIN) && (pItem->Type <= ITEM_TYPE_CHARM_MIXWING + EWS_END)))
    {
        return true;
    }

    if ((pItem->Type >= ITEM_POTION + 55 && pItem->Type <= ITEM_POTION + 57) || pItem->Type == ITEM_HELPER + 43 ||
        pItem->Type == ITEM_HELPER + 44 || pItem->Type == ITEM_HELPER + 45 ||
        (pItem->Type >= ITEM_HELPER && pItem->Type <= ITEM_HORN_OF_DINORANT) || pItem->Type == ITEM_BOLT ||
        pItem->Type == ITEM_ARROWS || pItem->Type >= ITEM_POTION ||
        (pItem->Type >= ITEM_ORB_OF_TWISTING_SLASH && pItem->Type <= ITEM_ORB_OF_DEATH_STAB) ||
        (pItem->Type >= ITEM_LOCHS_FEATHER && pItem->Type <= ITEM_WEAPON_OF_ARCHANGEL) ||
        pItem->Type == ITEM_POTION + 21 || pItem->Type == ITEM_DARK_HORSE_ITEM || pItem->Type == ITEM_DARK_RAVEN_ITEM ||
        pItem->Type == ITEM_MOONSTONE_PENDANT || pItem->Type == ITEM_PET_RUDOLF || pItem->Type == ITEM_PET_PANDA ||
        pItem->Type == ITEM_PANDA_TRANSFORMATION_RING || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING ||
        pItem->Type == ITEM_PET_SKELETON || pItem->Type == ITEM_PET_UNICORN ||
        pItem->Type == ITEM_CHERRY_BLOSSOM_PLAYBOX || pItem->Type == ITEM_CHERRY_BLOSSOM_WINE ||
        pItem->Type == ITEM_CHERRY_BLOSSOM_RICE_CAKE || pItem->Type == ITEM_CHERRY_BLOSSOM_FLOWER_PETAL ||
        pItem->Type == ITEM_POTION + 88 || pItem->Type == ITEM_POTION + 89 ||
        pItem->Type == ITEM_GOLDEN_CHERRY_BLOSSOM_BRANCH
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || g_pMyInventory->IsInvenItem(pItem->Type)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || pItem->Type == ITEM_HELPER + 7 || pItem->Type == ITEM_TRANSFORMATION_RING ||
        pItem->Type == ITEM_LIFE_STONE_ITEM || pItem->Type == ITEM_WIZARDS_RING ||
        pItem->Type == ITEM_ARMOR_OF_GUARDSMAN || pItem->Type == ITEM_SPLINTER_OF_ARMOR ||
        pItem->Type == ITEM_BLESS_OF_GUARDIAN || pItem->Type == ITEM_CLAW_OF_BEAST ||
        pItem->Type == ITEM_FRAGMENT_OF_HORN || pItem->Type == ITEM_BROKEN_HORN || pItem->Type == ITEM_HORN_OF_FENRIR ||
        pItem->Type == ITEM_OLD_SCROLL || pItem->Type == ITEM_ILLUSION_SORCERER_COVENANT ||
        pItem->Type == ITEM_SCROLL_OF_BLOOD || pItem->Type == ITEM_HELPER + 66 || pItem->Type == ITEM_HELPER + 71 ||
        pItem->Type == ITEM_HELPER + 72 || pItem->Type == ITEM_HELPER + 73 || pItem->Type == ITEM_HELPER + 74 ||
        pItem->Type == ITEM_HELPER + 75)
    {
        return true;
    }

    if (Check_ItemAction(pItem, eITEM_REPAIR))
        return true;

    return false;
}

bool IsWingItem(ITEM* pItem)
{
    switch (pItem->Type)
    {
        case ITEM_WING:
        case ITEM_WINGS_OF_HEAVEN:
        case ITEM_WINGS_OF_SATAN:
        case ITEM_WINGS_OF_SPIRITS:
        case ITEM_WINGS_OF_SOUL:
        case ITEM_WINGS_OF_DRAGON:
        case ITEM_WINGS_OF_DARKNESS:
        case ITEM_CAPE_OF_LORD:
        case ITEM_WING_OF_STORM:
        case ITEM_WING_OF_ETERNAL:
        case ITEM_WING_OF_ILLUSION:
        case ITEM_WING_OF_RUIN:
        case ITEM_CAPE_OF_EMPEROR:
        case ITEM_WING_OF_CURSE:
        case ITEM_WINGS_OF_DESPAIR:
        case ITEM_WING_OF_DIMENSION:
        case ITEM_WING + 130:
        case ITEM_WING + 131:
        case ITEM_WING + 132:
        case ITEM_WING + 133:
        case ITEM_WING + 134:
        case ITEM_CAPE_OF_FIGHTER:
        case ITEM_CAPE_OF_OVERRULE:
        case ITEM_WING + 135:
            return true;
    }

    return false;
}

bool IsJewelItem(ITEM* pItem)
{
    if (pItem->Type == ITEM_JEWEL_OF_BLESS || pItem->Type == ITEM_JEWEL_OF_SOUL || pItem->Type == ITEM_JEWEL_OF_LIFE ||
        pItem->Type == ITEM_JEWEL_OF_CHAOS || pItem->Type == ITEM_JEWEL_OF_CREATION ||
        pItem->Type == ITEM_JEWEL_OF_GUARDIAN)
    {
        return true;
    }

    return false;
}

bool IsExcellentItem(ITEM* pItem)
{
    return pItem->ExcellentFlags;
}

bool IsAncientItem(ITEM* pItem)
{
    return pItem->AncientDiscriminator;
}

bool IsMoneyItem(ITEM* pItem)
{
    return pItem->Type == ITEM_ZEN;
}

std::wstring GetItemDisplayName(ITEM* pItem)
{
    // NOTE:
    // There may be already another function for this (the one being used for displaying dropped items).
    // This version currently only applies to ascii names of items

    ITEM_ATTRIBUTE* pAttr = &ItemAttribute[pItem->Type];

    auto         nNameLen = wcsnlen(pAttr->Name, MAX_ITEM_NAME);
    std::wstring strDisplayName(pAttr->Name, nNameLen);
    std::wstring strOptions;

    if (pItem->Level)
    {
        strOptions += L"+" + std::to_wstring(pItem->Level);
    }
    if (pItem->HasSkill)
    {
        strOptions += L"+Skill";  // TODO: Use I18N::Game::Skill
    }
    if (pItem->OptionLevel)
    {
        strOptions += L"+Option";  // TODO: Use I18N::Game::Option
    }
    if (pItem->HasLuck)
    {
        strOptions += L"+Luck";  // TODO: Use I18N::Game::Luck
    }

    return strDisplayName + (strOptions.empty() ? L"" : L" " + strOptions);
}

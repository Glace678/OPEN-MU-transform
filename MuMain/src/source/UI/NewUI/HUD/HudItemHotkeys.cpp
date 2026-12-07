// Purpose: Present and activate the four quick item slots.
// Entry points: CNewUIItemHotKey draw, index, and activation methods.
// Collaborators: The main HUD and shared layout bridge.
// Invariant: The existing selection and packet contract is unchanged.
#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"

#include <optional>
#include <array>
#include <cmath>
#include <algorithm>
#include "I18N/All.h"

#include "UI/NewUI/HUD/NewUIMainFrameWindow.h"  // self
#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
#include "UI/NewUI/Widgets/NewUIRenderNumber.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Widgets/UIBaseDef.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"

#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "Core/Time/CTimCheck.h"
#include "GameLogic/Social/MonkSystem.h"

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "GameShop/InGameShopSystem.h"
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

#include "UI/NewUI/HUD/HudBarPresentation.h"

using namespace UI::HUD::Presentation;

SEASON3B::CNewUIItemHotKey::CNewUIItemHotKey()
{
    for (int i = 0; i < HOTKEY_COUNT; ++i)
    {
        m_iHotKeyItemType[i]  = -1;
        m_iHotKeyItemLevel[i] = 0;
    }
}

SEASON3B::CNewUIItemHotKey::~CNewUIItemHotKey() {}

bool SEASON3B::CNewUIItemHotKey::GetSlotIdentity(int slot, int& inventoryIndex, DWORD& key)
{
    if (slot < 0 || slot >= HOTKEY_COUNT || !g_pMyInventory)
        return false;
    inventoryIndex = FindHotKeyItem(slot);
    ITEM* item     = inventoryIndex < 0 ? nullptr : g_pMyInventory->FindItem(inventoryIndex);
    if (!item)
        return false;
    key = item->Key;
    return true;
}

SEASON3B::CNewUIItemHotKey::ItemTypeRange SEASON3B::CNewUIItemHotKey::GetHotKeyTypeRange(int hotKey)
{
    if (hotKey != HOTKEY_Q && hotKey != HOTKEY_W && hotKey != HOTKEY_E && hotKey != HOTKEY_R)
        return {0, 0};

    ItemTypeRange common;
    if (GetHotKeyCommonItem(hotKey, common.high, common.low))
        return common;

    const int itemType = m_iHotKeyItemType[hotKey];
    const bool healing = itemType >= ITEM_APPLE && itemType <= ITEM_LARGE_HEALING_POTION;
    const bool mana = itemType >= ITEM_SMALL_MANA_POTION && itemType <= ITEM_LARGE_MANA_POTION;
    if (healing || (hotKey == HOTKEY_Q && !mana))
        return {ITEM_LARGE_HEALING_POTION, ITEM_APPLE};

    if (mana || hotKey == HOTKEY_W)
        return {ITEM_LARGE_MANA_POTION, ITEM_SMALL_MANA_POTION};

    if (hotKey == HOTKEY_E)
        return {ITEM_ANTIDOTE, ITEM_ANTIDOTE};

    return {ITEM_LARGE_SHIELD_POTION, ITEM_SMALL_SHIELD_POTION};
}

static bool IsHotKeyHealingItem(int itemType)
{
    return itemType >= ITEM_APPLE && itemType <= ITEM_LARGE_HEALING_POTION;
}

int SEASON3B::CNewUIItemHotKey::CountHotKeyItems(ItemTypeRange range, int itemLevel)
{
    auto* inventory = g_pMyInventory->GetInventoryCtrl();
    const int inventorySize = inventory->GetNumberOfItems();
    int total = 0;
    for (int itemType = range.high; itemType >= range.low; --itemType)
    {
        for (int slot = 0; slot < inventorySize; ++slot)
        {
            const ITEM* item = inventory->GetItem(slot);
            if (!item || item->Type != itemType)
                continue;
            if (item->Level != itemLevel && !IsHotKeyHealingItem(itemType))
                continue;

            if (itemType == ITEM_ALE || itemType == ITEM_TOWN_PORTAL_SCROLL || itemType == ITEM_POTION + 20)
                ++total;
            else
                total += item->Durability;
        }
    }
    return total;
}

int SEASON3B::CNewUIItemHotKey::FindHotKeyItem(ItemTypeRange range, int itemLevel)
{
    for (int itemType = range.high; itemType >= range.low; --itemType)
    {
        const int index = IsHotKeyHealingItem(itemType)
            ? g_pMyInventory->FindItemReverseIndex(itemType)
            : g_pMyInventory->FindItemReverseIndex(itemType, itemLevel);
        if (index == -1)
            continue;

        const ITEM* item = g_pMyInventory->FindItem(index);
        const bool needsLevelMatch = item->Type == ITEM_SIEGE_POTION || item->Type == ITEM_TOWN_PORTAL_SCROLL ||
                                     item->Type == ITEM_POTION + 20;
        if (!needsLevelMatch || item->Level == itemLevel)
            return index;
    }
    return -1;
}

int SEASON3B::CNewUIItemHotKey::FindHotKeyItem(int hotKey)
{
    const auto range = GetHotKeyTypeRange(hotKey);
    return FindHotKeyItem(range, m_iHotKeyItemLevel[hotKey]);
}

bool SEASON3B::CNewUIItemHotKey::GetHotKeyCommonItem(IN int iHotKey, OUT int& iStart, OUT int& iEnd)
{
    switch (m_iHotKeyItemType[iHotKey])
    {
        case ITEM_SIEGE_POTION:
        case ITEM_ANTIDOTE:
        case ITEM_ALE:
        case ITEM_TOWN_PORTAL_SCROLL:
        case ITEM_POTION + 20:
        case ITEM_JACK_OLANTERN_BLESSINGS:
        case ITEM_JACK_OLANTERN_WRATH:
        case ITEM_JACK_OLANTERN_CRY:
        case ITEM_JACK_OLANTERN_FOOD:
        case ITEM_JACK_OLANTERN_DRINK:
        case ITEM_POTION + 70:
        case ITEM_POTION + 71:
        case ITEM_POTION + 78:
        case ITEM_POTION + 79:
        case ITEM_POTION + 80:
        case ITEM_POTION + 81:
        case ITEM_POTION + 82:
        case ITEM_POTION + 94:
        case ITEM_CHERRY_BLOSSOM_WINE:
        case ITEM_CHERRY_BLOSSOM_RICE_CAKE:
        case ITEM_CHERRY_BLOSSOM_FLOWER_PETAL:
        case ITEM_POTION + 133:
            if (m_iHotKeyItemType[iHotKey] != ITEM_POTION + 20 || m_iHotKeyItemLevel[iHotKey] == 0)
            {
                iStart = iEnd = m_iHotKeyItemType[iHotKey];
                return true;
            }
            break;
        default:
            if (m_iHotKeyItemType[iHotKey] >= ITEM_SMALL_SHIELD_POTION &&
                m_iHotKeyItemType[iHotKey] <= ITEM_LARGE_SHIELD_POTION)
            {
                iStart = ITEM_LARGE_SHIELD_POTION;
                iEnd   = ITEM_SMALL_SHIELD_POTION;
                return true;
            }
            else if (m_iHotKeyItemType[iHotKey] >= ITEM_SMALL_COMPLEX_POTION &&
                     m_iHotKeyItemType[iHotKey] <= ITEM_LARGE_COMPLEX_POTION)
            {
                iStart = ITEM_LARGE_COMPLEX_POTION;
                iEnd   = ITEM_SMALL_COMPLEX_POTION;
                return true;
            }
            break;
    }
    return false;
}

int SEASON3B::CNewUIItemHotKey::GetHotKeyItemCount(int hotKey)
{
    const auto range = GetHotKeyTypeRange(hotKey);
    return CountHotKeyItems(range, m_iHotKeyItemLevel[hotKey]);
}

void SEASON3B::CNewUIItemHotKey::SetHotKey(int iHotKey, int iItemType, int iItemLevel)
{
    if (iHotKey < 0 || iHotKey >= HOTKEY_COUNT)
    {
        return;
    }

    if (CNewUIMyInventory::CanRegisterItemHotKey(iItemType) == true)
    {
        m_iHotKeyItemType[iHotKey]  = iItemType;
        m_iHotKeyItemLevel[iHotKey] = iItemLevel;
    }
    else
    {
        m_iHotKeyItemType[iHotKey]  = -1;
        m_iHotKeyItemLevel[iHotKey] = 0;
    }
}

int SEASON3B::CNewUIItemHotKey::GetHotKey(int iHotKey)
{
    if (iHotKey >= 0 && iHotKey < HOTKEY_COUNT)
    {
        return m_iHotKeyItemType[iHotKey];
    }

    return -1;
}

int SEASON3B::CNewUIItemHotKey::GetHotKeyLevel(int iHotKey)
{
    if (iHotKey >= 0 && iHotKey < HOTKEY_COUNT)
    {
        return m_iHotKeyItemLevel[iHotKey];
    }

    return 0;
}

void SEASON3B::CNewUIItemHotKey::RenderItems()
{
    float x, y, width, height;

    for (int i = 0; i < HOTKEY_COUNT; ++i)
    {
        int iIndex = FindHotKeyItem(i);
        if (iIndex != -1)
        {
            ITEM* pItem = g_pMyInventory->FindItem(iIndex);
            if (pItem)
            {
                x      = 10 + (i * 38);
                y      = 443;
                width  = 20;
                height = 20;
                RenderItem3D(HudX(x), HudY(y), HudW(width), HudH(height), pItem->Type, pItem->Level, 0, 0);
            }
        }
    }
}

void SEASON3B::CNewUIItemHotKey::RenderItemCount()
{
    float x, y, width, height;

    glColor4f(1.f, 1.f, 1.f, 1.f);

    for (int i = 0; i < HOTKEY_COUNT; ++i)
    {
        int iCount = GetHotKeyItemCount(i);
        if (iCount > 0)
        {
            x      = 30 + (i * 38);
            y      = 457;
            width  = 8;
            height = 9;
            RenderHudNumber(x, y, iCount);
        }
    }
}

void SEASON3B::CNewUIItemHotKey::UseItemRButton()
{
    constexpr float firstSlotX = 10.f;
    constexpr float slotY = 445.f;
    constexpr float slotStride = 38.f;
    constexpr float slotSize = 20.f;

    for (int slot = 0; slot < HOTKEY_COUNT; ++slot)
    {
        const float slotX = firstSlotX + slot * slotStride;
        if (!CheckHudMouseIn(slotX, slotY, slotSize, slotSize) || !MouseRButtonPush)
            continue;

        MouseRButtonPush = false;
        if (UseSlot(slot))
            return;
    }
}

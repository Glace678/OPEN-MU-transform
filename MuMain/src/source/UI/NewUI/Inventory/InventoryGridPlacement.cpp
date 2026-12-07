// Purpose: Place, index and retire items in a rectangular inventory.
// Entry points: CNewUIInventoryCtrl item operations and refresh debounce.
// Collaborators: Inventory control, item manager, and the shared panel layout.
// Invariant: Every published footprint has exactly one managed item reference.
#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "UI/NewUI/Inventory/NewUIItemMng.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "Network/Server/SocketSystem.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Items/MixMgr.h"
#include "UI/Items/Touch/InventoryTouchAdapter.h"
using namespace SEASON3B;

bool SEASON3B::CNewUIInventoryCtrl::AddItem(int iLinealPos, std::span<const BYTE> itemData)
{
    iLinealPos -= m_nIndexOffset;
    if (iLinealPos < 0 || iLinealPos >= m_nColumn * m_nRow)
        return false;

    const int iColumnX = iLinealPos % m_nColumn;
    const int iRowY    = iLinealPos / m_nColumn;

    return AddItem(iColumnX, iRowY, itemData);
}

bool SEASON3B::CNewUIInventoryCtrl::AddItem(int iColumnX, int iRowY, std::span<const BYTE> itemData)
{
    if (!m_pNewItemMng || iColumnX < 0 || iColumnX >= m_nColumn || iRowY < 0 || iRowY >= m_nRow)
        return false;
    return PlaceManagedItem(iColumnX, iRowY, m_pNewItemMng->CreateItem(itemData));
}

bool SEASON3B::CNewUIInventoryCtrl::AddItem(int iColumnX, int iRowY, ITEM* pItem)
{
    if (!m_pNewItemMng || !pItem || iColumnX < 0 || iColumnX >= m_nColumn || iRowY < 0 || iRowY >= m_nRow)
        return false;
    return PlaceManagedItem(iColumnX, iRowY, m_pNewItemMng->CreateItem(pItem));
}

bool SEASON3B::CNewUIInventoryCtrl::AddItem(int iColumnX, int iRowY, BYTE byType, BYTE bySubType, BYTE byLevel,
                                            BYTE byDurability, BYTE byOption1, BYTE byOptionEx, BYTE byOption380,
                                            BYTE byOptionHarmony)
{
    if (!m_pNewItemMng || iColumnX < 0 || iColumnX >= m_nColumn || iRowY < 0 || iRowY >= m_nRow)
        return false;
    return PlaceManagedItem(iColumnX, iRowY, m_pNewItemMng->CreateItem(
        byType, bySubType, byLevel, byDurability, byOption1, byOptionEx, byOption380, byOptionHarmony));
}

bool SEASON3B::CNewUIInventoryCtrl::PlaceManagedItem(int column, int row, ITEM* item)
{
    if (!item)
        return false;
    if (!CanMove(column, row, item))
    {
        m_pNewItemMng->DeleteItem(item);
        return false;
    }

    const auto& shape = ItemAttribute[item->Type];
    bool listed = false;
    try
    {
        m_vecItem.push_back(item);
        listed = true;
        if (!m_grid.Place(item->Key, item, {column, row, shape.Width, shape.Height}))
        {
            m_vecItem.pop_back();
            m_pNewItemMng->DeleteItem(item);
            return false;
        }
    }
    catch (...)
    {
        if (listed)
            m_vecItem.pop_back();
        m_pNewItemMng->DeleteItem(item);
        throw;
    }
    item->x = column;
    item->y = row;
    return true;
}

void SEASON3B::CNewUIInventoryCtrl::RemoveItem(ITEM* pItem)
{
    if (!pItem)
        return;
    const auto entry = std::find(m_vecItem.begin(), m_vecItem.end(), pItem);
    if (entry == m_vecItem.end() || !m_grid.Erase(pItem->Key, pItem))
        return;
    m_vecItem.erase(entry);
    if (m_pToolTipItem == pItem)
        DeleteItemToolTip();
    if (m_pNewItemMng)
        m_pNewItemMng->DeleteItem(pItem);
}

bool SEASON3B::CNewUIInventoryCtrl::RemoveItemAt(int iLinealPos)
{
    iLinealPos -= m_nIndexOffset;
    ITEM* pItem = this->FindItemFromSlotIndex(iLinealPos, true);
    if (pItem == nullptr)
    {
        return false;
    }

    this->RemoveItem(pItem);
    return true;
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindItemFromSlotIndex(const int slotIndex, const bool recoverIfMissing)
{
    if (const auto* item = m_grid.FindAt(slotIndex))
        return item->item;
    if (recoverIfMissing && m_grid.RecoverSlot(slotIndex))
        RequestInventoryRefresh();
    return nullptr;
}

void SEASON3B::CNewUIInventoryCtrl::RequestInventoryRefresh() const
{
    if (SocketClient == nullptr || SocketClient->ToGameServer() == nullptr)
        return;
    const auto now = m_refreshClock ? m_refreshClock() : static_cast<std::uint32_t>(GetTickCount());
    if (m_refreshDebounce.TryAcquire(now))
        SocketClient->ToGameServer()->SendInventoryRequest();
}

void SEASON3B::CNewUIInventoryCtrl::RemoveAllItems()
{
    m_grid.Clear();
    if (m_pToolTipItem)
        DeleteItemToolTip();

    auto li = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
    {
        ITEM* pItem = (*li);
        if (m_pNewItemMng != nullptr)
        {
            m_pNewItemMng->DeleteItem(pItem);
        }
    }

    m_vecItem.clear();
}

size_t SEASON3B::CNewUIInventoryCtrl::GetNumberOfItems()
{
    return m_vecItem.size();
}

ITEM* SEASON3B::CNewUIInventoryCtrl::GetItem(int iIndex)
{
    if (iIndex < 0 || iIndex >= static_cast<int>(m_vecItem.size()))
        return nullptr;
    return m_vecItem[iIndex];
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindItem(int iLinealPos)
{
    iLinealPos -= m_nIndexOffset;
    return this->FindItemFromSlotIndex(iLinealPos, true);
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindItem(int iColumnX, int iRowY)
{
    if (iColumnX < 0 || iColumnX >= m_nColumn || iRowY < 0 || iRowY >= m_nRow)
        return nullptr;
    return FindItemFromSlotIndex(iRowY * m_nColumn + iColumnX, true);
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindItemByKey(DWORD dwKey)
{
    const auto* record = m_grid.Find(dwKey);
    return record ? record->item : nullptr;
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindTypeItem(short int siType)
{
    auto li = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
        if ((*li)->Type == siType)
            return (*li);
    return nullptr;
}

bool SEASON3B::CNewUIInventoryCtrl::IsItem(short int siType)
{
    auto li = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
        if ((*li)->Type == siType)
            return true;
    return false;
}

int SEASON3B::CNewUIInventoryCtrl::GetItemCount(short int siType, int iLevel)
{
    int  count = 0;
    auto li    = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
    {
        if ((*li)->Type == siType)
        {
            if (iLevel == -1 || (*li)->Level == iLevel)
            {
                count += ((*li)->Durability == 0) ? 1 : (*li)->Durability;
            }
        }
    }
    return count;
}

int SEASON3B::CNewUIInventoryCtrl::FindItemIndex(short int siType, int iLevel)
{
    auto li = m_vecItem.begin();
    for (; li != m_vecItem.end(); ++li)
    {
        if ((*li)->Type == siType)
        {
            if (iLevel == -1 || (*li)->Level == iLevel)
            {
                return GetIndexByItem(*li);
            }
        }
    }

    return -1;
}

int SEASON3B::CNewUIInventoryCtrl::FindItemReverseIndex(short sType, int iLevel)
{
    for (int column = m_nColumn - 1; column >= 0; --column)
        for (int row = m_nRow - 1; row >= 0; --row)
        {
            auto* item = FindItem(column, row);
            if (item && item->Type == sType && (iLevel == -1 || item->Level == iLevel))
                return GetIndexByItem(item);
        }
    return -1;
}

int SEASON3B::CNewUIInventoryCtrl::GetIndexByItem(ITEM* pItem)
{
    if (!pItem)
        return -1;
    const auto* record = m_grid.Find(pItem->Key);
    if (record && record->item == pItem)
        return GetIndex(record->rect.column, record->rect.row);
    // Purchase-shop tooltips map a foreign item through the local shop's index convention.
    return GetIndex(pItem->x, pItem->y);
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindItemPointedSquareIndex()
{
    if (m_iPointedSquareIndex == -1)
        return nullptr;
    return FindItemFromSlotIndex(m_iPointedSquareIndex - m_nIndexOffset, true);
}

int SEASON3B::CNewUIInventoryCtrl::GetPointedSquareIndex()
{
    return m_iPointedSquareIndex;
}

ITEM* SEASON3B::CNewUIInventoryCtrl::FindItemAtPt(int x, int y)
{
    const int iIndex = GetIndexAtPt(x, y);
    return FindItem(iIndex);
}

int SEASON3B::CNewUIInventoryCtrl::FindEmptySlot(IN int cx, IN int cy)
{
    int column = 0;
    int row = 0;
    if (FindEmptySlot(cx, cy, column, row))
        return GetIndex(column, row);
    return -1;
}
bool SEASON3B::CNewUIInventoryCtrl::FindEmptySlot(IN int cx, IN int cy, OUT int& iColumnX, OUT int& iColumnY)
{
    for (int y = 0; y < m_nRow; y++)
    {
        for (int x = 0; x < m_nColumn; x++)
        {
            if (CheckSlot(x, y, cx, cy))
            {
                iColumnX = x;
                iColumnY = y;
                return true;
            }
        }
    }
    return false;
}

int SEASON3B::CNewUIInventoryCtrl::GetNumItemByKey(DWORD dwItemKey)
{
    return m_grid.Find(dwItemKey) ? 1 : 0;
}

int SEASON3B::CNewUIInventoryCtrl::GetNumItemByType(short sItemType)
{
    int iCntItem = 0;
    for (const ITEM* pItem : m_vecItem)
    {
        if (pItem != nullptr && pItem->Type == sItemType)
        {
            iCntItem++;
        }
    }

    return iCntItem;
}

int SEASON3B::CNewUIInventoryCtrl::GetEmptySlotCount()
{
    return m_grid.FreeCells();
}

bool SEASON3B::CNewUIInventoryCtrl::CheckSlot(int startIndex, int width, int height)
{
    if (!m_grid.ContainsSlot(startIndex))
        return false;
    return CheckSlot(startIndex % m_nColumn, startIndex / m_nColumn, width, height);
}

bool SEASON3B::CNewUIInventoryCtrl::CheckSlot(int iColumnX, int iRowY, int width, int height)
{
    bool repaired = false;
    const bool clear = m_grid.CanPlace({iColumnX, iRowY, width, height}, &repaired);
    if (repaired)
        RequestInventoryRefresh();
    return clear;
}

int CNewUIInventoryCtrl::GetIndex(int column, int row)
{
    return column + row * m_nColumn + m_nIndexOffset;
}

bool SEASON3B::CNewUIInventoryCtrl::CanMove(int iLinealPos, ITEM* pItem)
{
    if (pItem == nullptr || pItem->Type < 0 || pItem->Type >= MAX_ITEM)
    {
        return false;
    }

    const auto startIndex = iLinealPos - m_nIndexOffset;
    if (startIndex < 0 || startIndex >= m_nColumn * m_nRow)
    {
        return false;
    }

    const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[pItem->Type];
    return CheckSlot(startIndex, pItemAttr->Width, pItemAttr->Height);
}

bool SEASON3B::CNewUIInventoryCtrl::CanMove(int iColumnX, int iRowY, ITEM* pItem)
{
    if (pItem == nullptr || pItem->Type < 0 || pItem->Type >= MAX_ITEM)
    {
        return false;
    }

    const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[pItem->Type];
    return CheckSlot(iColumnX, iRowY, pItemAttr->Width, pItemAttr->Height);
}

bool SEASON3B::CNewUIInventoryCtrl::CanMoveToPt(int x, int y, ITEM* pItem)
{
    int iColumnX, iRowY;
    if (GetSquarePosAtPt(x, y, iColumnX, iRowY))
        return CanMove(iColumnX, iRowY, pItem);
    return false;
}

bool SEASON3B::CNewUIInventoryCtrl::AreItemsStackable(ITEM* pSourceItem, ITEM* pTargetItem)
{
    if (!pSourceItem || !pTargetItem || pSourceItem->Type != pTargetItem->Type)
        return false;

    const int type = pSourceItem->Type;
    if (type == ITEM_BOLT || type == ITEM_ARROWS)
        return pSourceItem->Level == pTargetItem->Level;
    if (type == ITEM_SYMBOL_OF_KUNDUN || type == ITEM_POTION + 110 ||
        (type >= ITEM_SPLINTER_OF_ARMOR && type <= ITEM_CLAW_OF_BEAST))
        return true;

    struct StackLimit { int first; int last; int maxDurability; };
    constexpr StackLimit Limits[] = {
        {ITEM_SIEGE_POTION, ITEM_SIEGE_POTION, 250},
        {ITEM_POTION, ITEM_ANTIDOTE, 3},
        {ITEM_SMALL_COMPLEX_POTION, ITEM_LARGE_COMPLEX_POTION, 3},
        {ITEM_JACK_OLANTERN_BLESSINGS, ITEM_JACK_OLANTERN_DRINK, 3},
        {ITEM_POTION + 70, ITEM_POTION + 71, 50},
        {ITEM_POTION + 78, ITEM_POTION + 82, 3},
        {ITEM_POTION + 94, ITEM_POTION + 94, 50},
        {ITEM_CHERRY_BLOSSOM_WINE, ITEM_CHERRY_BLOSSOM_WINE, 3},
        {ITEM_CHERRY_BLOSSOM_RICE_CAKE, ITEM_CHERRY_BLOSSOM_RICE_CAKE, 3},
        {ITEM_CHERRY_BLOSSOM_FLOWER_PETAL, ITEM_CHERRY_BLOSSOM_FLOWER_PETAL, 3},
        {ITEM_POTION + 88, ITEM_POTION + 88, 10},
        {ITEM_POTION + 89, ITEM_POTION + 89, 30},
        {ITEM_GOLDEN_CHERRY_BLOSSOM_BRANCH, ITEM_GOLDEN_CHERRY_BLOSSOM_BRANCH, 50},
        {ITEM_POTION + 100, ITEM_POTION + 100, 255},
        {ITEM_SUSPICIOUS_SCRAP_OF_PAPER, ITEM_SUSPICIOUS_SCRAP_OF_PAPER, 5},
        {ITEM_POTION + 133, ITEM_POTION + 133, 50},
    };
    for (const auto& rule : Limits)
        if (type >= rule.first && type <= rule.last &&
            pSourceItem->Durability < rule.maxDurability && pTargetItem->Durability < rule.maxDurability)
            return true;
    return false;
}

bool SEASON3B::CNewUIInventoryCtrl::CanPushItem()
{
    return m_bCanPushItem;
}

bool SEASON3B::CNewUIInventoryCtrl::CanUpgradeItem(ITEM* pSourceItem, ITEM* pTargetItem)
{
    if (pSourceItem == nullptr || pTargetItem == nullptr)
    {
        return false;
    }

    const int iTargetLevel = pTargetItem->Level;

    if (((pTargetItem->Type >= ITEM_SWORD && pTargetItem->Type < ITEM_WING) && (pTargetItem->Type != ITEM_BOLT) &&
         (pTargetItem->Type != ITEM_ARROWS)) ||
        (pTargetItem->Type >= ITEM_WING && pTargetItem->Type <= ITEM_WINGS_OF_DARKNESS) ||
        (pTargetItem->Type >= ITEM_WING_OF_STORM && pTargetItem->Type <= ITEM_WING_OF_DIMENSION))
    {
        if ((pSourceItem->Type == ITEM_JEWEL_OF_BLESS) && (iTargetLevel >= 0 && iTargetLevel <= 5))
        {
            return true;
        }

        if ((pSourceItem->Type == ITEM_JEWEL_OF_SOUL) && (iTargetLevel >= 0 && iTargetLevel <= 8))
        {
            return true;
        }
    }

    return false;
}

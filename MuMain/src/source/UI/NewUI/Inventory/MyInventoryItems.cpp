// Purpose: Route inventory item access and pickup shortcuts.
// Entry points: Item operations, stack queries, shortcuts and personal shop toggles.
// Collaborators: The inventory window, item model, and panel geometry.
// Invariant: Input and draw ordering preserve the existing inventory contract.
#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/NewUI/NewUISystem.h"
#include "I18N/All.h"
extern bool SelectFlag;
#ifdef _EDITOR
#include "UI/Console/MuEditorConsoleUI.h"
#endif
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Engine/AI/GOBoid.h"
#include "Render/Effects/ZzzEffect.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Character/CSParts.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "GameLogic/Quests/CSQuest.h"
#include "Guild/UIGuildInfo.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "World/MapInfra/MapManager.h"
#include "Network/Server/SocketSystem.h"
#include "World/MapInfra/PortalMgr.h"
#ifdef CSK_FIX_BLUELUCKYBAG_MOVECOMMAND
#include "GameLogic/Events/Event.h"
#endif  // CSK_FIX_BLUELUCKYBAG_MOVECOMMAND
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInterface.h"

using namespace SEASON3B;

bool CNewUIMyInventory::InsertItem(int iIndex, std::span<const BYTE> pbyItemPacket) const
{
    if (m_pNewInventoryCtrl)
    {
        return m_pNewInventoryCtrl->AddItem(iIndex, pbyItemPacket);
    }

    return false;
}

void CNewUIMyInventory::DeleteItem(int iIndex) const
{
    if (!m_pNewInventoryCtrl)
        return;
    if (m_pNewInventoryCtrl->RemoveItemAt(iIndex))
    {
        return;
    }

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();
    if (pPickedItem)
    {
        if (pPickedItem->GetOwnerInventory() == m_pNewInventoryCtrl)
        {
            if (pPickedItem->GetSourceLinealPos() == iIndex)
            {
                CNewUIInventoryCtrl::DeletePickedItem();
            }
        }
    }
}

void CNewUIMyInventory::DeleteAllItems() const
{
    if (m_pNewInventoryCtrl)
        m_pNewInventoryCtrl->RemoveAllItems();
}

CNewUIInventoryCtrl* CNewUIMyInventory::GetInventoryCtrl() const
{
    return m_pNewInventoryCtrl;
}

ITEM* CNewUIMyInventory::FindItem(int iLinealPos) const
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->FindItem(iLinealPos);
    return nullptr;
}

ITEM* CNewUIMyInventory::FindItemByKey(DWORD dwKey) const
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->FindItemByKey(dwKey);
    return nullptr;
}

int CNewUIMyInventory::FindItemIndex(short int siType, int iLevel) const
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->FindItemIndex(siType, iLevel);
    return -1;
}

int CNewUIMyInventory::FindItemReverseIndex(short sType, int iLevel) const
{
    if (m_pNewInventoryCtrl)
    {
        return m_pNewInventoryCtrl->FindItemReverseIndex(sType, iLevel);
    }

    return -1;
}

int CNewUIMyInventory::FindEmptySlot(IN int cx, IN int cy) const
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->FindEmptySlot(cx, cy);
    return -1;
}

int CNewUIMyInventory::FindEmptySlotIncludingExtensions(IN int cx, IN int cy) const
{
    const int baseInventorySlot = FindEmptySlot(cx, cy);
    if (baseInventorySlot != -1)
    {
        return baseInventorySlot;
    }

    if (g_pMyInventoryExt != nullptr)
    {
        return g_pMyInventoryExt->FindEmptySlot(cx, cy);
    }

    return -1;
}

void CNewUIMyInventory::SetStandbyItemKey(DWORD dwItemKey)
{
    m_dwStandbyItemKey = dwItemKey;
}

DWORD CNewUIMyInventory::GetStandbyItemKey() const
{
    return m_dwStandbyItemKey;
}

int CNewUIMyInventory::GetStandbyItemIndex() const
{
    if (ITEM* pItem = GetStandbyItem())
    {
        return m_pNewInventoryCtrl->GetIndexByItem(pItem);
    }
    return -1;
}

ITEM* CNewUIMyInventory::GetStandbyItem() const
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->FindItemByKey(m_dwStandbyItemKey);
    return nullptr;
}

bool CNewUIMyInventory::InventoryProcess() const
{
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    if (!panel.Hit(m_Pos.x, m_Pos.y, INVENTORY_WIDTH, INVENTORY_HEIGHT))
    {
        return false;
    }

    if (m_pNewInventoryCtrl == nullptr)
    {
        return false;
    }

    return m_ActionController.HandleInventoryActions(m_pNewInventoryCtrl);
}

bool CNewUIMyInventory::CanRegisterItemHotKey(int iType)
{
    switch (iType)
    {
        case ITEM_APPLE:
        case ITEM_SMALL_HEALING_POTION:
        case ITEM_MEDIUM_HEALING_POTION:
        case ITEM_LARGE_HEALING_POTION:
        case ITEM_SMALL_MANA_POTION:
        case ITEM_MEDIUM_MANA_POTION:
        case ITEM_LARGE_MANA_POTION:
        case ITEM_SIEGE_POTION:
        case ITEM_ANTIDOTE:
        case ITEM_ALE:
        case ITEM_TOWN_PORTAL_SCROLL:
        case ITEM_POTION + 20:
        case ITEM_SMALL_SHIELD_POTION:
        case ITEM_MEDIUM_SHIELD_POTION:
        case ITEM_LARGE_SHIELD_POTION:
        case ITEM_SMALL_COMPLEX_POTION:
        case ITEM_MEDIUM_COMPLEX_POTION:
        case ITEM_LARGE_COMPLEX_POTION:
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
            return true;
    }

    return false;
}

bool CNewUIMyInventory::HandleInventoryActions(CNewUIInventoryCtrl* targetControl)
{
    if (g_pMyInventory)
    {
        return g_pMyInventory->m_ActionController.HandleInventoryActions(targetControl);
    }
    return false;
}

bool CNewUIMyInventory::CanOpenMyShopInterface()
{
    if (g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP) || g_pNewUISystem->IsVisible(INTERFACE_STORAGE) ||
        g_pNewUISystem->IsVisible(INTERFACE_MIXINVENTORY) ||
        g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) || g_pNewUISystem->IsVisible(INTERFACE_TRADE) ||
        gMapManager.IsCursedTemple())
    {
        return false;
    }
    return true;
}

bool CNewUIMyInventory::IsRepairEnableLevel() const
{
    return m_bRepairEnableLevel;
}

void CNewUIMyInventory::SetRepairEnableLevel(bool bOver)
{
    m_bRepairEnableLevel = bOver;
}

void CNewUIMyInventory::ChangeMyShopButtonStateOpen()
{
    m_MyShopMode = MYSHOP_MODE_OPEN;
    m_BtnMyShop.UnRegisterButtonState();
    m_BtnMyShop.RegisterButtonState(BUTTON_STATE_UP, IMAGE_INVENTORY_MYSHOP_OPEN_BTN, 0);
    m_BtnMyShop.RegisterButtonState(BUTTON_STATE_DOWN, IMAGE_INVENTORY_MYSHOP_OPEN_BTN, 1);
    m_BtnMyShop.ChangeImgIndex(IMAGE_INVENTORY_MYSHOP_OPEN_BTN, 0);
    m_BtnMyShop.ChangeToolTipText(&I18N::Game::OpenPersonalStoreS, true);
}

void CNewUIMyInventory::ChangeMyShopButtonStateClose()
{
    m_MyShopMode = MYSHOP_MODE_CLOSE;
    m_BtnMyShop.UnRegisterButtonState();
    m_BtnMyShop.RegisterButtonState(BUTTON_STATE_UP, IMAGE_INVENTORY_MYSHOP_CLOSE_BTN, 0);
    m_BtnMyShop.RegisterButtonState(BUTTON_STATE_DOWN, IMAGE_INVENTORY_MYSHOP_CLOSE_BTN, 1);
    m_BtnMyShop.ChangeImgIndex(IMAGE_INVENTORY_MYSHOP_CLOSE_BTN, 0);
    m_BtnMyShop.ChangeToolTipText(&I18N::Game::ClosePersonalStoreS, true);
}

void CNewUIMyInventory::LockMyShopButtonOpen()
{
    m_BtnMyShop.ChangeImgColor(BUTTON_STATE_UP, RGBA(100, 100, 100, 255));
    m_BtnMyShop.ChangeTextColor(RGBA(100, 100, 100, 255));
    m_BtnMyShop.Lock();
    m_BtnMyShop.ChangeToolTipText(&I18N::Game::OpenPersonalStoreS, true);
}

void CNewUIMyInventory::UnlockMyShopButtonOpen()
{
    m_BtnMyShop.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnMyShop.ChangeTextColor(RGBA(255, 255, 255, 255));
    m_BtnMyShop.UnLock();
    m_BtnMyShop.ChangeToolTipText(&I18N::Game::OpenPersonalStoreS, true);
}

void CNewUIMyInventory::ToggleRepairMode()
{
    if (m_RepairMode == REPAIR_MODE_OFF)
    {
        SetRepairMode(true);
    }
    else if (m_RepairMode == REPAIR_MODE_ON)
    {
        SetRepairMode(false);
    }
}

bool CNewUIMyInventory::IsItem(short int siType, bool bcheckPick) const
{
    if (bcheckPick == true)
    {
        const CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();

        if (pPickedItem)
        {
            const ITEM* pItemObj = pPickedItem->GetItem();

            if (pItemObj != nullptr && pItemObj->Type == siType)
                return true;
        }
    }

    if (m_pNewInventoryCtrl == nullptr)
        return false;

    const ITEM* pholyitemObj = m_pNewInventoryCtrl->FindTypeItem(siType);

    if (pholyitemObj)
        return true;

    return false;
}

int CNewUIMyInventory::GetNumItemByKey(DWORD dwItemKey) const
{
    return m_pNewInventoryCtrl ? m_pNewInventoryCtrl->GetNumItemByKey(dwItemKey) : 0;
}

int CNewUIMyInventory::GetNumItemByType(short sItemType) const
{
    return m_pNewInventoryCtrl ? m_pNewInventoryCtrl->GetNumItemByType(sItemType) : 0;
}

int CNewUIMyInventory::GetPointedItemIndex() const
{
    if (m_iPointedSlot >= 0 && m_iPointedSlot < MAX_EQUIPMENT_INDEX)
    {
        return m_iPointedSlot;
    }

    return m_pNewInventoryCtrl ? m_pNewInventoryCtrl->GetPointedSquareIndex() : -1;
}

int CNewUIMyInventory::FindManaItemIndex() const
{
    for (int i = ITEM_LARGE_MANA_POTION; i >= ITEM_SMALL_MANA_POTION; i--)
    {
        const int iIndex = FindItemReverseIndex(i);
        if (iIndex != -1)
        {
            return iIndex;
        }
    }

    return -1;
}

int CNewUIMyInventory::FindHealingItemIndex() const
{
    for (int i = ITEM_LARGE_HEALING_POTION; i >= ITEM_APPLE; i--)
    {
        const int iIndex = FindItemReverseIndex(i);
        if (iIndex != -1)
        {
            return iIndex;
        }
    }

    return -1;
}

void CNewUIMyInventory::ResetMouseLButton()
{
    MouseLButton     = false;
    MouseLButtonPop  = false;
    MouseLButtonPush = false;
}

void CNewUIMyInventory::ResetMouseRButton()
{
    MouseRButton     = false;
    MouseRButtonPop  = false;
    MouseRButtonPush = false;
}

int CNewUIMyInventory::FindEmptySlot(ITEM* pItem) const
{
    if (pItem == nullptr)
    {
        return -1;
    }

    const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[pItem->Type];
    if (m_pNewInventoryCtrl)
    {
        return m_pNewInventoryCtrl->FindEmptySlot(pItemAttr->Width, pItemAttr->Height);
    }

    return -1;
}

int CNewUIMyInventory::FindEmptySlotIncludingExtensions(ITEM* pItem) const
{
    if (pItem == nullptr)
    {
        return -1;
    }

    const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[pItem->Type];
    return FindEmptySlotIncludingExtensions(pItemAttr->Width, pItemAttr->Height);
}

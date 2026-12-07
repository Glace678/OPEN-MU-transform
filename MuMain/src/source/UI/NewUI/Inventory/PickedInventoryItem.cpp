// Purpose: Manage the picked item and rollback to its origin.
// Entry points: Picked-item creation, preview and restore.
// Collaborators: Inventory control, item manager, and the shared panel layout.
// Invariant: The item manager retains ownership and references are balanced.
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

SEASON3B::CNewUIPickedItem::CNewUIPickedItem()
{
    m_pNewItemMng   = nullptr;
    m_pSrcInventory = nullptr;
    m_pPickedItem   = nullptr;
    m_bShow         = true;
    m_Pos.x = m_Pos.y = 0;
    m_Size.cx = m_Size.cy = 0;
}

SEASON3B::CNewUIPickedItem::~CNewUIPickedItem()
{
    Release();
}

bool SEASON3B::CNewUIPickedItem::Create(CNewUIItemMng* pNewItemMng, CNewUIInventoryCtrl* pSrc, ITEM* pItem)
{
    if (g_pNewUI3DRenderMng == nullptr || pNewItemMng == nullptr || pItem == nullptr)
        return false;

    ITEM* pDuplicated = pNewItemMng->DuplicateItem(pItem);
    if (pDuplicated == nullptr)
    {
        return false;
    }

    if (pDuplicated->Type < 0 || pDuplicated->Type >= MAX_ITEM)
    {
        pNewItemMng->DeleteDuplicatedItem(pDuplicated);
        return false;
    }

    m_pNewItemMng   = pNewItemMng;
    m_pSrcInventory = pSrc;
    m_pPickedItem   = pDuplicated;

    g_pNewUI3DRenderMng->Add3DRenderObj(this, INFORMATION_CAMERA_Z_ORDER);

    const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[m_pPickedItem->Type];
    m_Size.cx                       = pItemAttr->Width * INVENTORY_SQUARE_WIDTH;
    m_Size.cy                       = pItemAttr->Height * INVENTORY_SQUARE_HEIGHT;
    m_Pos.x                         = MouseX - m_Size.cx / 2;
    m_Pos.y                         = MouseY - m_Size.cy / 2;

    return true;
}

CNewUIInventoryCtrl* SEASON3B::CNewUIPickedItem::GetOwnerInventory() const
{
    return m_pSrcInventory;
}

STORAGE_TYPE CNewUIPickedItem::GetSourceStorageType() const
{
    if (m_pSrcInventory)
    {
        const auto storageType = m_pSrcInventory->GetStorageType();
        if (storageType != STORAGE_TYPE::CHAOS_MIX)
        {
            return storageType;
        }

        return g_MixRecipeMgr.GetMixInventoryEquipmentIndex();
    }

    if (m_pPickedItem && m_pPickedItem->ex_src_type == ITEM_EX_SRC_EQUIPMENT)
    {
        return STORAGE_TYPE::INVENTORY;
    }

    return STORAGE_TYPE::UNDEFINED;
}

ITEM* SEASON3B::CNewUIPickedItem::GetItem() const
{
    return m_pPickedItem;
}

const POINT& SEASON3B::CNewUIPickedItem::GetPos() const
{
    return m_Pos;
}

const SIZE& SEASON3B::CNewUIPickedItem::GetSize() const
{
    return m_Size;
}

void SEASON3B::CNewUIPickedItem::GetRect(RECT& rcBox)
{
    rcBox.left   = m_Pos.x;
    rcBox.top    = m_Pos.y;
    rcBox.right  = rcBox.left + m_Size.cx;
    rcBox.bottom = rcBox.top + m_Size.cy;
}

int SEASON3B::CNewUIPickedItem::GetSourceLinealPos()
{
    if (m_pPickedItem == nullptr)
    {
        return -1;
    }

    if (m_pSrcInventory)
    {
        return m_pSrcInventory->GetIndex(m_pPickedItem->x, m_pPickedItem->y);
    }

    if (m_pPickedItem->ex_src_type > 0)
    {
        return m_pPickedItem->lineal_pos;
    }
    return -1;
}

bool SEASON3B::CNewUIPickedItem::GetTargetPos(CNewUIInventoryCtrl* pDest, int& iTargetColumnX, int& iTargetRowY)
{
    if (pDest != nullptr && m_pPickedItem != nullptr && m_pPickedItem->Type >= 0 && m_pPickedItem->Type < MAX_ITEM)
    {
        const ITEM_ATTRIBUTE* pItemAttr = &ItemAttribute[m_pPickedItem->Type];
        const int iPickedItemX = pDest->DragAnchorX(MouseX, pItemAttr->Width);
        const int             iPickedItemY = MouseY - ((pItemAttr->Height - 1) * INVENTORY_SQUARE_HEIGHT / 2);

        return pDest->GetSquarePosAtPt(iPickedItemX, iPickedItemY, iTargetColumnX, iTargetRowY);
    }
    return false;
}

int SEASON3B::CNewUIPickedItem::GetTargetLinealPos(CNewUIInventoryCtrl* pDest)
{
    int iTargetColumnX, iTargetRowY;
    if (GetTargetPos(pDest, iTargetColumnX, iTargetRowY))
    {
        return pDest->GetIndex(iTargetColumnX, iTargetRowY);
    }
    return -1;
}

bool SEASON3B::CNewUIPickedItem::IsVisible() const
{
    return m_bShow;
}

void SEASON3B::CNewUIPickedItem::ShowPickedItem()
{
    m_bShow = true;
}

void SEASON3B::CNewUIPickedItem::HidePickedItem()
{
    m_bShow = false;
}

void SEASON3B::CNewUIPickedItem::Render3D()
{
    if (m_pPickedItem && m_pPickedItem->Type >= 0)
    {
        m_Pos.x = MouseX - m_Size.cx / 2;
        m_Pos.y = MouseY - m_Size.cy / 2;
        RenderItem3D(m_Pos.x, m_Pos.y, m_Size.cx, m_Size.cy, m_pPickedItem->Type, m_pPickedItem->Level,
                     m_pPickedItem->ExcellentFlags, m_pPickedItem->AncientDiscriminator, true);
    }
}

CNewUIPickedItem* SEASON3B::CNewUIInventoryCtrl::ms_pPickedItem = nullptr;

CNewUIPickedItem* SEASON3B::CNewUIInventoryCtrl::GetPickedItem()
{
    return ms_pPickedItem;
}

bool SEASON3B::CNewUIInventoryCtrl::CreatePickedItem(CNewUIInventoryCtrl* pSrc, ITEM* pItem)
{
    if (g_pNewItemMng)
    {
        DeletePickedItem();
        CNewUIPickedItem* pPicked = new CNewUIPickedItem;
        if (!pPicked->Create(g_pNewItemMng, pSrc, pItem))
        {
            delete pPicked;
            return false;
        }
        ms_pPickedItem = pPicked;
        return true;
    }
    return false;
}

void SEASON3B::CNewUIInventoryCtrl::DeletePickedItem()
{
    if (ms_pPickedItem)
    {
        CNewUIInventoryCtrl* pOwner = ms_pPickedItem->GetOwnerInventory();
        if (pOwner)
        {
            pOwner->SetEventState(CNewUIInventoryCtrl::EVENT_NONE);
        }
    }

    SafeDelete(ms_pPickedItem);
}

void SEASON3B::CNewUIInventoryCtrl::BackupPickedItem()
{
    if (!ms_pPickedItem)
        return;
    auto* owner = ms_pPickedItem->GetOwnerInventory();
    auto* item = ms_pPickedItem->GetItem();
    if (!item)
    {
        DeletePickedItem();
        return;
    }
    if (owner)
    {
        if (owner->AddItem(item->x, item->y, item))
            DeletePickedItem();
        else
            owner->RequestInventoryRefresh();
        return;
    }
    if (item->ex_src_type != ITEM_EX_SRC_EQUIPMENT)
        return;
    RestorePickedEquipment(*item);
    DeletePickedItem();
}

void SEASON3B::CNewUIInventoryCtrl::RestorePickedEquipment(ITEM& item)
{
    if (!CharacterMachine || item.lineal_pos < 0 || item.lineal_pos >= MAX_EQUIPMENT_INDEX)
        return;
    auto* slot = &CharacterMachine->Equipment[item.lineal_pos];
    memcpy(slot, &item, sizeof(ITEM));
    if (g_pMyInventory)
        g_pMyInventory->CreateEquippingEffect(slot);
    if (slot->Type != ITEM_DARK_RAVEN_ITEM || gMapManager.InChaosCastle() || !Hero)
        return;
    PET_INFO* info = giPetManager::GetPetInfo(slot);
    giPetManager::CreatePetDarkSpirit_Now(Hero);
    if (Hero->m_pPet)
        static_cast<CSPetSystem*>(Hero->m_pPet)->SetPetInfo(info);
}

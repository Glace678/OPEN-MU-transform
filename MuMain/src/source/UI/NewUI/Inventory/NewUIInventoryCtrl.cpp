//////////////////////////////////////////////////////////////////////
// NewUIInventoryCtrl.cpp: implementation of the CNewUIInventoryCtrl class.
//////////////////////////////////////////////////////////////////////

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

SEASON3B::CNewUIInventoryCtrl::CNewUIInventoryCtrl()
{
    Init();
}

SEASON3B::CNewUIInventoryCtrl::~CNewUIInventoryCtrl()
{
    Release();
}

void SEASON3B::CNewUIInventoryCtrl::Init()
{
    m_pNew3DRenderMng = nullptr;
    m_pNewItemMng     = nullptr;
    m_pOwner          = nullptr;
    m_Pos.x = m_Pos.y = 0;
    m_Size.cx = m_Size.cy = 0;
    m_nColumn = m_nRow    = 0;
    m_grid = {};
    m_refreshDebounce = {};
    m_EventState          = EVENT_NONE;
    m_iPointedSquareIndex = -1;
    m_bShow               = true;
    m_bLock               = false;
    m_ToolTipType         = TOOLTIP_TYPE_INVENTORY;
    m_pToolTipItem        = nullptr;
    m_bRepairMode         = false;
    m_bCanPushItem        = true;
    Vector(0.1f, 0.4f, 0.8f, m_afColorStateNormal);
    Vector(1.f, 0.2f, 0.2f, m_afColorStateWarning);
}

void SEASON3B::CNewUIInventoryCtrl::LoadImages()
{
    LoadBitmap(L"Interface\\newui_item_box.tga", IMAGE_ITEM_SQUARE);
    LoadBitmap(L"Interface\\newui_item_table01(L).tga", IMAGE_ITEM_TABLE_TOP_LEFT);
    LoadBitmap(L"Interface\\newui_item_table01(R).tga", IMAGE_ITEM_TABLE_TOP_RIGHT);
    LoadBitmap(L"Interface\\newui_item_table02(L).tga", IMAGE_ITEM_TABLE_BOTTOM_LEFT);
    LoadBitmap(L"Interface\\newui_item_table02(R).tga", IMAGE_ITEM_TABLE_BOTTOM_RIGHT);
    LoadBitmap(L"Interface\\newui_item_table03(Up).tga", IMAGE_ITEM_TABLE_TOP_PIXEL);
    LoadBitmap(L"Interface\\newui_item_table03(Dw).tga", IMAGE_ITEM_TABLE_BOTTOM_PIXEL);
    LoadBitmap(L"Interface\\newui_item_table03(L).tga", IMAGE_ITEM_TABLE_LEFT_PIXEL);
    LoadBitmap(L"Interface\\newui_item_table03(R).tga", IMAGE_ITEM_TABLE_RIGHT_PIXEL);

#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    LoadBitmap(L"Interface\\newui_inven_usebox_01.tga", IMAGE_ITEM_SQUARE_FOR_1_BY_1);
    LoadBitmap(L"Interface\\newui_inven_usebox_02.tga", IMAGE_ITEM_SQUARE_TOP_RECT);
    LoadBitmap(L"Interface\\newui_inven_usebox_03.tga", IMAGE_ITEM_SQUARE_BOTTOM_RECT);
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
}

void SEASON3B::CNewUIInventoryCtrl::UnloadImages()
{
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    DeleteBitmap(IMAGE_ITEM_SQUARE_BOTTOM_RECT);
    DeleteBitmap(IMAGE_ITEM_SQUARE_TOP_RECT);
    DeleteBitmap(IMAGE_ITEM_SQUARE_FOR_1_BY_1);
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY

    DeleteBitmap(IMAGE_ITEM_TABLE_RIGHT_PIXEL);
    DeleteBitmap(IMAGE_ITEM_TABLE_LEFT_PIXEL);
    DeleteBitmap(IMAGE_ITEM_TABLE_BOTTOM_PIXEL);
    DeleteBitmap(IMAGE_ITEM_TABLE_TOP_PIXEL);
    DeleteBitmap(IMAGE_ITEM_TABLE_BOTTOM_RIGHT);
    DeleteBitmap(IMAGE_ITEM_TABLE_BOTTOM_LEFT);
    DeleteBitmap(IMAGE_ITEM_TABLE_TOP_RIGHT);
    DeleteBitmap(IMAGE_ITEM_TABLE_TOP_LEFT);
    DeleteBitmap(IMAGE_ITEM_SQUARE);
}

void SEASON3B::CNewUIInventoryCtrl::SetItemColorState(ITEM* pItem)
{
    if (pItem == nullptr || pItem->Type < 0 || pItem->Type >= MAX_ITEM)
    {
        return;
    }

    if (pItem->byColorState == ITEM_COLOR_TRADE_WARNING)
    {
        return;
    }

    ITEM_ATTRIBUTE* pItemAttr      = &ItemAttribute[pItem->Type];
    const int       iLevel         = pItem->Level;
    const int       iMaxDurability = CalcMaxDurability(pItem, pItemAttr, iLevel);

    if (pItem->Durability <= 0)
    {
        pItem->byColorState = ITEM_COLOR_DURABILITY_100;
    }
    else if (pItem->Durability <= (iMaxDurability * 0.2f))
    {
        pItem->byColorState = ITEM_COLOR_DURABILITY_80;
    }
    else if (pItem->Durability <= (iMaxDurability * 0.3f))
    {
        pItem->byColorState = ITEM_COLOR_DURABILITY_70;
    }
    else if (pItem->Durability <= (iMaxDurability * 0.5f))
    {
        pItem->byColorState = ITEM_COLOR_DURABILITY_50;
    }
    else
    {
        pItem->byColorState = ITEM_COLOR_NORMAL;
    }
}

bool SEASON3B::CNewUIInventoryCtrl::CanChangeItemColorState(ITEM* pItem)
{
    if (pItem == nullptr)
    {
        return false;
    }

    if (pItem->Type < ITEM_WING)
    {
        return true;
    }

    if (pItem->Type == ITEM_BOLT || pItem->Type == ITEM_ARROWS)
    {
        return false;
    }

    if (pItem->Type == ITEM_WIZARDS_RING && (pItem->Level == 1 || pItem->Level == 2))
    {
        return false;
    }

    if (pItem->Type >= ITEM_RING_OF_ICE && pItem->Type <= ITEM_RING_OF_POISON ||
        pItem->Type == ITEM_TRANSFORMATION_RING ||
        pItem->Type >= ITEM_PENDANT_OF_LIGHTING && pItem->Type <= ITEM_PENDANT_OF_FIRE ||
        pItem->Type == ITEM_WIZARDS_RING ||
        pItem->Type >= ITEM_RING_OF_FIRE && pItem->Type <= ITEM_PENDANT_OF_ABILITY ||
        pItem->Type >= ITEM_MOONSTONE_PENDANT && pItem->Type <= ITEM_GAME_MASTER_TRANSFORMATION_RING
#ifdef PJH_ADD_PANDA_CHANGERING
        || pItem->Type == ITEM_PANDA_TRANSFORMATION_RING
#endif  //PJH_ADD_PANDA_CHANGERING
        || pItem->Type == ITEM_SKELETON_TRANSFORMATION_RING || pItem->Type == ITEM_PET_PANDA ||
        pItem->Type == ITEM_DEMON || pItem->Type == ITEM_SPIRIT_OF_GUARDIAN || pItem->Type == ITEM_PET_SKELETON ||
        pItem->Type == ITEM_HELPER + 107 || pItem->Type == ITEM_HELPER + 109 || pItem->Type == ITEM_HELPER + 110 ||
        pItem->Type == ITEM_HELPER + 111 || pItem->Type == ITEM_HELPER + 112 || pItem->Type == ITEM_HELPER + 113 ||
        pItem->Type == ITEM_HELPER + 114 || pItem->Type == ITEM_HELPER + 115
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        || g_pMyInventory->IsInvenItem(pItem->Type)
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
    )
    {
        return true;
    }

    if (pItem->Type >= ITEM_HELPER && pItem->Type <= ITEM_DARK_RAVEN_ITEM || pItem->Type == ITEM_HORN_OF_FENRIR ||
        pItem->Type == ITEM_PET_UNICORN)
    {
        return true;
    }

    if (IsWingItem(pItem) == true)
    {
        return true;
    }

    return false;
}

bool SEASON3B::CNewUIInventoryCtrl::Create(STORAGE_TYPE storageType, CNewUI3DRenderMng* pNew3DRenderMng,
                                           CNewUIItemMng* pNewItemMng, CNewUIObj* pOwner, int x, int y, int nColumn,
                                           int nRow, int nIndexOffset)
{
    m_StorageType  = storageType;
    m_nIndexOffset = nIndexOffset;
    if (m_grid.Ready() || !m_vecItem.empty())
        return false;
    if (!pNew3DRenderMng || !pNewItemMng || nColumn > INT_MAX / INVENTORY_SQUARE_WIDTH
        || nRow > INT_MAX / INVENTORY_SQUARE_HEIGHT || !m_grid.Reset(nColumn, nRow))
        return false;

    m_pNew3DRenderMng = pNew3DRenderMng;
    m_pNew3DRenderMng->Add3DRenderObj(this, INVENTORY_CAMERA_Z_ORDER);

    m_pNewItemMng     = pNewItemMng;
    m_pOwner          = pOwner;
    m_Pos.x           = x;
    m_Pos.y           = y;
    m_Size.cx         = nColumn * INVENTORY_SQUARE_WIDTH;
    m_Size.cy         = nRow * INVENTORY_SQUARE_HEIGHT;
    m_nColumn         = nColumn;
    m_nRow            = nRow;

    LoadImages();

    if (m_StorageType == STORAGE_TYPE::UNDEFINED)
    {
        LockInventory();
    }

    return true;
}
void SEASON3B::CNewUIInventoryCtrl::Release()
{
    UI::Items::Touch::CancelItemContactForOwner(this);
    if (m_pNew3DRenderMng)
        m_pNew3DRenderMng->DeleteUI2DEffectObject(UI2DEffectCallback);

    RemoveAllItems();
    if (m_grid.Ready())
        UnloadImages();

    if (m_pNew3DRenderMng)
        m_pNew3DRenderMng->Remove3DRenderObj(this);

    Init();
}

void SEASON3B::CNewUIInventoryCtrl::SetSquareColorNormal(float fRed, float fGreen, float fBlue)
{
    Vector(fRed, fGreen, fBlue, m_afColorStateNormal);
}

void SEASON3B::CNewUIInventoryCtrl::GetSquareColorNormal(float* pfParams) const
{
    Vector(m_afColorStateNormal[0], m_afColorStateNormal[1], m_afColorStateNormal[2], pfParams);
}

void SEASON3B::CNewUIInventoryCtrl::SetSquareColorWarning(float fRed, float fGreen, float fBlue)
{
    Vector(fRed, fGreen, fBlue, m_afColorStateWarning);
}

void SEASON3B::CNewUIInventoryCtrl::GetSquareColorWarning(float* pfParams) const
{
    Vector(m_afColorStateWarning[0], m_afColorStateWarning[1], m_afColorStateWarning[2], pfParams);
}

bool SEASON3B::CNewUIInventoryCtrl::UpdateMouseEvent()
{
    if (m_EventState == EVENT_NONE && SEASON3B::IsNone(VK_LBUTTON) && m_iPointedSquareIndex != -1)
    {
        m_EventState = EVENT_HOVER;
    }
    else if (m_EventState == EVENT_HOVER && SEASON3B::IsRelease(VK_LBUTTON) && m_iPointedSquareIndex != -1 &&
             nullptr == GetPickedItem() && false == IsLocked() && m_bRepairMode == false)
    {
        m_EventState = EVENT_PICKING;
        ITEM* pItem  = this->FindItem(m_iPointedSquareIndex);
        if (pItem)
        {
            if (CreatePickedItem(this, pItem))
            {
                RemoveItem(pItem);
                return false;
            }
        }
    }
    else if (m_EventState == EVENT_HOVER && SEASON3B::IsNone(VK_LBUTTON) && m_iPointedSquareIndex != -1 &&
             nullptr == GetPickedItem() && m_grid.Ready() && g_pNewUIMng)
    {
        const int slotIndex = m_iPointedSquareIndex - m_nIndexOffset;
        if (slotIndex >= 0 && slotIndex < m_nColumn * m_nRow && m_grid.KeyAt(slotIndex) > 1)
        {
            ITEM* pItem = this->FindItem(m_iPointedSquareIndex);
            if (pItem != nullptr && pItem != m_pToolTipItem)
            {
                UpdateItemToolTip(pItem);
            }
        }
    }
    return true;
}

bool SEASON3B::CNewUIInventoryCtrl::Update()
{
    if (IsVisible())
    {
        UpdateProcess();
    }
    return true;
}

void SEASON3B::CNewUIInventoryCtrl::UpdateProcess()
{
    const int iCurSquareIndex = GetIndexAtPt(MouseX, MouseY);
    if (iCurSquareIndex != m_iPointedSquareIndex)
    {
        if ((GetPickedItem() == nullptr) && (g_pMyShopInventory->IsEnableInputValueTextBox() == false))
            giPetManager::InitItemBackup();
        m_iPointedSquareIndex = iCurSquareIndex;
    }

    bool hasValidPointedItem = false;
    if (m_iPointedSquareIndex != -1)
    {
        hasValidPointedItem = this->FindItem(m_iPointedSquareIndex) != nullptr;
    }

    if (m_iPointedSquareIndex == -1 || !hasValidPointedItem)
    {
        m_EventState = EVENT_NONE;
        DeleteItemToolTip();
    }
}

void SEASON3B::CNewUIInventoryCtrl::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;
}

const POINT& SEASON3B::CNewUIInventoryCtrl::GetPos() const
{
    return m_Pos;
}

int SEASON3B::CNewUIInventoryCtrl::GetNumberOfColumn() const
{
    return m_nColumn;
}

int SEASON3B::CNewUIInventoryCtrl::GetNumberOfRow() const
{
    return m_nRow;
}

float SEASON3B::CNewUIInventoryCtrl::MapGridX(float artX) const
{
    if (m_panelRightEdge < 0)
        return artX;
    return UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y).AtRightEdge(m_panelRightEdge).X(artX);
}

float SEASON3B::CNewUIInventoryCtrl::MapGridWidth(float artWidth) const
{
    if (m_panelRightEdge < 0)
        return artWidth;
    return UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y).W(artWidth);
}

int SEASON3B::CNewUIInventoryCtrl::DragAnchorX(int screenX, int itemColumns) const
{
    return screenX - static_cast<int>(std::lround(MapGridWidth((itemColumns - 1) * INVENTORY_SQUARE_WIDTH * 0.5f)));
}

int SEASON3B::CNewUIInventoryCtrl::ColumnAt(int screenX) const
{
    const float cellWidth = MapGridWidth(INVENTORY_SQUARE_WIDTH);
    const float left = MapGridX(m_Pos.x);
    const int guess = static_cast<int>(std::floor((screenX - left) / cellWidth));
    // Endpoint rounding is shared with GetRect and button interaction.
    const int high = static_cast<int>(std::lround(MapGridX(m_Pos.x + (guess + 1) * INVENTORY_SQUARE_WIDTH)));
    if (screenX >= high)
        return guess + 1;
    return guess;
}

void SEASON3B::CNewUIInventoryCtrl::GetRect(RECT& rcBox)
{
    rcBox.left   = static_cast<long>(std::lround(MapGridX(m_Pos.x)));
    rcBox.top    = m_Pos.y;
    rcBox.right  = static_cast<long>(std::lround(MapGridX(m_Pos.x + m_Size.cx)));
    rcBox.bottom = rcBox.top + m_Size.cy;
}

CNewUIInventoryCtrl::EVENT_STATE SEASON3B::CNewUIInventoryCtrl::GetEventState()
{
    return m_EventState;
}

CNewUIObj* SEASON3B::CNewUIInventoryCtrl::GetOwner() const
{
    return m_pOwner;
}

bool SEASON3B::CNewUIInventoryCtrl::IsVisible() const
{
    if (m_pOwner)
        return (m_pOwner->IsVisible() && m_bShow);
    return m_bShow;
}

void SEASON3B::CNewUIInventoryCtrl::ShowInventory()
{
    m_bShow = true;
}

void SEASON3B::CNewUIInventoryCtrl::HideInventory()
{
    UI::Items::Touch::CancelItemContactForOwner(this);
    m_bShow = false;
}

bool SEASON3B::CNewUIInventoryCtrl::IsLocked() const
{
    return m_bLock;
}

void SEASON3B::CNewUIInventoryCtrl::LockInventory()
{
    UI::Items::Touch::CancelItemContactForOwner(this);
    m_bLock = true;
}

void SEASON3B::CNewUIInventoryCtrl::UnlockInventory()
{
    m_bLock = false;
}

int SEASON3B::CNewUIInventoryCtrl::GetIndexAtPt(int x, int y)
{
    int iColumnX, iRowY;
    if (GetSquarePosAtPt(x, y, iColumnX, iRowY))
        return iRowY * m_nColumn + iColumnX + m_nIndexOffset;
    return -1;
}

bool SEASON3B::CNewUIInventoryCtrl::GetSquarePosAtPt(int x, int y, int& iColumnX, int& iRowY)
{
    RECT rcBox;
    GetRect(rcBox);

    if (x < rcBox.left || x >= rcBox.right || y < rcBox.top || y >= rcBox.bottom)
        return false;

    iColumnX = ColumnAt(x);
    iRowY    = (y - rcBox.top) / INVENTORY_SQUARE_HEIGHT;

    return true;
}

bool SEASON3B::CNewUIInventoryCtrl::CheckPtInRect(int x, int y)
{
    RECT rcSquare;
    GetRect(rcSquare);

    if (x < rcSquare.left || x >= rcSquare.right || y < rcSquare.top || y >= rcSquare.bottom)
        return false;
    return true;
}

bool SEASON3B::CNewUIInventoryCtrl::CheckRectInRect(const RECT& rcBox)
{
    RECT rcSquare;
    GetRect(rcSquare);

    if (rcBox.left >= rcSquare.left && rcBox.right <= rcSquare.right && rcBox.top >= rcSquare.top &&
        rcBox.bottom <= rcSquare.bottom)
        return true;
    return false;
}

void SEASON3B::CNewUIInventoryCtrl::SetToolTipType(TOOLTIP_TYPE ToolTipType)
{
    m_ToolTipType = ToolTipType;
}

void SEASON3B::CNewUIInventoryCtrl::UpdateItemToolTip(ITEM* item)
{
    CreateItemToolTip(item);
    if (m_pToolTipItem == nullptr || (item->Type != ITEM_DARK_HORSE_ITEM && item->Type != ITEM_DARK_RAVEN_ITEM))
        return;

    const auto& attributes = ItemAttribute[m_pToolTipItem->Type];
    const int   targetX =
        static_cast<int>(std::lround(MapGridX(m_Pos.x + m_pToolTipItem->x * INVENTORY_SQUARE_WIDTH +
                                            attributes.Width * INVENTORY_SQUARE_WIDTH * 0.5f)));
    const int targetY = m_Pos.y + m_pToolTipItem->y * INVENTORY_SQUARE_HEIGHT;
    giPetManager::RequestPetInfo(targetX, targetY, item);
}

void SEASON3B::CNewUIInventoryCtrl::CreateItemToolTip(ITEM* pItem)
{
    if (m_pToolTipItem)
        DeleteItemToolTip();

    if (g_pNewItemMng)
        m_pToolTipItem = g_pNewItemMng->CreateItem(pItem);
}

void SEASON3B::CNewUIInventoryCtrl::DeleteItemToolTip()
{
    if (m_pToolTipItem && g_pNewItemMng)
    {
        g_pNewItemMng->DeleteItem(m_pToolTipItem);
        m_pToolTipItem = nullptr;
    }
}

void SEASON3B::CNewUIInventoryCtrl::SetRepairMode(bool bRepair)
{
    if (bRepair)
        UI::Items::Touch::CancelItemContactForOwner(this);
    m_bRepairMode = bRepair;

    if (m_bRepairMode == true)
    {
        SetToolTipType(TOOLTIP_TYPE_REPAIR);
    }
    else
    {
        SetToolTipType(TOOLTIP_TYPE_INVENTORY);
    }
}

bool SEASON3B::CNewUIInventoryCtrl::IsRepairMode()
{
    return m_bRepairMode;
}

void SEASON3B::CNewUIInventoryCtrl::SetEventState(EVENT_STATE es)
{
    m_EventState = es;
}

void SEASON3B::CNewUIPickedItem::Release()
{
    if (g_pNewUI3DRenderMng)
        g_pNewUI3DRenderMng->Remove3DRenderObj(this);
    if (m_pNewItemMng)
        m_pNewItemMng->DeleteDuplicatedItem(m_pPickedItem);
    m_pPickedItem   = nullptr;
    m_pNewItemMng   = nullptr;
    m_pSrcInventory = nullptr;
    m_bShow         = true;
}

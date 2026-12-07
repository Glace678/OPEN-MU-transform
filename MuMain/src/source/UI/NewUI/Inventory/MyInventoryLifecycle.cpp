// Purpose: Own the inventory control and its window lifecycle.
// Entry points: Create, Release, frame movement, and window rendering.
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

CNewUIMyInventory::CNewUIMyInventory()
{
    m_pNewUIMng         = nullptr;
    m_pNewUI3DRenderMng = nullptr;
    m_pNewInventoryCtrl = nullptr;
    m_Pos.x = m_Pos.y = 0;

    memset(&m_EquipmentSlots, 0, sizeof(EQUIPMENT_ITEM) * MAX_EQUIPMENT_INDEX);
    m_iPointedSlot = -1;

    m_MyShopMode       = MYSHOP_MODE_OPEN;
    m_RepairMode       = REPAIR_MODE_OFF;
    m_dwStandbyItemKey = 0;

    m_bRepairEnableLevel = false;
    m_bMyShopOpen        = false;
}

CNewUIMyInventory::~CNewUIMyInventory()
{
    Release();
}

bool CNewUIMyInventory::Create(CNewUIManager* pNewUIMng, CNewUI3DRenderMng* pNewUI3DRenderMng, int x, int y)
{
    if (nullptr == pNewUIMng || nullptr == pNewUI3DRenderMng || nullptr == g_pNewItemMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(INTERFACE_INVENTORY, this);

    m_pNewUI3DRenderMng = pNewUI3DRenderMng;
    m_pNewUI3DRenderMng->Add3DRenderObj(this, INVENTORY_CAMERA_Z_ORDER);

    m_pNewInventoryCtrl = new CNewUIInventoryCtrl;
    if (false == m_pNewInventoryCtrl->Create(STORAGE_TYPE::INVENTORY, m_pNewUI3DRenderMng, g_pNewItemMng, this, x + 15,
                                             y + 200, 8, 8, MAX_EQUIPMENT))
    {
        SafeDelete(m_pNewInventoryCtrl);
        m_pNewUI3DRenderMng->Remove3DRenderObj(this);
        m_pNewUI3DRenderMng = nullptr;
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = nullptr;
        return false;
    }

    m_ActionController.SetContext(this);

    SetPos(x, y);
    LoadImages();
    SetEquipmentSlotInfo();
    SetButtonInfo();
    Show(false);
    return true;
}

void CNewUIMyInventory::Release()
{
    if (m_pNewUI3DRenderMng)
        m_pNewUI3DRenderMng->DeleteUI2DEffectObject(UI2DEffectCallback);

    UnequipAllItems();
    DeleteAllItems();

    SafeDelete(m_pNewInventoryCtrl);

    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->Remove3DRenderObj(this);
        m_pNewUI3DRenderMng = nullptr;
    }
    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = nullptr;
    }
}

void CNewUIMyInventory::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;

    SetEquipmentSlotInfo();

    m_pNewInventoryCtrl->SetPos(x + 15, y + 200);
    m_pNewInventoryCtrl->SetPanelRightEdge(x + INVENTORY_WIDTH);
    const auto panel = UI::Layout::SidePanel(x + INVENTORY_WIDTH);
    panel.Button(m_BtnExit, x + 13, y + 391, 36, 29);
    panel.Button(m_BtnRepair, x + 50, y + 391, 36, 29);
    panel.Button(m_BtnMyShop, x + 87, y + 391, 36, 29);
    panel.Button(m_BtnExpand, x + 124, y + 391, 36, 29);
}

const POINT& CNewUIMyInventory::GetPos() const
{
    return m_Pos;
}

SEASON3B::REPAIR_MODE CNewUIMyInventory::GetRepairMode() const
{
    return m_RepairMode;
}

void CNewUIMyInventory::SetRepairMode(bool bRepair)
{
    if (bRepair)
    {
        m_RepairMode = REPAIR_MODE_ON;
        if (m_pNewInventoryCtrl)
        {
            m_pNewInventoryCtrl->SetRepairMode(true);
        }
    }
    else
    {
        m_RepairMode = REPAIR_MODE_OFF;
        if (m_pNewInventoryCtrl)
        {
            m_pNewInventoryCtrl->SetRepairMode(false);
        }
    }
}

bool CNewUIMyInventory::Update()
{
    if (m_pNewInventoryCtrl && false == m_pNewInventoryCtrl->Update())
    {
        return false;
    }

    if (IsVisible())
    {
        m_iPointedSlot = GetEquipmentSlotAt(MouseX, MouseY);
    }
    return true;
}

bool CNewUIMyInventory::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderInventoryDetails();
    RenderSetOption();
    RenderSocketOption();
    RenderButtons();

    if (m_pNewInventoryCtrl)
        m_pNewInventoryCtrl->Render();

    RenderEquippedItem();
    DisableAlphaBlend();
    return true;
}

bool CNewUIMyInventory::IsVisible() const
{
    return CNewUIObj::IsVisible();
}

void CNewUIMyInventory::OpenningProcess()
{
    SetRepairMode(false);

    m_MyShopMode = MYSHOP_MODE_OPEN;
    ChangeMyShopButtonStateOpen();

    const WORD wLevel = CharacterAttribute->Level;

    if (wLevel >= 50)
    {
        m_bRepairEnableLevel = true;
    }
    else
    {
        m_bRepairEnableLevel = false;
    }

    if (wLevel >= 6)
    {
        m_bMyShopOpen = true;
    }
    else
    {
        m_bMyShopOpen = false;
    }

    if (g_QuestMng.IsIndexInCurQuestIndexList(0x1000F))
    {
        if (g_QuestMng.IsEPRequestRewardState(0x1000F))
        {
            SocketClient->ToGameServer()->SendQuestClientActionRequest(1, 0x0F);
            g_QuestMng.SetEPRequestRewardState(0x1000F, false);
        }
    }
}

void CNewUIMyInventory::ClosingProcess()
{
    m_pNewInventoryCtrl->BackupPickedItem();
    RepairEnable = 0;
    SetRepairMode(false);
}

float CNewUIMyInventory::GetLayerDepth()
{
    return 4.2f;
}

void CNewUIMyInventory::SetButtonInfo()
{
    m_BtnExit.ChangeButtonImgState(true, IMAGE_INVENTORY_EXIT_BTN, false);
    m_BtnExit.ChangeToolTipText(&I18N::Game::CloseIV, true);

    m_BtnRepair.ChangeButtonImgState(true, IMAGE_INVENTORY_REPAIR_BTN, false);
    m_BtnRepair.ChangeToolTipText(&I18N::Game::RepairL, true);

    m_BtnMyShop.ChangeButtonImgState(true, IMAGE_INVENTORY_MYSHOP_OPEN_BTN, false);
    m_BtnMyShop.ChangeToolTipText(&I18N::Game::OpenPersonalStoreS, true);

    m_BtnExpand.ChangeButtonImgState(true, IMAGE_INVENTORY_EXPAND_BTN, false);
    m_BtnExpand.ChangeToolTipText(&I18N::Game::OpenExpandedInventoryK, true);
}

void CNewUIMyInventory::LoadImages() const
{
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_INVENTORY_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back01.tga", IMAGE_INVENTORY_BACK_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back04.tga", IMAGE_INVENTORY_BACK_TOP2, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-L.tga", IMAGE_INVENTORY_BACK_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-R.tga", IMAGE_INVENTORY_BACK_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back03.tga", IMAGE_INVENTORY_BACK_BOTTOM, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_boots.tga", IMAGE_INVENTORY_ITEM_BOOT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_cap.tga", IMAGE_INVENTORY_ITEM_HELM, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_fairy.tga", IMAGE_INVENTORY_ITEM_FAIRY, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_wing.tga", IMAGE_INVENTORY_ITEM_WING, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_weapon(L).tga", IMAGE_INVENTORY_ITEM_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_weapon(R).tga", IMAGE_INVENTORY_ITEM_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_upper.tga", IMAGE_INVENTORY_ITEM_ARMOR, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_gloves.tga", IMAGE_INVENTORY_ITEM_GLOVES, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_lower.tga", IMAGE_INVENTORY_ITEM_PANTS, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_ring.tga", IMAGE_INVENTORY_ITEM_RING, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_necklace.tga", IMAGE_INVENTORY_ITEM_NECKLACE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_money.tga", IMAGE_INVENTORY_MONEY, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_exit_00.tga", IMAGE_INVENTORY_EXIT_BTN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_repair_00.tga", IMAGE_INVENTORY_REPAIR_BTN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_expansion_btn.tga", IMAGE_INVENTORY_EXPAND_BTN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_Bt_openshop.tga", IMAGE_INVENTORY_MYSHOP_OPEN_BTN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_Bt_closeshop.tga", IMAGE_INVENTORY_MYSHOP_CLOSE_BTN, GL_LINEAR);
}

void CNewUIMyInventory::UnloadImages()
{
    DeleteBitmap(IMAGE_INVENTORY_MYSHOP_CLOSE_BTN);
    DeleteBitmap(IMAGE_INVENTORY_MYSHOP_OPEN_BTN);
    DeleteBitmap(IMAGE_INVENTORY_REPAIR_BTN);
    DeleteBitmap(IMAGE_INVENTORY_EXIT_BTN);
    DeleteBitmap(IMAGE_INVENTORY_MONEY);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_NECKLACE);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_RING);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_PANTS);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_GLOVES);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_ARMOR);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_RIGHT);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_LEFT);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_WING);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_FAIRY);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_HELM);
    DeleteBitmap(IMAGE_INVENTORY_ITEM_BOOT);
    DeleteBitmap(IMAGE_INVENTORY_BACK_BOTTOM);
    DeleteBitmap(IMAGE_INVENTORY_BACK_RIGHT);
    DeleteBitmap(IMAGE_INVENTORY_BACK_LEFT);
    DeleteBitmap(IMAGE_INVENTORY_BACK_TOP2);
    DeleteBitmap(IMAGE_INVENTORY_BACK_TOP);
    DeleteBitmap(IMAGE_INVENTORY_BACK);
    DeleteBitmap(IMAGE_INVENTORY_EXPAND_BTN);
}

void CNewUIMyInventory::RenderFrame() const
{
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    const auto x = static_cast<float>(m_Pos.x);
    const auto y = static_cast<float>(m_Pos.y);

    panel.Image(IMAGE_INVENTORY_BACK, x, y, INVENTORY_WIDTH, INVENTORY_HEIGHT);
    panel.Image(IMAGE_INVENTORY_BACK_TOP2, x, y, 190.f, 64.f);
    panel.Image(IMAGE_INVENTORY_BACK_LEFT, x, y + 64, 21.f, 320.f);
    panel.Image(IMAGE_INVENTORY_BACK_RIGHT, x + INVENTORY_WIDTH - 21, y + 64, 21.f, 320.f);
    panel.Image(IMAGE_INVENTORY_BACK_BOTTOM, x, y + INVENTORY_HEIGHT - 45, 190.f, 45.f);
}

void CNewUIMyInventory::RenderButtons()
{
    EnableAlphaTest();

    if (g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP) == false && g_pNewUISystem->IsVisible(INTERFACE_TRADE) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_DEVILSQUARE) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_BLOODCASTLE) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_MIXINVENTORY) == false &&
        g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_STORAGE) == false)
    {
        if (m_bRepairEnableLevel == true)
        {
            m_BtnRepair.Render();
        }
        if (m_bMyShopOpen == true)
        {
            m_BtnMyShop.Render();
        }
    }
    m_BtnExit.Render();
    m_BtnExpand.Render();

    DisableAlphaBlend();
}

void CNewUIMyInventory::RenderInventoryDetails() const
{
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    EnableAlphaTest();

    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    panel.Text(m_Pos.x + 6, m_Pos.y + 12, I18N::Game::Inventory, INVENTORY_WIDTH - 12, 12,
                              RT3_SORT_CENTER_FIT);

    panel.Image(IMAGE_INVENTORY_MONEY, m_Pos.x + 11, m_Pos.y + 364, 170.f, 26.f);

    const DWORD dwZen = CharacterMachine->Gold;

    wchar_t Text[256] = {
        0,
    };
    ConvertGold(dwZen, Text);

    g_pRenderText->SetTextColor(getGoldColor(dwZen));
    constexpr int kZenLabelInset = 50;
    constexpr int kZenFieldRight = 175;
    panel.Text(m_Pos.x + kZenLabelInset, m_Pos.y + 369, Text, kZenFieldRight - kZenLabelInset, 15,
                              RT3_SORT_LEFT_FIT);

    g_pRenderText->SetFont(g_hFont);

    DisableAlphaBlend();
}

bool CNewUIMyInventory::BtnProcess()
{
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    // Top-right corner close "X" (shared frame): hides + swallows the click.
    if (panel.CloseCorner(*g_pNewUISystem, m_Pos.x, m_Pos.y, INTERFACE_INVENTORY))
        return true;
    if (m_BtnExit.UpdateMouseEvent())
    {
        if (g_pNewUISystem->IsVisible(INTERFACE_MYSHOP_INVENTORY))
        {
            g_pNewUISystem->Hide(INTERFACE_MYSHOP_INVENTORY);
        }
        g_pNewUISystem->Hide(INTERFACE_INVENTORY);
        return true;
    }

    if (m_BtnExpand.UpdateMouseEvent())
    {
        g_pNewUISystem->Toggle(INTERFACE_INVENTORY_EXT);
        return true;
    }

    if (g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP) == false && g_pNewUISystem->IsVisible(INTERFACE_TRADE) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_DEVILSQUARE) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_BLOODCASTLE) == false &&
        g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_MIXINVENTORY) == false &&
        g_pNewUISystem->IsVisible(INTERFACE_STORAGE) == false)
    {
        if (m_bRepairEnableLevel == true && m_BtnRepair.UpdateMouseEvent() == true)
        {
            ToggleRepairMode();
            return true;
        }

        if (m_bMyShopOpen == true && m_BtnMyShop.UpdateMouseEvent() == true)
        {
            if (m_MyShopMode == MYSHOP_MODE_OPEN)
            {
                ChangeMyShopButtonStateClose();
                g_pNewUISystem->Show(INTERFACE_MYSHOP_INVENTORY);
            }
            else if (m_MyShopMode == MYSHOP_MODE_CLOSE)
            {
                ChangeMyShopButtonStateOpen();
                g_pNewUISystem->Hide(INTERFACE_MYSHOP_INVENTORY);
                g_pNewUISystem->Hide(INTERFACE_PURCHASESHOP_INVENTORY);
            }

            return true;
        }
    }

    return false;
}

// Purpose: Own the recipe inventory window and assets.
// Entry points: Create, close, move, and draw the mix window.
// Collaborators: The inventory window, item model, and panel geometry.
// Invariant: Input and draw ordering preserve the existing inventory contract.
#include "stdafx.h"
#include "UI/NewUI/Inventory/NewUIMixInventory.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "GameLogic/Items/MixMgr.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "Network/Server/SocketSystem.h"

using namespace SEASON3B;

CNewUIMixInventory::CNewUIMixInventory()
{
    m_pNewUIMng         = NULL;
    m_pNewInventoryCtrl = NULL;
    m_Pos.x = m_Pos.y = 0;
    m_iMixState       = MIX_READY;
    m_iMixEffectTimer = 0;
}

CNewUIMixInventory::~CNewUIMixInventory()
{
    Release();
}

bool CNewUIMixInventory::Create(CNewUIManager* pNewUIMng, int x, int y)
{
    if (NULL == pNewUIMng || NULL == g_pNewUI3DRenderMng || NULL == g_pNewItemMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_MIXINVENTORY, this);

    m_pNewInventoryCtrl = new CNewUIInventoryCtrl;
    if (false == m_pNewInventoryCtrl->Create(STORAGE_TYPE::CHAOS_MIX, g_pNewUI3DRenderMng, g_pNewItemMng, this, x + 15,
                                             y + 110, 8, 4))
    {
        SafeDelete(m_pNewInventoryCtrl);
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
        return false;
    }

    SetPos(x, y);

    LoadImages();

    m_BtnMix.ChangeButtonImgState(true, IMAGE_MIXINVENTORY_MIXBTN, false);
    m_BtnMix.ChangeButtonInfo(m_Pos.x + INVENTORY_WIDTH * 0.5f - 22.f, m_Pos.y + 380, 44.f, 35.f);
    m_BtnMix.ChangeToolTipText(&I18N::Game::Combining, true);

    m_pNewInventoryCtrl->GetSquareColorNormal(m_fInventoryColor);
    m_pNewInventoryCtrl->GetSquareColorWarning(m_fInventoryWarningColor);

    Show(false);

    return true;
}

void CNewUIMixInventory::Release()
{
    SafeDelete(m_pNewInventoryCtrl);

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
    if (g_pNewUI3DRenderMng)
        g_pNewUI3DRenderMng->DeleteUI2DEffectObject(UI2DEffectCallback);
}

void CNewUIMixInventory::SetMixState(int iMixState)
{
    m_iMixState = iMixState;

    if (iMixState == MIX_REQUESTED)
    {
        m_iMixEffectTimer = 50;
        if (m_pNewInventoryCtrl)
            m_pNewInventoryCtrl->LockInventory();
        if (g_pMyInventory && g_pMyInventory->GetInventoryCtrl())
            g_pMyInventory->GetInventoryCtrl()->LockInventory();
        m_BtnMix.Lock();
    }
    else
    {
        if (m_pNewInventoryCtrl)
            m_pNewInventoryCtrl->UnlockInventory();
        if (g_pMyInventory && g_pMyInventory->GetInventoryCtrl())
            g_pMyInventory->GetInventoryCtrl()->UnlockInventory();
        m_BtnMix.UnLock();
    }
}

bool CNewUIMixInventory::InsertItem(int iIndex, std::span<const BYTE> pbyItemPacket)
{
    if (m_pNewInventoryCtrl)
        return m_pNewInventoryCtrl->AddItem(iIndex, pbyItemPacket);
    return false;
}

void CNewUIMixInventory::DeleteItem(int iIndex)
{
    if (m_pNewInventoryCtrl)
    {
        ITEM* pItem = m_pNewInventoryCtrl->FindItem(iIndex);
        if (pItem != NULL)
            m_pNewInventoryCtrl->RemoveItem(pItem);
    }
}

void CNewUIMixInventory::DeleteAllItems()
{
    if (m_pNewInventoryCtrl)
        m_pNewInventoryCtrl->RemoveAllItems();
}

void CNewUIMixInventory::OpeningProcess()
{
    g_MixRecipeMgr.SetPlusChaosRate(0);
    SocketClient->ToGameServer()->SendCrywolfChaosRateBenefitRequest();

    SetMixState(SEASON3B::CNewUIMixInventory::MIX_READY);

    if (g_MixRecipeMgr.GetMixInventoryType() == SEASON3A::MIXTYPE_GOBLIN_NORMAL)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CChaosMixMenuMsgBoxLayout));
    }
}

bool CNewUIMixInventory::ClosingProcess()
{
    if (g_pMixInventory->GetInventoryCtrl()->GetNumberOfItems() > 0 || CNewUIInventoryCtrl::GetPickedItem() != NULL)
    {
        g_pSystemLogBox->AddText(I18N::Game::CloseInventoryAfterMovingYourItemsInTheInventory,
                                 SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
        case SEASON3A::MIXTYPE_CASTLE_SENIOR:
        case SEASON3A::MIXTYPE_OSBOURNE:
        case SEASON3A::MIXTYPE_JERRIDON:
        case SEASON3A::MIXTYPE_ELPIS:
        case SEASON3A::MIXTYPE_CHAOS_CARD:
        case SEASON3A::MIXTYPE_CHERRYBLOSSOM:
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();
            break;
        case SEASON3A::MIXTYPE_TRAINER:
            SocketClient->ToGameServer()->SendCloseNpcRequest();
            break;
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
        case SEASON3A::MIXTYPE_DETACH_SOCKET:
            m_SocketListBox.Clear();
            SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();
            break;
        default:
            break;
    }
    g_pMixInventory->DeleteAllItems();
    g_MixRecipeMgr.ClearCheckRecipeResult();
    return true;
}

void CNewUIMixInventory::SetPos(int x, int y)
{
    m_Pos.x = x;
    m_Pos.y = y;

    m_pNewInventoryCtrl->SetPos(x + 15, y + 110);
}

bool CNewUIMixInventory::UpdateMouseEvent()
{
    if (m_pNewInventoryCtrl && false == m_pNewInventoryCtrl->UpdateMouseEvent())
        return false;

    if (true == InventoryProcess())
        return false;

    if (true == BtnProcess())
        return false;

    if (CheckMouseIn(m_Pos.x, m_Pos.y, INVENTORY_WIDTH, INVENTORY_HEIGHT))
    {
        if (SEASON3B::IsPress(VK_RBUTTON))
        {
            // Right-click on a craft-box item sends it back to the inventory (mirror of the
            // inventory -> craft-box right-click move).
            ProcessMixItemAutoMoveToInventory();
            MouseRButton     = false;
            MouseRButtonPop  = false;
            MouseRButtonPush = false;
            return false;
        }

        if (SEASON3B::IsNone(VK_LBUTTON) == false)
        {
            return false;
        }
    }

    return true;
}

bool CNewUIMixInventory::UpdateKeyEvent()
{
    return true;
}

bool CNewUIMixInventory::Render()
{
    EnableAlphaTest();
    glColor4f(1.f, 1.f, 1.f, 1.f);

    RenderFrame();

    if (m_pNewInventoryCtrl)
        m_pNewInventoryCtrl->Render();

    if (GetMixState() >= MIX_REQUESTED && g_pNewUI3DRenderMng)
        g_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, 0, 0);

    DisableAlphaBlend();

    return true;
}

float CNewUIMixInventory::GetLayerDepth()
{
    return 3.4f;
}

CNewUIInventoryCtrl* CNewUIMixInventory::GetInventoryCtrl() const
{
    return m_pNewInventoryCtrl;
}

void CNewUIMixInventory::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    if (pClass)
    {
        auto* pMixInventory = (CNewUIMixInventory*)pClass;
        pMixInventory->RenderMixEffect();
    }
}

void CNewUIMixInventory::LoadImages()
{
    LoadBitmap(L"Interface\\newui_msgbox_back.jpg", IMAGE_MIXINVENTORY_BACK, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back04.tga", IMAGE_MIXINVENTORY_TOP, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-L.tga", IMAGE_MIXINVENTORY_LEFT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back02-R.tga", IMAGE_MIXINVENTORY_RIGHT, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_item_back03.tga", IMAGE_MIXINVENTORY_BOTTOM, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_bt_mix.tga", IMAGE_MIXINVENTORY_MIXBTN, GL_LINEAR);

    LoadBitmap(L"Interface\\newui_scrollbar_up.tga", CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLL_TOP);
    LoadBitmap(L"Interface\\newui_scrollbar_m.tga", CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLL_MIDDLE);
    LoadBitmap(L"Interface\\newui_scrollbar_down.tga", CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLL_BOTTOM);
    LoadBitmap(L"Interface\\newui_scroll_on.tga", CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLLBAR_ON, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_scroll_off.tga", CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLLBAR_OFF, GL_LINEAR);
}

void CNewUIMixInventory::UnloadImages()
{
    DeleteBitmap(IMAGE_MIXINVENTORY_BOTTOM);
    DeleteBitmap(IMAGE_MIXINVENTORY_RIGHT);
    DeleteBitmap(IMAGE_MIXINVENTORY_LEFT);
    DeleteBitmap(IMAGE_MIXINVENTORY_TOP);
    DeleteBitmap(IMAGE_MIXINVENTORY_BACK);
    DeleteBitmap(IMAGE_MIXINVENTORY_MIXBTN);

    DeleteBitmap(CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLL_TOP);
    DeleteBitmap(CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLL_MIDDLE);
    DeleteBitmap(CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLL_BOTTOM);
    DeleteBitmap(CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLLBAR_ON);
    DeleteBitmap(CNewUIGuardWindow::IMAGE_GUARDWINDOW_SCROLLBAR_OFF);
}

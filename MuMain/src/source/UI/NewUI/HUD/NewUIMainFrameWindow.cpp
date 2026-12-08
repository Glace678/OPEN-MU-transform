// Main-frame HUD draws player resources, experience, and window shortcuts.
// CNewUISkillList owns the current skill, mouse capture, and the skill tooltip.
// Hit tests and rendering always share the same reference-canvas geometry.
// Cooldown graphics are advisory; the game server still validates casts.
// The render loop reads tooltip state; only fixed input ticks write it.

//////////////////////////////////////////////////////////////////////
// NewUIMainFrameWindow.cpp: implementation of the CNewUIMainFrameWindow class.
//////////////////////////////////////////////////////////////////////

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

bool SEASON3B::CNewUIMainFrameWindow::IsMouseInHudBar(int mouseX, int mouseY)
{
    return HudLayout().Bar().Contains(mouseX, mouseY);
}

float SEASON3B::CNewUIMainFrameWindow::MapScreenToHudX(float screenX)
{
    return HudLayout().InverseX(screenX);
}

float SEASON3B::CNewUIMainFrameWindow::MapScreenToHudY(float screenY)
{
    return HudLayout().InverseY(screenY);
}

float SEASON3B::CNewUIMainFrameWindow::GetHudLeft()
{
    return HudLayout().Bar().left;
}

float SEASON3B::CNewUIMainFrameWindow::GetHudRight()
{
    return HudLayout().Bar().right;
}

float SEASON3B::CNewUIMainFrameWindow::GetHudTop()
{
    return HudLayout().Bar().top;
}

SEASON3B::CNewUIMainFrameWindow::CNewUIMainFrameWindow()
{
    m_bExpEffect      = false;
    m_dwExpEffectTime = 0;
    m_dwPreExp        = 0;
    m_dwGetExp        = 0;
    m_bButtonBlink    = false;
}

SEASON3B::CNewUIMainFrameWindow::~CNewUIMainFrameWindow()
{
    Release();
}

void SEASON3B::CNewUIMainFrameWindow::LoadImages()
{
    LoadBitmap(L"Interface\\newui_menu01.jpg", IMAGE_MENU_1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu02.jpg", IMAGE_MENU_2, GL_LINEAR);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu03.jpg", IMAGE_MENU_3, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu02-03.jpg", IMAGE_MENU_2_1, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_blue.jpg", IMAGE_GAUGE_BLUE, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_green.jpg", IMAGE_GAUGE_GREEN, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_red.jpg", IMAGE_GAUGE_RED, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_ag.jpg", IMAGE_GAUGE_AG, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_menu_sd.jpg", IMAGE_GAUGE_SD, GL_LINEAR);
    LoadBitmap(L"Interface\\newui_exbar.jpg", IMAGE_GAUGE_EXBAR, GL_LINEAR);
    LoadBitmap(L"Interface\\Exbar_Master.jpg", IMAGE_MASTER_GAUGE_BAR, GL_LINEAR);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt05.jpg", IMAGE_MENU_BTN_CSHOP, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt01.jpg", IMAGE_MENU_BTN_CHAINFO, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt02.jpg", IMAGE_MENU_BTN_MYINVEN, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt03.jpg", IMAGE_MENU_BTN_FRIEND, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Interface\\partCharge1\\newui_menu_Bt04.jpg", IMAGE_MENU_BTN_WINDOW, GL_LINEAR, GL_CLAMP_TO_EDGE);
}

void SEASON3B::CNewUIMainFrameWindow::UnloadImages()
{
    DeleteBitmap(IMAGE_MENU_1);
    DeleteBitmap(IMAGE_MENU_2);
    DeleteBitmap(IMAGE_MENU_3);
    DeleteBitmap(IMAGE_MENU_2_1);
    DeleteBitmap(IMAGE_GAUGE_BLUE);
    DeleteBitmap(IMAGE_GAUGE_GREEN);
    DeleteBitmap(IMAGE_GAUGE_RED);
    DeleteBitmap(IMAGE_GAUGE_AG);
    DeleteBitmap(IMAGE_GAUGE_SD);
    DeleteBitmap(IMAGE_GAUGE_EXBAR);
    DeleteBitmap(IMAGE_MENU_BTN_CHAINFO);
    DeleteBitmap(IMAGE_MENU_BTN_MYINVEN);
    DeleteBitmap(IMAGE_MENU_BTN_FRIEND);
    DeleteBitmap(IMAGE_MENU_BTN_WINDOW);
}

bool SEASON3B::CNewUIMainFrameWindow::Create(CNewUIManager* pNewUIMng, CNewUI3DRenderMng* pNewUI3DRenderMng)
{
    if (NULL == pNewUIMng || NULL == pNewUI3DRenderMng)
        return false;

    m_pNewUIMng = pNewUIMng;
    m_pNewUIMng->AddUIObj(SEASON3B::INTERFACE_MAINFRAME, this);

    m_pNewUI3DRenderMng = pNewUI3DRenderMng;
    m_pNewUI3DRenderMng->Add3DRenderObj(this, ITEMHOTKEYNUMBER_CAMERA_Z_ORDER);

    LoadImages();

    SetButtonInfo();

    Show(true);

    return true;
}

void SEASON3B::CNewUIMainFrameWindow::UpdateButtonPositions()
{
    using Layout = UI::HUD::HudBarLayoutSpec;
    const auto layout = HudLayout();
    const std::array buttons{&m_BtnCShop, &m_BtnChaInfo, &m_BtnMyInven, &m_BtnFriend, &m_BtnWindow};
    for (int i = 0; i < static_cast<int>(buttons.size()); ++i)
    {
        const auto r = layout.MenuButton(i);
        auto& button = *buttons[i];
        button.SetSourceSize(static_cast<int>(Layout::MenuButtonWidth), static_cast<int>(Layout::MenuButtonHeight));
        button.ChangeButtonInfo(r.left, r.top, r.Width(), r.Height());
    }
}

void SEASON3B::CNewUIMainFrameWindow::SetButtonInfo()
{
    m_BtnCShop.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnCShop.ChangeButtonImgState(true, IMAGE_MENU_BTN_CSHOP, true);
    m_BtnCShop.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnCShop.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnCShop.ChangeToolTipText(&I18N::Game::MUItemShopX, true);

    m_BtnChaInfo.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnChaInfo.ChangeButtonImgState(true, IMAGE_MENU_BTN_CHAINFO, true);
    m_BtnChaInfo.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnChaInfo.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnChaInfo.ChangeToolTipText(&I18N::Game::CharacterC, true);

    m_BtnMyInven.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnMyInven.ChangeButtonImgState(true, IMAGE_MENU_BTN_MYINVEN, true);
    m_BtnMyInven.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnMyInven.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnMyInven.ChangeToolTipText(&I18N::Game::InventoryIV, true);

    m_BtnFriend.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnFriend.ChangeButtonImgState(true, IMAGE_MENU_BTN_FRIEND, true);
    m_BtnFriend.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnFriend.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnFriend.ChangeToolTipText(&I18N::Game::FriendF, true);

    m_BtnWindow.ChangeTextBackColor(RGBA(255, 255, 255, 0));
    m_BtnWindow.ChangeButtonImgState(true, IMAGE_MENU_BTN_WINDOW, true);
    m_BtnWindow.ChangeImgColor(BUTTON_STATE_UP, RGBA(255, 255, 255, 255));
    m_BtnWindow.ChangeImgColor(BUTTON_STATE_DOWN, RGBA(255, 255, 255, 255));
    m_BtnWindow.ChangeToolTipText(&I18N::Game::MenuU, true);

    UpdateButtonPositions();
}

void SEASON3B::CNewUIMainFrameWindow::Release()
{
    m_heartbeatGate.Reset();

    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->Remove3DRenderObj(this);
        m_pNewUI3DRenderMng = NULL;
    }

    if (m_pNewUIMng)
    {
        UnloadImages();
        m_pNewUIMng->RemoveUIObj(this);
        m_pNewUIMng = NULL;
    }
}

bool SEASON3B::CNewUIMainFrameWindow::Render()
{
    UpdateButtonPositions();

    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    RenderFrame();

    if (m_pNewUI3DRenderMng)
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(ITEMHOTKEYNUMBER_CAMERA_Z_ORDER, UI2DEffectCallback, this, 0, 0);
    }

    if (g_pSkillList)
    {
        g_pSkillList->RenderCurrentSkillAndHotSkillList();
    }

    EnableAlphaTest();
    RenderLifeMana();
    RenderGuageSD();
    RenderGuageAG();
    RenderButtons();
    RenderExperience();
    DisableAlphaBlend();

    return true;
}

void SEASON3B::CNewUIMainFrameWindow::Render3D()
{
    m_ItemHotKey.RenderItems();
}

void SEASON3B::CNewUIMainFrameWindow::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    g_pMainFrame->RenderHotKeyItemCount();
}

bool SEASON3B::CNewUIMainFrameWindow::IsVisible() const
{
    return CNewUIObj::IsVisible();
}

void SEASON3B::CNewUIMainFrameWindow::RenderFrame()
{
    float width, height;
    float x, y;

    width  = 256.f;
    height = 51.f;
    x      = 0.f;
    y      = (float)REFERENCE_HEIGHT - height;
    RenderHudImage(IMAGE_MENU_1, x, y, width, height);
    width = 128.f;
    x     = 256.f;
    RenderHudImage(IMAGE_MENU_2, x, y, width, height);
    width = 256.f;
    x     = 256.f + 128.f;
    RenderHudImage(IMAGE_MENU_3, x, y, width, height);

    if (g_pSkillList->IsSkillListUp() == true)
    {
        width  = 160.f;
        height = 40.f;
        x      = 222.f;
        RenderHudImage(IMAGE_MENU_2_1, x, y, width, height);
    }
}

void SEASON3B::CNewUIMainFrameWindow::RenderHotKeyItemCount()
{
    m_ItemHotKey.RenderItemCount();
}

bool SEASON3B::CNewUIMainFrameWindow::UpdateKeyEvent()
{
    if (m_ItemHotKey.UpdateKeyEvent() == false)
    {
        return false;
    }
    return true;
}

bool SEASON3B::CNewUIMainFrameWindow::Update()
{
    if (m_bExpEffect == true)
    {
        if (timeGetTime() - m_dwExpEffectTime > 2000)
        {
            m_bExpEffect      = false;
            m_dwExpEffectTime = 0;
            m_dwGetExp        = 0;
        }
    }

    UpdateLowLifeHeartbeat();

    return true;
}

float SEASON3B::CNewUIMainFrameWindow::GetLayerDepth()
{
    return 10.6f;
}

float SEASON3B::CNewUIMainFrameWindow::GetKeyEventOrder()
{
    return 2.9f;
}

void SEASON3B::CNewUIMainFrameWindow::SetItemHotKey(int iHotKey, int iItemType, int iItemLevel)
{
    m_ItemHotKey.SetHotKey(iHotKey, iItemType, iItemLevel);
}

int SEASON3B::CNewUIMainFrameWindow::GetItemHotKey(int iHotKey)
{
    return m_ItemHotKey.GetHotKey(iHotKey);
}

int SEASON3B::CNewUIMainFrameWindow::GetItemHotKeyLevel(int iHotKey)
{
    return m_ItemHotKey.GetHotKeyLevel(iHotKey);
}

void SEASON3B::CNewUIMainFrameWindow::UseHotKeyItemRButton()
{
    m_ItemHotKey.UseItemRButton();
}

bool SEASON3B::CNewUIMainFrameWindow::UseTouchItemSlot(int slot)
{
    return m_ItemHotKey.UseSlot(slot);
}

bool SEASON3B::CNewUIMainFrameWindow::GetTouchItemSlotIdentity(int slot, int& inventoryIndex, DWORD& key)
{
    return m_ItemHotKey.GetSlotIdentity(slot, inventoryIndex, key);
}

void SEASON3B::CNewUIMainFrameWindow::UpdateItemHotKey()
{
    m_ItemHotKey.UpdateKeyEvent();
}

void SEASON3B::CNewUIMainFrameWindow::ResetSkillHotKey()
{
    g_pSkillList->Reset();
}

void SEASON3B::CNewUIMainFrameWindow::SetSkillHotKey(int iHotKey, int iSkillType)
{
    g_pSkillList->SetHotKey(iHotKey, iSkillType);
}

int SEASON3B::CNewUIMainFrameWindow::GetSkillHotKey(int iHotKey)
{
    return g_pSkillList->GetHotKey(iHotKey);
}

int SEASON3B::CNewUIMainFrameWindow::GetSkillHotKeyIndex(int iSkillType)
{
    return g_pSkillList->GetSkillIndex(iSkillType);
}

bool SEASON3B::CNewUIItemHotKey::UpdateKeyEvent()
{
    constexpr int keys[] = {'Q', 'W', 'E', 'R'};
    for (int slot = 0; slot < HOTKEY_COUNT; ++slot)
        if (SEASON3B::IsPress(keys[slot]))
            return !UseSlot(slot);
    return true;
}

bool SEASON3B::CNewUIItemHotKey::UseSlot(int slot)
{
    int   iIndex = -1;
    DWORD key    = 0;
    if (GetSlotIdentity(slot, iIndex, key))
    {
        ITEM* pItem = g_pMyInventory->FindItem(iIndex);
        if ((pItem->Type >= ITEM_POTION + 78 && pItem->Type <= ITEM_POTION + 82))
        {
            std::list<eBuffState> secretPotionbufflist;
            secretPotionbufflist.push_back(eBuff_SecretPotion1);
            secretPotionbufflist.push_back(eBuff_SecretPotion2);
            secretPotionbufflist.push_back(eBuff_SecretPotion3);
            secretPotionbufflist.push_back(eBuff_SecretPotion4);
            secretPotionbufflist.push_back(eBuff_SecretPotion5);

            if (g_isCharacterBufflist((&Hero->Object), secretPotionbufflist) != eBuffNone)
            {
                SEASON3B::CreateOkMessageBox(I18N::Game::YouCannotUseThisItemWhileThePotionEffectsRemainActive,
                                             RGBA(255, 30, 0, 255));
            }
            else
            {
                SendManualRequestUse(iIndex, 0);
            }
        }
        else

        {
            SendManualRequestUse(iIndex, 0);
        }
        return true;
    }

    return false;
}

// Purpose: Trainer And Refinery Dialogs behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Data/GameConfig/GameConfig.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Combat/DuelMgr.h"
#include "GameLogic/Events/MatchEvent.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/NewUI/NewUISystem.h"

extern int  DeleteIndex;
extern int  AppointStatus;
extern bool LogOut;

extern char AppointType;

#define SUBGUILDMASTER 64
#define BATTLEMASTER   32

using namespace SEASON3B;


SEASON3B::CLuckyTradeMenuMsgBox::CLuckyTradeMenuMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CLuckyTradeMenuMsgBox::~CLuckyTradeMenuMsgBox()
{
    Release();
}

void SEASON3B::CLuckyTradeMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CLuckyTradeMenuMsgBox::Update()
{
    m_BtnTrade.Update();
    m_BtnRefinery.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CLuckyTradeMenuMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

bool SEASON3B::CLuckyTradeMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CLuckyTradeMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    CLuckyTradeMenuMsgBox* pMsgBox = dynamic_cast<CLuckyTradeMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnTrade.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_LUCKYITEM_TRADE);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnRefinery.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_LUCKYITEM_REFINERY);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnExit.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CLuckyTradeMenuMsgBox::LuckyItemTradeBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                       const leaf::xstreambuf&     xParam)
{
    g_pLuckyItemWnd->SetAct(eLuckyItemType_Trade);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_LUCKYITEMWND);
    //g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CLuckyTradeMenuMsgBox::LuckyItemRefineryBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                          const leaf::xstreambuf&     xParam)
{
    g_pLuckyItemWnd->SetAct(eLuckyItemType_Refinery);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_LUCKYITEMWND);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CLuckyTradeMenuMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CLuckyTradeMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CLuckyTradeMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CLuckyTradeMenuMsgBox::LuckyItemTradeBtnDown, MSGBOX_EVENT_USER_CUSTOM_LUCKYITEM_TRADE);
    AddCallbackFunc(SEASON3B::CLuckyTradeMenuMsgBox::LuckyItemRefineryBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_LUCKYITEM_REFINERY);
    AddCallbackFunc(SEASON3B::CLuckyTradeMenuMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CLuckyTradeMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 85;
    m_BtnTrade.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                       CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnTrade.SetText(L"\ub7ed\ud0a4\uc544\uc774\ud15c \uad50\ud658");  // "GlobalText"

    y = FrameRect().y + 120;
    m_BtnRefinery.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRefinery.SetText(L"\ub7ed\ud0a4\uc544\uc774\ud15c \uc81c\ub828");  // "GlobalText"

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CLuckyTradeMenuMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP_TITLEBAR, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < m_iMiddleCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CLuckyTradeMenuMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(szText, L"\ub7ed\ud0a4\uc544\uc774\ud15c \uad50\ud658NPC");  // "LuckyItem Trade NPC"
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetFont(g_hFont);
    mu_swprintf(szText, L"\ub7ed\ud0a4\uc544\uc774\ud15c\uc73c\ub85c \uad50\ud658\ud558\uac70\ub098 \uc81c\ub828\ud560 \uc218 \uc788\uc2b5\ub2c8?");
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CLuckyTradeMenuMsgBox::RenderButtons()
{
    m_BtnTrade.Render();
    m_BtnRefinery.Render();
    m_BtnExit.Render();
}

//////////////////////////////////////////////////////////////////////////

SEASON3B::CTrainerMenuMsgBox::CTrainerMenuMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CTrainerMenuMsgBox::~CTrainerMenuMsgBox()
{
    Release();
}

bool SEASON3B::CTrainerMenuMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

void SEASON3B::CTrainerMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CTrainerMenuMsgBox::Update()
{
    m_BtnRecover.Update();
    m_BtnRevive.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CTrainerMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CTrainerMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                        const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CTrainerMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnRecover.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_RECOVER);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnRevive.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_REVIVE);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnExit.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CTrainerMenuMsgBox::RecoverBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CTrainerRecoverMsgBoxLayout));

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CTrainerMenuMsgBox::ReviveBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_TRAINER);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CTrainerMenuMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendCloseNpcRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CTrainerMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CTrainerMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CTrainerMenuMsgBox::RecoverBtnDown, MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_RECOVER);
    AddCallbackFunc(SEASON3B::CTrainerMenuMsgBox::ReviveBtnDown, MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_REVIVE);
    AddCallbackFunc(SEASON3B::CTrainerMenuMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CTrainerMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 85;
    m_BtnRecover.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                         CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRecover.SetText(I18N::Game::RestoreLifeDurability);

    y = FrameRect().y + 120;
    m_BtnRevive.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRevive.SetText(I18N::Game::ResurrectSpirit);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CTrainerMenuMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP_TITLEBAR, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < m_iMiddleCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CTrainerMenuMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(szText, I18N::Game::Trainer);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetFont(g_hFont);
    mu_swprintf(szText, I18N::Game::Hi);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    mu_swprintf(szText, I18N::Game::SWhatIsYourCommand, Hero->ID);
    g_pRenderText->RenderText(fPos_x, fPos_y + 2 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CTrainerMenuMsgBox::RenderButtons()
{
    m_BtnRecover.Render();
    m_BtnRevive.Render();
    m_BtnExit.Render();
}

SEASON3B::CTrainerRecoverMsgBox::CTrainerRecoverMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CTrainerRecoverMsgBox::~CTrainerRecoverMsgBox()
{
    Release();
}

bool SEASON3B::CTrainerRecoverMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

void SEASON3B::CTrainerRecoverMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CTrainerRecoverMsgBox::Update()
{
    m_BtnRecoverDarkSpirit.Update();
    m_BtnRecoverDarkHorse.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CTrainerRecoverMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CTrainerRecoverMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CTrainerRecoverMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnRecoverDarkSpirit.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_RECOVER_DARKSPRIT);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnRecoverDarkHorse.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_RECOVER_DARKHORSE);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnExit.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CTrainerRecoverMsgBox::RecoverDarkSpiritrBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                           const leaf::xstreambuf&     xParam)
{
    npcBreeder::RecoverPet(REVIVAL_DARKSPIRIT);
    SocketClient->ToGameServer()->SendCloseNpcRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CTrainerRecoverMsgBox::RecoverDarkHorseBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    npcBreeder::RecoverPet(REVIVAL_DARKHORSE);
    SocketClient->ToGameServer()->SendCloseNpcRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CTrainerRecoverMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendCloseNpcRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CTrainerRecoverMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CTrainerRecoverMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CTrainerRecoverMsgBox::RecoverDarkSpiritrBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_RECOVER_DARKSPRIT);
    AddCallbackFunc(SEASON3B::CTrainerRecoverMsgBox::RecoverDarkHorseBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_TRAINER_MENU_RECOVER_DARKHORSE);
    AddCallbackFunc(SEASON3B::CTrainerRecoverMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CTrainerRecoverMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);

    y = FrameRect().y + 65;
    m_BtnRecoverDarkHorse.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                                  CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRecoverDarkHorse.SetText(I18N::Game::DarkHorse);

    y = FrameRect().y + 115;
    m_BtnRecoverDarkSpirit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                                   CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRecoverDarkSpirit.SetText(I18N::Game::DarkRaven);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CTrainerRecoverMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP_TITLEBAR, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < m_iMiddleCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CTrainerRecoverMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(szText, I18N::Game::Trainer);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetFont(g_hFont);
    mu_swprintf(szText, I18N::Game::SelectThePetToRecoverLife);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    g_pRenderText->SetTextColor(206, 192, 146, 255);
    npcBreeder::CalcRecoveryZen(REVIVAL_DARKHORSE, szText);
    g_pRenderText->RenderText(fPos_x, fPos_y + 75, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    npcBreeder::CalcRecoveryZen(REVIVAL_DARKSPIRIT, szText);
    g_pRenderText->RenderText(fPos_x, fPos_y + 125, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CTrainerRecoverMsgBox::RenderButtons()
{
    m_BtnRecoverDarkSpirit.Render();
    m_BtnRecoverDarkHorse.Render();
    m_BtnExit.Render();
}

SEASON3B::CElpisMsgBox::CElpisMsgBox()
{
    m_iMiddleCount = 12;
    m_iMessageType = 0;
}

SEASON3B::CElpisMsgBox::~CElpisMsgBox()
{
    Release();
}

bool SEASON3B::CElpisMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

void SEASON3B::CElpisMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CElpisMsgBox::Update()
{
    m_BtnAboutRefinary.Update();
    m_BtnAboutJewelOfHarmony.Update();
    m_BtnRefine.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CElpisMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CElpisMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    auto* pMsgBox = dynamic_cast<CElpisMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnAboutRefinary.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_REFINARY);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnAboutJewelOfHarmony.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_JEWELOFHARMONY);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnRefine.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_ELPIS_REFINE);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnExit.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CElpisMsgBox::AboutRefinaryBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CElpisMsgBox*>(pOwner);
    if (pMsgBox)
    {
        pMsgBox->SetMessageType(MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_REFINARY);
    }

    PlayBuffer(SOUND_CLICK01);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CElpisMsgBox::AboutJewelOfHarmonyBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CElpisMsgBox*>(pOwner);
    if (pMsgBox)
    {
        pMsgBox->SetMessageType(MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_JEWELOFHARMONY);
    }

    PlayBuffer(SOUND_CLICK01);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CElpisMsgBox::RefineBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                      const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_ELPIS);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CElpisMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CElpisMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CElpisMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CElpisMsgBox::AboutRefinaryBtnDown, MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_REFINARY);
    AddCallbackFunc(SEASON3B::CElpisMsgBox::AboutJewelOfHarmonyBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_JEWELOFHARMONY);
    AddCallbackFunc(SEASON3B::CElpisMsgBox::RefineBtnDown, MSGBOX_EVENT_USER_CUSTOM_ELPIS_REFINE);
    AddCallbackFunc(SEASON3B::CElpisMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CElpisMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 145;
    m_BtnAboutRefinary.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                               CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnAboutRefinary.SetText(I18N::Game::AboutRefinery);

    y = FrameRect().y + 175;
    m_BtnAboutJewelOfHarmony.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                                     CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnAboutJewelOfHarmony.SetText(I18N::Game::JewelOfHarmony);

    y = FrameRect().y + 205;
    m_BtnRefine.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnRefine.SetText(I18N::Game::RefineGemstone);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CElpisMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP_TITLEBAR, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < m_iMiddleCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y + 120, width = MSGBOX_LINE_WIDTH;
    height = MSGBOX_LINE_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_LINE, x, y, width, height);
}

void SEASON3B::CElpisMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(szText, I18N::Game::Elpis);
    g_pRenderText->RenderText(fPos_x, fPos_y + 0 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetTextColor(220, 183, 131, 255);  // Gold

    switch (m_iMessageType)
    {
        case 0:
            mu_swprintf(szText, I18N::Game::WhatWouldYouLikeToKnow);
            g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
            break;
        case MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_REFINARY: {
            wchar_t Textlist[7][100];
            int     lineSize = 0;
            lineSize = CutText3(I18N::Game::GemstoneOfJewelOfHarmonyHas, Textlist[0], MSGBOX_WIDTH - 60.0f, 7, 100);
            for (int i = 0; i < lineSize; ++i)
            {
                g_pRenderText->RenderText(fPos_x + 20, fPos_y + (i + 1) * 18, Textlist[i]);
            }
        }
        break;
        case MSGBOX_EVENT_USER_CUSTOM_ELPIS_ABOUT_JEWELOFHARMONY: {
            wchar_t Textlist[7][100];
            int     lineSize = 0;
            lineSize         = CutText3(I18N::Game::NewPowerCanBeGrantedTo, Textlist[0], MSGBOX_WIDTH - 60.0f, 7, 100);
            for (int i = 0; i < lineSize; ++i)
            {
                g_pRenderText->RenderText(fPos_x + 20, fPos_y + (i + 1) * 18, Textlist[i]);
            }
        }
        break;
    }
}

void SEASON3B::CElpisMsgBox::RenderButtons()
{
    m_BtnAboutRefinary.Render();
    m_BtnAboutJewelOfHarmony.Render();
    m_BtnRefine.Render();
    m_BtnExit.Render();
}

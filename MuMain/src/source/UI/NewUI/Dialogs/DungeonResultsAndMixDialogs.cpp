// Purpose: Dungeon Results And Mix Dialogs behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
#include "stdafx.h"
#include "UI/NewUI/Dialogs/DialogTextRows.h"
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


SEASON3B::CBloodCastleResultMsgBox::CBloodCastleResultMsgBox() {}

SEASON3B::CBloodCastleResultMsgBox::~CBloodCastleResultMsgBox() {}

bool SEASON3B::CBloodCastleResultMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    AddCallbackFunc(SEASON3B::CBloodCastleResultMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CBloodCastleResultMsgBox::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    x      = FrameRect().x + (GetSize().cx / 2) - (MSGBOX_BTN_WIDTH / 2);
    y      = FrameRect().y + GetSize().cy - (MSGBOX_BTN_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height,
                    CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

    return true;
}

bool SEASON3B::CBloodCastleResultMsgBox::Update()
{
    m_BtnOk.Update();

    return true;
}

bool SEASON3B::CBloodCastleResultMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    m_BtnOk.Render();
    EnableAlphaBlend();
    matchEvent::RenderResult();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CBloodCastleResultMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < MIDDLE_COUNT; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

CALLBACK_RESULT SEASON3B::CBloodCastleResultMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CBloodCastleResultMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnOk.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_OK);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CBloodCastleResultMsgBox::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

SEASON3B::CDevilSquareRankMsgBox::CDevilSquareRankMsgBox() {}

SEASON3B::CDevilSquareRankMsgBox::~CDevilSquareRankMsgBox() {}

bool SEASON3B::CDevilSquareRankMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    AddCallbackFunc(SEASON3B::CDevilSquareRankMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CDevilSquareRankMsgBox::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT1 * MSGBOX_MIDDLE_HEIGHT) + (MIDDLE_COUNT2 * MSGBOX_MIDDLE_HEIGHT) +
             MSGBOX_LINE_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    x      = FrameRect().x + (GetSize().cx / 2) - (MSGBOX_BTN_WIDTH / 2);
    y      = FrameRect().y + GetSize().cy - (MSGBOX_BTN_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height);

    return true;
}

bool SEASON3B::CDevilSquareRankMsgBox::Update()
{
    m_BtnOk.Update();
    matchEvent::SetPosition(FrameRect().x, FrameRect().y);

    return true;
}

bool SEASON3B::CDevilSquareRankMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    m_BtnOk.Render();
    EnableAlphaBlend();
    matchEvent::RenderResult();
    DisableAlphaBlend();

    return true;
}

CALLBACK_RESULT SEASON3B::CDevilSquareRankMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CDevilSquareRankMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnOk.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_OK);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CDevilSquareRankMsgBox::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                            const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CDevilSquareRankMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < MIDDLE_COUNT1; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_LINE_WIDTH;
    height = MSGBOX_LINE_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_LINE, x, y, width, height);
    y += height;

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;

    for (int i = 0; i < MIDDLE_COUNT2; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);

    x      = FrameRect().x + 13;
    y      = FrameRect().y + 75;
    width  = MSGBOX_SEPARATE_LINE_WIDTH;
    height = MSGBOX_SEPARATE_LINE_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_SEPARATE_LINE, x, y, width, height);

    x      = FrameRect().x + 13;
    y      = FrameRect().y + 93;
    width  = MSGBOX_SEPARATE_LINE_WIDTH;
    height = MSGBOX_SEPARATE_LINE_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_SEPARATE_LINE, x, y, width, height);

    x      = FrameRect().x + 13;
    y      = FrameRect().y + 255;
    width  = MSGBOX_SEPARATE_LINE_WIDTH;
    height = MSGBOX_SEPARATE_LINE_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_SEPARATE_LINE, x, y, width, height);

    x      = FrameRect().x + 13;
    y      = FrameRect().y + 273;
    width  = MSGBOX_SEPARATE_LINE_WIDTH;
    height = MSGBOX_SEPARATE_LINE_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_SEPARATE_LINE, x, y, width, height);
}

SEASON3B::CChaosCastleResultMsgBox::CChaosCastleResultMsgBox() {}

SEASON3B::CChaosCastleResultMsgBox::~CChaosCastleResultMsgBox() {}

bool SEASON3B::CChaosCastleResultMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    AddCallbackFunc(SEASON3B::CChaosCastleResultMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CChaosCastleResultMsgBox::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    x      = FrameRect().x + (GetSize().cx / 2) - (MSGBOX_BTN_WIDTH / 2);
    y      = FrameRect().y + GetSize().cy - (MSGBOX_BTN_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    width  = MSGBOX_BTN_WIDTH;
    height = MSGBOX_BTN_HEIGHT;
#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height,
                    CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
#else   // KJH_ADD_INGAMESHOP_UI_SYSTEM
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_OK, x, y, width, height);
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

    return true;
}

bool SEASON3B::CChaosCastleResultMsgBox::Update()
{
    m_BtnOk.Update();

    return true;
}

bool SEASON3B::CChaosCastleResultMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    m_BtnOk.Render();
    EnableAlphaBlend();
    matchEvent::RenderResult();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CChaosCastleResultMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CChaosCastleResultMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnOk.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_OK);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CChaosCastleResultMsgBox::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

void SEASON3B::CChaosCastleResultMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    for (int i = 0; i < MIDDLE_COUNT; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

//////////////////////////////////////////////////////////////////////////

SEASON3B::CChaosMixMenuMsgBox::CChaosMixMenuMsgBox() {}

SEASON3B::CChaosMixMenuMsgBox::~CChaosMixMenuMsgBox()
{
    Release();
}

bool SEASON3B::CChaosMixMenuMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void SEASON3B::CChaosMixMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CChaosMixMenuMsgBox::Update()
{
    m_BtnGeneralMix.Update();
    m_BtnChaosMix.Update();
    m_BtnMix380.Update();
    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CChaosMixMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CChaosMixMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                         const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CChaosMixMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnGeneralMix.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_MIXMENU_GENERALMIX);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnChaosMix.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_MIXMENU_CHAOSMIX);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnMix380.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_MIXMENU_MIX380);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnCancel.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_CANCEL);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CChaosMixMenuMsgBox::GeneralMixBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(0);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CChaosMixMenuMsgBox::ChaosMixBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(1);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CChaosMixMenuMsgBox::Mix380BtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(2);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CChaosMixMenuMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.ClearCheckRecipeResult();
    g_pNewUISystem->Hide(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CChaosMixMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CChaosMixMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CChaosMixMenuMsgBox::GeneralMixBtnDown, MSGBOX_EVENT_USER_CUSTOM_MIXMENU_GENERALMIX);
    AddCallbackFunc(SEASON3B::CChaosMixMenuMsgBox::ChaosMixBtnDown, MSGBOX_EVENT_USER_CUSTOM_MIXMENU_CHAOSMIX);
    AddCallbackFunc(SEASON3B::CChaosMixMenuMsgBox::Mix380BtnDown, MSGBOX_EVENT_USER_CUSTOM_MIXMENU_MIX380);
    AddCallbackFunc(SEASON3B::CChaosMixMenuMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CChaosMixMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 85;
    m_BtnGeneralMix.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                            CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnGeneralMix.SetText(I18N::Game::RegularCombination);

    y = FrameRect().y + 155;
    m_BtnChaosMix.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnChaosMix.SetText(I18N::Game::ChaosWeaponCombination);

    y = FrameRect().y + 225;
    m_BtnMix380.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnMix380.SetText(I18N::Game::ItemOptionCombination);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnCancel.SetCancelAction();
    m_BtnCancel.SetText(I18N::Game::Close388);
}

void SEASON3B::CChaosMixMenuMsgBox::RenderFrame()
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
    for (int i = 0; i < MIDDLE_COUNT; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CChaosMixMenuMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 128, 0, 255);
    g_pRenderText->SetFont(g_hFontBold);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::SelectMethodOfCombination);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFont);

    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Wings7TypesFruitDevilSInvitation);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 15, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Dinorant1015ItemsCloakOfInvisibility);
    g_pRenderText->RenderText(fPos_x, fPos_y + 2 * 15, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::FenrirSHornScrollOfBloodCondorSFeather);
    g_pRenderText->RenderText(fPos_x, fPos_y + 3 * 15, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 100;
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ChaosDragonAxeChaosLightningStaff);
    g_pRenderText->RenderText(fPos_x, fPos_y + 0 * 15, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ChaosNatureBow);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 15, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 85;
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Add380ItemOption);
    g_pRenderText->RenderText(fPos_x, fPos_y + 0 * 15, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CChaosMixMenuMsgBox::RenderButtons()
{
    m_BtnGeneralMix.Render();
    m_BtnChaosMix.Render();
    m_BtnMix380.Render();
    m_BtnCancel.Render();
}

SEASON3B::CDialogMsgBox::CDialogMsgBox() {}

SEASON3B::CDialogMsgBox::~CDialogMsgBox()
{
    Release();
}

bool SEASON3B::CDialogMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void SEASON3B::CDialogMsgBox::Release()
{
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

void SEASON3B::CDialogMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    int iOrigSize = m_MsgDataList.size();
    int iLine     = SeparateText(strMsg, dwColor, byFontType);
    int iSize     = m_MsgDataList.size();

    if (iSize > 2)
    {
        float height = GetSize().cy;

        if (iOrigSize < 2)
        {
            iLine = iLine + iOrigSize - 2;
        }

        height += (MSGBOX_MIDDLE_HEIGHT * iLine);
        SetSize(GetSize().cx, height);
        AddButtonBlank(iLine);
    }
}

CALLBACK_RESULT SEASON3B::CDialogMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    auto* pMsgBox = dynamic_cast<CDialogMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnEnd.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_DIALOG_END);
            return CALLBACK_BREAK;
        }
    }

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CDialogMsgBox::EndBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CDialogMsgBox::Update()
{
    m_BtnEnd.Update();

    return true;
}

bool SEASON3B::CDialogMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CDialogMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CDialogMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CDialogMsgBox::EndBtnDown, MSGBOX_EVENT_USER_CUSTOM_DIALOG_END);
}

int SEASON3B::CDialogMsgBox::SeparateText(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    return UI::Dialogs::AppendDialogRows(m_MsgDataList, strMsg, MSGBOX_TEXT_MAXWIDTH, dwColor, byFontType, false);
}

void SEASON3B::CDialogMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnEnd.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                     CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnEnd.SetText(I18N::Game::ConversationIsOver);
}

void SEASON3B::CDialogMsgBox::AddButtonBlank(int iAddLine)
{
    m_BtnEnd.AddBlank(iAddLine * MSGBOX_MIDDLE_HEIGHT);
}

void SEASON3B::CDialogMsgBox::RenderFrame()
{
    float x, y, width, height;

    x = FrameRect().x;
    y = FrameRect().y + 2.f, width = GetSize().cx - MSGBOX_BACK_BLANK_WIDTH;
    height = GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_MIDDLE_HEIGHT;
    if (m_MsgDataList.size() > 2)
    {
        int iCount = m_MsgDataList.size() - 2;
        for (int i = 0; i < iCount; ++i)
        {
            RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
            y += height;
        }
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CDialogMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x;
    y       = FrameRect().y + MSGBOX_TEXT_TOP_BLANK;
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        g_pRenderText->SetTextColor((*vi)->dwColor);
        g_pRenderText->SetBgColor(0, 0, 0, 0);
        switch ((*vi)->byFontType)
        {
            case MSGBOX_FONT_NORMAL:
                g_pRenderText->SetFont(g_hFont);
                break;
            case MSGBOX_FONT_BOLD:
                g_pRenderText->SetFont(g_hFontBold);
                break;
        }

        SIZE   TextSize;
        size_t TextExtentWidth, TextExtentHeight;

        MuGameTextExtent(g_pRenderText->GetFontDC(), (*vi)->strMsg.c_str(), (*vi)->strMsg.size(), &TextSize);
        TextExtentWidth  = (size_t)(TextSize.cx / g_fScreenRate_x);
        TextExtentHeight = (size_t)(TextSize.cy / g_fScreenRate_y);

        x = FrameRect().x + (MSGBOX_WIDTH / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CDialogMsgBox::RenderButtons()
{
    m_BtnEnd.Render();
}

//////////////////////////////////////////////////////////////////////////

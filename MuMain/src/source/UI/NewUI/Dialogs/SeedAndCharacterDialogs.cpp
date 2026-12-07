// Purpose: Seed And Character Dialogs behavior and layout.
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

char AppointType;

#define SUBGUILDMASTER 64
#define BATTLEMASTER   32

using namespace SEASON3B;


SEASON3B::CSeedMasterMenuMsgBox::CSeedMasterMenuMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CSeedMasterMenuMsgBox::~CSeedMasterMenuMsgBox()
{
    Release();
}

bool SEASON3B::CSeedMasterMenuMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

void SEASON3B::CSeedMasterMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CSeedMasterMenuMsgBox::Update()
{
    m_BtnExtractSeed.Update();
    m_BtnSeedSphere.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CSeedMasterMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CSeedMasterMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CSeedMasterMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnExtractSeed.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SEED_MASTER_MENU_EXTRACT_SEED);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnSeedSphere.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SEED_MASTER_MENU_SEED_SPHERE);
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

CALLBACK_RESULT SEASON3B::CSeedMasterMenuMsgBox::ExtractSeedBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_EXTRACT_SEED);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSeedMasterMenuMsgBox::SeedSphereBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_SEED_SPHERE);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSeedMasterMenuMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CSeedMasterMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CSeedMasterMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CSeedMasterMenuMsgBox::ExtractSeedBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_SEED_MASTER_MENU_EXTRACT_SEED);
    AddCallbackFunc(SEASON3B::CSeedMasterMenuMsgBox::SeedSphereBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_SEED_MASTER_MENU_SEED_SPHERE);
    AddCallbackFunc(SEASON3B::CSeedMasterMenuMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CSeedMasterMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 85;
    m_BtnExtractSeed.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                             CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnExtractSeed.SetText(I18N::Game::SeedExtraction);

    y = FrameRect().y + 120;
    m_BtnSeedSphere.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                            CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnSeedSphere.SetText(I18N::Game::SeedSphereAssembly);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CSeedMasterMenuMsgBox::RenderFrame()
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

void SEASON3B::CSeedMasterMenuMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    mu_swprintf(szText, I18N::Game::SeedMaster);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetFont(g_hFont);
    mu_swprintf(szText, I18N::Game::ExtractTheSeedOrTheSeedSphere);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    mu_swprintf(szText, I18N::Game::YouMayAssemblyThemTogether);
    g_pRenderText->RenderText(fPos_x, fPos_y + 2 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CSeedMasterMenuMsgBox::RenderButtons()
{
    m_BtnExtractSeed.Render();
    m_BtnSeedSphere.Render();
    m_BtnExit.Render();
}

SEASON3B::CSeedInvestigatorMenuMsgBox::CSeedInvestigatorMenuMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CSeedInvestigatorMenuMsgBox::~CSeedInvestigatorMenuMsgBox()
{
    Release();
}

bool SEASON3B::CSeedInvestigatorMenuMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

void SEASON3B::CSeedInvestigatorMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CSeedInvestigatorMenuMsgBox::Update()
{
    m_BtnAttachSocket.Update();
    m_BtnDetachSocket.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CSeedInvestigatorMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CSeedInvestigatorMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CSeedInvestigatorMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnAttachSocket.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SEED_INVESTIGATOR_MENU_ATTACH_SOCKET);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnDetachSocket.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SEED_INVESTIGATOR_MENU_DETACH_SOCKET);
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

CALLBACK_RESULT SEASON3B::CSeedInvestigatorMenuMsgBox::AttachSocketBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                           const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_ATTACH_SOCKET);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSeedInvestigatorMenuMsgBox::DetachSocketBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                           const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_DETACH_SOCKET);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSeedInvestigatorMenuMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CSeedInvestigatorMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CSeedInvestigatorMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CSeedInvestigatorMenuMsgBox::AttachSocketBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_SEED_INVESTIGATOR_MENU_ATTACH_SOCKET);
    AddCallbackFunc(SEASON3B::CSeedInvestigatorMenuMsgBox::DetachSocketBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_SEED_INVESTIGATOR_MENU_DETACH_SOCKET);
    AddCallbackFunc(SEASON3B::CSeedInvestigatorMenuMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CSeedInvestigatorMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 85;
    m_BtnAttachSocket.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                              CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnAttachSocket.SetText(I18N::Game::SeedSphereApplication);

    y = FrameRect().y + 120;
    m_BtnDetachSocket.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                              CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnDetachSocket.SetText(I18N::Game::SeedSphereDestruction);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CSeedInvestigatorMenuMsgBox::RenderFrame()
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

void SEASON3B::CSeedInvestigatorMenuMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::SeedResearcher);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 15;
    g_pRenderText->SetFont(g_hFont);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::EitherApplyTheSeedSphere);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::OrDestroyTheSeedSphereAccordingly);
    g_pRenderText->RenderText(fPos_x, fPos_y + 2 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CSeedInvestigatorMenuMsgBox::RenderButtons()
{
    m_BtnAttachSocket.Render();
    m_BtnDetachSocket.Render();
    m_BtnExit.Render();
}

SEASON3B::CResetCharacterPointMsgBox::CResetCharacterPointMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CResetCharacterPointMsgBox::~CResetCharacterPointMsgBox()
{
    Release();
}

bool SEASON3B::CResetCharacterPointMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x = 0, y = 0, width = 0, height = 0;

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();
    return true;
}

void SEASON3B::CResetCharacterPointMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 105;
    m_ResetCharacterPointBtn.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                                     CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_ResetCharacterPointBtn.SetText(I18N::Game::StatReInitialization);  // Reset stats

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CResetCharacterPointMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

void SEASON3B::CResetCharacterPointMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CResetCharacterPointMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CResetCharacterPointMsgBox::ResetCharacterPointBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_RESET_CHARACTER_POINT);
    AddCallbackFunc(SEASON3B::CResetCharacterPointMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

CALLBACK_RESULT SEASON3B::CResetCharacterPointMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                                const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CResetCharacterPointMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_ResetCharacterPointBtn.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_RESET_CHARACTER_POINT);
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

bool SEASON3B::CResetCharacterPointMsgBox::Update()
{
    m_ResetCharacterPointBtn.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CResetCharacterPointMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CResetCharacterPointMsgBox::RenderFrame()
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

void SEASON3B::CResetCharacterPointMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ReInitializationHelper);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 25;
    g_pRenderText->SetFont(g_hFont);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ClickOnTheButtonToReinitializeAllStatPoints);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 18, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CResetCharacterPointMsgBox::RenderButtons()
{
    m_ResetCharacterPointBtn.Render();
    m_BtnExit.Render();
}

bool SEASON3B::CResetCharacterPointMsgBox::isCharacterEquipmentItem()
{
    for (int i = 0; i < MAX_EQUIPMENT; i++)
    {
        if (CharacterMachine->Equipment[i].Type != -1)
        {
            return true;
        }
    }
    return false;
}

CALLBACK_RESULT SEASON3B::CResetCharacterPointMsgBox::ResetCharacterPointBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);

    for (int i = 0; i < MAX_EQUIPMENT; i++)
    {
        if (CharacterMachine->Equipment[i].Type != -1)
        {
            g_pSystemLogBox->AddText(I18N::Game::TheAppliedEquipmentsCannotBeReset, SEASON3B::TYPE_ERROR_MESSAGE);
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
            return CALLBACK_BREAK;
        }
    }

    SocketClient->ToGameServer()->SendResetCharacterPointRequest();

    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CResetCharacterPointMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

bool SEASON3B::CGuildBreakPasswordMsgBoxLayout::SetLayout()
{
    CNewUITextInputMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    int _temp  = (g_iLengthAuthorityCode / 10) <= 0 ? 1 : (g_iLengthAuthorityCode / 10);
    int _width = INPUTBOX_WIDTH * _temp;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_NUMBER, _width, INPUTBOX_HEIGHT,
                                 g_iLengthAuthorityCode, true))
        return false;

    pMsgBox->SetInputBoxOption(UIOPTION_PAINTBACK);
    pMsgBox->AddMsg(I18N::Game::IfYouWantToLeaveYourGuild);
    pMsgBox->AddMsg(I18N::Game::PleaseEnterYourWEBZENCOMPassword);

    pMsgBox->AddCallbackFunc(SEASON3B::CGuildBreakPasswordMsgBoxLayout::ReturnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(SEASON3B::CGuildBreakPasswordMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(SEASON3B::CGuildBreakPasswordMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CGuildBreakPasswordMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CGuildBreakPasswordMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CGuildBreakPasswordMsgBoxLayout::ReturnDown(class CNewUIMessageBoxBase* pOwner,
                                                                      const leaf::xstreambuf&     xParam)
{
    return ProcessOk(pOwner, xParam);
}

CALLBACK_RESULT SEASON3B::CGuildBreakPasswordMsgBoxLayout::ProcessOk(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUITextInputMsgBox*>(pOwner);

    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    // Sized like the other GetInputBoxText callers (MAX_TEXT_LENGTH): GetText
    // fills up to its default length, so the old [20] buffer overflowed the
    // stack on Linux when entering the guild security code / break password.
    wchar_t strText[MAX_TEXT_LENGTH] = {
        0,
    };

    pMsgBox->GetInputBoxText(strText);
    int iInputTextSize = wcslen(strText);

    if (iInputTextSize > 0)
    {
        if (DeleteIndex >= 0 && DeleteIndex < MAX_GUILDS)
        {
            SocketClient->ToGameServer()->SendGuildKickPlayerRequest(GuildList[DeleteIndex].Name, strText);
        }
    }
    else
    {
        g_pSystemLogBox->AddText(I18N::Game::ThePasswordYouHaveEnteredIsIncorrect, SEASON3B::TYPE_ERROR_MESSAGE);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGuildBreakPasswordMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

SEASON3B::CGuild_ToPerson_Position::CGuild_ToPerson_Position()
{
    COMGEM::m_cGemType = COMGEM::CELE;
    AppointType        = SUBGUILDMASTER;
}

SEASON3B::CGuild_ToPerson_Position::~CGuild_ToPerson_Position()
{
    Release();
}

bool SEASON3B::CGuild_ToPerson_Position::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (MIDDLE_COUNT * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void SEASON3B::CGuild_ToPerson_Position::Release()
{
    CNewUIMessageBoxBase::Release();

    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

bool SEASON3B::CGuild_ToPerson_Position::Update()
{
    m_BtnBlessing.Update();
    m_BtnSoul.Update();
    m_BtnOk.Update();
    m_BtnCancel.Update();

    return true;
}

bool SEASON3B::CGuild_ToPerson_Position::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CGuild_ToPerson_Position::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    auto* pMsg       = new MSGBOX_TEXTDATA;
    pMsg->strMsg     = strMsg;
    pMsg->dwColor    = dwColor;
    pMsg->byFontType = byFontType;
    m_MsgDataList.push_back(pMsg);
}

void SEASON3B::CGuild_ToPerson_Position::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CGuild_ToPerson_Position::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CGuild_ToPerson_Position::BlessingBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_BLESSING);
    AddCallbackFunc(SEASON3B::CGuild_ToPerson_Position::SoulBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_SOUL);
    AddCallbackFunc(SEASON3B::CGuild_ToPerson_Position::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    AddCallbackFunc(SEASON3B::CGuild_ToPerson_Position::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CGuild_ToPerson_Position::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH + 50;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = FrameRect().x + 57;
    y            = FrameRect().y + 30;
    m_BtnBlessing.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnBlessing.SetText(I18N::Game::AppointAsAssistantGuildMaster);

    y += 27;
    m_BtnSoul.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnSoul.SetText(I18N::Game::AppointAsABattleMaster);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x -= 9;
    y += 70;
    m_BtnOk.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                    CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnOk.SetText(I18N::Game::OK);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x += 64;
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnCancel.SetCancelAction();
    m_BtnCancel.SetText(I18N::Game::Close388);
}

void SEASON3B::CGuild_ToPerson_Position::RenderFrame()
{
    float x, y, width, height;

    x      = FrameRect().x;
    y      = FrameRect().y + 2.f;
    width  = (GetSize().cx - MSGBOX_BACK_BLANK_WIDTH);
    height = (GetSize().cy - MSGBOX_BACK_BLANK_HEIGHT) - 75;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BACK, x, y, width, height);

    x = FrameRect().x;
    y = FrameRect().y, width = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_TOP, x, y, width, height);

    x = FrameRect().x;
    y += MSGBOX_TOP_HEIGHT;
    width      = MSGBOX_WIDTH;
    height     = MSGBOX_MIDDLE_HEIGHT;
    int iCount = 5;
    for (int i = 0; i < iCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CGuild_ToPerson_Position::RenderTexts()
{

    float x, y;

    x = FrameRect().x;
    y = (FrameRect().y + (MSGBOX_TEXT_TOP_BLANK / 2)) + 80;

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

        x = FrameRect().x + (GetSize().cx / 2) - (TextExtentWidth / 2);
        g_pRenderText->RenderText((int)x, (int)y, (*vi)->strMsg.c_str());
        y += (TextExtentHeight + 4);
    }
}

void SEASON3B::CGuild_ToPerson_Position::RenderButtons()
{
    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();

    wchar_t        strText[256] = {};
    const wchar_t* targetName =
        (DeleteIndex >= 0 && DeleteIndex < MAX_GUILDS) ? GuildList[DeleteIndex].Name : L"";
    if (COMGEM::m_cGemType == COMGEM::CELE)
    {
        swprintf_s(strText, _countof(strText), I18N::Game::SAsAS, targetName, I18N::Game::AssistM);
        AppointType = SUBGUILDMASTER;
        AddMsg(strText, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
        glColor4f(1.0f, 1.0f, 0.2f, 1.0f);
        m_BtnBlessing.Render();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    else
    {
        m_BtnBlessing.Render();
    }

    if (COMGEM::m_cGemType == COMGEM::SOUL)
    {
        swprintf_s(strText, _countof(strText), I18N::Game::SAsAS, targetName, I18N::Game::BattleM);
        AppointType = BATTLEMASTER;
        AddMsg(strText, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
        glColor4f(1.0f, 1.0f, 0.2f, 1.0f);
        m_BtnSoul.Render();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    else
    {
        m_BtnSoul.Render();
    }

    m_BtnOk.Render();
    m_BtnCancel.Render();
    AddMsg(I18N::Game::DoYouWantToAppoint, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
}

CALLBACK_RESULT SEASON3B::CGuild_ToPerson_Position::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CGuild_ToPerson_Position*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnBlessing.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_BLESSING);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnSoul.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_UNITY_SOUL);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnOk.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_COMMON_OK);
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

CALLBACK_RESULT SEASON3B::CGuild_ToPerson_Position::BlessingBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    COMGEM::SetGem(COMGEM::CELE);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CGuild_ToPerson_Position::SoulBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                const leaf::xstreambuf&     xParam)
{
    COMGEM::SetGem(COMGEM::SOUL);

    return CALLBACK_CONTINUE;
}

CALLBACK_RESULT SEASON3B::CGuild_ToPerson_Position::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    COMGEM::Exit();
    if (DeleteIndex >= 0 && DeleteIndex < MAX_GUILDS)
    {
        SocketClient->ToGameServer()->SendGuildRoleAssignRequest(AppointType, GuildList[DeleteIndex].Name,
                                                                 AppointStatus == G_PERSON ? 0x01 : 0x02);
    }

    SocketClient->ToGameServer()->SendGuildListRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGuild_ToPerson_Position::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    COMGEM::Exit();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CGuild_ToPerson_PositionLayout::SetLayout()
{
    CGuild_ToPerson_Position* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;

    if (false == pMsgBox->Create())
        return false;

    return true;
}

SEASON3B::CDelgardoMainMenuMsgBox::CDelgardoMainMenuMsgBox()
{
    m_iMiddleCount = 7;
}

SEASON3B::CDelgardoMainMenuMsgBox::~CDelgardoMainMenuMsgBox()
{
    Release();
}

bool SEASON3B::CDelgardoMainMenuMsgBox::Create(float fPriority)
{
    SetAddCallbackFunc();

    int x, y, width, height;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (m_iMiddleCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);
    SetButtonInfo();

    return true;
}

void SEASON3B::CDelgardoMainMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CDelgardoMainMenuMsgBox::Update()
{
    m_BtnReg.Update();
    m_BtnExchange.Update();
    m_BtnExit.Update();

    return true;
}

bool SEASON3B::CDelgardoMainMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

CALLBACK_RESULT SEASON3B::CDelgardoMainMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CDelgardoMainMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnReg.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_DELGARDO_REGISTRATION_LUCKY_COIN);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnExchange.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_DELGARDO_EXCHANGE_LUCKY_COIN);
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

CALLBACK_RESULT SEASON3B::CDelgardoMainMenuMsgBox::RegBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    g_pNewUISystem->Show(SEASON3B::INTERFACE_LUCKYCOIN_REGISTRATION);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CDelgardoMainMenuMsgBox::ExchangeBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    g_pNewUISystem->Show(SEASON3B::INTERFACE_EXCHANGE_LUCKYCOIN);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CDelgardoMainMenuMsgBox::ExitBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    SocketClient->ToGameServer()->SendCraftingDialogCloseRequest();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CDelgardoMainMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CDelgardoMainMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CDelgardoMainMenuMsgBox::RegBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_DELGARDO_REGISTRATION_LUCKY_COIN);
    AddCallbackFunc(SEASON3B::CDelgardoMainMenuMsgBox::ExchangeBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_DELGARDO_EXCHANGE_LUCKY_COIN);
    AddCallbackFunc(SEASON3B::CDelgardoMainMenuMsgBox::ExitBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

void SEASON3B::CDelgardoMainMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 85;
    m_BtnReg.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                     CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnReg.SetText(I18N::Game::LuckyCoinRegistration);

    y = FrameRect().y + 120;
    m_BtnExchange.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnExchange.SetText(I18N::Game::LuckyCoinExchange);

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + GetSize().cy - (MSGBOX_BTN_EMPTY_HEIGHT + MSGBOX_BTN_BOTTOM_BLANK);
    m_BtnExit.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                      CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnExit.SetText(I18N::Game::Close388);
}

void SEASON3B::CDelgardoMainMenuMsgBox::RenderFrame()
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

void SEASON3B::CDelgardoMainMenuMsgBox::RenderTexts()
{
    wchar_t szText[256] = {
        0,
    };
    float fPos_x = FrameRect().x + 10;
    float fPos_y = FrameRect().y + 10;

    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetFont(g_hFontBold);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Delgado);
    g_pRenderText->RenderText(fPos_x, fPos_y, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);

    fPos_y += 26;
    g_pRenderText->SetFont(g_hFont);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::RegisterYourLuckyCoinsOr);
    g_pRenderText->RenderText(fPos_x, fPos_y + 1 * 12, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::UseTheLuckyCoinsYouAlreadyHave);
    g_pRenderText->RenderText(fPos_x, fPos_y + 2 * 12, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
    swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::AndExchangeThemForItems);
    g_pRenderText->RenderText(fPos_x, fPos_y + 3 * 12, szText, MSGBOX_WIDTH - 20.0f, 0, RT3_SORT_CENTER);
}

void SEASON3B::CDelgardoMainMenuMsgBox::RenderButtons()
{
    m_BtnReg.Render();
    m_BtnExchange.Render();
    m_BtnExit.Render();
}

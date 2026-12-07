// Purpose: Gem Disjoint And System Dialogs behavior and layout.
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


SEASON3B::CGemIntegrationDisjointMsgBox::CGemIntegrationDisjointMsgBox()
{
    m_iMiddleFrameCount = 0;
}

SEASON3B::CGemIntegrationDisjointMsgBox::~CGemIntegrationDisjointMsgBox()
{
    Release();
}

bool SEASON3B::CGemIntegrationDisjointMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width               = MSGBOX_WIDTH;
    m_iMiddleFrameCount = 1;
    height              = MSGBOX_TOP_HEIGHT + (m_iMiddleFrameCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    AddMsg(I18N::Game::DismantleJewel, RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
    SetButtonInfo();
    ChangeMiddleFrameBig();
    AddMsg(L" ", RGBA(255, 128, 0, 255), MSGBOX_FONT_BOLD);
    AddMsg(I18N::Game::SelectAJewelToDissolve, CLRDW_YELLOW, MSGBOX_FONT_BOLD);

    return true;
}

void SEASON3B::CGemIntegrationDisjointMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();

    auto vi = m_MsgDataList.begin();
    for (; vi != m_MsgDataList.end(); vi++)
    {
        SafeDelete(*vi);
    }
    m_MsgDataList.clear();
}

bool SEASON3B::CGemIntegrationDisjointMsgBox::Update()
{
    m_BtnCancel.Update();

    if (true)
    {
        COMGEM::MoveUnMixList();

        UNMIX_TEXT* pUT = COMGEM::m_UnmixTarList.GetSelectedText();
        if (pUT)
        {
            m_BtnDisjoint.SetEnable(true);
            m_BtnDisjoint.Update();
        }
    }

    return true;
}

bool SEASON3B::CGemIntegrationDisjointMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderTexts();
    RenderButtons();
    RenderGemList();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CGemIntegrationDisjointMsgBox::ChangeMiddleFrameSmall()
{
    int height = 0;

    m_iMiddleFrameCount = 1;
    height              = MSGBOX_TOP_HEIGHT + (m_iMiddleFrameCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    SetSize(GetSize().cx, height);

    m_BtnCancel.SetPos(m_BtnCancel.GetPosX(), FrameRect().y + 80);

    m_BtnDisjoint.SetEnable(false);
}

void SEASON3B::CGemIntegrationDisjointMsgBox::ChangeMiddleFrameBig()
{
    int height = 0;

    m_iMiddleFrameCount = 10;
    height              = MSGBOX_TOP_HEIGHT + (m_iMiddleFrameCount * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    SetSize(GetSize().cx, height);

    m_BtnCancel.SetPos(m_BtnCancel.GetPosX(), FrameRect().y + GetSize().cy - 50);

    m_BtnDisjoint.SetPos(m_BtnDisjoint.GetPosX(), FrameRect().y + GetSize().cy - 85);
}

void SEASON3B::CGemIntegrationDisjointMsgBox::AddMsg(const type_string& strMsg, DWORD dwColor, BYTE byFontType)
{
    auto* pMsg       = new MSGBOX_TEXTDATA;
    pMsg->strMsg     = strMsg;
    pMsg->dwColor    = dwColor;
    pMsg->byFontType = byFontType;
    m_MsgDataList.push_back(pMsg);
}

void SEASON3B::CGemIntegrationDisjointMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CGemIntegrationDisjointMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CGemIntegrationDisjointMsgBox::BlessingBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT_BLESSING);
    AddCallbackFunc(SEASON3B::CGemIntegrationDisjointMsgBox::SoulBtnDown, MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT_SOUL);
    AddCallbackFunc(SEASON3B::CGemIntegrationDisjointMsgBox::DisjointBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT_DISJOINT);
    AddCallbackFunc(SEASON3B::CGemIntegrationDisjointMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
}

CALLBACK_RESULT SEASON3B::CGemIntegrationDisjointMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                                   const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CGemIntegrationDisjointMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnBlessing.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT_BLESSING);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnSoul.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT_SOUL);
            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnDisjoint.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_GEM_DISJOINT_DISJOINT);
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

CALLBACK_RESULT SEASON3B::CGemIntegrationDisjointMsgBox::BlessingBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CGemIntegrationDisjointMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    COMGEM::SetGem(COMGEM::CELE);

    COMGEM::ResetWantedList();
    COMGEM::FindWantedList();

    if (COMGEM::m_UnmixTarList.IsEmpty() == true)
    {
        g_pSystemLogBox->AddText(I18N::Game::CanTBeDismantled, SEASON3B::TYPE_ERROR_MESSAGE);
        COMGEM::GetBack();
        pMsgBox->ChangeMiddleFrameSmall();
    }
    else
    {
        pMsgBox->ChangeMiddleFrameBig();
    }

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationDisjointMsgBox::SoulBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CGemIntegrationDisjointMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    COMGEM::SetGem(COMGEM::SOUL);

    COMGEM::ResetWantedList();
    COMGEM::FindWantedList();

    if (COMGEM::m_UnmixTarList.IsEmpty() == true)
    {
        g_pSystemLogBox->AddText(I18N::Game::CanTBeDismantled, SEASON3B::TYPE_ERROR_MESSAGE);
        COMGEM::GetBack();
        pMsgBox->ChangeMiddleFrameSmall();
    }
    else
    {
        pMsgBox->ChangeMiddleFrameBig();
    }

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationDisjointMsgBox::DisjointBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    UNMIX_TEXT* pUT = COMGEM::m_UnmixTarList.GetSelectedText();
    if (pUT)
    {
        const ITEM* pItem = FindInventoryItemBySlot(pUT->m_iInvenIdx);
        if (pItem == nullptr)
        {
            return CALLBACK_BREAK;
        }

        COMGEM::SelectFromList(pUT->m_iInvenIdx, pUT->m_cLevel);

        SEASON3B::CNewUICommonMessageBox* pMsgBox = NULL;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGemIntegrationDisjointCheckMsgBoxLayout), &pMsgBox);

        if (pMsgBox)
        {
            wchar_t strText[256] = {
                0,
            };
            int iGemLevel = COMGEM::GetUnMixGemLevel() + 1;
            int nIdx      = COMGEM::Check_Jewel(pItem->Type);
            COMGEM::SetGem(nIdx);
            mu_swprintf(strText, I18N::Game::AreYouSureToDisbandSD,
                        I18N::Game::Lookup(COMGEM::GetJewelIndex(nIdx, COMGEM::eGEM_NAME)), iGemLevel);

            pMsgBox->AddMsg(strText, CLRDW_DARKYELLOW, MSGBOX_FONT_BOLD);
            mu_swprintf(strText, I18N::Game::DissolvingCostDZen, COMGEM::m_iValue);
            pMsgBox->AddMsg(strText, CLRDW_DARKYELLOW, MSGBOX_FONT_BOLD);
        }
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGemIntegrationDisjointMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                       const leaf::xstreambuf&     xParam)
{
    COMGEM::Exit();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

void SEASON3B::CGemIntegrationDisjointMsgBox::SetButtonInfo()
{
    float x, y, width, height;

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH + 20;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;

    width        = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 40;
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnCancel.SetCancelAction();
    m_BtnCancel.SetText(I18N::Game::Close388);

    x     = UI::Dialogs::CenteredX(FrameRect(), width);
    width = MSGBOX_BTN_EMPTY_SMALL_WIDTH;
    m_BtnDisjoint.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY_SMALL, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY_SMALL);
    m_BtnDisjoint.SetText(I18N::Game::Disband);
    m_BtnDisjoint.SetEnable(false);
}

void SEASON3B::CGemIntegrationDisjointMsgBox::RenderFrame()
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
    for (int i = 0; i < m_iMiddleFrameCount; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CGemIntegrationDisjointMsgBox::RenderTexts()
{

    float x, y;

    x       = FrameRect().x;
    y       = FrameRect().y + (MSGBOX_TEXT_TOP_BLANK / 2);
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

void SEASON3B::CGemIntegrationDisjointMsgBox::RenderGemList()
{

    int x, y;
    y = FrameRect().y + 80;

    m_BtnDisjoint.Render();

    x = FrameRect().x + (GetSize().cx / 2) - (COMGEM::m_UnmixTarList.GetWidth() / 2);

    COMGEM::m_UnmixTarList.SetPosition(x, y + 40 + COMGEM::m_UnmixTarList.GetHeight() / 2.0f);
    COMGEM::RenderUnMixList();
}

void SEASON3B::CGemIntegrationDisjointMsgBox::RenderButtons()
{
    m_BtnCancel.Render();
}

//////////////////////////////////////////////////////////////////////////

SEASON3B::CSystemMenuMsgBox::CSystemMenuMsgBox() {}

SEASON3B::CSystemMenuMsgBox::~CSystemMenuMsgBox()
{
    Release();
}

bool SEASON3B::CSystemMenuMsgBox::Create(float fPriority)
{
    int x, y, width, height;

    SetAddCallbackFunc();

    width  = MSGBOX_WIDTH;
    height = MSGBOX_TOP_HEIGHT + (5 * MSGBOX_MIDDLE_HEIGHT) + MSGBOX_BOTTOM_HEIGHT;

    CNewUIMessageBoxBase::CreateCentered(width, height, fPriority);

    SetButtonInfo();

    return true;
}

void SEASON3B::CSystemMenuMsgBox::Release()
{
    CNewUIMessageBoxBase::Release();
}

bool SEASON3B::CSystemMenuMsgBox::Update()
{
    m_BtnGameOver.Update();
    m_BtnChooseServer.Update();
    m_BtnChooseCharacter.Update();
    m_BtnOption.Update();
    m_BtnCancel.Update();
    return true;
}

bool SEASON3B::CSystemMenuMsgBox::Render()
{
    EnableAlphaTest();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderFrame();
    RenderButtons();
    DisableAlphaBlend();
    return true;
}

void SEASON3B::CSystemMenuMsgBox::RenderFrame()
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
    for (int i = 0; i < 5; ++i)
    {
        RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_MIDDLE, x, y, width, height);
        y += height;
    }

    x      = FrameRect().x;
    width  = MSGBOX_WIDTH;
    height = MSGBOX_BOTTOM_HEIGHT;
    RenderImage(CNewUIMessageBoxMng::IMAGE_MSGBOX_BOTTOM, x, y, width, height);
}

void SEASON3B::CSystemMenuMsgBox::RenderButtons()
{
    m_BtnGameOver.Render();
    m_BtnChooseServer.Render();
    m_BtnChooseCharacter.Render();
    m_BtnOption.Render();
    m_BtnCancel.Render();
}

void SEASON3B::CSystemMenuMsgBox::SetAddCallbackFunc()
{
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::LButtonUp, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::GameOverBtnDown, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_GAMEOVER);
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::ChooseServerBtnDown, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_CHOOSESERVER);
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::ChooseCharacterBtnDown,
                    MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_CHOOSECHARACTER);
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::OptionBtnDown, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_OPTION);
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    AddCallbackFunc(SEASON3B::CSystemMenuMsgBox::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
}

void SEASON3B::CSystemMenuMsgBox::SetButtonInfo()
{
    float x, y, width, height;


    width        = MSGBOX_BTN_EMPTY_WIDTH;
    height       = MSGBOX_BTN_EMPTY_HEIGHT;
    x            = UI::Dialogs::CenteredX(FrameRect(), width);
    y            = FrameRect().y + 23;
    m_BtnGameOver.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                          CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnGameOver.SetText(I18N::Game::ExitGame);

    y += 30.f;
    m_BtnChooseServer.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                              CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnChooseServer.SetText(I18N::Game::SelectServer);

    y += 30.f;
    m_BtnChooseCharacter.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                                 CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnChooseCharacter.SetText(I18N::Game::SwitchCharacter);

    y += 30.f;
    m_BtnOption.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnOption.SetText(I18N::Game::Option385);

    y += 30.f;
    m_BtnCancel.SetInfo(CNewUIMessageBoxMng::IMAGE_MSGBOX_BTN_EMPTY, x, y, width, height,
                        CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_EMPTY);
    m_BtnCancel.SetCancelAction();
    m_BtnCancel.SetText(I18N::Game::Cancel);
}

CALLBACK_RESULT SEASON3B::CSystemMenuMsgBox::LButtonUp(class CNewUIMessageBoxBase* pOwner,
                                                       const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CSystemMenuMsgBox*>(pOwner);
    if (pMsgBox)
    {
        if (pMsgBox->m_BtnGameOver.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_GAMEOVER);

            if (Hero->PK)
                return CALLBACK_BREAK;

            g_pNewUIHotKey->SetStateGameOver(true);

            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnChooseServer.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_CHOOSESERVER);

            if (Hero->PK)
                return CALLBACK_BREAK;

            g_pNewUIHotKey->SetStateGameOver(true);

            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnChooseCharacter.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_CHOOSECHARACTER);

            if (Hero->PK)
                return CALLBACK_BREAK;

            g_pNewUIHotKey->SetStateGameOver(true);

            return CALLBACK_BREAK;
        }
        if (pMsgBox->m_BtnOption.IsMouseIn() == true)
        {
            g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_USER_CUSTOM_SYSTEMMENU_OPTION);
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

CALLBACK_RESULT SEASON3B::CSystemMenuMsgBox::GameOverBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    SaveOptions();
    SaveMacro(L"Data\\Macro.txt");

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MIXINVENTORY))
    {
        g_pSystemLogBox->AddText(I18N::Game::ExitGameAfterClosingTheChaosInterface, SEASON3B::TYPE_ERROR_MESSAGE);
    }
    else
    {
        MUHelper::g_MuHelper.TriggerStop();
        LogOut = true;
        SocketClient->ToGameServer()->SendLogOut(LogOutType::CloseGame);
        g_ConsoleDebug->Write(MCD_SEND, L"0xF1 [SendRequestLogOut] 0");
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSystemMenuMsgBox::ChooseServerBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    View_End_Result = false;
    Suc_Or_Fail     = -1;
    M34CryWolf1st::CryWolfMVPInit();

    g_ErrorReport.Write(L"> Menu - Join another server. ");
    g_ErrorReport.WriteCurrentTime();

    SaveOptions();
    SaveMacro(L"Data\\Macro.txt");

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MIXINVENTORY))
    {
        g_pSystemLogBox->AddText(I18N::Game::ExitGameAfterClosingTheChaosInterface, SEASON3B::TYPE_ERROR_MESSAGE);
    }
    else
    {
        MUHelper::g_MuHelper.TriggerStop();
        g_pNewUIMng->ResetActiveUIObj();
        LogOut = true;
        SocketClient->ToGameServer()->SendLogOut(LogOutType::BackToServerSelection);
        g_ConsoleDebug->Write(MCD_SEND, L"0xF1 [SendRequestLogOut] 2");
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSystemMenuMsgBox::ChooseCharacterBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                    const leaf::xstreambuf&     xParam)
{
    View_End_Result = false;
    Suc_Or_Fail     = -1;
    M34CryWolf1st::CryWolfMVPInit();

    g_ErrorReport.Write(L"> Menu - Join with another character. ");
    g_ErrorReport.WriteCurrentTime();

    // Save the settings selected in the game.
    SaveOptions();
    SaveMacro(L"Data\\Macro.txt");

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_MIXINVENTORY))
    {
        g_pSystemLogBox->AddText(I18N::Game::ExitGameAfterClosingTheChaosInterface, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
    else
    {
        MUHelper::g_MuHelper.TriggerStop();
        g_pNewUIMng->ResetActiveUIObj();
        LogOut = true;
        SocketClient->ToGameServer()->SendLogOut(LogOutType::BackToCharacterSelection);
        g_ConsoleDebug->Write(MCD_SEND, L"0xF1 [SendRequestLogOut] 1");
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSystemMenuMsgBox::OptionBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    g_pNewUISystem->Show(SEASON3B::INTERFACE_OPTION);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CSystemMenuMsgBox::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

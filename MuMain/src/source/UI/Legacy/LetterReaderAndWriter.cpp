// Purpose: Letter Reader And Writer behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UIWindows.h"
#include "Core/Time/FrameTimerScheduler.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/AI/GOBoid.h"
#include "UIManager.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/GlobalUBO.h"
#include "Character/CSParts.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "Camera/CameraProjection.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include "I18N/All.h"

extern int              g_iChatInputType;
extern DWORD            g_dwActiveUIID;
extern DWORD            g_dwMouseUseUIID;
extern CUITextInputBox* g_pSingleTextInputBox;
extern DWORD            g_dwTopWindow;
extern DWORD            g_dwKeyFocusUIID;
extern void             ReceiveLetterText(std::span<const BYTE> ReceiveBuffer, bool isCached);


extern int g_iLetterReadNextPos_x, g_iLetterReadNextPos_y;
void SetLineColor(int iType, float fAlphaRate = 1.0f);
void RenderWindowVLine(float x,float y,float h);
void RenderWindowHLine(float x,float y,float w);
bool TestAlphabeticOrder(const wchar_t* left, const wchar_t* right, BOOL* equal = nullptr);

void CUILetterWriteWindow::ConfigureLetterActions()
{
    m_SendButton.Init(1, I18N::Game::Send);
    m_SendButton.SetParentUIID(GetUIID());
    m_SendButton.SetArrangeType(2, 12, 16);
    m_SendButton.SetSize(50, 14);

    m_CloseButton.Init(2, I18N::Game::Close388);
    m_CloseButton.SetParentUIID(GetUIID());
    m_CloseButton.SetArrangeType(2, 63, 16);
    m_CloseButton.SetSize(50, 14);

    //	m_PhotoShowButton.Init(3, I18N::Game::EitherTheReceiverDoesNotExistOrThereIsNoMailBox);
    //	m_PhotoShowButton.SetParentUIID(GetUIID());
    //	m_PhotoShowButton.SetArrangeType(2, 114, 16);
    //	m_PhotoShowButton.SetSize(50, 14);

    m_PrevPoseButton.Init(4, I18N::Game::PrevAction);
    m_PrevPoseButton.SetParentUIID(GetUIID());
    m_PrevPoseButton.SetArrangeType(2, 250, 16);
    m_PrevPoseButton.SetSize(50, 14);

    m_NextPoseButton.Init(5, I18N::Game::NextAction);
    m_NextPoseButton.SetParentUIID(GetUIID());
    m_NextPoseButton.SetArrangeType(2, 301, 16);
    m_NextPoseButton.SetSize(50, 14);
}
void CUILetterWriteWindow::InitControls()
{
    SIZE size;
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::Receiver, wcslen(I18N::Game::Receiver), &size);

    size.cx = (size.cx / g_fScreenRate_x) + 0.5f;

    m_MailtoInputBox.Init(g_hWnd, 238, 14, 50);
    m_MailtoInputBox.SetParentUIID(m_dwUIID);
    m_MailtoInputBox.SetFont(g_hFont);
    m_MailtoInputBox.SetOption(UIOPTION_NULL);
    m_MailtoInputBox.SetBackColor(0, 0, 0, 0);
    m_MailtoInputBox.SetTextLimit(MAX_USERNAME_SIZE);
    m_MailtoInputBox.SetParentUIID(GetUIID());
    m_MailtoInputBox.SetArrangeType(0, size.cx, 3);
    m_MailtoInputBox.SetState(UISTATE_NORMAL);

    m_TitleInputBox.Init(g_hWnd, 238, 14, 50);
    m_TitleInputBox.SetParentUIID(m_dwUIID);
    m_TitleInputBox.SetFont(g_hFont);
    m_TitleInputBox.SetOption(UIOPTION_NULL);
    m_TitleInputBox.SetBackColor(0, 0, 0, 0);
    m_TitleInputBox.SetTextLimit(MAX_LETTER_TITLE_LENGTH - 1);
    m_TitleInputBox.SetParentUIID(GetUIID());
    m_TitleInputBox.SetArrangeType(0, size.cx, 18);
    m_TitleInputBox.SetState(UISTATE_NORMAL);

    m_TextInputBox.SetMultiline(TRUE);
    m_TextInputBox.Init(g_hWnd, 238, 135, 50);
    m_TextInputBox.SetTextLimit(MAX_LETTERTEXT_LENGTH - 1);
    m_TextInputBox.SetParentUIID(m_dwUIID);
    m_TextInputBox.SetFont(g_hFont);
    m_TextInputBox.SetOption(UIOPTION_NULL);
    m_TextInputBox.SetBackColor(0, 0, 0, 0);
    m_TextInputBox.SetParentUIID(GetUIID());
    m_TextInputBox.SetArrangeType(0, 5, 33);
    m_TextInputBox.SetState(UISTATE_NORMAL);

    m_MailtoInputBox.SetTabTarget(&m_TitleInputBox);
    m_TitleInputBox.SetTabTarget(&m_TextInputBox);
    m_TextInputBox.SetTabTarget(&m_MailtoInputBox);

    ConfigureLetterActions();

    m_MailtoInputBox.GiveFocus();
    m_iLastTabIndex = 0;
    m_bHaveTextBox  = TRUE;

    m_Photo.Init(0);
    m_Photo.SetOption(UIPHOTOVIEWER_CANCONTROL);
    m_Photo.SetParentUIID(GetUIID());
    m_Photo.SetArrangeType(1, 119, 30);
    m_Photo.SetSize(119, RHeight() - 49);
    m_Photo.CopyPlayer();
    m_Photo.SetAutoupdatePlayer(TRUE);
    m_Photo.SetAnimation(AT_STAND1);
    m_Photo.SetAngle(90);
    Refresh();
}

void CUILetterWriteWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);

    SetPosition(50, 50);
    SetSize(250, 216);
    SetLimitSize(250, 150);
    SetOption(UIWINDOWSTYLE_TITLEBAR | UIWINDOWSTYLE_FRAME | UIWINDOWSTYLE_MOVEABLE | UIWINDOWSTYLE_MINBUTTON);

    m_iShowType = 1;
    SetSize(GetWidth() + 120, GetHeight());
    SetLimitSize(250 + 120, 150);
}

void CUILetterWriteWindow::Refresh()
{
    m_MailtoInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_TitleInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_SendButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_CloseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    //m_PhotoShowButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_PrevPoseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_NextPoseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_Photo.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
}

void CUILetterWriteWindow::SetMailtoText(const wchar_t* pszText)
{
    m_MailtoInputBox.SetText(pszText);
    m_TitleInputBox.GiveFocus();
    m_iLastTabIndex = 1;
}

void CUILetterWriteWindow::SetMainTitleText(const wchar_t* pszText)
{
    m_TitleInputBox.SetText(pszText);
    m_TextInputBox.GiveFocus();
    m_iLastTabIndex = 2;
}

void CUILetterWriteWindow::SetMailContextText(const wchar_t* pszText)
{
    m_TextInputBox.SetText(pszText);
}

void CUILetterWriteWindow::RenderSub()
{
    EnableAlphaTest();
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_SendButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_CloseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_MailtoInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_TitleInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        //m_PhotoShowButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_PrevPoseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_NextPoseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_Photo.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        //		if (GetState() == UISTATE_RESIZE)
        //		{
        //			m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        //		}
    }

    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(0), (float)RWidth(), 29.0f);
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(14), (float)RWidth(), 1.0f);
    RenderColor((float)RPos_x(0), (float)RPos_y(29), (float)RWidth(), 1.0f);

    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 19, (float)RWidth(), 19.0f);
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 19, (float)RWidth(), 1.0f);
    EndRenderColor();

    SIZE size;

    g_pRenderText->SetTextColor(230, 220, 200, 255);
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::Receiver, wcslen(I18N::Game::Receiver), &size);
    g_pRenderText->RenderText(RPos_x(3), RPos_y(3), I18N::Game::Receiver, size.cx / g_fScreenRate_x, 0, RT3_SORT_RIGHT);
    g_pRenderText->RenderText(RPos_x(3), RPos_y(18), I18N::Game::Title, size.cx / g_fScreenRate_x, 0, RT3_SORT_RIGHT);

    m_MailtoInputBox.Render();
    m_TitleInputBox.Render();
    m_TextInputBox.Render();
    DisableAlphaBlend();

    m_SendButton.Render();
    m_CloseButton.Render();
    //m_PhotoShowButton.Render();
    if (m_iShowType == 1)
    {
        m_PrevPoseButton.Render();
        m_NextPoseButton.Render();
    }
}

void CUILetterWriteWindow::RenderOver()
{
    if (m_iShowType == 1)
    {
        m_Photo.Render();
    }
}

void CUILetterWriteWindow::SendComposedLetter()
{
    wchar_t szMailto[MAX_USERNAME_SIZE + 1]   = {'\0'};
    wchar_t szTitle[MAX_LETTER_TITLE_LENGTH]  = {'\0'};
    wchar_t szTempText[MAX_LETTERTEXT_LENGTH] = {'\0'};
    m_MailtoInputBox.GetText(szMailto, MAX_USERNAME_SIZE + 1);
    m_TitleInputBox.GetText(szTitle, MAX_LETTER_TITLE_LENGTH);
    m_TextInputBox.GetText(szTempText, MAX_LETTERTEXT_LENGTH);
    if (szMailto[0] == '\0' || wcslen(szMailto) == 0)
    {
        g_pWindowMgr->AddWindow(UIWNDTYPE_OK, UIWND_DEFAULT, UIWND_DEFAULT,
                                I18N::Game::EnterTheNameOfTheReceiver);
        m_MailtoInputBox.GiveFocus();
        m_iLastTabIndex = 0;
        return;
    }

    if (szTitle[0] == '\0' || wcslen(szTitle) == 0)
    {
        g_pWindowMgr->AddWindow(UIWNDTYPE_OK, UIWND_DEFAULT, UIWND_DEFAULT,
                                I18N::Game::EnterTheTitle);
        m_TitleInputBox.GiveFocus();
        m_iLastTabIndex = 1;
        return;
    }

    if (szTempText[0] == '\0' || wcslen(szTempText) == 0)
    {
        g_pWindowMgr->AddWindow(UIWNDTYPE_OK, UIWND_DEFAULT, UIWND_DEFAULT,
                                I18N::Game::EnterYourMessage);
        m_TextInputBox.GiveFocus();
        m_iLastTabIndex = 2;
        return;
    }

    wchar_t   szText[1024] = {0};
    const int tempLen      = (int)wcslen(szTempText);

    for (int i = 0, j = 0; i < tempLen && j < MAX_LETTERTEXT_LENGTH; ++i, ++j)
    {
        if (szTempText[i] == L'\r')
        {
            szText[j] = L'\n';
            if (i + 3 < tempLen && szTempText[i + 1] == L'\n' && szTempText[i + 2] == L'\r' &&
                szTempText[i + 3] == L'\n' && j + 1 < MAX_LETTERTEXT_LENGTH)
            {
                szText[++j] = L' ';
            }
            if (i + 1 < tempLen && szTempText[i + 1] == L'\n')
            {
                ++i;
            }
        }
        else
        {
            szText[j] = szTempText[i];
        }
    }

    szText[MAX_LETTERTEXT_LENGTH] = '\0';
    WORD len                      = std::min<int>(MAX_LETTERTEXT_LENGTH, wcslen(szText));
    m_bIsSend                     = TRUE;
    int  iAngle                   = m_Photo.GetCurrentAngle() / 6;
    int  iZoom                    = (m_Photo.GetCurrentZoom() * 100.0f - 80 + 5) / 10;
    BYTE Data1                    = (iZoom << 6) & 0xC0 | iAngle & 0x3F;
    BYTE Data2                    = m_Photo.GetCurrentAction() - AT_ATTACK1;
    SocketClient->ToGameServer()->SendLetterSendRequest(GetUIID(), szMailto, szTitle, Data1, Data2,
                                                        len, szText);
}
BOOL CUILetterWriteWindow::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            switch (m_iLastTabIndex)
            {
                case 0:
                    m_MailtoInputBox.GiveFocus();
                    break;
                case 1:
                    m_TitleInputBox.GiveFocus();
                    m_iLastTabIndex = 0;
                    break;
                case 2:
                    m_TextInputBox.GiveFocus();
                    m_iLastTabIndex = 0;
                    break;
                default:
                    break;
            }
            break;
        case UI_MESSAGE_BTNLCLICK: {
            if (g_dwTopWindow != 0)
                break;

            DWORD dwUIID = 0;

            switch (m_WorkMessage.m_iParam1)
            {
                case 1:
                    if (!m_bIsSend)
                        SendComposedLetter();
                    break;
                case 2:
                    if (CloseCheck() == TRUE)
                        g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
                    break;
                case 3:
                    break;
                case 4:
                    m_Photo.ChangeAnimation(-1);
                    break;
                case 5:
                    m_Photo.ChangeAnimation(1);
                    break;
                default:
                    break;
            }
        }
        break;
        case UI_MESSAGE_YNRETURN:
            if (m_WorkMessage.m_iParam2 == 1)
            {
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
            }
            break;
        default:
            break;
    }
    return FALSE;
}

void CUILetterWriteWindow::DoActionSub(BOOL bMessageOnly)
{
    m_MailtoInputBox.DoAction(bMessageOnly);
    m_TitleInputBox.DoAction(bMessageOnly);
    m_TextInputBox.DoAction(bMessageOnly);
    m_SendButton.DoAction(bMessageOnly);
    m_CloseButton.DoAction(bMessageOnly);
    //m_PhotoShowButton.DoAction(bMessageOnly);
    if (m_iShowType == 1)
    {
        m_PrevPoseButton.DoAction(bMessageOnly);
        m_NextPoseButton.DoAction(bMessageOnly);
        m_Photo.SetShowType(m_iShowType);
        m_Photo.DoAction(bMessageOnly);
    }
}

void CUILetterWriteWindow::DoMouseActionSub() {}

BOOL CUILetterWriteWindow::CloseCheck()
{
    wchar_t szTest[16] = {0};
    m_TitleInputBox.GetText(szTest, 15);
    int iTextSize = (szTest[0] == '\0' ? 0 : wcslen(szTest));
    m_TextInputBox.GetText(szTest, 15);
    iTextSize += (szTest[0] == '\0' ? 0 : wcslen(szTest));
    if (iTextSize == 0)
    {
        return TRUE;
    }
    else
    {
        g_pWindowMgr->AddWindow(UIWNDTYPE_QUESTION, UIWND_DEFAULT, UIWND_DEFAULT,
                                I18N::Game::DoYouWishToQuitWritingThisLetter, GetUIID());
        return FALSE;
    }
}

CUILetterReadWindow::~CUILetterReadWindow()
{
    g_pWindowMgr->CloseLetterRead(m_LetterHead.m_dwLetterID);
}

void CUILetterReadWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);

    SetPosition(50, 50);
    //SetSize(213, 170);
    SetSize(250, 182);
    SetLimitSize(250, 182);
    SetOption(UIWINDOWSTYLE_TITLEBAR | UIWINDOWSTYLE_FRAME | UIWINDOWSTYLE_MOVEABLE | UIWINDOWSTYLE_MINBUTTON);

    m_LetterTextBox.SetParentUIID(GetUIID());
    m_LetterTextBox.SetArrangeType(2, 0, 20);
    m_LetterTextBox.SetResizeType(3, 0, -36);

    m_ReplyButton.Init(1, I18N::Game::Reply);
    m_ReplyButton.SetParentUIID(GetUIID());
    m_ReplyButton.SetArrangeType(2, 2, 16);
    m_ReplyButton.SetSize(50, 14);

    m_DeleteButton.Init(2, I18N::Game::Delete);
    m_DeleteButton.SetParentUIID(GetUIID());
    m_DeleteButton.SetArrangeType(2, 53, 16);
    m_DeleteButton.SetSize(50, 14);

    m_CloseButton.Init(3, I18N::Game::Close388);
    m_CloseButton.SetParentUIID(GetUIID());
    m_CloseButton.SetArrangeType(2, 186, 16);
    m_CloseButton.SetSize(50, 14);

    //	m_PhotoButton.Init(4, L">>");
    //	m_PhotoButton.SetParentUIID(GetUIID());
    //	m_PhotoButton.SetArrangeType(2, 186, 16);
    //	m_PhotoButton.SetSize(50, 14);

    m_PrevButton.Init(5, I18N::Game::Previous);
    m_PrevButton.SetParentUIID(GetUIID());
    m_PrevButton.SetArrangeType(2, 104, 16);
    m_PrevButton.SetSize(40, 14);

    m_NextButton.Init(6, I18N::Game::Next);
    m_NextButton.SetParentUIID(GetUIID());
    m_NextButton.SetArrangeType(2, 145, 16);
    m_NextButton.SetSize(40, 14);

    m_Photo.Init(0);
    m_Photo.SetOption(UIPHOTOVIEWER_CANCONTROL);
    m_Photo.SetParentUIID(GetUIID());
    m_Photo.SetArrangeType(1, 119, 15);
    m_Photo.SetResizeType(2, 119, -15);

    m_LetterTextBox.SetResizeType(3, 0 - 120, -36);
    SetSize(GetWidth() + 120, GetHeight());
    SetLimitSize(250 + 120, 182);
}

void CUILetterReadWindow::Refresh()
{
    m_LetterTextBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_ReplyButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_DeleteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_CloseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    //m_PhotoButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_PrevButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_NextButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_Photo.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

    m_LetterTextBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_LetterTextBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_Photo.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
}

void CUILetterReadWindow::SetLetter(LETTERLIST_TEXT* pLetterHead, const wchar_t* pLetterText)
{
    memcpy(&m_LetterHead, pLetterHead, sizeof(LETTERLIST_TEXT));

    wchar_t* temp = new wchar_t[wcslen(pLetterText) + 20];
    wcsncpy(temp, pLetterText, wcslen(pLetterText) + 1);
    wchar_t* context = nullptr;
    wchar_t* token   = wcstok_s(temp, L"\n", &context);
    while (token != NULL)
    {
        m_LetterTextBox.AddText(token);
        token = wcstok_s(NULL, L"\n", &context);
    }
    m_LetterTextBox.SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
    delete[] temp;
}

void CUILetterReadWindow::RenderSub()
{
    EnableAlphaTest();
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_LetterTextBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_ReplyButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_DeleteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_CloseButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_PrevButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_NextButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_Photo.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        if (GetState() == UISTATE_RESIZE)
        {
            m_LetterTextBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
            m_Photo.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        }
    }

    m_LetterTextBox.Render();

    if (m_iShowType >= 2)
    {
        SetLineColor(2);
        RenderColor((float)(RPos_x(0) + RWidth() - 120), (float)RPos_y(0) + RHeight() - 19, 1, 19);
        RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 20, (float)RWidth() - 120, 1.0f);
        SetLineColor(7);
        RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 19, (float)RWidth() - 120, 18.0f);
    }
    else
    {
        SetLineColor(2);
        RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 20, (float)RWidth(), 1.0f);
        SetLineColor(7);
        RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 19, (float)RWidth(), 18.0f);
    }

    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(14), (float)RWidth(), 1.0f);
    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(0), (float)RWidth(), 14.0f);
    EndRenderColor();

    wchar_t szMailFrom[256] = {0};
    mu_swprintf(szMailFrom, I18N::Game::SenderSSS, m_LetterHead.m_szID, m_LetterHead.m_szDate, m_LetterHead.m_szTime);
    g_pRenderText->RenderText(RPos_x(3), RPos_y(3), szMailFrom);

    m_ReplyButton.Render();
    m_DeleteButton.Render();
    m_CloseButton.Render();
    m_PrevButton.Render();
    m_NextButton.Render();

    DisableAlphaBlend();
}

void CUILetterReadWindow::RenderOver()
{
    if (m_iShowType >= 2)
    {
        m_Photo.Render();
    }
}

void CUILetterReadWindow::ReadNeighbor(DWORD id)
{
    auto* friends = g_pWindowMgr->GetFriendMainWindow();
    if (friends)
        friends->PrevNextCursorMove(g_pLetterList->GetLineNum(id ? id : m_LetterHead.m_dwLetterID));
    if (!id)
        return;
    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
    g_pWindowMgr->CloseLetterRead(m_LetterHead.m_dwLetterID);
    g_iLetterReadNextPos_x = GetPosition_x();
    g_iLetterReadNextPos_y = GetPosition_y();
    if (g_pWindowMgr->LetterReadCheck(id))
    {
        const DWORD window = g_pWindowMgr->GetLetterReadWindow(id);
        if (window)
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, window, 0);
        return;
    }
    const auto* cached = reinterpret_cast<const BYTE*>(g_pLetterList->GetLetterText(id));
    if (cached)
        ReceiveLetterText(std::span(cached, sizeof(FS_LETTER_TEXT)), true);
    else
        SocketClient->ToGameServer()->SendLetterReadRequest(id);
}
BOOL CUILetterReadWindow::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            break;
        case UI_MESSAGE_BTNLCLICK: {
            if (g_dwTopWindow != 0)
                break;
            DWORD dwUIID = 0;
            switch (m_WorkMessage.m_iParam1)
            {
                case 1: {
                    wchar_t temp[MAX_TEXT_LENGTH + 1];
                    mu_swprintf(temp, I18N::Game::WriteLetterCostDZen, g_cdwLetterCost);

                    dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_WRITELETTER, 100, 100, temp);
                    if (dwUIID == 0)
                        break;
                    ((CUILetterWriteWindow*)g_pWindowMgr->GetWindow(dwUIID))->SetMailtoText(m_LetterHead.m_szID);
                    wchar_t szMailTitle[MAX_TEXT_LENGTH + 1] = {0};
                    mu_swprintf(szMailTitle, I18N::Game::ReS, m_LetterHead.m_szText);
                    wchar_t szMailTitleResult[32 + 1] = {0};
                    CutText4(szMailTitle, szMailTitleResult, NULL, 32);
                    ((CUILetterWriteWindow*)g_pWindowMgr->GetWindow(dwUIID))->SetMainTitleText(szMailTitleResult);
                }
                break;
                case 2: {
                    wchar_t tempTxt[MAX_TEXT_LENGTH + 1] = {0};
                    wcscat(tempTxt, I18N::Game::AreYouSureYouWantToDeleteTheLetter);
                    dwUIID =
                        g_pWindowMgr->AddWindow(UIWNDTYPE_QUESTION, UIWND_DEFAULT, UIWND_DEFAULT, tempTxt, GetUIID());
                }
                break;
                case 3:
                    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
                    break;
                case 4:
                    break;
                case 5: {
                    ReadNeighbor(g_pLetterList->GetPrevLetterID(m_LetterHead.m_dwLetterID));
                }
                break;
                case 6: {
                    ReadNeighbor(g_pLetterList->GetNextLetterID(m_LetterHead.m_dwLetterID));
                }
                break;
                default:
                    break;
            }
        }
        break;
        case UI_MESSAGE_YNRETURN:
            if (m_WorkMessage.m_iParam2 == 1)
            {
                SocketClient->ToGameServer()->SendLetterDeleteRequest(m_LetterHead.m_dwLetterID);
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
            }
            break;
        default:
            break;
    }
    return FALSE;
}

void CUILetterReadWindow::DoActionSub(BOOL bMessageOnly)
{
    m_LetterTextBox.DoAction(bMessageOnly);
    m_ReplyButton.DoAction(bMessageOnly);
    m_DeleteButton.DoAction(bMessageOnly);
    m_CloseButton.DoAction(bMessageOnly);
    //m_PhotoButton.DoAction(bMessageOnly);
    m_PrevButton.DoAction(bMessageOnly);
    m_NextButton.DoAction(bMessageOnly);
    m_Photo.SetShowType(m_iShowType);
    m_Photo.DoAction(bMessageOnly);
}

void CUILetterReadWindow::DoMouseActionSub() {}

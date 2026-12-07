// Purpose: Messenger Prompt And Menu behavior and layout.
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

void CUITextInputWindow::InitControls()
{
    m_TextInputBox.Init(g_hWnd, 80, 14, 10);
    m_TextInputBox.SetParentUIID(m_dwUIID);
    m_TextInputBox.SetFont(g_hFont);
    m_TextInputBox.SetOption(UIOPTION_PAINTBACK);
    m_TextInputBox.SetBackColor(0, 0, 0, 0);
    m_TextInputBox.SetParentUIID(GetUIID());
    m_TextInputBox.SetArrangeType(0, 30, 14);
    m_TextInputBox.SetState(UISTATE_NORMAL);

    m_AddButton.Init(1, I18N::Game::OK);
    m_AddButton.SetParentUIID(GetUIID());
    m_AddButton.SetArrangeType(0, 18, 40);
    m_AddButton.SetSize(50, 20);

    m_CancelButton.Init(2, I18N::Game::Cancel);
    m_CancelButton.SetParentUIID(GetUIID());
    m_CancelButton.SetArrangeType(0, 73, 40);
    m_CancelButton.SetSize(50, 20);
    Refresh();
}

void CUITextInputWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(0);
    m_dwReturnWindowUIID = dwParentID;

    SetPosition(50, 50);
    //SetSize(213, 170);
    SetSize(150, 100);
    SetLimitSize(150, 100);
    SetOption(UIWINDOWSTYLE_FIXED);
}

void CUITextInputWindow::Refresh()
{
    m_AddButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_CancelButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

    m_TextInputBox.GiveFocus();
    m_bHaveTextBox = TRUE;
}

void CUITextInputWindow::RenderSub()
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_AddButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_CancelButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    }

    m_AddButton.Render();
    m_CancelButton.Render();
    EnableAlphaTest();
    m_TextInputBox.Render();
    DisableAlphaBlend();
}

void CUITextInputWindow::ReturnText()
{
    wchar_t* pszReturnText = new wchar_t[MAX_TEXT_LENGTH + 1];
    m_TextInputBox.GetText(pszReturnText);
    m_TextInputBox.SetText(NULL);
    if (pszReturnText[0] == '\0')
    {
        delete[] pszReturnText;
        return;
    }

    g_pWindowMgr->SendUIMessageToWindow(m_dwReturnWindowUIID, UI_MESSAGE_TXTRETURN, GetUIID(),
                                        reinterpret_cast<LONG_PTR>(pszReturnText));
    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
}

BOOL CUITextInputWindow::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            m_TextInputBox.GiveFocus();
            break;
        case UI_MESSAGE_TEXTINPUT: {
            ReturnText();
        }
        break;
        case UI_MESSAGE_BTNLCLICK: {
            switch (m_WorkMessage.m_iParam1)
            {
                case 1:
                    ReturnText();
                    break;
                case 2:
                    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
                    break;
                default:
                    break;
            }
        }
        break;
        default:
            break;
    }
    return FALSE;
}

void CUITextInputWindow::DoActionSub(BOOL bMessageOnly)
{
    m_AddButton.DoAction(bMessageOnly);
    m_CancelButton.DoAction(bMessageOnly);
    m_TextInputBox.DoAction(bMessageOnly);
}

void CUITextInputWindow::DoMouseActionSub()
{
    //	if (g_dwMouseUseUIID == GetUIID() && MouseLButton == true)
    //	{
    //		m_TextInputBox.GiveFocus();
    //	}
}

void CUIQuestionWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    if (m_iDialogType == 0)
        SetTitle(I18N::Game::Question);
    else if (m_iDialogType == 1)
        SetTitle(I18N::Game::OK);
    SetParentUIID(0);
    m_dwReturnWindowUIID = dwParentID;
    memset(m_szCaption, 0, sizeof(m_szCaption));
    memset(m_szSaveID, 0, sizeof(m_szSaveID));
    CutText3(pszTitle, m_szCaption[0], 125, 2, 256);

    SetPosition(50, 50);
    //SetSize(213, 170);
    SetSize(150, 100);
    SetLimitSize(150, 100);
    SetOption(UIWINDOWSTYLE_FIXED);

    if (m_iDialogType == 0)
    {
        m_AddButton.Init(1, I18N::Game::Yes);
        m_AddButton.SetParentUIID(GetUIID());
        m_AddButton.SetArrangeType(0, 18, 40);
        m_AddButton.SetSize(50, 20);

        m_CancelButton.Init(2, I18N::Game::No);
        m_CancelButton.SetParentUIID(GetUIID());
        m_CancelButton.SetArrangeType(0, 73, 40);
        m_CancelButton.SetSize(50, 20);
    }
    else if (m_iDialogType == 1)
    {
        m_AddButton.Init(1, I18N::Game::OK);
        m_AddButton.SetParentUIID(GetUIID());
        m_AddButton.SetArrangeType(0, 45, 40);
        m_AddButton.SetSize(50, 20);
    }
}
extern int KeyState[256];

void CUIQuestionWindow::Refresh()
{
    m_AddButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_CancelButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

    KeyState[VK_RETURN] = true;
}

void CUIQuestionWindow::RenderSub()
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_AddButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_CancelButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    }

    g_pRenderText->SetTextColor(255, 255, 255, 255);
    g_pRenderText->SetBgColor(0);

    SIZE TextSize;
    g_pRenderText->RenderText(RPos_x(5), RPos_y(8), m_szCaption[0], 0, 0, RT3_SORT_LEFT, &TextSize);
    if (m_szCaption[1][0] != '\0')
        g_pRenderText->RenderText(RPos_x(5), RPos_y(8 + TextSize.cy), m_szCaption[1]);

    m_AddButton.Render();
    if (m_iDialogType == 0)
        m_CancelButton.Render();
}

BOOL CUIQuestionWindow::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            break;
        case UI_MESSAGE_BTNLCLICK: {
            switch (m_WorkMessage.m_iParam1)
            {
                case 1:
                    if (m_dwReturnWindowUIID == -1)
                    {
                        SocketClient->ToGameServer()->SendFriendAddResponse(0x01, m_szSaveID);
                    }
                    else if (m_dwReturnWindowUIID != 0)
                    {
                        g_pWindowMgr->SendUIMessageToWindow(m_dwReturnWindowUIID, UI_MESSAGE_YNRETURN, GetUIID(), 1);
                    }
                    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
                    break;
                case 2:
                    if (m_iDialogType != 0)
                        break;
                    if (m_dwReturnWindowUIID == -1)
                    {
                        SocketClient->ToGameServer()->SendFriendAddResponse(0x00, m_szSaveID);
                    }
                    else if (m_dwReturnWindowUIID != 0)
                    {
                        g_pWindowMgr->SendUIMessageToWindow(m_dwReturnWindowUIID, UI_MESSAGE_YNRETURN, GetUIID(), 0);
                    }
                    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
                    break;
                default:
                    break;
            }
        }
        break;
        default:
            break;
    }
    return FALSE;
}

void CUIQuestionWindow::DoActionSub(BOOL bMessageOnly)
{
    if (g_pWindowMgr->GetTopWindowUIID() == GetUIID() && PressKey(VK_RETURN))
    {
        SendUIMessage(UI_MESSAGE_BTNLCLICK, 1, 0);
    }

    m_AddButton.DoAction(bMessageOnly);
    m_CancelButton.DoAction(bMessageOnly);
}

void CUIQuestionWindow::SaveID(const wchar_t* pszText)
{
    if (pszText[0] != '\0')
    {
        wcsncpy(m_szSaveID, pszText, MAX_USERNAME_SIZE);
        m_szSaveID[MAX_USERNAME_SIZE] = '\0';
    }
    else
        m_szSaveID[0] = '\0';
}

void CUIFriendMenu::Reset()
{
    if (m_WindowList.size() != 0)
        m_WindowListSelectIter = m_WindowList.end();

    m_WindowList.clear();
    m_NewChatWindowList.clear();
    RemoveAllRequestWindow();
}

void CUIFriendMenu::Init()
{
    memset(&m_WorkMessage, 0, sizeof(UI_MESSAGE));
    m_iMouseClickPos_x = 0;
    m_iMouseClickPos_y = 0;
    m_iMinWidth        = 100;
    m_iMinHeight       = 100;
    m_iMaxWidth        = 0;
    m_iMaxHeight       = 0;
    SetOption(UIWINDOWSTYLE_NULL);
    m_bHaveTextBox        = FALSE;
    m_iControlButtonClick = 0;

    m_iFriendMenuPos_y  = 459 - 24;
    m_iFriendMenuHeight = 18;
    SetPosition(582, m_iFriendMenuPos_y);
    SetSize(52, 0);  //m_iFriendMenuHeight);
    m_fLineHeight          = 0;
    m_WindowListSelectIter = m_WindowList.end();
    SetState(UISTATE_HIDE);
    m_fMenuAlpha    = 0;
    m_fMenuAlphaAdd = 0;
    m_bNewMailAlert = FALSE;
    m_iBlinkTemp    = 0;
    m_iLetterBlink  = 0;
    m_fBlinkAccum   = 0.f;
    m_bHotKey       = FALSE;
}

void CUIFriendMenu::AddWindow(DWORD dwUIID, CUIBaseWindow* pWindow)
{
    if (pWindow == NULL)
        return;

    m_WindowList.push_back(dwUIID);
}

void CUIFriendMenu::RemoveWindow(DWORD dwUIID)
{
    BOOL bFind = FALSE;
    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter)
    {
        if (*m_WindowListIter == dwUIID)
        {
            bFind = TRUE;
            break;
        }
    }
    if (bFind == FALSE)
        return;
    m_WindowList.erase(m_WindowListIter);
    m_WindowListSelectIter = m_WindowList.end();
}

BOOL CUIFriendMenu::HandleMessage()
{
    return FALSE;
}

void CUIFriendMenu::DoActionSub(BOOL bMessageOnly)
{
    if (m_bHotKey == TRUE && PressKey(VK_RETURN))
    {
        if (m_WindowListSelectIter != m_WindowList.end() && g_pWindowMgr->GetWindow(*m_WindowListSelectIter) != NULL)
        {
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, *m_WindowListSelectIter, 0);
        }
        HideMenu();
        m_bHotKey = FALSE;
    }
}

void CUIFriendMenu::SelectMenuRow(int iLineHeight)
{
    m_bHotKey = FALSE;
    g_pWindowMgr->SetWindowsEnable(m_dwUIID);

    int iSelectLine  = m_WindowList.size() - (MouseY - m_iFriendMenuPos_y + iLineHeight) / (m_fLineHeight + 4);
    m_WindowListIter = m_WindowList.begin();
    for (int i = 0; i < iSelectLine; ++i)
    {
        ++m_WindowListIter;
        if (m_WindowListIter == m_WindowList.end())
            break;
    }
    m_WindowListSelectIter = m_WindowListIter;
    if (m_WindowListSelectIter == m_WindowList.end())
        return;  // #MG-16: never dereference end
    if (MouseLButtonPop && GetState() == UISTATE_NORMAL)
    {
        SetFocus(g_hWnd);
        PlayBuffer(SOUND_CLICK01);
        MouseLButtonPop = FALSE;
        if (g_pWindowMgr->GetWindow(*m_WindowListSelectIter) == NULL)
            ;
        else if (g_pWindowMgr->GetWindow(*m_WindowListSelectIter)->GetState() == UISTATE_HIDE ||
                 g_pWindowMgr->GetTopNotMainWindowUIID() != *m_WindowListSelectIter)
        {
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, *m_WindowListSelectIter, 0);
            MouseLButton = false;
        }
        else
        {
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_HIDE, *m_WindowListSelectIter, 0);
        }
        HideMenu();
    }
    MouseOnWindow = true;
}
void CUIFriendMenu::DoMouseActionSub()
{
    int iLineHeight = (m_fLineHeight + 4) * m_WindowList.size();

    if (GetState() == UISTATE_NORMAL)
    {
        if (CheckMouseIn(m_iPos_x, m_iFriendMenuPos_y - iLineHeight, m_iWidth, iLineHeight) == TRUE)
        {
            SelectMenuRow(iLineHeight);
        }
        else if (m_bHotKey == FALSE)
            m_WindowListSelectIter = m_WindowList.end();
    }
}

int CUIFriendMenu::GetBlinkTemp()
{
    return m_iBlinkTemp;
}

void CUIFriendMenu::IncreaseBlinkTemp()
{
    // Tick the blink phase on the 25fps reference clock instead of raw rendered
    // frames, so the chat/mail envelope blink cycle and new-mail auto-dismiss keep
    // a constant wall-clock period at 30/60/144Hz.
    extern float FPS_ANIMATION_FACTOR;
    m_fBlinkAccum += FPS_ANIMATION_FACTOR;
    while (m_fBlinkAccum >= 1.0f)
    {
        m_fBlinkAccum -= 1.0f;
        ++m_iBlinkTemp;

        if (m_iBlinkTemp > 23)
        {
            m_iBlinkTemp = 0;
        }
    }
}

int CUIFriendMenu::GetLetterBlink()
{
    return m_iLetterBlink;
}

void CUIFriendMenu::IncreaseLetterBlink()
{
    m_iLetterBlink++;

    if (m_iLetterBlink > 5)
    {
        m_iLetterBlink  = 0;
        m_bNewMailAlert = FALSE;
    }
}

void CUIFriendMenu::DrawOpenMailAlert(BOOL bIsAlertTime)
{
    if (g_pFriendMenu->IsNewMailAlert())
    {
        if (g_pLetterList->CheckNoReadLetter() == FALSE)
            g_pFriendMenu->SetNewMailAlert(FALSE);

        if (bIsAlertTime)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 16, m_iPos_x + 36, m_iFriendMenuPos_y + 7, 15.f, 9.f, 0.f, 0.f,
                         15.f / 16.f, 9.f / 16.f);
            if (m_iBlinkTemp % 24 == 11)
                ++m_iLetterBlink;
            if (m_iLetterBlink > 5)
            {
                m_iLetterBlink = 0;
                g_pFriendMenu->SetNewMailAlert(FALSE);
            }
        }
    }
    else if (g_pLetterList->CheckNoReadLetter())
    {
        RenderBitmap(BITMAP_INTERFACE_EX + 16, m_iPos_x + 36, m_iFriendMenuPos_y + 7, 15.f, 9.f, 0.f, 0.f,
                     15.f / 16.f, 9.f / 16.f);
    }
}
void CUIFriendMenu::DrawClosedMailAlert(BOOL bIsAlertTime)
{
    if (g_pFriendMenu->IsNewMailAlert())
    {
        if (bIsAlertTime)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 16, m_iPos_x + 33, m_iFriendMenuPos_y + 5, 15.f, 9.f, 0.f, 0.f,
                         15.f / 16.f, 9.f / 16.f);
            if (m_iBlinkTemp % 24 == 11)
                ++m_iLetterBlink;
            if (m_iLetterBlink > 5)
            {
                m_iLetterBlink = 0;
                g_pFriendMenu->SetNewMailAlert(FALSE);
            }
        }
    }
    else if (g_pLetterList->CheckNoReadLetter())
    {
        RenderBitmap(BITMAP_INTERFACE_EX + 16, m_iPos_x + 33, m_iFriendMenuPos_y + 5, 15.f, 9.f, 0.f, 0.f,
                     15.f / 16.f, 9.f / 16.f);
    }
}
void CUIFriendMenu::RenderFriendButton()
{
    BOOL bIsAlertTime = (m_iBlinkTemp % 24 < 12);
    if (g_pWindowMgr->GetFriendMainWindow() != NULL)
    {
        RenderBitmap(BITMAP_INTERFACE_EX + 18, m_iPos_x, m_iFriendMenuPos_y, m_iWidth, m_iFriendMenuHeight, 0.f, 0.f,
                     m_iWidth / 64.f, m_iFriendMenuHeight / 32.f);

        if (g_pFriendMenu->IsNewChatAlert() && bIsAlertTime)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 17, m_iPos_x + 7, m_iFriendMenuPos_y + 3, 25.f, 14.f, 0.f, 14.f / 32.f,
                         25.f / 32.f, 14.f / 32.f);
        }
        DrawOpenMailAlert(bIsAlertTime);
    }
    else
    {
        if (g_pFriendMenu->IsNewChatAlert() && bIsAlertTime)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 17, m_iPos_x + 4, m_iFriendMenuPos_y + 2, 25.f, 14.f, 0.f, 0.f / 32.f,
                         25.f / 32.f, 14.f / 32.f);
        }
        DrawClosedMailAlert(bIsAlertTime);
    }
    IncreaseBlinkTemp();
}

void CUIFriendMenu::RenderSub()
{
    if (m_fLineHeight == 0)
    {
        SIZE TextSize;
        MuGameTextExtent(g_pRenderText->GetFontDC(), L"0", 1, &TextSize);

        m_fLineHeight = TextSize.cy / g_fScreenRate_y;
    }
    m_fMenuAlpha += m_fMenuAlphaAdd;
    if (m_fMenuAlpha < 0.0f)
    {
        m_fMenuAlphaAdd = 0;
        m_fMenuAlpha    = 0;
    }
    else if (m_fMenuAlpha > 1.0f)
    {
        m_fMenuAlphaAdd = 0;
        m_fMenuAlpha    = 1.0f;
    }

    EnableAlphaTest();

    if (m_WindowList.empty() == false && GetState() == UISTATE_NORMAL)
    {
        int iSize = 0;
        for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end();
             ++m_WindowListIter, ++iSize)
        {
            assert(g_pWindowMgr->GetWindow(*m_WindowListIter) != NULL);
            if (g_pWindowMgr->GetWindow(*m_WindowListIter)->GetState() == UISTATE_READY)
            {
                --iSize;
                continue;
            }
        }
        if (iSize != 0)
        {
            int iLineHeight = (m_fLineHeight + 4) * iSize;

            SetLineColor(3, m_fMenuAlpha);
            RenderColor(m_iPos_x, m_iFriendMenuPos_y - iLineHeight, m_iWidth, iLineHeight);
            SetLineColor(15, m_fMenuAlpha);
            RenderColor(m_iPos_x, m_iFriendMenuPos_y - iLineHeight, m_iWidth, 1);
            RenderColor(m_iPos_x, m_iFriendMenuPos_y - iLineHeight, 1, iLineHeight);
            RenderColor(m_iPos_x + m_iWidth - 1, m_iFriendMenuPos_y - iLineHeight, 1, iLineHeight);
            RenderColor(m_iPos_x, m_iFriendMenuPos_y, m_iWidth, 1);
            EndRenderColor();

            RenderWindowList();
        }
    }
    DisableAlphaBlend();
}

void CUIFriendMenu::RenderWindowRowTitle(int i)
{
    wchar_t szText[64] = {0};
    g_pRenderText->SetBgColor(0);
    CUIBaseWindow* pChatBase            = g_pWindowMgr->GetWindow(*m_WindowListIter);
    const wchar_t* pszChatTitleOriginal = (pChatBase != nullptr) ? pChatBase->GetTitle() : L"";

    wchar_t temp[MAX_TEXT_LENGTH + 1] = {0};
    wcsncpy_s(temp, _countof(temp), pszChatTitleOriginal ? pszChatTitleOriginal : L"", _TRUNCATE);
    wchar_t*     context      = nullptr;
    wchar_t*     pszChatTitle = wcstok_s(temp, L",", &context);
    const size_t talkingLen   = wcslen(I18N::Game::Talking);
    const size_t offlineLen   = wcslen(I18N::Game::Offline);

    if (pszChatTitle != nullptr && wcslen(pszChatTitle) > talkingLen)
    {
        if (wcsncmp(pszChatTitle, I18N::Game::Offline, offlineLen) == 0 &&
            wcslen(pszChatTitle) > offlineLen + talkingLen)
        {
            CutText3(pszChatTitle + offlineLen + talkingLen, szText, m_iWidth - 8, 1, 64);
        }
        else if (wcsncmp(pszChatTitle, I18N::Game::Offline, offlineLen) != 0)
        {
            CutText3(pszChatTitle + talkingLen, szText, m_iWidth - 8, 1, 64);
        }
        else
        {
            wcsncpy_s(szText, _countof(szText), I18N::Game::Offline, _TRUNCATE);
        }
    }
    else
    {
        wcsncpy_s(szText, _countof(szText), I18N::Game::Offline, _TRUNCATE);
    }
    g_pRenderText->RenderText(m_iPos_x + 2, m_iFriendMenuPos_y - (m_fLineHeight + 4) * i + 3, szText);
}
void CUIFriendMenu::RenderWindowList()
{
    int i = 1;
    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter, ++i)
    {
        BOOL bAlert = FALSE;
        if (g_pWindowMgr->GetWindow(*m_WindowListIter)->GetState() == UISTATE_READY)
        {
            --i;
            continue;
        }
        BYTE bAlpha = m_fMenuAlpha * 255;

        for (std::deque<DWORD>::iterator iter = m_NewChatWindowList.begin(); iter != m_NewChatWindowList.end(); ++iter)
        {
            if (*iter == *m_WindowListIter)
            {
                bAlert = TRUE;
            }
        }

        if (m_WindowListSelectIter == m_WindowListIter || bAlert == TRUE)
        {
            EnableAlphaTest();
            if (m_WindowListSelectIter == m_WindowListIter)
                SetLineColor(16, m_fMenuAlpha);
            else
                SetLineColor(17, m_fMenuAlpha);
            RenderColor(m_iPos_x + 1, m_iFriendMenuPos_y - (m_fLineHeight + 4) * i + 1, m_iWidth - 2,
                        m_fLineHeight + 3);
            EndRenderColor();
            g_pRenderText->SetTextColor(0, 0, 0, bAlpha);
        }
        else
        {
            g_pRenderText->SetTextColor(230, 220, 200, bAlpha);
        }

        RenderWindowRowTitle(i);

        auto* pWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(*m_WindowListIter);
        if (pWindow != NULL && pWindow->GetUserCount() > 2)
        {
            glColor3f(255, 0, 0);
            RenderBitmap(BITMAP_INTERFACE_EX + 15, (float)m_iPos_x + m_iWidth - 7,
                         (float)m_iFriendMenuPos_y - (m_fLineHeight + 4) * i + 5, (float)4, (float)6, 0.f, 0.f,
                         4.f / 8.f, 6.f / 8.f);
            glColor3f(255, 255, 255);
        }
    }
}

void CUIFriendMenu::SelectHotkeyWindow()
{
    if (m_bHotKey == TRUE)
    {
        m_WindowListSelectIter = m_WindowList.begin();
        if (m_WindowList.size() > 1)
        {
            while (*m_WindowListSelectIter == g_pWindowMgr->GetTopWindowUIID())
            {
                ++m_WindowListSelectIter;
                if (m_WindowListSelectIter == m_WindowList.end())
                    break;
            };
        }
    }
}
void CUIFriendMenu::ShowMenu(BOOL bHotKey)
{
    if (m_WindowList.empty() == TRUE)
        return;
    m_bHotKey = bHotKey;

    if (GetState() == UISTATE_HIDE)
    {
        SetState(UISTATE_NORMAL);
        m_iHeight += (m_fLineHeight + 4) * m_WindowList.size();
        m_iPos_y -= (m_fLineHeight + 4) * m_WindowList.size();
        m_fMenuAlphaAdd = 0.25f;

        SelectHotkeyWindow();
    }
    else if (bHotKey == TRUE)
    {
        if (m_WindowListSelectIter == m_WindowList.end())
            m_WindowListSelectIter = m_WindowList.begin();
        else
        {
            ++m_WindowListSelectIter;
            if (m_WindowListSelectIter == m_WindowList.end())
                m_WindowListSelectIter = m_WindowList.begin();
        }
    }
}

void CUIFriendMenu::HideMenu()
{
    if (GetState() == UISTATE_NORMAL)
    {
        SetState(UISTATE_HIDE);
        m_iHeight       = 0;
        m_iPos_y        = m_iFriendMenuPos_y;
        m_fMenuAlphaAdd = -0.25f;
        m_bHotKey       = FALSE;
    }
}

void CUIFriendMenu::SetNewChatAlert(DWORD dwAlertWindowID)
{
    BOOL bFind = FALSE;
    for (m_WindowListIter = m_NewChatWindowList.begin(); m_WindowListIter != m_NewChatWindowList.end();
         ++m_WindowListIter)
    {
        if (*m_WindowListIter == dwAlertWindowID)
        {
            bFind = TRUE;
            break;
        }
    }
    PlayBuffer(SOUND_FRIEND_CHAT_ALERT);

    if (bFind == FALSE)
        m_NewChatWindowList.push_back(dwAlertWindowID);
}

void CUIFriendMenu::SetNewChatAlertOff(DWORD dwAlertWindowID)
{
    if (m_NewChatWindowList.empty() == TRUE)
        return;

    BOOL bFind = FALSE;
    for (m_WindowListIter = m_NewChatWindowList.begin(); m_WindowListIter != m_NewChatWindowList.end();
         ++m_WindowListIter)
    {
        if (*m_WindowListIter == dwAlertWindowID)
        {
            bFind = TRUE;
            break;
        }
    }
    if (bFind == TRUE)
        m_NewChatWindowList.erase(m_WindowListIter);
}

BOOL CUIFriendMenu::IsNewChatAlert()
{
    if (m_NewChatWindowList.empty() == FALSE)
        return TRUE;
    else
        return FALSE;
}

void CUIFriendMenu::SetNewMailAlert(BOOL bAlert)
{
    m_bNewMailAlert = bAlert;
}

DWORD CUIFriendMenu::CheckChatRoomDuplication(const wchar_t* pszTargetName)
{
    if (pszTargetName == nullptr)
        return 0;

    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter)
    {
        auto* pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(*m_WindowListIter);
        if (pChatWindow == nullptr)
            continue;
        int            iResult = 0;
        const wchar_t* pName   = pChatWindow->GetChatFriend(&iResult);
        if (iResult == 2 || iResult == 0)
        {
            continue;
        }
        else if (pName == NULL || pName[0] == '\0')
        {
            return MCI_SEQ_MAPPER;
        }
        else if (wcsncmp(pName, pszTargetName, MAX_USERNAME_SIZE) == 0)
        {
            return *m_WindowListIter;
        }
    }
    return 0;
}

void CUIFriendMenu::SendChatRoomConnectCheck()
{
    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter)
    {
        auto* pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(*m_WindowListIter);
        if (pChatWindow != nullptr)
        {
            Connection* pSocket = pChatWindow->GetCurrentSocket();
            if (pSocket != nullptr && pSocket->ToChatServer() != nullptr)
            {
                pSocket->ToChatServer()->SendKeepAlive();
            }
        }
    }
}

void CUIFriendMenu::UpdateAllChatWindowInviteList()
{
    CUIChatWindow* pChatWindow = NULL;
    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter)
    {
        pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(*m_WindowListIter);
        if (pChatWindow != NULL)
        {
            if (pChatWindow->GetShowType() == 2)
                pChatWindow->UpdateInvitePalList();
        }
    }
}

void CUIFriendMenu::AddRequestWindow(const wchar_t* szTargetName)
{
    if (szTargetName == NULL)
        return;
    if (wcslen(szTargetName) > MAX_USERNAME_SIZE)
        return;
    wchar_t* pszName = new wchar_t[MAX_USERNAME_SIZE + 1];
    wcsncpy(pszName, szTargetName, MAX_USERNAME_SIZE);
    pszName[MAX_USERNAME_SIZE] = '\0';
    m_RequestChatWindowList.push_back(pszName);
}

BOOL CUIFriendMenu::IsRequestWindow(const wchar_t* szTargetName)
{
    for (m_RequestChatWindowListIter = m_RequestChatWindowList.begin();
         m_RequestChatWindowListIter != m_RequestChatWindowList.end(); ++m_RequestChatWindowListIter)
    {
        if (wcsncmp(*m_RequestChatWindowListIter, szTargetName, MAX_USERNAME_SIZE) == 0)
            return TRUE;
    }
    return FALSE;
}

void CUIFriendMenu::RemoveRequestWindow(const wchar_t* szTargetName)
{
    BOOL bFind = FALSE;
    for (m_RequestChatWindowListIter = m_RequestChatWindowList.begin();
         m_RequestChatWindowListIter != m_RequestChatWindowList.end(); ++m_RequestChatWindowListIter)
    {
        if (wcsncmp(*m_RequestChatWindowListIter, szTargetName, MAX_USERNAME_SIZE) == 0)
        {
            bFind = TRUE;
            break;
        }
    }
    if (bFind == TRUE)
    {
        if (*m_RequestChatWindowListIter != NULL)
        {
            delete[] *m_RequestChatWindowListIter;
            *m_RequestChatWindowListIter = NULL;
        }
        m_RequestChatWindowList.erase(m_RequestChatWindowListIter);
    }
}

void CUIFriendMenu::RemoveAllRequestWindow()
{
    for (m_RequestChatWindowListIter = m_RequestChatWindowList.begin();
         m_RequestChatWindowListIter != m_RequestChatWindowList.end(); ++m_RequestChatWindowListIter)
    {
        if (*m_RequestChatWindowListIter != NULL)
        {
            delete[] *m_RequestChatWindowListIter;
            *m_RequestChatWindowListIter = NULL;
        }
    }
    m_RequestChatWindowList.clear();
}

void CUIFriendMenu::CloseAllChatWindow()
{
    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter)
    {
        g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, *m_WindowListIter, 0);
    }
    m_NewChatWindowList.clear();
    RemoveAllRequestWindow();
}

void CUIFriendMenu::LockAllChatWindow()
{
    CUIChatWindow* pWindow = NULL;
    for (m_WindowListIter = m_WindowList.begin(); m_WindowListIter != m_WindowList.end(); ++m_WindowListIter)
    {
        pWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(*m_WindowListIter);
        if (pWindow != NULL)
        {
            pWindow->AddChatText(255, I18N::Game::YouAreDisconnectedFromTheServer, 1, 0);
            pWindow->Lock(TRUE);
        }
    }
}

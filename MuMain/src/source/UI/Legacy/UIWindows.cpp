// Purpose: UI Windows behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "App/TimerIds.h"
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

namespace
{
void ReleasePortableFocusForWindow(DWORD windowId)
{
    auto* focused = CUITextInputBox::GetFocusedPortable();
    if (focused != nullptr && focused->GetParentUIID() == windowId)
        CUITextInputBox::ReleaseFocus();
}
}

int g_iLetterReadNextPos_x, g_iLetterReadNextPos_y;

CUIWindowMgr::CUIWindowMgr()
{
    m_bWindowsEnable = FALSE;
    memset(&m_WorkMessage, 0, sizeof(UI_MESSAGE));
    m_bRenderFrame     = TRUE;
    m_dwMainWindowUIID = 0;

    m_iMainWindowPos_x          = 0;
    m_iMainWindowPos_y          = 0;
    m_iMainWindowWidth          = 0;
    m_iMainWindowHeight         = 0;
    m_iMainWindowBackPos_y      = 0;
    m_iMainWindowBackHeight     = 0;
    m_bIsMainWindowMaximize     = FALSE;
    m_bChatReject               = FALSE;
    m_iLastFriendWindowTabIndex = 0;

    Core::Time::FrameTimerScheduler::Instance().SetRepeating(CHATCONNECT_TIMER, 15 * 1000,
                                                             [] { g_pFriendMenu->SendChatRoomConnectCheck(); });

    g_iLetterReadNextPos_x = UIWND_DEFAULT;
    g_iLetterReadNextPos_y = UIWND_DEFAULT;
}

CUIWindowMgr::~CUIWindowMgr()
{
    Reset();
}

void CUIWindowMgr::Reset()
{
    CancelLegacyButtonPress();
    m_dwMainWindowUIID = 0;
    for (m_WindowMapIter = m_WindowMap.begin(); m_WindowMapIter != m_WindowMap.end(); ++m_WindowMapIter)
    {
        if (m_WindowMapIter->second != NULL)
        {
            ReleasePortableFocusForWindow(m_WindowMapIter->first);
            delete m_WindowMapIter->second;
            m_WindowMapIter->second = NULL;
        }
    }
    m_WindowMap.clear();
    m_WindowArrangeList.clear();
    m_LetterReadMap.clear();

    HideAllWindowClear();
    m_ForceTopWindowList.clear();
    g_dwTopWindow                  = 0;
    m_iLastFriendWindowTabIndex    = 0;
    m_bServerEnable                = TRUE;
    m_iFriendMainWindowTitleNumber = 990;
    m_dwAddWindowUIID              = 0;
    SetChatReject(FALSE);
    if (GetFriendMainWindow() != NULL)
    {
        GetFriendMainWindow()->Reset();
    }
    if (g_iChatInputType == 0)
    {
        // for OpenMU the following line is not required.
        // 2 probably means logging out.
        SocketClient->ToGameServer()->SendSetFriendOnlineState(2);
    }
}

DWORD CUIWindowMgr::AddWindow(int iWindowType, int iPos_x, int iPos_y, const wchar_t* pszTitle, DWORD dwParentID,
                              int iOption)
{
    if (g_iChatInputType == 0 /* || g_dwTopWindow != 0*/)
        return 0;
    CUIBaseWindow* pbw = NULL;

    switch (iWindowType)
    {
        case UIWNDTYPE_EMPTY:
            pbw = new CUIDefaultWindow;
            break;
        case UIWNDTYPE_CHAT:
        case UIWNDTYPE_CHAT_READY:
            pbw = new CUIChatWindow;
            if (m_dwMainWindowUIID != 0)
            {
                auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);
                if (pMainWnd != NULL)
                    pMainWnd->AddWindow(pbw->GetUIID(), pszTitle);
            }
            break;
        case UIWNDTYPE_FRIENDMAIN:
            if (m_dwMainWindowUIID == 0)
            {
                pbw                = new CUIFriendWindow;
                m_dwMainWindowUIID = pbw->GetUIID();
                if (g_pFriendMenu->IsNewMailAlert() == TRUE)
                {
                    ((CUIFriendWindow*)pbw)->SetTabIndex(1);
                }
                else
                {
                    ((CUIFriendWindow*)pbw)->SetTabIndex(m_iLastFriendWindowTabIndex);
                }
                g_pFriendMenu->SetNewMailAlert(FALSE);
                if (IsServerEnable() == FALSE)
                {
                    SocketClient->ToGameServer()->SendFriendListRequest();
                }
            }
            else
                return 0;
            break;
        case UIWNDTYPE_TEXTINPUT:
            if (g_dwTopWindow != 0)
                return 0;
            pbw = new CUITextInputWindow;
            {
                auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);
                if (pMainWnd != NULL)
                    pMainWnd->AddWindow(pbw->GetUIID(), pszTitle);
            }
            g_dwTopWindow = pbw->GetUIID();
            break;
        case UIWNDTYPE_QUESTION:
        case UIWNDTYPE_QUESTION_FORCE:
            pbw = new CUIQuestionWindow(0);
            {
                auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);

                if (pMainWnd != NULL)
                    pMainWnd->AddWindow(pbw->GetUIID(), I18N::Game::Question);
            }
            if (iWindowType == UIWNDTYPE_QUESTION)
                g_dwTopWindow = pbw->GetUIID();
            else
                AddForceTopWindowList(pbw->GetUIID());
            break;
        case UIWNDTYPE_OK:
            if (g_dwTopWindow != 0)
                return 0;
        case UIWNDTYPE_OK_FORCE:
            pbw = new CUIQuestionWindow(1);
            {
                auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);
                if (pMainWnd != NULL)
                    pMainWnd->AddWindow(pbw->GetUIID(), I18N::Game::OK);
            }
            if (iWindowType == UIWNDTYPE_OK)
                g_dwTopWindow = pbw->GetUIID();
            else
                AddForceTopWindowList(pbw->GetUIID());
            break;
        case UIWNDTYPE_READLETTER:
            pbw = new CUILetterReadWindow;
            if (m_dwMainWindowUIID != 0)
            {
                auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);
                if (pMainWnd != NULL)
                    pMainWnd->AddWindow(pbw->GetUIID(), pszTitle);
            }
            break;
        case UIWNDTYPE_WRITELETTER:
            if (g_dwTopWindow != 0)
                return 0;
            pbw = new CUILetterWriteWindow;
            if (m_dwMainWindowUIID != 0)
            {
                auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);
                if (pMainWnd != NULL)
                    pMainWnd->AddWindow(pbw->GetUIID(), pszTitle);
            }
            break;
        default:
            return 0;
            break;
    };

    if (iPos_x == UIWND_DEFAULT)
        iPos_x = 0;
    if (iPos_y == UIWND_DEFAULT)
        iPos_y = 332;
    if (!pbw)
        return 0;

    pbw->Init(pszTitle, dwParentID);

    if (!(iOption & UIADDWND_FORCEPOSITION))
    {
        for (m_WindowMapIter = m_WindowMap.begin(); m_WindowMapIter != m_WindowMap.end(); ++m_WindowMapIter)
        {
            if (m_WindowMapIter->second->GetPosition_x() == iPos_x &&
                m_WindowMapIter->second->GetPosition_y() == iPos_y)
            {
                if (iPos_x + pbw->GetWidth() + 20 <= REFERENCE_WIDTH)
                    iPos_x += 20;
                if (iPos_y + pbw->GetHeight() + 20 <= REFERENCE_HEIGHT)
                    iPos_y += 20;
                if (iPos_x + pbw->GetWidth() + 20 > REFERENCE_WIDTH &&
                    iPos_y + pbw->GetHeight() + 20 > REFERENCE_HEIGHT)
                {
                    if (iPos_y % 10 == 9)
                    {
                        DWORD failedId = pbw->GetUIID();
                        if (m_dwMainWindowUIID == failedId)
                        {
                            m_dwMainWindowUIID = 0;
                        }
                        else if (m_dwMainWindowUIID != 0)
                        {
                            if (auto* pMainWnd = GetFriendMainWindow())
                                pMainWnd->RemoveWindow(failedId);
                        }
                        if (g_dwTopWindow == failedId)
                        {
                            g_dwTopWindow = 0;
                        }
                        RemoveForceTopWindowList(failedId);
                        delete pbw;
                        return 0;
                    }
                    iPos_x = iPos_y = iPos_y % 10 + 1;
                }
                m_WindowMapIter = m_WindowMap.begin();
            }
        }
    }
    pbw->SetPosition(iPos_x, iPos_y);

    DWORD dwUIID = pbw->GetUIID();

    m_WindowMap.insert(std::pair<DWORD, CUIBaseWindow*>(dwUIID, pbw));
    m_WindowArrangeList.push_back(dwUIID);
    if (iWindowType == UIWNDTYPE_CHAT || iWindowType == UIWNDTYPE_CHAT_READY)
        g_pFriendMenu->AddWindow(dwUIID, pbw);

    pbw->Refresh();
    if (iWindowType == UIWNDTYPE_CHAT)
    {
        ((CUIChatWindow*)pbw)->FocusReset();
    }

    return dwUIID;
}

void CUIWindowMgr::RemoveWindow(DWORD dwUIID)
{
    if (m_dwMainWindowUIID == dwUIID)
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_FRIEND);

        if (g_dwTopWindow != 0)
        {
            return;
        }

        CUIBaseWindow* pWindow = GetWindow(m_dwMainWindowUIID);
        if (pWindow != NULL)
        {
            m_iMainWindowPos_x  = pWindow->GetPosition_x();
            m_iMainWindowPos_y  = pWindow->GetPosition_y();
            m_iMainWindowWidth  = pWindow->GetWidth();
            m_iMainWindowHeight = pWindow->GetHeight();
            pWindow->GetBackPosition(&m_bIsMainWindowMaximize, &m_iMainWindowBackPos_y, &m_iMainWindowBackHeight);
            m_iLastFriendWindowTabIndex = ((CUIFriendWindow*)pWindow)->GetTabIndex();
        }
        m_dwMainWindowUIID = 0;
    }

    if (GetAddFriendWindow() == dwUIID)
    {
        SetAddFriendWindow(0);
    }

    m_WindowMapIter = m_WindowMap.find(dwUIID);
    if (m_WindowMapIter == m_WindowMap.end())
    {
        return;
    }

    CancelLegacyButtonPress();
    ReleasePortableFocusForWindow(dwUIID);

    RemoveForceTopWindowList(dwUIID);

    if (m_WindowMapIter->second != NULL)
    {
        delete m_WindowMapIter->second;
        m_WindowMapIter->second = NULL;
    }
    m_WindowMap.erase(m_WindowMapIter);
    m_WindowArrangeList.remove(dwUIID);
    if (m_WindowArrangeList.empty())
        SetWindowsEnable(FALSE);

    if (m_dwMainWindowUIID != 0)
    {
        auto* pMainWnd = (CUIFriendWindow*)GetWindow(m_dwMainWindowUIID);
        if (pMainWnd != NULL)
            pMainWnd->RemoveWindow(dwUIID);
    }
    g_pFriendMenu->RemoveWindow(dwUIID);

    if (g_dwTopWindow == dwUIID)
    {
        g_dwTopWindow = 0;
    }
}

void RenderWindowVLine(float pos_x, float pos_y, float height);
void RenderColor(float x, float y, float Width, float Height, float Alpha, int Flag);

void CUIWindowMgr::Render()
{
    for (m_WindowArrangeListIter = m_WindowArrangeList.begin(); m_WindowArrangeListIter != m_WindowArrangeList.end();
         ++m_WindowArrangeListIter)
    {
        m_WindowMapIter = m_WindowMap.find(*m_WindowArrangeListIter);
        if (m_WindowMapIter != m_WindowMap.end())
        {
            if (m_WindowMapIter->second->GetState() != UISTATE_HIDE &&
                m_WindowMapIter->second->GetState() != UISTATE_READY)
                m_WindowMapIter->second->Render();
        }
    }
    m_bRenderFrame = TRUE;
}

void CUIWindowMgr::DoAction()
{
    if (g_dwTopWindow != 0)
    {
        if (g_pWindowMgr->GetWindow(g_dwTopWindow) == NULL)
        {
            g_dwTopWindow = 0;
        }
    }

    if (GetFocus() == g_hWnd && PressKey(VK_F5))
    {
        g_pFriendMenu->ShowMenu(TRUE);
    }

    if (PressKey(VK_F6))
    {
        if ((m_bCurrentHideWindowState == FALSE || m_HideWindowList.empty() == FALSE))
        {
            g_pWindowMgr->HideAllWindow(TRUE, TRUE);
        }
    }

    if (m_dwMainWindowUIID > 0)
    {
        CUIFriendWindow* pMainWnd = GetFriendMainWindow();
        if (pMainWnd == NULL)
        {
            m_dwMainWindowUIID = 0;
        }
        else if (pMainWnd->GetState() == UISTATE_HIDE)
        {
            CloseMainWnd();
        }
    }

    for (m_WindowReverseArrangeListIter = m_WindowArrangeList.rbegin();
         m_WindowReverseArrangeListIter != m_WindowArrangeList.rend(); ++m_WindowReverseArrangeListIter)
    {
        m_WindowMapIter = m_WindowMap.find(*m_WindowReverseArrangeListIter);
        if (m_WindowMapIter != m_WindowMap.end())
        {
            if (m_WindowMapIter->second->GetState() != UISTATE_HIDE &&
                m_WindowMapIter->second->GetState() != UISTATE_READY)
                m_WindowMapIter->second->DoAction();
        }
    }

    while (m_MessageList.empty() == FALSE)
    {
        GetUIMessage();
        HandleMessage();
    }

    m_bRenderFrame = FALSE;
}

void CUIWindowMgr::ShowHideWindow(DWORD dwUIID, BOOL bShowWindow)
{
    CUIBaseWindow* pWindow = GetWindow(dwUIID);
    if (pWindow != NULL)
    {
        if (bShowWindow == TRUE)
        {
            pWindow->SetState(UISTATE_NORMAL);
        }
        else
        {
            CancelLegacyButtonPress();
            ReleasePortableFocusForWindow(dwUIID);
            pWindow->SetState(UISTATE_HIDE);
        }
    }
}

void CUIWindowMgr::HideAllWindow(BOOL bHide, BOOL bMainClose)
{
    if (bHide == TRUE)
        CancelLegacyButtonPress();

    int iCount = 0;
    for (m_WindowMapIter = m_WindowMap.begin(); m_WindowMapIter != m_WindowMap.end(); ++m_WindowMapIter)
    {
        if ((bMainClose == TRUE || m_WindowMapIter->first != m_dwMainWindowUIID) &&
            m_WindowMapIter->first != g_dwTopWindow)
        {
            if (bHide == TRUE)
            {
                if (m_WindowMapIter->second->GetState() == UISTATE_NORMAL)
                {
                    if (bMainClose == TRUE)
                        m_HideWindowList.push_back(m_WindowMapIter->first);
                    ReleasePortableFocusForWindow(m_WindowMapIter->first);
                    m_WindowMapIter->second->SetState(UISTATE_HIDE);
                }
            }
            else
            {
                for (std::list<DWORD>::iterator iter = m_HideWindowList.begin(); iter != m_HideWindowList.end(); ++iter)
                {
                    if (m_WindowMapIter->first == *iter)
                    {
                        ++iCount;
                        m_WindowMapIter->second->SetState(UISTATE_NORMAL);
                    }
                }
            }
        }
    }
    if (bHide == FALSE)
    {
        int iHideSize = m_HideWindowList.size();
        if (iHideSize - iCount > 0)
        {
            OpenMainWnd(REFERENCE_WIDTH - 250, 432 - 170);
        }
        if (iCount > 0 && GetTopNotMainWindowUIID() > 0)
        {
            SendUIMessage(UI_MESSAGE_SELECT, GetTopNotMainWindowUIID(), 0);
        }
        m_HideWindowList.clear();
    }
    else
    {
        SetWindowsEnable(FALSE);
        SetFocus(g_hWnd);
        CUITextInputBox::ReleaseFocus();
    }
}

void CUIWindowMgr::HideAllWindowClear()
{
    m_bCurrentHideWindowState = FALSE;
    m_HideWindowList.clear();
}

DWORD CUIWindowMgr::GetTopNotMainWindowUIID()
{
    if (m_WindowArrangeList.empty() == TRUE)
        return 0;
    m_WindowReverseArrangeListIter = m_WindowArrangeList.rbegin();
    DWORD dwResult                 = *m_WindowReverseArrangeListIter;
    if (dwResult == m_dwMainWindowUIID)
    {
        if (m_WindowArrangeList.size() == 1)
            return 0;
        else
            dwResult = *(++m_WindowReverseArrangeListIter);
    }
    return dwResult;
}

void CUIWindowMgr::AddWindowFinder(CUIBaseWindow* pWindow)
{
    if (pWindow == NULL)
        return;
    DWORD dwUIID = pWindow->GetUIID();
    m_WindowFindMap.insert(std::pair<DWORD, CUIBaseWindow*>(dwUIID, pWindow));
}

void CUIWindowMgr::RemoveWindowFinder(DWORD dwUIID)
{
    m_WindowMapIter = m_WindowFindMap.find(dwUIID);
    if (m_WindowMapIter != m_WindowFindMap.end())
    {
        m_WindowFindMap.erase(m_WindowMapIter);
    }
}

CUIBaseWindow* CUIWindowMgr::GetWindow(DWORD dwUIID)
{
    m_WindowMapIter = m_WindowMap.find(dwUIID);
    if (m_WindowMapIter == m_WindowMap.end())
    {
        m_WindowMapIter = m_WindowFindMap.find(dwUIID);
        if (m_WindowMapIter == m_WindowFindMap.end())
        {
            return NULL;
        }
        else
        {
            return m_WindowMapIter->second;
        }
    }
    else
        return m_WindowMapIter->second;
}

BOOL CUIWindowMgr::IsWindow(DWORD dwUIID)
{
    m_WindowMapIter = m_WindowMap.find(dwUIID);
    if (m_WindowMapIter == m_WindowMap.end())
    {
        m_WindowMapIter = m_WindowFindMap.find(dwUIID);
        if (m_WindowMapIter == m_WindowFindMap.end())
        {
            return FALSE;
        }
        else
        {
            return TRUE;
        }
    }
    else
        return TRUE;
}

void CUIWindowMgr::SendUIMessageToWindow(DWORD dwUIID, int iMessage, LONG_PTR iParam1, LONG_PTR iParam2)
{
    CUIBaseWindow* pWindow = GetWindow(dwUIID);
    if (pWindow != NULL)
    {
        pWindow->SendUIMessage(iMessage, iParam1, iParam2);
    }
}

void CUIWindowMgr::HandleMessage()
{
    assert(m_WorkMessage.m_iParam1 != 0 && "Error Handle message");

    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECT:
            if (m_WorkMessage.m_iParam1 != 0 && GetWindow(m_WorkMessage.m_iParam1) != NULL)
            {
                if (GetWindow(m_WorkMessage.m_iParam1)->HaveTextBox() == FALSE)
                {
                    if ((GetWindow(GetTopWindowUIID()) != NULL &&
                         GetWindow(GetTopWindowUIID())->HaveTextBox() == TRUE) ||
                        g_pSingleTextInputBox->HaveFocus() == TRUE)
                        SaveIMEStatus();

                    SetFocus(g_hWnd);
                    CUITextInputBox::ReleaseFocus();
                }
                if (GetWindow(m_WorkMessage.m_iParam1)->GetState() == UISTATE_HIDE)
                    ShowHideWindow(m_WorkMessage.m_iParam1, TRUE);

                const bool needArrange = m_WindowArrangeList.empty() ||
                                         (int)(*m_WindowArrangeList.rbegin()) != m_WorkMessage.m_iParam1 ||
                                         GetFocus() == g_hWnd;
                if (needArrange)
                {
                    m_WindowArrangeList.remove(m_WorkMessage.m_iParam1);
                    m_WindowArrangeList.push_back(m_WorkMessage.m_iParam1);
                    SendUIMessageToWindow(m_WorkMessage.m_iParam1, UI_MESSAGE_SELECTED, 0, 0);
                }

                SetWindowsEnable(m_WorkMessage.m_iParam1);
                g_pFriendMenu->SetNewChatAlertOff(m_WorkMessage.m_iParam1);
                g_pFriendMenu->HideMenu();
            }
            break;
        case UI_MESSAGE_HIDE:
            if (m_WorkMessage.m_iParam1 != 0)
            {
                if (g_dwTopWindow != 0 && m_dwMainWindowUIID != 0 && m_WorkMessage.m_iParam1 == (int)m_dwMainWindowUIID)
                    break;

                PlayBuffer(SOUND_CLICK01);
                ShowHideWindow(m_WorkMessage.m_iParam1, FALSE);
                m_WindowArrangeList.remove(m_WorkMessage.m_iParam1);
                m_WindowArrangeList.push_front(m_WorkMessage.m_iParam1);
                if (GetTopWindowUIID() != 0)
                {
                    CUIBaseWindow* pWindow = GetWindow(GetTopWindowUIID());
                    if (pWindow != NULL)
                    {
                        if (pWindow->GetState() != UISTATE_HIDE && pWindow->GetState() != UISTATE_READY)
                        {
                            //GetWindow(GetTopWindowUIID())->SetState(UISTATE_NORMAL);
                            SendUIMessageToWindow(GetTopWindowUIID(), UI_MESSAGE_SELECTED, 0, 0);
                        }
                        else
                        {
                            g_pWindowMgr->SetWindowsEnable(FALSE);
                            SetFocus(g_hWnd);
                            CUITextInputBox::ReleaseFocus();
                        }
                    }
                }
                else
                {
                    g_pWindowMgr->SetWindowsEnable(FALSE);
                    SetFocus(g_hWnd);
                    CUITextInputBox::ReleaseFocus();
                }
            }
            break;
        case UI_MESSAGE_MAXIMIZE:
            if (m_WorkMessage.m_iParam1 != 0)
            {
                if (GetWindow(m_WorkMessage.m_iParam1) != NULL)
                {
                    GetWindow(m_WorkMessage.m_iParam1)->Maximize();
                    PlayBuffer(SOUND_CLICK01);
                }
            }
            break;
        case UI_MESSAGE_CLOSE:
            if (m_WorkMessage.m_iParam1 != 0)
            {
                PlayBuffer(SOUND_CLICK01);

                if (GetWindow(m_WorkMessage.m_iParam1) != NULL &&
                    GetWindow(m_WorkMessage.m_iParam1)->HaveTextBox() == TRUE)
                {
                    SaveIMEStatus();
                }
                RemoveWindow(m_WorkMessage.m_iParam1);
                if (GetTopWindowUIID() != 0)
                {
                    CUIBaseWindow* pWindow = GetWindow(GetTopWindowUIID());
                    if (pWindow != NULL)
                    {
                        if (pWindow->GetState() != UISTATE_HIDE && pWindow->GetState() != UISTATE_READY)
                        {
                            //GetWindow(GetTopWindowUIID())->SetState(UISTATE_NORMAL);
                            SendUIMessageToWindow(GetTopWindowUIID(), UI_MESSAGE_SELECTED, 0, 0);
                        }
                        else
                        {
                            g_pWindowMgr->SetWindowsEnable(FALSE);
                            SetFocus(g_hWnd);
                            CUITextInputBox::ReleaseFocus();
                        }
                    }
                }
                else
                {
                    g_pWindowMgr->SetWindowsEnable(FALSE);
                    SetFocus(g_hWnd);
                    CUITextInputBox::ReleaseFocus();
                }
            }
            break;
        case UI_MESSAGE_BOTTOM:
            if (m_WorkMessage.m_iParam1 != 0 && GetWindow(m_WorkMessage.m_iParam1) != NULL)
            {
                if ((int)(*m_WindowArrangeList.begin()) != m_WorkMessage.m_iParam1)
                {
                    m_WindowArrangeList.remove(m_WorkMessage.m_iParam1);
                    m_WindowArrangeList.push_front(m_WorkMessage.m_iParam1);
                }
            }
            break;
        default:
            break;
    }
}

void CUIWindowMgr::OpenMainWnd(int iPos_x, int iPos_y)
{
    g_pWindowMgr->HideAllWindowClear();
    if (g_iChatInputType == 0)
    {
        if (g_pSystemLogBox->CheckChatRedundancy(I18N::Game::YouCannotUseTheMyFriend, 2) == FALSE)
            g_pSystemLogBox->AddText(I18N::Game::YouCannotUseTheMyFriend, SEASON3B::TYPE_SYSTEM_MESSAGE);
        return;
    }
    int iLevel = CharacterAttribute->Level;

    if (iLevel < 6)
    {
        if (g_pSystemLogBox->CheckChatRedundancy(I18N::Game::YouMustBeAtLeastLevel6ToUseTheMyFriendFunction) == FALSE)
            g_pSystemLogBox->AddText(I18N::Game::YouMustBeAtLeastLevel6ToUseTheMyFriendFunction,
                                     SEASON3B::TYPE_SYSTEM_MESSAGE);
        return;
    }

    if (m_dwMainWindowUIID != 0)
    {
        if (GetWindow(m_dwMainWindowUIID)->GetState() == UISTATE_HIDE)
        {
            ShowHideWindow(m_dwMainWindowUIID, TRUE);
            PlayBuffer(SOUND_CLICK01);
            PlayBuffer(SOUND_INTERFACE01);
        }
        else if (GetWindow(m_dwMainWindowUIID)->GetState() == UISTATE_NORMAL)
        {
            CloseMainWnd();
        }
        return;
    }
    if (m_iMainWindowWidth == 0)
    {
        AddWindow(UIWNDTYPE_FRIENDMAIN, iPos_x, iPos_y, I18N::Game::Lookup(m_iFriendMainWindowTitleNumber));
        g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, m_dwMainWindowUIID, 0);
        RefreshMainWndChatRoomList();
        PlayBuffer(SOUND_CLICK01);
        PlayBuffer(SOUND_INTERFACE01);
    }
    else
    {
        AddWindow(UIWNDTYPE_FRIENDMAIN, m_iMainWindowPos_x, m_iMainWindowPos_y,
                  I18N::Game::Lookup(m_iFriendMainWindowTitleNumber));
        g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, m_dwMainWindowUIID, 0);
        CUIBaseWindow* pWindow = GetWindow(m_dwMainWindowUIID);
        if (pWindow != NULL)
        {
            pWindow->SetSize(m_iMainWindowWidth, m_iMainWindowHeight);
            pWindow->SetBackPosition(m_bIsMainWindowMaximize, m_iMainWindowBackPos_y, m_iMainWindowBackHeight);
            // \uc708\ub3c4\uc6b0 \ubaa9\ub85d \ubcf5\uad6c
            RefreshMainWndChatRoomList();
            pWindow->Refresh();
            //			((CUIFriendWindow *)pWindow)->SetTabIndex(m_iLastFriendWindowTabIndex);
            PlayBuffer(SOUND_CLICK01);
            PlayBuffer(SOUND_INTERFACE01);
        }
        else
        {
            return;
        }
        DoAction();
    }
}

void CUIWindowMgr::CloseMainWnd()
{
    if (m_dwMainWindowUIID == 0)
        return;
    RemoveWindow(m_dwMainWindowUIID);
    //SendUIMessage(UI_MESSAGE_CLOSE, m_dwMainWindowUIID, 0);
}

void CUIWindowMgr::RefreshMainWndChatRoomList()
{
    CUIBaseWindow* pWindow = GetWindow(m_dwMainWindowUIID);
    if (pWindow == NULL)
        return;
    ((CUIFriendWindow*)pWindow)->ResetWindow();
    for (m_WindowMapIter = m_WindowMap.begin(); m_WindowMapIter != m_WindowMap.end(); ++m_WindowMapIter)
    {
        if (m_dwMainWindowUIID != m_WindowMapIter->first && m_WindowMapIter->second->GetState() != UISTATE_READY)
            ((CUIFriendWindow*)pWindow)->AddWindow(m_WindowMapIter->first, m_WindowMapIter->second->GetTitle());
    }
}

BOOL CUIWindowMgr::LetterReadCheck(DWORD dwLetterID)
{
    m_LetterReadMapIter = m_LetterReadMap.find(dwLetterID);
    if (m_LetterReadMapIter == m_LetterReadMap.end())
    {
        m_LetterReadMap.insert(std::pair<DWORD, DWORD>(dwLetterID, 0));
        return FALSE;
    }
    return TRUE;
}

void CUIWindowMgr::CloseLetterRead(DWORD dwLetterID)
{
    m_LetterReadMapIter = m_LetterReadMap.find(dwLetterID);
    if (m_LetterReadMapIter != m_LetterReadMap.end())
    {
        m_LetterReadMap.erase(m_LetterReadMapIter);
    }
}

void CUIWindowMgr::SetLetterReadWindow(DWORD dwLetterID, DWORD dwWindowUIID)
{
    m_LetterReadMapIter = m_LetterReadMap.find(dwLetterID);
    if (m_LetterReadMapIter != m_LetterReadMap.end())
    {
        m_LetterReadMapIter->second = dwWindowUIID;
    }
}

DWORD CUIWindowMgr::GetLetterReadWindow(DWORD dwLetterID)
{
    m_LetterReadMapIter = m_LetterReadMap.find(dwLetterID);
    if (m_LetterReadMapIter != m_LetterReadMap.end())
    {
        return m_LetterReadMapIter->second;
    }
    return 0;
}

void CUIWindowMgr::AddForceTopWindowList(DWORD dwWindowUIID)
{
    if (IsForceTopWindow(dwWindowUIID) == FALSE)
        m_ForceTopWindowList.push_back(dwWindowUIID);
}

void CUIWindowMgr::RemoveForceTopWindowList(DWORD dwWindowUIID)
{
    m_ForceTopWindowList.remove(dwWindowUIID);
}

BOOL CUIWindowMgr::IsForceTopWindow(DWORD dwWindowUIID)
{
    for (std::list<DWORD>::iterator iter = m_ForceTopWindowList.begin(); iter != m_ForceTopWindowList.end(); ++iter)
    {
        if (*iter == dwWindowUIID)
            return TRUE;
    }
    return FALSE;
}

void CUIWindowMgr::SetServerEnable(BOOL bFlag)
{
    m_bServerEnable = bFlag;
    if (bFlag == TRUE)
    {
        if (m_iFriendMainWindowTitleNumber != 990)
        {
            m_iFriendMainWindowTitleNumber = 990;
            if (GetFriendMainWindow() != NULL)
                GetFriendMainWindow()->SetTitle(I18N::Game::Lookup(m_iFriendMainWindowTitleNumber));
        }
    }
    else
    {
        if (m_iFriendMainWindowTitleNumber != 1066)
        {
            m_iFriendMainWindowTitleNumber = 1066;
            if (GetFriendMainWindow() != NULL)
                GetFriendMainWindow()->SetTitle(I18N::Game::Lookup(m_iFriendMainWindowTitleNumber));
        }
    }
}
void SetLineColor(int iType, float fAlphaRate)
{
    GLubyte ubWindowAlpha = 255 * fAlphaRate;

    switch (iType)
    {
        case 0:
            glColor4ub(146, 134, 121, ubWindowAlpha);
            break;
        case 1:
            glColor4ub(37, 37, 37, ubWindowAlpha);
            break;
        case 2:
            glColor4ub(106, 97, 88, ubWindowAlpha);
            break;
        case 3:
            glColor4ub(0, 0, 0, 179 * fAlphaRate);
            break;
        case 4:
            glColor4ub(173, 167, 150, ubWindowAlpha);
            break;
        case 5:
            glColor4ub(53, 49, 48, ubWindowAlpha);
            break;
        case 6:
            glColor4ub(26, 22, 21, ubWindowAlpha);
            break;
        case 7:
            glColor4ub(0, 0, 0, 255 * fAlphaRate);
            break;
        case 8:
            glColor4ub(153, 156, 166, ubWindowAlpha);
            break;
        case 9:
            glColor4ub(136, 138, 147, ubWindowAlpha);
            break;
        case 10:
            glColor4ub(83, 85, 93, ubWindowAlpha);
            break;
        case 11:
            glColor4ub(102, 104, 112, ubWindowAlpha);
            break;
        case 12:
            glColor4ub(0, 0, 8, ubWindowAlpha);
            break;
        case 13:
            glColor4ub(0, 0, 0, ubWindowAlpha);
            break;
        case 14:
            glColor4ub(185, 185, 185, ubWindowAlpha);
            break;
        case 15:
            glColor4ub(194, 194, 194, ubWindowAlpha);
            break;
        case 16:
            glColor4ub(194, 194, 194, ubWindowAlpha);
            break;
        case 17:
            glColor4ub(209, 188, 134, ubWindowAlpha);
            break;
        case 18:
            glColor4ub(205, 209, 133, ubWindowAlpha);
            break;
        default:
            break;
    }
}

void RenderWindowVLine(float pos_x, float pos_y, float height)
{
    SetLineColor(2);
    RenderColor(pos_x, pos_y, 1.0f, height);
    RenderColor(pos_x + 4, pos_y, 1.0f, height);
    SetLineColor(1);
    RenderColor(pos_x + 1, pos_y, 3.0f, height);
}

void RenderWindowHLine(float pos_x, float pos_y, float width)
{
    SetLineColor(2);
    RenderColor(pos_x, pos_y, width, 1.0f);
    RenderColor(pos_x, pos_y + 4, width, 1.0f);
    SetLineColor(1);
    RenderColor(pos_x, pos_y + 1, width, 3.0f);
}

CUIBaseWindow::CUIBaseWindow()
{
    memset(&m_WorkMessage, 0, sizeof(UI_MESSAGE));
    m_iMouseClickPos_x = 0;
    m_iMouseClickPos_y = 0;
    m_iMinWidth        = 100;
    m_iMinHeight       = 100;
    m_iMaxWidth        = 0;
    m_iMaxHeight       = 0;
    SetOption(UIWINDOWSTYLE_NORMAL);
    m_bHaveTextBox        = FALSE;
    m_iControlButtonClick = 0;
    m_bIsMaximize         = FALSE;
    m_iBackPos_y          = 0;
    m_iBackHeight         = 0;
    m_iResizeDir          = 0;
}

CUIBaseWindow::~CUIBaseWindow() {}

void CUIBaseWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);

    SetPosition(50, 50);
    SetSize(213, 170);
}

void CUIBaseWindow::SetTitle(const wchar_t* pszTitle)
{
    if (!pszTitle)
        return;

    m_strTitle = std::wstring(pszTitle);
}

void CUIBaseWindow::DrawOutLine(int iPos_x, int iPos_y, int iWidth, int iHeight)
{
    SetLineColor(0);
    RenderColor((float)iPos_x, (float)iPos_y, (float)iWidth, (float)1);
    SetLineColor(1);
    RenderColor((float)iPos_x, (float)iPos_y + 1, (float)iWidth, (float)3);
    SetLineColor(2);
    RenderColor((float)iPos_x, (float)iPos_y + 4, (float)iWidth, (float)1);

    SetLineColor(2);
    RenderColor((float)iPos_x, (float)iPos_y + iHeight - 5, (float)iWidth, (float)1);
    SetLineColor(1);
    RenderColor((float)iPos_x, (float)iPos_y + iHeight - 4, (float)iWidth, (float)3);
    SetLineColor(0);
    RenderColor((float)iPos_x, (float)iPos_y + iHeight - 1, (float)iWidth, (float)1);

    SetLineColor(0);
    RenderColor((float)iPos_x, (float)iPos_y, (float)1, (float)iHeight);
    SetLineColor(1);
    RenderColor((float)iPos_x + 1, (float)iPos_y + 5, (float)3, (float)iHeight - 10);
    SetLineColor(2);
    RenderColor((float)iPos_x + 4, (float)iPos_y + 1, (float)1, (float)iHeight - 2);

    SetLineColor(2);
    RenderColor((float)iPos_x + iWidth - 5, (float)iPos_y + 1, (float)1, (float)iHeight - 2);
    SetLineColor(1);
    RenderColor((float)iPos_x + iWidth - 4, (float)iPos_y + 5, (float)3, (float)iHeight - 10);
    SetLineColor(0);
    RenderColor((float)iPos_x + iWidth - 1, (float)iPos_y, (float)1, (float)iHeight);

    SetLineColor(4);
    RenderColor((float)iPos_x + 2, (float)iPos_y + 2, (float)1, (float)1);
    RenderColor((float)iPos_x + iWidth - 3, (float)iPos_y + 2, (float)1, (float)1);
    RenderColor((float)iPos_x + 2, (float)iPos_y + iHeight - 3, (float)1, (float)1);
    if (!CheckOption(UIWINDOWSTYLE_RESIZEABLE))
        RenderColor((float)iPos_x + iWidth - 3, (float)iPos_y + iHeight - 3, (float)1, (float)1);
}

void CUIBaseWindow::SetControlButtonColor(int iSelect)
{
    if (m_iControlButtonClick == iSelect && CheckMouseIn(m_iPos_x + m_iWidth - 38, m_iPos_y + 8, 38, 9) == TRUE)
    {
        if (MouseLButtonPush == true)
            glColor4f(0.6f, 0.6f, 0.6f, 1.0f);
        else
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    else
    {
        glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
    }
}

void CUIBaseWindow::Render()
{
    std::call_once(_controlsInitialized, [this]() { InitControls(); });

    EnableAlphaTest();

    if (m_iOptions == UIWINDOWSTYLE_NULL)
        ;
    else if (CheckOption(UIWINDOWSTYLE_FRAME))
    {
        SetLineColor(3);
        RenderColor((float)m_iPos_x, (float)m_iPos_y + 5, (float)m_iWidth, (float)m_iHeight - 10);
    }
    else
    {
        SetLineColor(3);
        RenderColor((float)m_iPos_x, (float)m_iPos_y + 5, (float)m_iWidth, (float)m_iHeight);
    }
    EndRenderColor();

    g_pRenderText->SetFont(g_hFont);

    RenderSub();

    BOOL bBackWindow = FALSE;
    if (g_pWindowMgr->GetTopWindowUIID() != GetUIID())
    {
        bBackWindow = TRUE;
    }
    if (bBackWindow == TRUE)
        glColor4f(0.5f, 0.5f, 0.5f, 1.0f);
    if (CheckOption(UIWINDOWSTYLE_FRAME))
    {
        if (CheckOption(UIWINDOWSTYLE_TITLEBAR))
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 8, (float)m_iPos_x + 6, (float)m_iPos_y + 5, (float)m_iWidth - 12,
                         (float)15, 0.f, 0.f, 4.f / 4.f, 15.f / 16.f);
            if (bBackWindow == TRUE)
                SetLineColor(10);
            else
                SetLineColor(8);
            RenderColor((float)m_iPos_x + 5, (float)m_iPos_y + 5, (float)1, (float)1);
            if (bBackWindow == TRUE)
                SetLineColor(10);
            else
                SetLineColor(9);
            RenderColor((float)m_iPos_x + 5, (float)m_iPos_y + 6, (float)1, (float)13);
            SetLineColor(10);
            RenderColor((float)m_iPos_x + 5, (float)m_iPos_y + 19, (float)1, (float)1);
            SetLineColor(11);
            RenderColor((float)m_iPos_x + m_iWidth - 6, (float)m_iPos_y + 5, (float)1, (float)1);
            SetLineColor(12);
            RenderColor((float)m_iPos_x + m_iWidth - 6, (float)m_iPos_y + 6, (float)1, (float)13);
            SetLineColor(13);
            RenderColor((float)m_iPos_x + m_iWidth - 6, (float)m_iPos_y + 19, (float)1, (float)1);
        }

        DrawOutLine(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight);
        EndRenderColor();
    }
    if (CheckOption(UIWINDOWSTYLE_TITLEBAR))
    {
        EnableAlphaTest();
        SetLineColor(2);
        RenderColor((float)m_iPos_x + 5, (float)m_iPos_y + 20, (float)m_iWidth - 10, (float)1);
        EndRenderColor();

        g_pRenderText->SetFont(g_hFontBold);
        if (bBackWindow == FALSE)
        {
            g_pRenderText->SetTextColor(230, 220, 200, 255);
        }
        else
        {
            g_pRenderText->SetTextColor(115, 110, 100, 255);
        }
        g_pRenderText->SetBgColor(0);

        wchar_t szTempTitle[256] = {0};
        CutText3(m_strTitle.c_str(), szTempTitle, m_iWidth - 50, 1, 256);
        g_pRenderText->RenderText(m_iPos_x + 9, m_iPos_y + 8, szTempTitle);
        if (CheckOption(UIWINDOWSTYLE_MINBUTTON))
        {
            SetControlButtonColor(1);
            RenderBitmap(BITMAP_INTERFACE_EX + 10,
                         (float)m_iPos_x + m_iWidth - (CheckOption(UIWINDOWSTYLE_MAXBUTTON) ? 38 : 27),
                         (float)m_iPos_y + 8, (float)9, (float)9, 0.f, 0.f, 9.f / 32.f, 9.f / 32.f);
        }
        if (CheckOption(UIWINDOWSTYLE_MAXBUTTON))
        {
            SetControlButtonColor(2);
            if (m_bIsMaximize == FALSE)
                RenderBitmap(BITMAP_INTERFACE_EX + 10, (float)m_iPos_x + m_iWidth - 27, (float)m_iPos_y + 8, (float)9,
                             (float)9, 9.f / 32.f, 0.f, 9.f / 32.f, 9.f / 32.f);
            else
                RenderBitmap(BITMAP_INTERFACE_EX + 10, (float)m_iPos_x + m_iWidth - 27, (float)m_iPos_y + 8, (float)9,
                             (float)9, 9.f / 32.f, 9.f / 32.f, 9.f / 32.f, 9.f / 32.f);
        }
        SetControlButtonColor(3);
        RenderBitmap(BITMAP_INTERFACE_EX + 10, (float)m_iPos_x + m_iWidth - 16, (float)m_iPos_y + 8, (float)9, (float)9,
                     0.f, 9.f / 32.f, 9.f / 32.f, 9.f / 32.f);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetFont(g_hFont);
    }
    if (CheckOption(UIWINDOWSTYLE_RESIZEABLE))
    {
        RenderBitmap(BITMAP_INTERFACE_EX + 11, (float)m_iPos_x + m_iWidth - 10, (float)m_iPos_y + m_iHeight - 10,
                     (float)9, (float)9, 0.f, 0.f, 9.f / 16.f, 9.f / 16.f);
    }
    if (g_pWindowMgr->GetTopWindowUIID() != GetUIID() || !g_pUIManager->IsOpen(INTERFACE_FRIEND))
    {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        DisableAlphaBlend();
    }

    RenderOver();
}

BOOL CUIBaseWindow::DoMouseAction()
{
    m_iControlButtonClick = 0;
    if (CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight))
    {
        if (CheckOption(UIWINDOWSTYLE_TITLEBAR) && CheckMouseIn(m_iPos_x + m_iWidth - 16, m_iPos_y + 8, 9, 9))
        {
            m_iControlButtonClick = 3;
            if (MouseOnWindow == false && MouseLButtonPop == true)
            {
                if (CloseCheck() == TRUE)
                {
                    g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
                }
                MouseLButtonPop = false;
            }
        }
        else if (CheckOption(UIWINDOWSTYLE_MAXBUTTON) && CheckMouseIn(m_iPos_x + m_iWidth - 27, m_iPos_y + 8, 9, 9))
        {
            m_iControlButtonClick = 2;
            if (MouseOnWindow == false && MouseLButtonPop == true)
            {
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_MAXIMIZE, GetUIID(), 0);
                MouseLButtonPop = false;
            }
        }
        else if (CheckOption(UIWINDOWSTYLE_MINBUTTON) &&
                 CheckMouseIn(m_iPos_x + m_iWidth - (CheckOption(UIWINDOWSTYLE_MAXBUTTON) ? 38 : 27), m_iPos_y + 8, 9,
                              9))
        {
            m_iControlButtonClick = 1;
            if (MouseOnWindow == false && MouseLButtonPop == true)
            {
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_HIDE, GetUIID(), 0);
                MouseLButtonPop = false;
            }
        }
        else if (CheckOption(UIWINDOWSTYLE_RESIZEABLE) && CheckMouseIn(m_iPos_x, m_iPos_y, 7, 7))
        {
            if (MouseLButton == true && GetState() != UISTATE_RESIZE && g_dwActiveUIID == 0)
            {
                g_dwActiveUIID = GetUIID();
                SetState(UISTATE_RESIZE);
                m_iResizeDir       = 315;
                m_iMouseClickPos_x = MouseX;
                m_iMouseClickPos_y = MouseY;
                m_bIsMaximize      = FALSE;
            }
        }
        else if (CheckOption(UIWINDOWSTYLE_MOVEABLE) && CheckOption(UIWINDOWSTYLE_TITLEBAR) &&
                 CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, 20))
        {
            if (MouseLButton == true && GetState() != UISTATE_MOVE && g_dwActiveUIID == 0)
            {
                g_dwActiveUIID = GetUIID();
                SetState(UISTATE_MOVE);
                m_iMouseClickPos_x = MouseX;
                m_iMouseClickPos_y = MouseY;
            }
        }
        else if (CheckOption(UIWINDOWSTYLE_RESIZEABLE) &&
                 CheckMouseIn(m_iPos_x + m_iWidth - 10, m_iPos_y + m_iHeight - 10, 10, 10))
        {
            if (MouseLButton == true && GetState() != UISTATE_RESIZE && g_dwActiveUIID == 0)
            {
                g_dwActiveUIID = GetUIID();
                SetState(UISTATE_RESIZE);
                m_iResizeDir       = 135;
                m_iMouseClickPos_x = MouseX;
                m_iMouseClickPos_y = MouseY;
                m_bIsMaximize      = FALSE;
            }
        }
        else if (g_dwActiveUIID == GetUIID() && GetState() != UISTATE_MOVE && GetState() != UISTATE_RESIZE)
        {
            MouseLButton     = false;
            MouseLButtonPush = false;
        }
        MouseOnWindow = true;
    }
    if (GetState() == UISTATE_MOVE)
    {
        if (MouseLButton == true)
        {
            if (g_dwMouseUseUIID == 0)
                g_dwMouseUseUIID = GetUIID();
            MouseOnWindow = true;

            if (m_iPos_x + MouseX - m_iMouseClickPos_x < 0)
                m_iPos_x = 0;
            else if (m_iPos_x + m_iWidth + MouseX - m_iMouseClickPos_x > REFERENCE_WIDTH)
                m_iPos_x = REFERENCE_WIDTH - m_iWidth;
            else
                m_iPos_x += MouseX - m_iMouseClickPos_x;

            if (m_iPos_y + MouseY - m_iMouseClickPos_y < 0)
            {
                m_iPos_y = 0;
            }
            else if (m_iPos_y + m_iHeight + MouseY - m_iMouseClickPos_y > REFERENCE_HEIGHT)
            {
                m_iPos_y = REFERENCE_HEIGHT - m_iHeight;
            }
            else
            {
                m_iPos_y += MouseY - m_iMouseClickPos_y;
            }

            m_iMouseClickPos_x = MouseX;
            m_iMouseClickPos_y = MouseY;
        }
        else
        {
            SetState(UISTATE_NORMAL);
            if (g_dwActiveUIID == GetUIID())
                g_dwActiveUIID = 0;
        }
    }
    else if (GetState() == UISTATE_RESIZE)
    {
        if (MouseLButton == true)
        {
            if (m_iResizeDir == 135)
            {
                if (g_dwMouseUseUIID == 0)
                    g_dwMouseUseUIID = GetUIID();
                MouseOnWindow = true;

                if (m_iPos_x + m_iWidth + MouseX - m_iMouseClickPos_x > REFERENCE_WIDTH)
                    m_iWidth = REFERENCE_WIDTH - m_iPos_x;
                else
                    m_iWidth += MouseX - m_iMouseClickPos_x;

                if (m_iWidth < m_iMinWidth)
                {
                    m_iWidth = m_iMinWidth;
                }
                else if (m_iMaxWidth > 0 && m_iWidth > m_iMaxWidth)
                {
                    m_iWidth = m_iMaxWidth;
                }
                else
                    m_iMouseClickPos_x = MouseX;

                if (m_iPos_y + m_iHeight + MouseY - m_iMouseClickPos_y > REFERENCE_HEIGHT)
                    m_iHeight = REFERENCE_HEIGHT - m_iPos_y;
                else
                    m_iHeight += MouseY - m_iMouseClickPos_y;

                if (m_iHeight < m_iMinHeight)
                {
                    m_iHeight = m_iMinHeight;
                }
                else if (m_iMaxHeight > 0 && m_iHeight > m_iMaxHeight)
                {
                    m_iHeight = m_iMaxHeight;
                }
                else
                    m_iMouseClickPos_y = MouseY;
            }
            else if (m_iResizeDir == 315)
            {
                if (g_dwMouseUseUIID == 0)
                    g_dwMouseUseUIID = GetUIID();
                MouseOnWindow = true;

                if (m_iWidth + m_iMouseClickPos_x - MouseX >= m_iMinWidth &&
                    m_iPos_x - (m_iMouseClickPos_x - MouseX) >= 0)
                {
                    m_iPos_x -= m_iMouseClickPos_x - MouseX;
                    m_iWidth += m_iMouseClickPos_x - MouseX;
                }
                m_iMouseClickPos_x = MouseX;

                if (m_iHeight + m_iMouseClickPos_y - MouseY >= m_iMinHeight &&
                    m_iPos_y - (m_iMouseClickPos_y - MouseY) >= 0)
                {
                    m_iPos_y -= m_iMouseClickPos_y - MouseY;
                    m_iHeight += m_iMouseClickPos_y - MouseY;
                }
                m_iMouseClickPos_y = MouseY;
            }
        }
        else
        {
            SetState(UISTATE_NORMAL);
            if (g_dwActiveUIID == GetUIID())
                g_dwActiveUIID = 0;
        }
    }
    DoMouseActionSub();

    return TRUE;
}

void CUIBaseWindow::Maximize()
{
    if (m_bIsMaximize == FALSE)
    {
        m_iBackPos_y  = m_iPos_y;
        m_iBackHeight = m_iHeight;
        m_iPos_y      = 0;
        m_iHeight     = REFERENCE_HEIGHT - 48;
        Refresh();
        m_bIsMaximize = TRUE;
    }
    else
    {
        m_iPos_y  = m_iBackPos_y;
        m_iHeight = m_iBackHeight;
        Refresh();
        m_bIsMaximize = FALSE;
    }
}

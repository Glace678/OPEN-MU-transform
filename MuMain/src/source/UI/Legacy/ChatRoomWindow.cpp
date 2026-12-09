// Purpose: Chat Room Window behavior and layout.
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

CUIChatWindow::CUIChatWindow() : _connection(nullptr), m_iShowType(1), m_dwRoomNumber(0) {}

CUIChatWindow::~CUIChatWindow()
{
    DisconnectToChatServer();
}

void CUIChatWindow::InitControls()
{
    m_TextInputBox.Init(g_hWnd, 238, 14, 50);
    m_TextInputBox.SetSize(180, 14);
    m_TextInputBox.SetParentUIID(m_dwUIID);
    m_TextInputBox.SetFont(g_hFont);

    m_TextInputBox.SetOption(UIOPTION_ENTERIMECHKOFF);
    m_TextInputBox.SetBackColor(0, 0, 0, 0);

    m_TextInputBox.SetParentUIID(GetUIID());
    m_TextInputBox.SetArrangeType(2, 2, 12);
    m_TextInputBox.SetState(UISTATE_NORMAL);
    m_TextInputBox.SetTextLimit(MAX_CHATROOM_TEXT_LENGTH - 1);

    m_InviteButton.Init(1, I18N::Game::Invite);
    m_InviteButton.SetParentUIID(GetUIID());
    m_InviteButton.SetSize(53, 13);
    m_InviteButton.SetArrangeType(3, 54, 14);

    m_CloseInviteButton.Init(2, I18N::Game::Invite);
    m_CloseInviteButton.SetParentUIID(GetUIID());
    m_CloseInviteButton.SetSize(73, 13);
    m_CloseInviteButton.SetArrangeType(3, 74, 14);
    Refresh();
}

void CUIChatWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    memset(m_szLastText, 0, sizeof(m_szLastText));

    SetTitle(pszTitle);
    SetParentUIID(dwParentID);

    SetPosition(50, 50);
    SetSize(250, 170);
    SetLimitSize(250, 150);

    m_ChatListBox.SetParentUIID(GetUIID());
    m_ChatListBox.SetArrangeType(2, 0, 16);
    m_ChatListBox.SetResizeType(3, 0, -16);

    m_PalListBox.SetParentUIID(GetUIID());
    m_PalListBox.SetArrangeType(3, 75, 16);
    m_PalListBox.SetResizeType(2, 75, -16);


    m_InvitePalListBox.SetParentUIID(GetUIID());
    m_InvitePalListBox.SetArrangeType(3, 75, 16);
    m_InvitePalListBox.SetResizeType(2, 75, -16);

    m_iPrevWidth = 0;
}

void CUIChatWindow::Refresh()
{
    m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_InviteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_CloseInviteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

    m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
    m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);

    m_bHaveTextBox   = TRUE;
    g_dwKeyFocusUIID = m_PalListBox.GetUIID();
}

void TranslateChattingProtocol(DWORD dwWindowUIID, const BYTE* ReceiveBuffer, int Size);

void CUIChatWindow::HandlePacketS(int32_t handle, const BYTE* ReceiveBuffer, int32_t Size)
{
    // Connection invokes this only from the main-loop callback drain. All UI-map mutations share that thread.
    auto it = ConnectionHandleToWindowUuid.find(handle);
    if (it != ConnectionHandleToWindowUuid.end() && it->second != 0)
    {
        TranslateChattingProtocol(it->second, ReceiveBuffer, Size);
    }
}

void CUIChatWindow::ConnectToChatServer(const wchar_t* pszIP, DWORD dwRoomNumber, DWORD dwTicket)
{
    DisconnectToChatServer();

    m_dwRoomNumber = dwRoomNumber;

    _connection = new Connection(pszIP, 55980, true, &HandlePacketS);

    if (!_connection->IsConnected())
    {
        delete _connection;
        _connection = nullptr;
        return;
    }

    ConnectionHandleToWindowUuid[_connection->GetHandle()] = this->GetUIID();
    _connection->ToChatServer()->SendAuthenticateExt(dwRoomNumber, dwTicket);
}

void CUIChatWindow::DisconnectToChatServer()
{
    if (_connection != nullptr)
    {
        const auto window = GetUIID();
        std::erase_if(ConnectionHandleToWindowUuid, [window](const auto& entry) { return entry.second == window; });
        if (_connection->IsConnected())
        {
            _connection->ToChatServer()->SendLeaveChatRoom();
            _connection->Close();
        }

        delete _connection;
        _connection = nullptr;
    }
}

int CUIChatWindow::AddChatPal(const wchar_t* pszID, BYTE Number, BYTE Server)
{
    BOOL bFind = FALSE;
    for (std::deque<GUILDLIST_TEXT>::iterator iter = m_PalListBox.GetFriendList().begin();
         iter != m_PalListBox.GetFriendList().end(); ++iter)
    {
        wchar_t* n = iter->m_szID;

        if (wcscmp(iter->m_szID, pszID) == 0)
        {
            iter->m_Number = Number;
            iter->m_Server = Server;
            bFind          = TRUE;
            break;
        }
    }
    if (bFind == FALSE)
        m_PalListBox.AddText(pszID, Number, Server);

    wchar_t szTitle[128] = {0};
    wcsncpy(szTitle, I18N::Game::Talking, wcslen(I18N::Game::Talking));
    m_PalListBox.MakeTitleText(szTitle);
    SetTitle(szTitle);
    g_pWindowMgr->RefreshMainWndChatRoomList();

    if (m_PalListBox.GetLineNum() >= 2)
    {
        Lock(FALSE);
    }

    if (m_PalListBox.GetLineNum() > 2)
    {
        if (m_iShowType >= 2)
            m_ChatListBox.SetResizeType(3, -80 - 80, -16);
        else
            m_ChatListBox.SetResizeType(3, -80, -16);
        m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    }

    return m_PalListBox.GetLineNum();
}

void CUIChatWindow::RemoveChatPal(const wchar_t* pszID)
{
    if (m_PalListBox.GetLineNum() > 2)
    {
        m_PalListBox.DeleteText(pszID);

        wchar_t szTitle[128] = {0};
        wcsncpy(szTitle, I18N::Game::Talking, wcslen(I18N::Game::Talking));
        m_PalListBox.MakeTitleText(szTitle);
        SetTitle(szTitle);
        g_pWindowMgr->RefreshMainWndChatRoomList();
    }

    if (m_PalListBox.GetLineNum() <= 2)
    {
        if (m_iShowType >= 2)
            m_ChatListBox.SetResizeType(3, -80 - 80, -16);
        else
            m_ChatListBox.SetResizeType(3, 0, -16);
        m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    }
}

void CUIChatWindow::AddChatText(BYTE byIndex, const wchar_t* pszText, int iType, int iColor)
{
    const wchar_t* pszID = m_PalListBox.GetNameByNumber(byIndex);
    m_ChatListBox.AddText((pszID != NULL ? pszID : L""), pszText, iType, iColor);
}

void CUIChatWindow::RenderSub()
{
    EnableAlphaTest();
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_InviteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_CloseInviteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_TextInputBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        if (GetState() == UISTATE_RESIZE)
        {
            m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
            m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
            m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        }
    }

    m_ChatListBox.Render();
    if (m_PalListBox.GetLineNum() > 2 || m_iShowType >= 2)
    {
        m_PalListBox.Render();
    }
    if (m_iShowType >= 2)
    {
        m_InvitePalListBox.Render();
        EnableAlphaTest();
        RenderWindowVLine((float)(RPos_x(0) + RWidth() - 160), (float)RPos_y(0), (float)RHeight() - 16);
    }
    if (m_PalListBox.GetLineNum() > 2 || m_iShowType >= 2)
    {
        RenderWindowVLine((float)(RPos_x(0) + RWidth() - 80), (float)RPos_y(0), (float)RHeight() - 16);
    }

    EnableAlphaTest();
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 16, (float)RWidth(), 1.0f);
    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(0) + RHeight() - 15, (float)RWidth(), 15);
    EndRenderColor();

    m_InviteButton.Render();
    m_TextInputBox.Render();
    if (m_iShowType >= 2)
        m_CloseInviteButton.Render();
    DisableAlphaBlend();
}

void CUIChatWindow::UpdateInvitePalList()
{
    g_pFriendList->UpdateFriendList(m_InvitePalListBox.GetFriendList(), NULL);

    std::deque<GUILDLIST_TEXT>::iterator iter;

    for (iter = m_PalListBox.GetFriendList().begin(); iter != m_PalListBox.GetFriendList().end(); ++iter)
    {
        if (wcscmp(iter->m_szID, Hero->ID) != 0)
            m_InvitePalListBox.DeleteText(iter->m_szID);
    }

    for (iter = m_InvitePalListBox.GetFriendList().begin(); iter != m_InvitePalListBox.GetFriendList().end();)
    {
        if (iter->m_Server >= 253)
        {
            m_InvitePalListBox.DeleteText(iter->m_szID);
            iter = m_InvitePalListBox.GetFriendList().begin();
        }
        else
        {
            ++iter;
        }
    }
    m_InvitePalListBox.Scrolling(0);
}

void CUIChatWindow::ToggleInvitePanel()
{
    if (m_iShowType == 1)
    {
        m_iShowType = 2;
        SetSize(GetWidth() + 80, GetHeight());
        SetLimitSize(250 + 80, 150, 540 / g_fScreenRate_x + 80);
        m_ChatListBox.SetResizeType(3, -80 - 80, -16);
        m_PalListBox.SetArrangeType(3, 75 + 80, 16);
        m_InviteButton.SetArrangeType(3, 54 + 80, 14);
        m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        m_CloseInviteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_InviteButton.SetCaption(I18N::Game::CloseInvitation);

        UpdateInvitePalList();

        if (m_iPos_x + m_iWidth > REFERENCE_WIDTH)
            m_iPos_x = REFERENCE_WIDTH - m_iWidth;
        Refresh();
    }
    else if (m_iShowType >= 2)
    {
        m_iShowType = 1;
        SetSize(GetWidth() - 80, GetHeight());
        SetLimitSize(250, 150, 540 / g_fScreenRate_x);
        if (m_PalListBox.GetLineNum() > 2)
            m_ChatListBox.SetResizeType(3, -80, -16);
        else
            m_ChatListBox.SetResizeType(3, 0, -16);
        m_PalListBox.SetArrangeType(3, 75, 16);
        m_InviteButton.SetArrangeType(3, 54, 14);
        m_ChatListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        m_CloseInviteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_InvitePalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_InviteButton.SetCaption(I18N::Game::Invite);
    }
}

void CUIChatWindow::InviteSelectedFriend()
{
    if (m_TextInputBox.IsLocked() == FALSE && m_InvitePalListBox.GetSelectedText() != NULL)
    {
        if (m_PalListBox.GetLineNum() <= 1)
            ;
        else if (m_PalListBox.GetLineNum() >= 30)
        {
            AddChatText(255, I18N::Game::YouHaveReachedTheMaximumNumberOfFriendsYouCanList, 1, 0);
        }
        else
        {
            SocketClient->ToGameServer()->SendChatRoomInvitationRequest(
                m_InvitePalListBox.GetSelectedText()->m_szID, m_dwRoomNumber, GetUIID());
        }
    }
}

void CUIChatWindow::SubmitChatText()
{
    wchar_t pszText[MAX_CHATROOM_TEXT_LENGTH] = {};

    m_TextInputBox.GetText(pszText, MAX_CHATROOM_TEXT_LENGTH);
    //if (CheckAbuseFilter(pszText, false))
    //{
    //    wcsncpy(pszText, I18N::Game::PwnedByTheFilter, sizeof pszText);
    //}

    if (wcsncmp(m_szLastText, pszText, MAX_CHATROOM_TEXT_LENGTH) != 0)
    {
        wcsncpy(m_szLastText, pszText, MAX_CHATROOM_TEXT_LENGTH);

        if (pszText[0] != L'\0')
        {
            int iSize = wcslen(pszText);
            if (_connection != nullptr)
            {
                _connection->ToChatServer()->SendChatMessageExt(0, pszText);
            }
        }
    }

    m_TextInputBox.SetText(NULL);
    if (m_PalListBox.GetLineNum() < 2)
    {
        Lock(TRUE);
    }
}
BOOL CUIChatWindow::HandleMessage()
{
    if (m_WorkMessage.m_iMessage == UI_MESSAGE_LISTDBLCLICK)
    {
        if (m_WorkMessage.m_iParam1 == (int)(m_InvitePalListBox.GetUIID()))
        {
            PlayBuffer(SOUND_CLICK01);
            m_WorkMessage.m_iMessage = UI_MESSAGE_BTNLCLICK;
            m_WorkMessage.m_iParam1  = 2;
        }
    }
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            m_TextInputBox.GiveFocus();
            g_dwKeyFocusUIID = m_PalListBox.GetUIID();
            break;
        case UI_MESSAGE_TEXTINPUT: {
            SubmitChatText();
        }
        break;
        case UI_MESSAGE_BTNLCLICK: {
            if (g_dwTopWindow != 0)
                break;
            DWORD dwUIID = 0;
            switch (m_WorkMessage.m_iParam1)
            {
                case 1:
                    ToggleInvitePanel();
                    break;
                case 2:
                    InviteSelectedFriend();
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

void CUIChatWindow::DoActionSub(BOOL bMessageOnly)
{
    if (m_iPrevWidth != 0 && m_iPrevWidth != m_iWidth)
    {
        int iNewWidth = RWidth() - m_InviteButton.GetWidth() - 7;
        if (m_iShowType == 2)
            iNewWidth -= m_CloseInviteButton.GetWidth() + 7;
        m_TextInputBox.SetSize(iNewWidth, 14);
    }
    m_iPrevWidth = m_iWidth;

    m_InviteButton.DoAction(bMessageOnly);
    m_ChatListBox.DoAction(bMessageOnly);
    m_PalListBox.DoAction(bMessageOnly);
    m_InvitePalListBox.DoAction(bMessageOnly);
    m_TextInputBox.DoAction(bMessageOnly);
    m_CloseInviteButton.DoAction(bMessageOnly);
}
////////////////////////////////////////////////////////////////////////////////////////////////////

void CUIChatWindow::DoMouseActionSub()
{
    //	if (g_dwMouseUseUIID == GetUIID() && MouseLButton == true)
    //	{
    //		m_TextInputBox.GiveFocus();
    //	}
}

const wchar_t* CUIChatWindow::GetChatFriend(int* piResult)
{
    if (m_PalListBox.GetFriendList().size() > 2)
    {
        if (piResult != NULL)
            *piResult = 2;
        return NULL;
    }
    else
    {
        std::deque<GUILDLIST_TEXT>& pPalList = m_PalListBox.GetFriendList();
        for (std::deque<GUILDLIST_TEXT>::iterator PalListIter = pPalList.begin(); PalListIter != pPalList.end();
             ++PalListIter)
        {
            if (wcsncmp(PalListIter->m_szID, Hero->ID, MAX_USERNAME_SIZE) != 0)
            {
                if (piResult != NULL)
                    *piResult = 1;
                return PalListIter->m_szID;
            }
        }
        if (piResult != NULL)
            *piResult = 0;
        return NULL;
    }
}

void CUIChatWindow::Lock(BOOL bFlag)
{
    const wchar_t* curTitle   = GetTitle() ? GetTitle() : L"";
    const size_t   offlineLen = wcslen(I18N::Game::Offline);
    if (bFlag == TRUE)
    {
        m_TextInputBox.Lock(TRUE);
        wchar_t szTitle[128] = {0};
        if (wcsncmp(curTitle, I18N::Game::Offline, offlineLen) != 0)
        {
            wcsncpy_s(szTitle, _countof(szTitle), I18N::Game::Offline, _TRUNCATE);
        }
        wcsncat_s(szTitle, _countof(szTitle), curTitle, _TRUNCATE);
        SetTitle(szTitle);
    }
    else
    {
        m_TextInputBox.Lock(FALSE);
        if (wcsncmp(curTitle, I18N::Game::Offline, offlineLen) == 0)
        {
            wchar_t szTitle[128] = {0};
            wcsncpy_s(szTitle, _countof(szTitle), curTitle + offlineLen, _TRUNCATE);
            SetTitle(szTitle);
        }
    }
}

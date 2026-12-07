// Purpose: Messenger Friend And Room Lists behavior and layout.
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

void CFriendList::AddFriend(const wchar_t* pszID, BYTE Number, BYTE Server)
{
    static GUILDLIST_TEXT FriendData;
    wcsncpy(FriendData.m_szID, pszID, MAX_USERNAME_SIZE);
    FriendData.m_szID[MAX_USERNAME_SIZE] = '\0';
    FriendData.m_Number                  = Number;
    FriendData.m_Server                  = Server;

    m_FriendList.insert(m_FriendList.end(), FriendData);
}

void CFriendList::RemoveFriend(const wchar_t* pszID)
{
    for (m_FriendListIter = m_FriendList.begin(); m_FriendListIter != m_FriendList.end(); ++m_FriendListIter)
    {
        if (wcsncmp(m_FriendListIter->m_szID, pszID, MAX_USERNAME_SIZE) == 0)
        {
            m_FriendList.erase(m_FriendListIter);
            break;
        }
    }
}

void CFriendList::ClearFriendList()
{
    m_FriendList.clear();
    m_FriendListIter = m_FriendList.begin();
}

int CFriendList::UpdateFriendList(std::deque<GUILDLIST_TEXT>& pDestData, const wchar_t* pszID)
{
    pDestData.clear();
    int i = 1, iResult = 0;
    for (m_FriendListIter = m_FriendList.begin(); m_FriendListIter != m_FriendList.end(); ++m_FriendListIter, ++i)
    {
        pDestData.push_back(*m_FriendListIter);
        if (pszID != NULL && wcsncmp(m_FriendListIter->m_szID, pszID, MAX_USERNAME_SIZE) == 0)
            iResult = i;
    }
    return iResult;
}

void CFriendList::UpdateFriendState(const wchar_t* pszID, BYTE Number, BYTE Server)
{
    for (m_FriendListIter = m_FriendList.begin(); m_FriendListIter != m_FriendList.end(); ++m_FriendListIter)
    {
        if (wcsncmp(m_FriendListIter->m_szID, pszID, MAX_USERNAME_SIZE) == 0)
        {
            m_FriendListIter->m_Number = Number;
            m_FriendListIter->m_Server = Server;
            break;
        }
    }
}

void CFriendList::UpdateAllFriendState(BYTE Number, BYTE Server)
{
    for (m_FriendListIter = m_FriendList.begin(); m_FriendListIter != m_FriendList.end(); ++m_FriendListIter)
    {
        m_FriendListIter->m_Number = Number;
        m_FriendListIter->m_Server = Server;
    }
}

bool TestAlphabeticOrder(const wchar_t* pszText1, const wchar_t* pszText2, BOOL* pbEqual)
{
    if (pbEqual != NULL)
        *pbEqual = FALSE;
    int iLength = std::min<int>(wcslen(pszText1), wcslen(pszText2));
    for (int i = 0; i < iLength; ++i)
    {
        if (pszText1[i] == pszText2[i])
            ;
        else if (pszText1[i] > pszText2[i])
            return true;
        else
            return false;
    }
    if (pbEqual != NULL)
        *pbEqual = TRUE;
    return false;  // Identical content
}

bool FriendListSortByID(const GUILDLIST_TEXT& lhs, const GUILDLIST_TEXT& rhs)
{
    return TestAlphabeticOrder(lhs.m_szID, rhs.m_szID);
}

bool FriendListSortByServer(const GUILDLIST_TEXT& lhs, const GUILDLIST_TEXT& rhs)
{
    return (lhs.m_Server > rhs.m_Server);
}

void CFriendList::Sort(int iType)
{
    if (iType != -1)
        m_iCurrentSortType = iType;
    switch (m_iCurrentSortType)
    {
        case 0:
            sort(m_FriendList.begin(), m_FriendList.end(), FriendListSortByID);
            break;
        case 1:
            sort(m_FriendList.begin(), m_FriendList.end(), FriendListSortByServer);
            break;
        default:
            return;
            break;
    }
}

void CUIFriendListTabWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);
    SetOption(UIWINDOWSTYLE_NULL);

    SetPosition(50, 50);
    SetSize(250, 170);
    SetLimitSize(250, 150);

    RefreshPalList();

    m_PalListBox.SetParentUIID(GetUIID());
    m_PalListBox.SetArrangeType(2, 0, 22);
    m_PalListBox.SetResizeType(3, 0, -39);
    m_PalListBox.SetLayout(1);

    m_AddFriendButton.Init(1, I18N::Game::AddFriend);
    m_AddFriendButton.SetParentUIID(GetUIID());
    m_AddFriendButton.SetArrangeType(2, 2, 17);
    m_AddFriendButton.SetSize(50, 14);

    m_DelFriendButton.Init(2, I18N::Game::DeleteFriend);
    m_DelFriendButton.SetParentUIID(GetUIID());
    m_DelFriendButton.SetArrangeType(2, 53, 17);
    m_DelFriendButton.SetSize(50, 14);

    m_TalkButton.Init(3, I18N::Game::Chat);
    m_TalkButton.SetParentUIID(GetUIID());
    m_TalkButton.SetArrangeType(2, 104, 17);
    m_TalkButton.SetSize(50, 14);

    m_LetterButton.Init(4, I18N::Game::Write);
    m_LetterButton.SetParentUIID(GetUIID());
    m_LetterButton.SetArrangeType(2, 155, 17);
    m_LetterButton.SetSize(50, 14);
}

void CUIFriendListTabWindow::Refresh()
{
    m_AddFriendButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_DelFriendButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_TalkButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_LetterButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_PalListBox.SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
}

const wchar_t* CUIFriendListTabWindow::GetCurrentSelectedFriend(BYTE* pNumber, BYTE* pServer)
{
    if (m_PalListBox.GetSelectedText() == NULL)
        return NULL;
    else
    {
        if (pNumber != NULL)
            *pNumber = m_PalListBox.GetSelectedText()->m_Number;
        if (pServer != NULL)
            *pServer = m_PalListBox.GetSelectedText()->m_Server;
        return m_PalListBox.GetSelectedText()->m_szID;
    }
}

void CUIFriendListTabWindow::RenderSub()
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        m_AddFriendButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_DelFriendButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_TalkButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_LetterButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        if (GetState() == UISTATE_RESIZE)
        {
            m_PalListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        }
    }

    EnableAlphaTest();
    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(18 + m_PalListBox.GetHeight()), (float)RWidth(),
                (float)RHeight() - m_PalListBox.GetHeight() - 18);
    EndRenderColor();
    DisableAlphaBlend();

    m_PalListBox.Render();

    m_AddFriendButton.Render();
    m_DelFriendButton.Render();
    m_TalkButton.Render();
    m_LetterButton.Render();

    EnableAlphaTest();
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(16), (float)RWidth(), 1.0f);
    SetLineColor(5);
    RenderColor((float)RPos_x(0), (float)RPos_y(0), (float)RWidth(), 16);
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(17 + m_PalListBox.GetHeight()), (float)RWidth(), 1.0f);
    RenderColor((float)RPos_x(0) + m_PalListBox.GetColumnPos_x(1), (float)RPos_y(17), 1.0f, (float)RHeight() - 22 - 17);
    SetLineColor(14);
    RenderColor((float)RPos_x(0) + m_PalListBox.GetColumnPos_x(1), (float)RPos_y(3), 1.0f, 10);
    EndRenderColor();

    g_pRenderText->SetBgColor(0);

    if (CheckMouseIn(RPos_x(0) + m_PalListBox.GetColumnPos_x(0), RPos_y(0), m_PalListBox.GetColumnWidth(0), 19) ==
            TRUE ||
        g_pFriendList->GetCurrentSortType() == 0)
    {
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->RenderText(RPos_x(4) + m_PalListBox.GetColumnPos_x(0), RPos_y(3), I18N::Game::FriendSName);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    else
        g_pRenderText->RenderText(RPos_x(4) + m_PalListBox.GetColumnPos_x(0), RPos_y(3), I18N::Game::FriendSName);

    if (CheckMouseIn(RPos_x(0) + m_PalListBox.GetColumnPos_x(1), RPos_y(0), m_PalListBox.GetColumnWidth(1), 19) ==
            TRUE ||
        g_pFriendList->GetCurrentSortType() == 1)
    {
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->RenderText(RPos_x(4) + m_PalListBox.GetColumnPos_x(1), RPos_y(3), I18N::Game::Server);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    else
        g_pRenderText->RenderText(RPos_x(4) + m_PalListBox.GetColumnPos_x(1), RPos_y(3), I18N::Game::Server);

    DisableAlphaBlend();
}

void CUIFriendListTabWindow::OpenSelectedFriendChat()
{
    constexpr BYTE OfflineServer    = 0xFF;
    constexpr BYTE LastOnlineServer = 0xFC;
    BYTE           server           = OfflineServer;
    const wchar_t* selectedName     = GetCurrentSelectedFriend(nullptr, &server);
    if (selectedName == nullptr || server > LastOnlineServer)
        return;

    wchar_t name[MAX_USERNAME_SIZE + 1]{};
    wcsncpy(name, selectedName, MAX_USERNAME_SIZE);
    const DWORD existingRoom = g_pFriendMenu->CheckChatRoomDuplication(name);
    if (existingRoom == 0)
    {
        if (!g_pWindowMgr->GetChatReject() && !g_pFriendMenu->IsRequestWindow(name))
        {
            g_pFriendMenu->AddRequestWindow(name);
            SocketClient->ToGameServer()->SendChatRoomCreateRequest(name);
        }
        return;
    }

    constexpr DWORD PendingRoom = static_cast<DWORD>(-1);
    if (existingRoom != PendingRoom)
    {
        if (auto* window = g_pWindowMgr->GetWindow(existingRoom))
        {
            window->SetState(UISTATE_HIDE);
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, existingRoom, 0);
        }
    }
}

void CUIFriendListTabWindow::HandleFriendButton()
{
    DWORD dwUIID = 0;
    switch (m_WorkMessage.m_iParam1)
    {
        case 1:
            dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_TEXTINPUT, UIWND_DEFAULT, UIWND_DEFAULT,
                                             I18N::Game::EnterTheIDOfTheFriendYouDLikeToAdd, GetUIID());
            g_pWindowMgr->SetAddFriendWindow(dwUIID);
            break;
        case 2: {
            if (GetCurrentSelectedFriend() == NULL)
                break;
            wchar_t tempTxt[MAX_TEXT_LENGTH + 1] = {0};
            mu_swprintf(tempTxt, L"%ls %ls", I18N::Game::DoYouReallyWishToDeleteThisFriend,
                        GetCurrentSelectedFriend());  // "Do you really wish to delete this friend?"
            dwUIID =
                g_pWindowMgr->AddWindow(UIWNDTYPE_QUESTION, UIWND_DEFAULT, UIWND_DEFAULT, tempTxt, GetUIID());
        }
        break;
        case 3:
            OpenSelectedFriendChat();
            break;
        case 4:  // Compose a letter
        {
            wchar_t temp[MAX_TEXT_LENGTH + 1];
            mu_swprintf(temp, I18N::Game::WriteLetterCostDZen, g_cdwLetterCost);
            dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_WRITELETTER, 100, 100, temp);  // Compose a letter
            if (dwUIID == 0)
                break;
            if (GetCurrentSelectedFriend() != NULL)
                ((CUILetterWriteWindow*)g_pWindowMgr->GetWindow(dwUIID))
                    ->SetMailtoText((const wchar_t*)GetCurrentSelectedFriend());
        }
        break;
        default:
            break;
    }
    if (dwUIID != 0)
    {
        CUIBaseWindow* pWindow = g_pWindowMgr->GetWindow(dwUIID);
        if (pWindow != NULL)
        {
            pWindow->SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
            pWindow->SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        }
    }
}
BOOL CUIFriendListTabWindow::HandleMessage()
{
    if (m_WorkMessage.m_iMessage == UI_MESSAGE_LISTDBLCLICK)
    {
        PlayBuffer(SOUND_CLICK01);
        m_WorkMessage.m_iMessage = UI_MESSAGE_BTNLCLICK;
        m_WorkMessage.m_iParam1  = 3;
    }

    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            break;
        case UI_MESSAGE_BTNLCLICK: {
            if (g_dwTopWindow != 0)
                break;
            HandleFriendButton();
        }
        break;
        case UI_MESSAGE_TXTRETURN:
            if (m_WorkMessage.m_iParam2 != 0)
            {
                wchar_t* pText = (wchar_t*)m_WorkMessage.m_iParam2;
                SocketClient->ToGameServer()->SendFriendAddRequest(pText);
                delete[] pText;
            }
            break;
        case UI_MESSAGE_YNRETURN:
            if (m_WorkMessage.m_iParam2 == 1)
            {
                if (GetCurrentSelectedFriend() == NULL)
                    break;
                SocketClient->ToGameServer()->SendFriendDelete(GetCurrentSelectedFriend());
            }
            break;
        default:
            break;
    }
    return FALSE;
}

void CUIFriendListTabWindow::DoActionSub(BOOL bMessageOnly)
{
    m_PalListBox.DoAction(bMessageOnly);

    m_AddFriendButton.DoAction(bMessageOnly);
    m_DelFriendButton.DoAction(bMessageOnly);
    m_TalkButton.DoAction(bMessageOnly);
    m_LetterButton.DoAction(bMessageOnly);
}

void CUIFriendListTabWindow::DoMouseActionSub()
{
    if (MouseLButton)
    {
        if (CheckMouseIn(RPos_x(0) + m_PalListBox.GetColumnPos_x(0), RPos_y(0), m_PalListBox.GetColumnWidth(0), 19) ==
            TRUE)
        {
            if (g_pFriendList->GetCurrentSortType() != 0)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pFriendList->Sort(0);
                RefreshPalList();
            }
            MouseLButton = FALSE;
        }
        else if (CheckMouseIn(RPos_x(0) + m_PalListBox.GetColumnPos_x(1), RPos_y(0), m_PalListBox.GetColumnWidth(1),
                              19) == TRUE)
        {
            if (g_pFriendList->GetCurrentSortType() != 1)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pFriendList->Sort(0);
                g_pFriendList->Sort(1);
                RefreshPalList();
            }
            MouseLButton = FALSE;
        }
    }
}

void CUIFriendListTabWindow::RefreshPalList()
{
    wchar_t szID[MAX_USERNAME_SIZE + 1] = {0};
    if (m_PalListBox.SLGetSelectLineNum() > 0)
        wcsncpy(szID, m_PalListBox.SLGetSelectLine()->m_szID, MAX_USERNAME_SIZE);
    int iSelectNum = g_pFriendList->UpdateFriendList(m_PalListBox.GetFriendList(), (wchar_t*)&szID);
    m_PalListBox.SLSetSelectLine(iSelectNum);
    m_PalListBox.Scrolling(0);
}

/*
BOOL CChatRoomSocketList::AddChatRoomSocket(DWORD dwRoomID, DWORD dwWindowUIID, const std::wstring pszIP, void(*packetHandler)(int32_t Handle, const BYTE*, int32_t))
{
    int32_t usPort = 55980;

    DWORD dwSocketID = CreateChatRoomSocketID(dwRoomID);
    if (dwSocketID == -1) return FALSE;

    CHATROOM_SOCKET * pCRSocket;
    pCRSocket = new CHATROOM_SOCKET;
    pCRSocket->m_dwRoomID = dwRoomID;
    pCRSocket->m_dwWindowUIID = dwWindowUIID;
    pCRSocket->m_WSClient = new Connection(pszIP, usPort, packetHandler);

    if (!pCRSocket->m_WSClient->IsConnected())
    {
        assert(!"RemoveChatRoomSocket Connect!!!");
        return FALSE;
    }

    m_ChatRoomSocketMap.insert(std::pair<DWORD, CHATROOM_SOCKET *>(dwRoomID, pCRSocket));

    return TRUE;
}

void CChatRoomSocketList::RemoveChatRoomSocket(DWORD dwRoomID)
{
    m_ChatRoomSocketMapIter = m_ChatRoomSocketMap.find(dwRoomID);
    if (m_ChatRoomSocketMapIter == m_ChatRoomSocketMap.end())
    {
        assert(!"RemoveChatRoomSocket!!!");
        return;
    }
    m_ChatRoomSocketMapIter->second->m_WSClient.Close();
    delete m_ChatRoomSocketMapIter->second;
    m_ChatRoomSocketMapIter->second = NULL;
    m_ChatRoomSocketMap.erase(m_ChatRoomSocketMapIter);

    BOOL bFind = FALSE;
    for (m_ChatRoomSocketStatusMapIter = m_ChatRoomSocketStatusMap.begin(); m_ChatRoomSocketStatusMapIter != m_ChatRoomSocketStatusMap.end(); ++m_ChatRoomSocketStatusMapIter)
    {
        if (m_ChatRoomSocketStatusMapIter->second == dwRoomID)
        {
            bFind = TRUE;
            break;
        }
    }
    if (bFind == FALSE)
    {
        assert(!"RemoveChatRoomSocket bFind!!!");
        return;
    }
    m_bChatRoomSocketStatus[m_ChatRoomSocketStatusMapIter->first] = FALSE;
    m_ChatRoomSocketStatusMap.erase(m_ChatRoomSocketStatusMapIter);
}

void CChatRoomSocketList::ClearChatRoomSocketList()
{
    for (m_ChatRoomSocketMapIter = m_ChatRoomSocketMap.begin(); m_ChatRoomSocketMapIter != m_ChatRoomSocketMap.end(); ++m_ChatRoomSocketMapIter)
    {
        delete m_ChatRoomSocketMapIter->second;
        m_ChatRoomSocketMapIter->second = NULL;
    }
    m_ChatRoomSocketMap.clear();

    memset(m_bChatRoomSocketStatus, 0, 256 * sizeof(BYTE));
    m_ChatRoomSocketStatusMap.clear();
    m_bCurrectCreateID = 0;
}

DWORD CChatRoomSocketList::CreateChatRoomSocketID(DWORD dwRoomID)
{
//	++m_bCurrectCreateID;

    int iWhileCount = 0;
    while (m_bChatRoomSocketStatus[m_bCurrectCreateID] == TRUE)
    {
        ++iWhileCount;
        if (m_bCurrectCreateID == 255) m_bCurrectCreateID = 0;
        else ++m_bCurrectCreateID;

        if (iWhileCount > 256)
        {
            return MCI_SEQ_MAPPER;
        }
    };
    m_bChatRoomSocketStatus[m_bCurrectCreateID] = TRUE;
    m_ChatRoomSocketStatusMap.insert(std::pair < DWORD, DWORD > (m_bCurrectCreateID, dwRoomID));
    return m_bCurrectCreateID;
}

DWORD CChatRoomSocketList::GetChatRoomSocketID(DWORD dwSocketID)
{
    m_ChatRoomSocketStatusMapIter = m_ChatRoomSocketStatusMap.find(dwSocketID);
    if (m_ChatRoomSocketStatusMapIter == m_ChatRoomSocketStatusMap.end())
    {
        return MCI_SEQ_MAPPER;
    }
    else return m_ChatRoomSocketStatusMapIter->second;
}

CHATROOM_SOCKET * CChatRoomSocketList::GetChatRoomSocketData(DWORD dwRoomID)
{
    m_ChatRoomSocketMapIter = m_ChatRoomSocketMap.find(dwRoomID);
    if (m_ChatRoomSocketMapIter == m_ChatRoomSocketMap.end())
    {
        return NULL;
    }
    return m_ChatRoomSocketMapIter->second;
}*/

void ReceiveChatRoomConnectResult(DWORD dwWindowUIID, const BYTE* ReceiveBuffer)
{
    auto Data = (LPFS_CHAT_JOIN_RESULT)ReceiveBuffer;
    switch (Data->Result)
    {
        case 0x00:
            g_pWindowMgr->AddWindow(UIWNDTYPE_OK_FORCE, UIWND_DEFAULT, UIWND_DEFAULT, I18N::Game::ChatRoomIsFull);
            break;
        case 0x01:
            break;
        default:
            break;
    };
}

void ReceiveChatRoomUserStateChange(DWORD dwWindowUIID, const BYTE* ReceiveBuffer)
{
    auto  Data        = (LPFS_CHAT_CHANGE_STATE)ReceiveBuffer;
    auto* pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(dwWindowUIID);
    if (pChatWindow == NULL)
        return;
    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
    szName[MAX_USERNAME_SIZE]           = '\0';
    wchar_t szText[MAX_TEXT_LENGTH + 1] = {0};
    CMultiLanguage::ConvertFromUtf8(szText, Data->Name, MAX_USERNAME_SIZE);
    szText[MAX_USERNAME_SIZE] = '\0';
    switch (Data->Type)
    {
        case 0x00:
            if (pChatWindow->AddChatPal(szName, Data->Index, 0) >= 3)
            {
                wcscat(szText, I18N::Game::HasEntered);
                pChatWindow->AddChatText(255, szText, 1, 0);
            }
            break;
        case 0x01:
            if (pChatWindow->GetUserCount() >= 3)
            {
                wcscat(szText, I18N::Game::HasLeft);
                pChatWindow->AddChatText(255, szText, 1, 0);
            }
            pChatWindow->RemoveChatPal(szName);
            break;
        default:
            return;
            break;
    };
    if (pChatWindow->GetShowType() == 2)
        pChatWindow->UpdateInvitePalList();
}

void ReceiveChatRoomUserList(DWORD dwWindowUIID, const BYTE* ReceiveBuffer)
{
    auto* pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(dwWindowUIID);
    if (pChatWindow == NULL)
        return;

    auto    Header                        = (LPFS_CHAT_USERLIST_HEADER)ReceiveBuffer;
    int     iMoveOffset                   = sizeof(FS_CHAT_USERLIST_HEADER);
    wchar_t szName[MAX_USERNAME_SIZE + 1] = {0};
    for (int i = 0; i < Header->Count; ++i)
    {
        auto Data = (LPFS_CHAT_USERLIST_DATA)(ReceiveBuffer + iMoveOffset);
        CMultiLanguage::ConvertFromUtf8(szName, Data->Name, MAX_USERNAME_SIZE);
        szName[MAX_USERNAME_SIZE] = '\0';
        pChatWindow->AddChatPal(szName, Data->Index, 0);
        iMoveOffset += sizeof(FS_CHAT_USERLIST_DATA);
    }
}

void ReceiveChatRoomChatText(DWORD dwWindowUIID, const BYTE* ReceiveBuffer)
{
    auto  Data        = (LPFS_CHAT_TEXT)ReceiveBuffer;
    auto* pChatWindow = (CUIChatWindow*)g_pWindowMgr->GetWindow(dwWindowUIID);
    if (pChatWindow == NULL)
        return;

    char temp[MAX_CHATROOM_TEXT_LENGTH] = {};
    if (Data->MsgSize >= MAX_CHATROOM_TEXT_LENGTH)
        return;

    memcpy(temp, Data->Msg, Data->MsgSize);
    BuxConvert((LPBYTE)temp, Data->MsgSize);

    wchar_t chatMessage[MAX_CHATROOM_TEXT_LENGTH] = {};
    CMultiLanguage::ConvertFromUtf8(chatMessage, temp, MAX_CHATROOM_TEXT_LENGTH);

    if (pChatWindow->GetState() == UISTATE_READY)
    {
        g_pFriendMenu->SetNewChatAlert(dwWindowUIID);
        g_pSystemLogBox->AddText(I18N::Game::NewMessageHasArrived, SEASON3B::TYPE_SYSTEM_MESSAGE);
        pChatWindow->SetState(UISTATE_HIDE);
        if (g_pWindowMgr->GetFriendMainWindow() != NULL)
        {
            g_pWindowMgr->GetFriendMainWindow()->AddWindow(dwWindowUIID,
                                                           g_pWindowMgr->GetWindow(dwWindowUIID)->GetTitle());
        }
    }
    else if (pChatWindow->GetState() == UISTATE_HIDE || g_pWindowMgr->GetTopWindowUIID() != dwWindowUIID)
    {
        g_pFriendMenu->SetNewChatAlert(dwWindowUIID);
    }
    pChatWindow->AddChatText(Data->Index, chatMessage, 3, 0);
}

void ReceiveChatRoomNoticeText(DWORD dwWindowUIID, const BYTE* ReceiveBuffer)
{
    const auto* Data = reinterpret_cast<const FS_CHAT_TEXT*>(ReceiveBuffer);
    char        rawMsg[sizeof(Data->Msg) + 1]{};
    memcpy(rawMsg, Data->Msg, sizeof(Data->Msg) - 1);
    if (rawMsg[0] == '\0')
    {
        return;
    }

    wchar_t message[sizeof(Data->Msg)]{};
    CMultiLanguage::ConvertFromUtf8(message, rawMsg, sizeof(message));
    if (g_pSystemLogBox != nullptr)
    {
        g_pSystemLogBox->AddText(message, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
}

void TranslateChattingProtocol(DWORD dwWindowUIID, const BYTE* ReceiveBuffer, int Size)
{
    if (!ReceiveBuffer || Size < 4)
    {
        return;
    }

    int  HeadCode;
    BOOL bIsC1C3 = ReceiveBuffer[0] % 2 == 1;
    if (bIsC1C3)  // C1 and C3
    {
        HeadCode = ReceiveBuffer[2];
    }
    else
    {
        HeadCode = ReceiveBuffer[3];
    }

    switch (HeadCode)
    {
        case 0x00:
            ReceiveChatRoomConnectResult(dwWindowUIID, ReceiveBuffer);
            break;
        case 0x01:
            if (Size < (int)sizeof(FS_CHAT_CHANGE_STATE))
                break;
            ReceiveChatRoomUserStateChange(dwWindowUIID, ReceiveBuffer);
            break;
        case 0x02: {
            // #MG-14: validate header + Count records against actual frame size.
            if (Size < (int)sizeof(FS_CHAT_USERLIST_HEADER))
                break;
            auto ulHdr = (LPFS_CHAT_USERLIST_HEADER)ReceiveBuffer;
            long ulNeed =
                (long)sizeof(FS_CHAT_USERLIST_HEADER) + (long)ulHdr->Count * (long)sizeof(FS_CHAT_USERLIST_DATA);
            if (ulHdr->Count < 0 || ulNeed > Size)
                break;
        }
            ReceiveChatRoomUserList(dwWindowUIID, ReceiveBuffer);
            break;
        case 0x04: {
            if (Size < (int)offsetof(FS_CHAT_TEXT, Msg))
                break;
            const auto* ct = reinterpret_cast<const FS_CHAT_TEXT*>(ReceiveBuffer);
            if ((int)offsetof(FS_CHAT_TEXT, Msg) + (int)ct->MsgSize > Size || ct->MsgSize > sizeof(ct->Msg))
                break;
            ReceiveChatRoomChatText(dwWindowUIID, ReceiveBuffer);
            break;
        }
        case 0x0D:
            if (Size < (int)sizeof(FS_CHAT_TEXT))
                break;  // #MG-13: reject short notice frame before writing Msg[99]
            ReceiveChatRoomNoticeText(dwWindowUIID, ReceiveBuffer);
            break;
        default:
            break;
    }
}

/*
void CChatRoomSocketList::ProcessSocketMessage(DWORD dwSocketID, WORD wMessage)
{
    CHATROOM_SOCKET * pChatroomSocket = GetChatRoomSocketData(GetChatRoomSocketID(dwSocketID));
    if (pChatroomSocket == NULL) return;
    Connection* pSocketClient = &pChatroomSocket->m_WSClient;

    if (pSocketClient == NULL)
    {
        return;
    }
    switch(wMessage)
    {
    case FD_CONNECT:
        break;
    case FD_READ :
        // pSocketClient->nRecv();
        break;
    case FD_WRITE :
        // pSocketClient->FDWriteSend();
        break;
    case FD_CLOSE :
        CUIChatWindow * pWindow = (CUIChatWindow *)g_pWindowMgr->GetWindow(pChatroomSocket->m_dwWindowUIID);
        if (pWindow != NULL)
            pWindow->AddChatText(255, I18N::Game::YouAreDisconnectedFromTheServer, 1, 0);
        pSocketClient->Close();
        break;
    }
}

//void CChatRoomSocketList::ProtocolCompile()
//{
//	// TODO: Change that
//	for (m_ChatRoomSocketMapIter = m_ChatRoomSocketMap.begin(); m_ChatRoomSocketMapIter != m_ChatRoomSocketMap.end(); ++m_ChatRoomSocketMapIter)
//	{
//		ProtocolCompiler(&m_ChatRoomSocketMapIter->second->m_WSClient, 1, m_ChatRoomSocketMapIter->second->m_dwWindowUIID);
//	}
//}
*/
////////////////////////////////////////////////////////////////////////////////////////////////////

void CUIChatRoomListTabWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);
    SetOption(UIWINDOWSTYLE_NULL);

    SetPosition(50, 50);
    //SetSize(213, 170);
    SetSize(250, 170);
    SetLimitSize(250, 150);

    m_WindowListBox.SetParentUIID(GetUIID());
    m_WindowListBox.SetArrangeType(2, 0, 22);
    m_WindowListBox.SetResizeType(3, 0, -39);

    m_HideAllButton.Init(1, I18N::Game::HideAll);
    m_HideAllButton.SetParentUIID(GetUIID());
    m_HideAllButton.SetArrangeType(2, 2, 17);
    m_HideAllButton.SetSize(50, 14);
}

void CUIChatRoomListTabWindow::Refresh()
{
    m_HideAllButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_WindowListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_WindowListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_WindowListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_WindowListBox.SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
}

void CUIChatRoomListTabWindow::AddWindow(DWORD dwUIID, const wchar_t* pszTitle)
{
    m_WindowListBox.AddText(dwUIID, pszTitle);
}

void CUIChatRoomListTabWindow::RemoveWindow(DWORD dwUIID)
{
    m_WindowListBox.DeleteText(dwUIID);
    m_WindowListBox.Scrolling(0);
}

DWORD CUIChatRoomListTabWindow::GetCurrentSelectedWindow()
{
    if (m_WindowListBox.GetSelectedText() == nullptr)
        return 0;
    else
        return m_WindowListBox.GetSelectedText()->m_dwUIID;
}

void CUIChatRoomListTabWindow::RenderSub()
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_WindowListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_HideAllButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        if (GetState() == UISTATE_RESIZE)
        {
            m_WindowListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        }
    }

    EnableAlphaTest();
    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(18 + m_WindowListBox.GetHeight()), (float)RWidth(),
                (float)RHeight() - m_WindowListBox.GetHeight() - 18);
    EndRenderColor();

    m_WindowListBox.Render();
    m_HideAllButton.Render();

    EnableAlphaTest();
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(0) + 16, (float)RWidth(), 1.0f);
    SetLineColor(5);
    RenderColor((float)RPos_x(0), (float)RPos_y(0), (float)RWidth(), 16);
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(17 + m_WindowListBox.GetHeight()), (float)RWidth(), 1.0f);
    EndRenderColor();

    EnableAlphaTest();

    g_pRenderText->SetTextColor(230, 220, 200, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    g_pRenderText->RenderText(RPos_x(8), RPos_y(3), I18N::Game::WindowTitle);
    DisableAlphaBlend();
}

BOOL CUIChatRoomListTabWindow::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            break;
        case UI_MESSAGE_LISTDBLCLICK: {
            DWORD          dwSelWnd = GetCurrentSelectedWindow();
            CUIBaseWindow* pSelWnd  = (dwSelWnd != 0) ? g_pWindowMgr->GetWindow(dwSelWnd) : nullptr;
            if (pSelWnd == nullptr)
                break;
            if (pSelWnd->GetState() == UISTATE_HIDE || g_pWindowMgr->GetTopNotMainWindowUIID() != dwSelWnd)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, dwSelWnd, 0);
                g_pWindowMgr->HideAllWindowClear();
                MouseLButton = false;
            }
            else
            {
                g_pWindowMgr->SendUIMessage(UI_MESSAGE_HIDE, dwSelWnd, 0);
            }
            break;
        }
        case UI_MESSAGE_BTNLCLICK: {
            if (g_dwTopWindow != 0)
                break;
            switch (m_WorkMessage.m_iParam1)
            {
                case 1:
                    g_pWindowMgr->HideAllWindow(TRUE);
                    break;
                default:
                    break;
            }
        }
        default:
            break;
    }
    return FALSE;
}

void CUIChatRoomListTabWindow::DoActionSub(BOOL bMessageOnly)
{
    m_WindowListBox.DoAction(bMessageOnly);
    m_HideAllButton.DoAction(bMessageOnly);
}

void CUIChatRoomListTabWindow::DoMouseActionSub() {}

// Purpose: Messenger Mail And Tabs behavior and layout.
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

void CLetterList::AddLetter(DWORD dwLetterID, const wchar_t* pszID, const wchar_t* pszText, const wchar_t* pszDate,
                            const wchar_t* pszTime, BOOL bIsRead)
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        if (m_LetterListIter->m_dwLetterID == dwLetterID)
        {
            return;
        }
    }

    static LETTERLIST_TEXT text;
    wcsncpy(text.m_szID, pszID, MAX_USERNAME_SIZE);
    text.m_szID[MAX_USERNAME_SIZE] = '\0';
    wcsncpy(text.m_szText, pszText, 32);
    text.m_szText[32] = '\0';
    wcsncpy(text.m_szDate, pszDate, 16);
    wcsncpy(text.m_szTime, pszTime, 16);
    text.m_bIsRead    = bIsRead;
    text.m_dwLetterID = dwLetterID;

    //m_LetterList.insert(m_LetterList.end(), text);
    m_LetterList.push_back(text);
}

void CLetterList::RemoveLetter(DWORD dwLetterID)
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        if (m_LetterListIter->m_dwLetterID == dwLetterID)
        {
            m_LetterList.erase(m_LetterListIter);
            break;
        }
    }
}

void CLetterList::ClearLetterList()
{
    m_LetterList.clear();
    m_LetterListIter = m_LetterList.begin();
    ClearLetterTextCache();
}

int CLetterList::UpdateLetterList(std::deque<LETTERLIST_TEXT>& pDestData, DWORD dwSelectLineNum)
{
    pDestData.clear();
    int i = 1, iResult = 0;
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter, ++i)
    {
        pDestData.push_back(*m_LetterListIter);
        if (m_LetterListIter->m_dwLetterID == dwSelectLineNum)
            iResult = i;
    }
    return iResult;
}

bool LetterListSortByRead(const LETTERLIST_TEXT& lhs, const LETTERLIST_TEXT& rhs)
{
    return (lhs.m_bIsRead == TRUE && rhs.m_bIsRead == FALSE);
}

bool LetterListSortByID(const LETTERLIST_TEXT& lhs, const LETTERLIST_TEXT& rhs)
{
    return TestAlphabeticOrder(lhs.m_szID, rhs.m_szID);
}

bool LetterListSortByTime(const LETTERLIST_TEXT& lhs, const LETTERLIST_TEXT& rhs)
{
    BOOL bEqual  = FALSE;
    bool bResult = TestAlphabeticOrder(rhs.m_szDate, lhs.m_szDate, &bEqual);
    if (bEqual == TRUE)
        return TestAlphabeticOrder(rhs.m_szTime, lhs.m_szTime);
    else
        return bResult;
}

bool LetterListSortByTitle(const LETTERLIST_TEXT& lhs, const LETTERLIST_TEXT& rhs)
{
    return TestAlphabeticOrder(lhs.m_szText, rhs.m_szText);
}

void CLetterList::Sort(int iType)
{
    if (iType != -1)
        m_iCurrentSortType = iType;
    switch (m_iCurrentSortType)
    {
        case 0:
            sort(m_LetterList.begin(), m_LetterList.end(), LetterListSortByRead);
            break;
        case 1:
            sort(m_LetterList.begin(), m_LetterList.end(), LetterListSortByID);
            break;
        case 2:
            sort(m_LetterList.begin(), m_LetterList.end(), LetterListSortByTime);
            break;
        case 3:
            sort(m_LetterList.begin(), m_LetterList.end(), LetterListSortByTitle);
            break;
        default:
            return;
            break;
    }
}

DWORD CLetterList::GetPrevLetterID(DWORD dwLetterID)
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        if (m_LetterListIter->m_dwLetterID == dwLetterID)
            break;
    }
    if (m_LetterListIter == m_LetterList.end())
        return 0;
    ++m_LetterListIter;
    if (m_LetterListIter == m_LetterList.end())
        return 0;
    return m_LetterListIter->m_dwLetterID;
}

DWORD CLetterList::GetNextLetterID(DWORD dwLetterID)
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        if (m_LetterListIter->m_dwLetterID == dwLetterID)
            break;
    }
    if (m_LetterListIter == m_LetterList.end())
        return 0;
    if (m_LetterListIter == m_LetterList.begin())
        return 0;
    --m_LetterListIter;
    return m_LetterListIter->m_dwLetterID;
}

LETTERLIST_TEXT* CLetterList::GetLetter(DWORD dwLetterID)
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        if (m_LetterListIter->m_dwLetterID == dwLetterID)
            break;
    }
    if (m_LetterListIter == m_LetterList.end())
        return NULL;
    return &(*m_LetterListIter);
}

void CLetterList::ResetLetterSelect(BOOL bFlag)
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        m_LetterListIter->m_bIsSelected = bFlag;
    }
}

BOOL CLetterList::CheckNoReadLetter()
{
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        if (m_LetterListIter->m_bIsRead == FALSE)
            return TRUE;
    }
    return FALSE;
}

void CLetterList::CacheLetterText(DWORD dwIndex, LPFS_LETTER_TEXT pLetterText)
{
    m_LetterCache.insert(std::pair<DWORD, FS_LETTER_TEXT>(dwIndex, *pLetterText));
}

LPFS_LETTER_TEXT CLetterList::GetLetterText(DWORD dwIndex)
{
    m_LetterCacheIter = m_LetterCache.find(dwIndex);
    if (m_LetterCacheIter == m_LetterCache.end())
        return NULL;
    return &m_LetterCacheIter->second;
}

void CLetterList::RemoveLetterTextCache(DWORD dwIndex)
{
    m_LetterCacheIter = m_LetterCache.find(dwIndex);
    if (m_LetterCacheIter != m_LetterCache.end())
    {
        m_LetterCache.erase(m_LetterCacheIter);
    }
}

void CLetterList::ClearLetterTextCache()
{
    m_LetterCache.clear();
}

int CLetterList::GetLineNum(DWORD dwLetterID)
{
    int iCount = 0;
    for (m_LetterListIter = m_LetterList.begin(); m_LetterListIter != m_LetterList.end(); ++m_LetterListIter)
    {
        ++iCount;
        if (m_LetterListIter->m_dwLetterID == dwLetterID)
        {
            return iCount;
        }
    }
    return 0;
}
////////////////////////////////////////////////////////////////////////////////////////////////////

void CUILetterBoxTabWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);
    SetOption(UIWINDOWSTYLE_NULL);

    SetPosition(50, 50);
    //SetSize(213, 170);
    SetSize(250, 170);
    SetLimitSize(250, 150);

    RefreshLetterList();

    m_LetterListBox.SetParentUIID(GetUIID());
    m_LetterListBox.SetArrangeType(2, 0, 22);
    m_LetterListBox.SetResizeType(3, 0, -39);

    m_WriteButton.Init(1, I18N::Game::Write);
    m_WriteButton.SetParentUIID(GetUIID());
    m_WriteButton.SetArrangeType(2, 2, 17);
    m_WriteButton.SetSize(50, 14);

    m_ReadButton.Init(2, I18N::Game::Read);
    m_ReadButton.SetParentUIID(GetUIID());
    m_ReadButton.SetArrangeType(2, 53, 17);
    m_ReadButton.SetSize(50, 14);

    m_ReplyButton.Init(3, I18N::Game::Reply);
    m_ReplyButton.SetParentUIID(GetUIID());
    m_ReplyButton.SetArrangeType(2, 104, 17);
    m_ReplyButton.SetSize(50, 14);

    m_DeleteButton.Init(4, I18N::Game::Delete);
    m_DeleteButton.SetParentUIID(GetUIID());
    m_DeleteButton.SetArrangeType(2, 155, 17);
    m_DeleteButton.SetSize(50, 14);
}

void CUILetterBoxTabWindow::Refresh()
{
    m_WriteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_ReadButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_ReplyButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_DeleteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_LetterListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_LetterListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_LetterListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_LetterListBox.SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
}

LETTERLIST_TEXT* CUILetterBoxTabWindow::GetCurrentSelectedLetter()
{
    if (m_LetterListBox.GetSelectedText() == NULL)
        return NULL;
    else
        return m_LetterListBox.GetSelectedText();
}

void CUILetterBoxTabWindow::RefreshLetterList()
{
    int iSelectNum = g_pLetterList->UpdateLetterList(
        m_LetterListBox.GetLetterList(),
        (m_LetterListBox.SLGetSelectLineNum() > 0 ? m_LetterListBox.SLGetSelectLine()->m_dwLetterID : -1));
    m_LetterListBox.SLSetSelectLine(iSelectNum);
    m_LetterListBox.Scrolling(0);
    CheckAll(FALSE);
}

void CUILetterBoxTabWindow::CheckAll(BOOL bCheck)
{
    m_LetterListBox.ResetCheckedLine(bCheck);
    g_pLetterList->ResetLetterSelect(bCheck);
    m_bCheckAllState = bCheck;
}

void CUILetterBoxTabWindow::PrevNextCursorMove(int iMove)
{
    m_LetterListBox.SLSetSelectLine(iMove);
}

void CUILetterBoxTabWindow::RenderColumnDividers()
{
    EnableAlphaTest();
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(16), (float)RWidth(), 1.0f);
    SetLineColor(5);
    RenderColor((float)RPos_x(0), (float)RPos_y(0), (float)RWidth(), 16);
    SetLineColor(2);
    RenderColor((float)RPos_x(0), (float)RPos_y(17 + m_LetterListBox.GetHeight()), (float)RWidth(), 1.0f);

    RenderColor((float)RPos_x(0) + m_LetterListBox.GetColumnPos_x(1), (float)RPos_y(17), 1.0f,
                (float)RHeight() - 22 - 17);
    RenderColor((float)RPos_x(0) + m_LetterListBox.GetColumnPos_x(2), (float)RPos_y(17), 1.0f,
                (float)RHeight() - 22 - 17);
    RenderColor((float)RPos_x(0) + m_LetterListBox.GetColumnPos_x(3), (float)RPos_y(17), 1.0f,
                (float)RHeight() - 22 - 17);
    SetLineColor(14);
    RenderColor((float)RPos_x(0) + m_LetterListBox.GetColumnPos_x(1), (float)RPos_y(3), 1.0f, 10);
    RenderColor((float)RPos_x(0) + m_LetterListBox.GetColumnPos_x(2), (float)RPos_y(3), 1.0f, 10);
    RenderColor((float)RPos_x(0) + m_LetterListBox.GetColumnPos_x(3), (float)RPos_y(3), 1.0f, 10);
    EndRenderColor();
}
void CUILetterBoxTabWindow::RepositionMailboxControls()
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_LetterListBox.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        m_WriteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_ReadButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_ReplyButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_DeleteButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        //		m_DeliveryButton.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

        if (GetState() == UISTATE_RESIZE)
        {
            m_LetterListBox.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
        }
    }
}
void CUILetterBoxTabWindow::RenderSub()
{
    RepositionMailboxControls();

    EnableAlphaTest();
    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(18 + m_LetterListBox.GetHeight()), (float)RWidth(),
                (float)RHeight() - m_LetterListBox.GetHeight() - 18);
    EndRenderColor();
    DisableAlphaBlend();

    m_LetterListBox.Render();

    RenderColumnDividers();

    g_pRenderText->SetTextColor(230, 220, 200, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);

    RenderCheckBox(RPos_x(1), RPos_y(3), m_bCheckAllState);
    RenderBitmap(BITMAP_INTERFACE_EX + 14, RPos_x(1 + 10), RPos_y(3), 13.0f, 9.0f, 0.f, 0.f, 13.f / 16.f, 9.f / 32.f);

    if (CheckMouseIn(RPos_x(0) + m_LetterListBox.GetColumnPos_x(1), RPos_y(0), m_LetterListBox.GetColumnWidth(1), 19) ==
            TRUE ||
        g_pLetterList->GetCurrentSortType() == 1)
    {
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->RenderText(RPos_x(4) + m_LetterListBox.GetColumnPos_x(1), RPos_y(3), I18N::Game::Sender);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    else
    {
        g_pRenderText->RenderText(RPos_x(4) + m_LetterListBox.GetColumnPos_x(1), RPos_y(3), I18N::Game::Sender);
    }

    if (CheckMouseIn(RPos_x(0) + m_LetterListBox.GetColumnPos_x(2), RPos_y(0), m_LetterListBox.GetColumnWidth(2), 19) ==
            TRUE ||
        g_pLetterList->GetCurrentSortType() == 2)
    {
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->RenderText(RPos_x(4) + m_LetterListBox.GetColumnPos_x(2), RPos_y(3), I18N::Game::DateRcvd);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    else
    {
        g_pRenderText->RenderText(RPos_x(4) + m_LetterListBox.GetColumnPos_x(2), RPos_y(3), I18N::Game::DateRcvd);
    }

    if (CheckMouseIn(RPos_x(0) + m_LetterListBox.GetColumnPos_x(3), RPos_y(0), m_LetterListBox.GetColumnWidth(3), 19) ==
            TRUE ||
        g_pLetterList->GetCurrentSortType() == 3)
    {
        g_pRenderText->SetTextColor(255, 255, 255, 255);
        g_pRenderText->RenderText(RPos_x(4) + m_LetterListBox.GetColumnPos_x(3), RPos_y(3), I18N::Game::Title1030);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    else
    {
        g_pRenderText->RenderText(RPos_x(4) + m_LetterListBox.GetColumnPos_x(3), RPos_y(3), I18N::Game::Title1030);
    }

    DisableAlphaBlend();

    m_WriteButton.Render();
    m_ReadButton.Render();
    m_ReplyButton.Render();
    m_DeleteButton.Render();
    //	m_DeliveryButton.Render();
}

void CUILetterBoxTabWindow::OpenSelectedLetter()
{
    if (GetCurrentSelectedLetter() == NULL)
        return;
    DWORD dwLetterID = GetCurrentSelectedLetter()->m_dwLetterID;
    if (g_pWindowMgr->LetterReadCheck(dwLetterID) == FALSE)
    {
        // Cache
        if (g_pLetterList->GetLetterText(dwLetterID) == NULL)
        {
            SocketClient->ToGameServer()->SendLetterReadRequest(dwLetterID);
        }
        else
        {
            auto data = reinterpret_cast<const BYTE*>(g_pLetterList->GetLetterText(dwLetterID));
            ReceiveLetterText(std::span(data, sizeof(FS_LETTER_TEXT)), true);
        }
    }
    else
    {
        DWORD dwFindUIID = g_pWindowMgr->GetLetterReadWindow(dwLetterID);
        if (dwFindUIID != 0)
            g_pWindowMgr->SendUIMessage(UI_MESSAGE_SELECT, dwFindUIID, 0);
    }
}

DWORD CUILetterBoxTabWindow::ReplyToSelectedLetter()
{
    DWORD dwUIID = 0;
    if (GetCurrentSelectedLetter() == NULL)
        return 0;
    wchar_t temp[MAX_TEXT_LENGTH + 1];
    mu_swprintf(temp, I18N::Game::WriteLetterCostDZen, g_cdwLetterCost);
    dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_WRITELETTER, 100, 100, temp);
    if (dwUIID == 0)
        return 0;
    ((CUILetterWriteWindow*)g_pWindowMgr->GetWindow(dwUIID))
        ->SetMailtoText(GetCurrentSelectedLetter()->m_szID);
    wchar_t szMailTitle[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(szMailTitle, I18N::Game::ReS, GetCurrentSelectedLetter()->m_szText);
    wchar_t szMailTitleResult[32 + 1] = {0};
    CutText4(szMailTitle, szMailTitleResult, NULL, 32);
    ((CUILetterWriteWindow*)g_pWindowMgr->GetWindow(dwUIID))->SetMainTitleText(szMailTitleResult);
    return dwUIID;
}
void CUILetterBoxTabWindow::ActivateMailboxButton()
{
    DWORD dwUIID = 0;
    switch (m_WorkMessage.m_iParam1)
    {
        case 1: {
            wchar_t temp[MAX_TEXT_LENGTH + 1];
            mu_swprintf(temp, I18N::Game::WriteLetterCostDZen, g_cdwLetterCost);
            dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_WRITELETTER, 100, 100, temp);
        }
        break;
        case 2: {
            OpenSelectedLetter();
        }
        break;
        case 3: {
            dwUIID = ReplyToSelectedLetter();
        }
        break;
        case 4: {
            if (m_LetterListBox.HaveCheckedLine() == FALSE)
            {
                dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_OK, UIWND_DEFAULT, UIWND_DEFAULT,
                                                 I18N::Game::SelectTheLetterYouDLikeToDelete);
                break;
            }
            dwUIID = g_pWindowMgr->AddWindow(UIWNDTYPE_QUESTION, UIWND_DEFAULT, UIWND_DEFAULT,
                                             I18N::Game::AreYouSureYouWantToDeleteTheLetter, GetUIID());
        }
        break;
        case 5: {
            SocketClient->ToGameServer()->SendLetterListRequest();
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

void CUILetterBoxTabWindow::DeleteCheckedLetters()
{
    if (m_WorkMessage.m_iParam2 != 1 || !m_LetterListBox.HaveCheckedLine())
        return;
    std::deque<LETTERLIST_TEXT*> selected;
    m_LetterListBox.GetCheckedLines(&selected);
    for (const auto* entry : selected)
        SocketClient->ToGameServer()->SendLetterDeleteRequest(entry->m_dwLetterID);
}
BOOL CUILetterBoxTabWindow::HandleMessage()
{
    if (m_WorkMessage.m_iMessage == UI_MESSAGE_LISTDBLCLICK)
    {
        PlayBuffer(SOUND_CLICK01);
        m_WorkMessage.m_iMessage = UI_MESSAGE_BTNLCLICK;
        m_WorkMessage.m_iParam1  = 2;
    }
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            break;
        case UI_MESSAGE_BTNLCLICK: {
            if (g_dwTopWindow != 0)
                break;
            ActivateMailboxButton();
        }
        break;
        case UI_MESSAGE_YNRETURN:
            DeleteCheckedLetters();
            break;
        default:
            break;
    }
    return FALSE;
}

void CUILetterBoxTabWindow::DoActionSub(BOOL bMessageOnly)
{
    m_LetterListBox.DoAction(bMessageOnly);

    m_WriteButton.DoAction(bMessageOnly);
    m_ReadButton.DoAction(bMessageOnly);
    m_ReplyButton.DoAction(bMessageOnly);
    m_DeleteButton.DoAction(bMessageOnly);
    //	m_DeliveryButton.DoAction(bMessageOnly);
}

void CUILetterBoxTabWindow::DoMouseActionSub()
{
    if (MouseLButton)
    {
        if (CheckMouseIn(RPos_x(0), RPos_y(0), 10, 19) == TRUE)
        {
            if (g_dwTopWindow != 0)
                ;
            else if (m_bCheckAllState == FALSE)
            {
                PlayBuffer(SOUND_CLICK01);
                CheckAll(TRUE);
            }
            else
            {
                PlayBuffer(SOUND_CLICK01);
                CheckAll(FALSE);
            }
            MouseLButton = FALSE;
        }
        else if (CheckMouseIn(RPos_x(0) + 10, RPos_y(0), m_LetterListBox.GetColumnWidth(0) - 10, 19) == TRUE)
        {
            if (g_pLetterList->GetCurrentSortType() != 0)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pLetterList->Sort(0);
                RefreshLetterList();
            }
            MouseLButton = FALSE;
        }
        else if (CheckMouseIn(RPos_x(0) + m_LetterListBox.GetColumnPos_x(1), RPos_y(0),
                              m_LetterListBox.GetColumnWidth(1), 19) == TRUE)
        {
            if (g_pLetterList->GetCurrentSortType() != 1)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pLetterList->Sort(1);
                RefreshLetterList();
            }
            MouseLButton = FALSE;
        }
        else if (CheckMouseIn(RPos_x(0) + m_LetterListBox.GetColumnPos_x(2), RPos_y(0),
                              m_LetterListBox.GetColumnWidth(2), 19) == TRUE)
        {
            if (g_pLetterList->GetCurrentSortType() != 2)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pLetterList->Sort(2);
                RefreshLetterList();
            }
            MouseLButton = FALSE;
        }
        else if (CheckMouseIn(RPos_x(0) + m_LetterListBox.GetColumnPos_x(3), RPos_y(0),
                              m_LetterListBox.GetColumnWidth(3), 19) == TRUE)
        {
            if (g_pLetterList->GetCurrentSortType() != 3)
            {
                PlayBuffer(SOUND_CLICK01);
                g_pLetterList->Sort(3);
                RefreshLetterList();
            }
            MouseLButton = FALSE;
        }
    }
}
////////////////////////////////////////////////////////////////////////////////////////////////////

void CUIFriendWindow::Init(const wchar_t* pszTitle, DWORD dwParentID)
{
    SetTitle(pszTitle);
    SetParentUIID(dwParentID);

    SetPosition(50, 50);
    //SetSize(213, 170);
    SetSize(250, 170);
    SetLimitSize(250, 150);

    m_FriendListWnd.Init(I18N::Game::FriendsList, GetUIID());
    m_ChatRoomListWnd.Init(I18N::Game::WindowList, GetUIID());
    m_LetterBoxWnd.Init(I18N::Game::LetterBox, GetUIID());

    g_pWindowMgr->AddWindowFinder(&m_FriendListWnd);
    g_pWindowMgr->AddWindowFinder(&m_ChatRoomListWnd);
    g_pWindowMgr->AddWindowFinder(&m_LetterBoxWnd);

    m_FriendListWnd.SetArrangeType(0, 0, 21);
    m_FriendListWnd.SetResizeType(3, 0, -19);

    m_ChatRoomListWnd.SetArrangeType(0, 0, 21);
    m_ChatRoomListWnd.SetResizeType(3, 0, -19);

    m_LetterBoxWnd.SetArrangeType(0, 0, 21);
    m_LetterBoxWnd.SetResizeType(3, 0, -19);
}

void CUIFriendWindow::Reset()
{
    SetTabIndex(0);
}

void CUIFriendWindow::Close()
{
    if (g_pWindowMgr->GetWindow(GetUIID())->GetState() == UISTATE_NORMAL)
        g_pWindowMgr->SendUIMessage(UI_MESSAGE_CLOSE, GetUIID(), 0);
}

void CUIFriendWindow::Refresh()
{
    m_FriendListWnd.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_ChatRoomListWnd.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
    m_LetterBoxWnd.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);

    m_FriendListWnd.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_ChatRoomListWnd.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
    m_LetterBoxWnd.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);

    m_FriendListWnd.Refresh();
    m_ChatRoomListWnd.Refresh();
    m_LetterBoxWnd.Refresh();

    g_dwKeyFocusUIID = m_FriendListWnd.GetKeyMoveListUIID();
}

void RenderTabLine(int iPos_x, int iPos_y, int iTabWidth, int iTabHeight, int iTabNum, int iSelectNum)
{
    for (int i = 0; i < iTabNum; ++i)
    {
        SetLineColor(2);
        auto fRPos_x = float(iPos_x + i * iTabWidth);
        if (i == iSelectNum)
        {
            RenderColor((float)fRPos_x, (float)iPos_y, (float)iTabWidth, (float)1);
            RenderColor((float)fRPos_x - 1, (float)iPos_y, (float)1, (float)iTabHeight);
            RenderColor((float)fRPos_x + iTabWidth - 1, (float)iPos_y, (float)1, (float)iTabHeight);
            SetLineColor(5);
            RenderColor((float)fRPos_x, (float)iPos_y + 1, (float)iTabWidth - 1, (float)iTabHeight - 1);
        }
        else
        {
            RenderColor((float)fRPos_x, (float)iPos_y + 1, (float)iTabWidth, (float)1);
            RenderColor((float)fRPos_x + iTabWidth - 1, (float)iPos_y + 1, (float)1, (float)iTabHeight - 1);
            RenderColor((float)fRPos_x, (float)iPos_y + iTabHeight - 1, (float)iTabWidth, (float)1);
            SetLineColor(6);
            RenderColor((float)fRPos_x, (float)iPos_y + 2, (float)iTabWidth - 1, (float)iTabHeight - 3);
        }
    }
}

void CUIFriendWindow::RenderTabCaptions()
{
    SIZE TextSize;
    int  TextLen;
    g_pRenderText->SetBgColor(0);

    if (m_FriendListWnd.GetTitle() != NULL)
    {
        if (m_iTabIndex == 0 || m_iTabMouseOverIndex == 0)
        {
            g_pRenderText->SetTextColor(255, 255, 255, 255);
        }
        else
        {
            g_pRenderText->SetTextColor(230, 220, 200, 255);
        }

        TextLen = lstrlen(m_FriendListWnd.GetTitle());

        MuGameTextExtent(g_pRenderText->GetFontDC(), m_FriendListWnd.GetTitle(), TextLen, &TextSize);
        g_pRenderText->RenderText(RPos_x(0) + (52 - (float)TextSize.cx / g_fScreenRate_x + 0.5f) / 2,
                                  RPos_y(0) + (24 - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                                  m_FriendListWnd.GetTitle());
    }
    if (m_LetterBoxWnd.GetTitle() != NULL)
    {
        if (m_iTabIndex == 1 || m_iTabMouseOverIndex == 1)
        {
            g_pRenderText->SetTextColor(255, 255, 255, 255);
        }
        else
        {
            g_pRenderText->SetTextColor(230, 220, 200, 255);
        }
        TextLen = lstrlen(m_LetterBoxWnd.GetTitle());

        MuGameTextExtent(g_pRenderText->GetFontDC(), m_LetterBoxWnd.GetTitle(), TextLen, &TextSize);
        g_pRenderText->RenderText(RPos_x(54) + (52 - (float)TextSize.cx / g_fScreenRate_x + 0.5f) / 2,
                                  RPos_y(0) + (24 - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                                  m_LetterBoxWnd.GetTitle());
    }
    if (m_ChatRoomListWnd.GetTitle() != NULL)
    {
        if (m_iTabIndex == 2 || m_iTabMouseOverIndex == 2)
        {
            g_pRenderText->SetTextColor(255, 255, 255, 255);
        }
        else
        {
            g_pRenderText->SetTextColor(230, 220, 200, 255);
        }
        TextLen = lstrlen(m_ChatRoomListWnd.GetTitle());

        MuGameTextExtent(g_pRenderText->GetFontDC(), m_ChatRoomListWnd.GetTitle(), TextLen, &TextSize);
        g_pRenderText->RenderText(RPos_x(107) + (52 - (float)TextSize.cx / g_fScreenRate_x + 0.5f) / 2,
                                  RPos_y(0) + (24 - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                                  m_ChatRoomListWnd.GetTitle());
    }

    g_pRenderText->SetTextColor(230, 220, 200, 255);
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::RefuseChat, wcslen(I18N::Game::RefuseChat), &TextSize);
    g_pRenderText->RenderText(RPos_x(0) + RWidth() - (float)TextSize.cx / g_fScreenRate_x - 2,
                              RPos_y(0) + (24 - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2,
                              I18N::Game::RefuseChat);

    float fCheckBoxPos_x = RPos_x(0) + RWidth() - (float)TextSize.cx / g_fScreenRate_x - 2 - 14;
    float fCheckBoxPos_y = RPos_y(0) + (24 - (float)TextSize.cy / g_fScreenRate_y + 0.5f) / 2;

    RenderCheckBox(fCheckBoxPos_x - 1, fCheckBoxPos_y - 1, g_pWindowMgr->GetChatReject());
}
void CUIFriendWindow::RenderSub()
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
    {
        m_FriendListWnd.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_ChatRoomListWnd.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_LetterBoxWnd.SendUIMessageDirect(UI_MESSAGE_P_MOVE, 0, 0);
        m_FriendListWnd.SetState(UISTATE_MOVE);
        m_ChatRoomListWnd.SetState(UISTATE_MOVE);
        m_LetterBoxWnd.SetState(UISTATE_MOVE);

        if (GetState() == UISTATE_RESIZE)
        {
            m_FriendListWnd.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
            m_ChatRoomListWnd.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
            m_LetterBoxWnd.SendUIMessageDirect(UI_MESSAGE_P_RESIZE, 0, 0);
            m_FriendListWnd.SetState(UISTATE_RESIZE);
            m_ChatRoomListWnd.SetState(UISTATE_RESIZE);
            m_LetterBoxWnd.SetState(UISTATE_RESIZE);
        }
    }

    switch (m_iTabIndex)
    {
        case 0:
            m_FriendListWnd.Render();
            break;
        case 1:
            m_LetterBoxWnd.Render();
            break;
        case 2:
            m_ChatRoomListWnd.Render();
            break;
        default:
            break;
    }

    EnableAlphaTest();

    SetLineColor(7);
    RenderColor((float)RPos_x(0), (float)RPos_y(0), (float)RWidth(), (float)20);
    RenderTabLine(RPos_x(0), RPos_y(2), 53, 19, 3, m_iTabIndex);
    SetLineColor(2);
    RenderColor(float(RPos_x(53 * 3)), float(RPos_y(2) + 19 - 1), float(RWidth() - 53 * 3), (float)1);
    EndRenderColor();

    RenderTabCaptions();
}

BOOL CUIFriendWindow::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_SELECTED:
            switch (m_iTabIndex)
            {
                case 0:
                    g_dwKeyFocusUIID = m_FriendListWnd.GetKeyMoveListUIID();
                    break;
                case 1:
                    g_dwKeyFocusUIID = m_LetterBoxWnd.GetKeyMoveListUIID();
                    break;
                case 2:
                    g_dwKeyFocusUIID = m_ChatRoomListWnd.GetKeyMoveListUIID();
                    break;
                default:
                    break;
            }
            break;
        case UI_MESSAGE_YNRETURN:
            if (m_WorkMessage.m_iParam2 == 1)
            {
                if (g_pWindowMgr->GetChatReject() == FALSE)
                {
                    SocketClient->ToGameServer()->SendSetFriendOnlineState(0);
                    g_pWindowMgr->SetChatReject(TRUE);
                    g_pFriendMenu->CloseAllChatWindow();
                }
            }
            break;
        default:
            break;
    }

    return FALSE;
}

void CUIFriendWindow::DoActionSub(BOOL bMessageOnly)
{
    if (GetState() == UISTATE_MOVE || GetState() == UISTATE_RESIZE)
        ;
    else
    {
        switch (m_iTabIndex)
        {
            case 0:
                m_FriendListWnd.DoAction(bMessageOnly);
                break;
            case 1:
                m_LetterBoxWnd.DoAction(bMessageOnly);
                break;
            case 2:
                m_ChatRoomListWnd.DoAction(bMessageOnly);
                break;
            default:
                break;
        }
    }
}

void CUIFriendWindow::HandleChatRefusal()
{
    m_iTabMouseOverIndex = m_iTabIndex;
    SIZE TextSize;

    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::RefuseChat, wcslen(I18N::Game::RefuseChat),
                         &TextSize);

    if (CheckMouseIn(RPos_x(0) + RWidth() - TextSize.cx - 2 - 14, RPos_y(4), TextSize.cx + 2 + 14, 20) == TRUE)
    {
        if (MouseLButtonPop)
        {
            PlayBuffer(SOUND_CLICK01);
            if (g_pWindowMgr->GetChatReject() == TRUE)
            {
                SocketClient->ToGameServer()->SendSetFriendOnlineState(1);
                g_pWindowMgr->SetChatReject(FALSE);
            }
            else
            {
                g_pWindowMgr->AddWindow(UIWNDTYPE_QUESTION, UIWND_DEFAULT, UIWND_DEFAULT,
                                        I18N::Game::IfYouRefuseChatAllChatWindowsWillClose, GetUIID());
            }
            MouseLButtonPop = FALSE;
        }
    }
}
void CUIFriendWindow::DoMouseActionSub()
{
    if (GetState() == UISTATE_RESIZE)
        return;

    BOOL bChangeTab = FALSE;
    if (CheckMouseIn(RPos_x(0), RPos_y(2), 53, 19) == TRUE)
    {
        m_iTabMouseOverIndex = 0;
        if (MouseLButton)
        {
            if (m_iTabIndex != 0)
            {
                bChangeTab = TRUE;
                PlayBuffer(SOUND_CLICK01);
            }
            m_iTabIndex      = 0;
            g_dwKeyFocusUIID = m_FriendListWnd.GetKeyMoveListUIID();
            MouseLButton     = FALSE;
            Refresh();
        }
    }
    else if (CheckMouseIn(RPos_x(53), RPos_y(2), 53, 19) == TRUE)
    {
        m_iTabMouseOverIndex = 1;
        if (MouseLButton)
        {
            if (m_iTabIndex != 1)
            {
                bChangeTab = TRUE;
                PlayBuffer(SOUND_CLICK01);
            }
            m_iTabIndex      = 1;
            g_dwKeyFocusUIID = m_LetterBoxWnd.GetKeyMoveListUIID();
            MouseLButton     = FALSE;
            Refresh();
        }
    }
    else if (CheckMouseIn(RPos_x(106), RPos_y(2), 53, 19) == TRUE)
    {
        m_iTabMouseOverIndex = 2;
        if (MouseLButton)
        {
            if (m_iTabIndex != 2)
            {
                bChangeTab = TRUE;
                PlayBuffer(SOUND_CLICK01);
            }
            m_iTabIndex      = 2;
            g_dwKeyFocusUIID = m_ChatRoomListWnd.GetKeyMoveListUIID();
            MouseLButton     = FALSE;
            Refresh();
        }
    }
    else
    {
        HandleChatRefusal();
    }

    if (bChangeTab == TRUE)
    {
        m_FriendListWnd.Refresh();
        m_ChatRoomListWnd.Refresh();
        m_LetterBoxWnd.Refresh();
    }
}

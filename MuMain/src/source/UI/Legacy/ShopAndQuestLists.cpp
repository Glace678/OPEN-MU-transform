// Purpose: Shop And Quest Lists behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/Widgets/PanelCanvas.h"
#include <cmath>
#include "Core/Platform/GameTextDC.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Input/KeyState.h"
#include "Core/Time/FrameTimerScheduler.h"
#include "Core/Text/TextBoxLayout.h"
#include "Core/Text/TextLineWrap.h"
#include "GameLogic/Items/CComGem.h"
#include "UIControls.h"
#include "UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/BindState.h"
#include "Render/RHI/RHI.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "I18N/All.h"

#include "Core/Utilities/ReadScript.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "UIManager.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/NewUI/NewUISystem.h"
#include <vector>


extern BYTE m_CrywolfState;
extern int g_iWidthEx;
extern int g_iChatInputType;
extern BOOL g_bUseWindowMode;
extern int DeleteGuildIndex;
extern bool ChatWindowEnable;
extern DWORD g_dwLastLetterID;
extern DWORD g_dwBKConv, g_dwBKSent;
extern BOOL g_bForceIMEConv, g_bForceIMESent;
extern BOOL g_bBKOpenState, g_bIMEBlock;
void SetLineColor(int iType, float fAlphaRate = 1.0f);
#define ARRAY_SIZE(pArray) (sizeof(pArray) / sizeof(pArray[0]))
#ifndef KJH_ADD_INGAMESHOP_UI_SYSTEM
const int UIMAX_TEXT_LINE = 150;
#endif

void RenderGoldRect(float fPos_x, float fPos_y, float fWidth, float fHeight, int iFillType = 0)
{
    switch (iFillType)
    {
        case 1:
            glColor4ub(146, 144, 141, 200);
            RenderColor(fPos_x, fPos_y, fWidth, fHeight);
            EndRenderColor();
            break;
        default:
            break;
    };

    RenderBitmap(BITMAP_INVENTORY + 19, fPos_x, fPos_y, fWidth, 2, 10 / 256.f, 5 / 16.f, 170.f / 256.f, 2.f / 16.f);
    RenderBitmap(BITMAP_INVENTORY + 19, fPos_x, fPos_y + fHeight, fWidth + 1, 2, 10 / 256.f, 5 / 16.f, 170.f / 256.f,
                 2.f / 16.f);
    RenderBitmap(BITMAP_INVENTORY, fPos_x, fPos_y, 2, fHeight, 1.f / 256.f, 5 / 16.f, 2.f / 256.f, 125.f / 256.f);
    RenderBitmap(BITMAP_INVENTORY, fPos_x + fWidth, fPos_y, 2, fHeight, 1.f / 256.f, 5 / 16.f, 2.f / 256.f,
                 125.f / 256.f);
}

CUIMoveCommandListBox::CUIMoveCommandListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;

    m_iNumRenderLine = 21;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine = TRUE;

    m_bUseNewUIScrollBar = TRUE;

    SetPosition(465, 324);
    SetSize(160, 195);
}

void CUIMoveCommandListBox::AddText(int iIndex, const wchar_t* szMapName, const wchar_t* szSubMapName, int iReqLevel,
                                    int iReqZen, int iGateNum)
{
    if (szMapName == nullptr || szMapName[0] == '\0' || iIndex < 0)
        return;

    static MOVECOMMAND_TEXT text;
    text.m_bIsSelected = FALSE;
    text.m_bCanMove    = FALSE;
    wcsncpy_s(text.szMainMapName, _countof(text.szMainMapName), szMapName, _TRUNCATE);
    wcsncpy_s(text.szSubMapName, _countof(text.szSubMapName), szSubMapName ? szSubMapName : L"", _TRUNCATE);
    text.iReqLevel = iReqLevel;
    text.iReqZen   = iReqZen;
    text.iGateNum  = iGateNum;

    m_TextList.push_front(text);

    RemoveText();
    SLSetSelectLine(0);
    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;
}

void CUIMoveCommandListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;

    m_iNumRenderLine = iLine;
}

void CUIMoveCommandListBox::RenderInterface() {}

int CUIMoveCommandListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIMoveCommandListBox::RenderDataLine(int iLineNumber)
{
    return TRUE;
}

BOOL CUIMoveCommandListBox::DoLineMouseAction(int iLineNumber)
{
    return TRUE;
}

CUICurQuestListBox::CUICurQuestListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 8;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine     = TRUE;
    m_bUseNewUIScrollBar = TRUE;
    m_iScrollType        = UILISTBOX_SCROLL_DOWNUP;

    SetSize(174, 105);
}

void CUICurQuestListBox::AddText(DWORD dwQuestIndex, const wchar_t* pszText)
{
    static SCurQuestItem sCurQuestItem;
    sCurQuestItem.m_bIsSelected = FALSE;
    sCurQuestItem.m_dwIndex     = dwQuestIndex;
    wcsncpy(sCurQuestItem.m_szText, pszText, 63);
    sCurQuestItem.m_szText[63] = L'\0';

    m_TextList.push_front(sCurQuestItem);

    SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
    SLSetSelectLine(0);
}

void CUICurQuestListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;

    m_iNumRenderLine = iLine;
}

void CUICurQuestListBox::RenderInterface()
{
    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();

    if (GetLineNum() <= m_iNumRenderLine)
        return;

    g_pGuardWindow->RenderScrollBarFrame(m_iPos_x + m_iWidth - 8, m_fScrollBarRange_top,
                                         m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    g_pGuardWindow->RenderScrollBar(m_iPos_x + m_iWidth - 12, m_fScrollBarPos_y,
                                    (GetState() == UISTATE_SCROLL && MouseLButtonPush));
}

int CUICurQuestListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUICurQuestListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        ::glColor4f(0.5f, 0.7f, 0.3f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
    }

    g_pRenderText->SetTextColor(255, 230, 210, 255);
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 5;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szText);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text, std::max(1, GetWidth() - 18), 13, RT3_SORT_LEFT_FIT);

    return TRUE;
}

BOOL CUICurQuestListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)  // MouseLButtonDBClick
        {
            MouseLButtonPush = false;

            int nSelLine = m_iCurrentRenderEndLine + iLineNumber + 1;

            if (SLGetSelectLineNum() == nSelLine)
                return TRUE;

            ::PlayBuffer(SOUND_CLICK01);

            SLSetSelectLine(nSelLine);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse

            m_TextListIter = SLGetSelectLine();
            if (g_QuestMng.IsQuestByEtc(m_TextListIter->m_dwIndex))
                g_pMyQuestInfoWindow->QuestOpenBtnEnable(true);
            else
                g_pMyQuestInfoWindow->QuestOpenBtnEnable(false);

            g_pMyQuestInfoWindow->QuestGiveUpBtnEnable(true);
            g_pMyQuestInfoWindow->SetSelQuestSummary();

            const auto questNumber = static_cast<uint16_t>(LOWORD(m_TextListIter->m_dwIndex));
            const auto questGroup  = static_cast<uint16_t>(HIWORD(m_TextListIter->m_dwIndex));
            SocketClient->ToGameServer()->SendQuestStateRequest(questNumber, questGroup);
        }
    }

    return TRUE;
}

void CUICurQuestListBox::DeleteText(DWORD dwQuestIndex)
{
    auto it = m_TextList.begin();
    for (; it != m_TextList.end(); ++it)
    {
        if (it->m_dwIndex == dwQuestIndex)
        {
            break;
        }
    }

    if (it == m_TextList.end())
        return;

    if (m_TextList.size() == 1)
    {
        m_TextList.erase(it);
        m_iCurrentRenderEndLine = 0;
        SLSetSelectLine(0);
        m_TextListIter = m_TextList.end();
        return;
    }

    if (SLGetSelectLineNum() != 1)
        SLSelectNextLine();

    m_TextList.erase(it);
    if (m_iCurrentRenderEndLine > 0 && m_iCurrentRenderEndLine > GetLineNum() - m_iNumRenderLine)
    {
        m_iCurrentRenderEndLine = std::max(0, GetLineNum() - m_iNumRenderLine);
    }
    m_TextListIter = m_TextList.begin();
}

CUIQuestContentsListBox::CUIQuestContentsListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 16;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine     = FALSE;
    m_bUseNewUIScrollBar = TRUE;
    m_iScrollType        = UILISTBOX_SCROLL_DOWNUP;

    SetSize(174, 208);
}

void CUIQuestContentsListBox::AddText(HFONT hFont, DWORD dwColor, int nSort, const wchar_t* pszText)
{
    static SQuestContents sQuestContents;

    sQuestContents.m_hFont   = hFont;
    sQuestContents.m_dwColor = dwColor;
    sQuestContents.m_nSort   = nSort;
    wcsncpy_s(sQuestContents.m_szText, _countof(sQuestContents.m_szText), pszText ? pszText : L"", _TRUNCATE);
    sQuestContents.m_dwType = 0;
    sQuestContents.m_wIndex = 0;
    sQuestContents.m_pItem  = nullptr;

    m_TextList.push_front(sQuestContents);

    SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
}

void CUIQuestContentsListBox::AddText(SRequestRewardText* pRequestRewardText, int nSort)
{
    if (!pRequestRewardText)
        return;

    static SQuestContents sQuestContents;

    sQuestContents.m_hFont   = pRequestRewardText->m_hFont;
    sQuestContents.m_dwColor = pRequestRewardText->m_dwColor;
    sQuestContents.m_nSort   = nSort;
    wcsncpy_s(sQuestContents.m_szText, _countof(sQuestContents.m_szText), pRequestRewardText->m_szText, _TRUNCATE);
    sQuestContents.m_eRequestReward = pRequestRewardText->m_eRequestReward;
    sQuestContents.m_dwType         = pRequestRewardText->m_dwType;
    sQuestContents.m_wIndex         = pRequestRewardText->m_wIndex;
    sQuestContents.m_pItem          = pRequestRewardText->m_pItem;

    m_TextList.push_front(sQuestContents);

    SendUIMessageDirect(UI_MESSAGE_LISTSCRLTOP, 0, 0);
}

void CUIQuestContentsListBox::RenderInterface()
{
    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();

    if (GetLineNum() > m_iNumRenderLine)
    {
        g_pGuardWindow->RenderScrollBarFrame(m_iPos_x + m_iWidth - 8, m_fScrollBarRange_top,
                                             m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        g_pGuardWindow->RenderScrollBar(m_iPos_x + m_iWidth - 12, m_fScrollBarPos_y,
                                        (GetState() == UISTATE_SCROLL && MouseLButtonPush));
    }
}

int CUIQuestContentsListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIQuestContentsListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    g_pRenderText->SetFont(m_TextListIter->m_hFont);
    g_pRenderText->SetTextColor(m_TextListIter->m_dwColor);
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 5;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szText);
    const int sort = m_TextListIter->m_nSort == RT3_SORT_CENTER ? RT3_SORT_CENTER_FIT : RT3_SORT_LEFT_FIT;
    g_pRenderText->RenderText(iPos_x, iPos_y, Text, std::max(1, GetWidth() - 18), 13, sort);

    return TRUE;
}

void CUIQuestContentsListBox::RenderCoveredInterface()
{
    m_TextListIter = SLGetSelectLine();

    if (SLGetSelectLine() == m_TextList.end())
        return;

    // Is this an item?
    if (QUEST_REQUEST_ITEM == m_TextListIter->m_dwType || QUEST_REWARD_ITEM == m_TextListIter->m_dwType)
    {
        int nX = m_iPos_x + GetWidth() / 2;
        int nY = GetRenderLinePos_y(SLGetSelectLineNum());
        ::RenderItemInfo(nX, nY, m_TextListIter->m_pItem, false, 0, true);
    }
}

void CUIQuestContentsListBox::DoActionSub(BOOL bMessageOnly)
{
    SLSetSelectLine(0);
}

BOOL CUIQuestContentsListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        int nSelLine = m_iCurrentRenderEndLine + iLineNumber + 1;
        SLSetSelectLine(nSelLine);
    }

    return TRUE;
}

#ifdef PBG_ADD_INGAMESHOP_UI_ITEMSHOP
CUIInGameShopListBox::CUIInGameShopListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 9;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine     = TRUE;
    m_bUseNewUIScrollBar = TRUE;
    m_iScrollType        = UILISTBOX_SCROLL_UPDOWN;

    SetSize(LISTBOX_WIDTH, LISTBOX_HEIGHT);
    SetPosition(490, 360);
}

void CUIInGameShopListBox::AddText(IGS_StorageItem& _StorageItem)
{
    static IGS_StorageItem sItem;

    sItem.m_bIsSelected = FALSE;

    sItem.m_iStorageSeq       = _StorageItem.m_iStorageSeq;
    sItem.m_iStorageItemSeq   = _StorageItem.m_iStorageItemSeq;
    sItem.m_iStorageGroupCode = _StorageItem.m_iStorageGroupCode;
    sItem.m_iProductSeq       = _StorageItem.m_iProductSeq;
    sItem.m_iPriceSeq         = _StorageItem.m_iPriceSeq;
    sItem.m_iNum              = _StorageItem.m_iNum;
    sItem.m_wItemCode         = _StorageItem.m_wItemCode;

    wcsncpy_s(sItem.m_szName, _countof(sItem.m_szName), _StorageItem.m_szName, _TRUNCATE);
    wcsncpy_s(sItem.m_szNum, _countof(sItem.m_szNum), _StorageItem.m_szNum, _TRUNCATE);
    wcsncpy_s(sItem.m_szPeriod, _countof(sItem.m_szPeriod), _StorageItem.m_szPeriod, _TRUNCATE);
    sItem.m_szType = _StorageItem.m_szType;
    wcsncpy_s(sItem.m_szSendUserName, _countof(sItem.m_szSendUserName), _StorageItem.m_szSendUserName, _TRUNCATE);
    wcsncpy_s(sItem.m_szMessage, _countof(sItem.m_szMessage), _StorageItem.m_szMessage, _TRUNCATE);

    m_TextList.push_front(sItem);

    RemoveText();
    SLSetSelectLine(0);

    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        Scrolling(-10000);
    }
}

void CUIInGameShopListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;

    m_iNumRenderLine = iLine;
}

void CUIInGameShopListBox::RenderInterface()
{
    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();
}

int CUIInGameShopListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIInGameShopListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        ::glColor4f(0.15f, 0.3f, 0.4f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 4, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
    }

    g_pRenderText->SetTextColor(255, 230, 210, 255);
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t szItemName[MAX_TEXT_LENGTH + 32] = {};
    if (m_TextListIter->m_iNum > 1)
    {
        swprintf_s(szItemName, _countof(szItemName), L"%ls(%d)", m_TextListIter->m_szName, m_TextListIter->m_iNum);
        g_pRenderText->RenderText(iPos_x, iPos_y, szItemName, 98, 0, RT3_SORT_LEFT);
    }
    else
    {
        g_pRenderText->RenderText(iPos_x, iPos_y, m_TextListIter->m_szName, 98, 0, RT3_SORT_LEFT);
    }

    g_pRenderText->RenderText(iPos_x + 102, iPos_y, m_TextListIter->m_szPeriod, 33, 0, RT3_SORT_RIGHT);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIInGameShopListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)  // MouseLButtonDBClick
        {
            MouseLButtonPush = false;

            int nSelLine = m_iCurrentRenderEndLine + iLineNumber + 1;

            if (SLGetSelectLineNum() == nSelLine)
                return TRUE;

            SLSetSelectLine(nSelLine);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse

            m_TextListIter = SLGetSelectLine();
        }
    }
    return TRUE;
}

CUIBuyingListBox::CUIBuyingListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 7;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine     = TRUE;
    m_bUseNewUIScrollBar = TRUE;
    m_iScrollType        = UILISTBOX_SCROLL_DOWNUP;

    m_bRenderLineColor = true;

    SetSize(LISTBOX_WIDTH, LISTBOX_HEIGHT);
}

extern wchar_t TextList[50][100];

void CUIBuyingListBox::AddText(const wchar_t* pszExplanationText)
{
    if (pszExplanationText == nullptr || pszExplanationText[0] == '\0')
        return;

    static IGS_BuyList sIGS_Buying;
    sIGS_Buying.m_bIsSelected = FALSE;
    wcsncpy(sIGS_Buying.m_pszItemExplanation, pszExplanationText, LINE_TEXTMAX);
    m_TextList.push_front(sIGS_Buying);

    RemoveText();
    SLSetSelectLine(0);

    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        Scrolling(-10000);
    }
}
void CUIBuyingListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;

    m_iNumRenderLine = iLine;
}
void CUIBuyingListBox::RenderInterface()
{
    EnableAlphaTest();
    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();

    if (GetLineNum() <= m_iNumRenderLine)
        return;

    g_pGuardWindow->RenderScrollBarFrame(m_iPos_x + m_iWidth - 8, m_fScrollBarRange_top,
                                         m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    g_pGuardWindow->RenderScrollBar(m_iPos_x + m_iWidth - 12, m_fScrollBarPos_y,
                                    (GetState() == UISTATE_SCROLL && MouseLButtonPush));
    DisableAlphaBlend();
}
int CUIBuyingListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}
BOOL CUIBuyingListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1 && GetLineColorRender())
    {
        ::glColor4f(0.15f, 0.3f, 0.4f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
    }

    g_pRenderText->SetTextColor(255, 230, 210, 255);
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 3;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    if (m_TextListIter->m_pszItemExplanation != nullptr)
    {
        mu_swprintf(Text, L"%ls", m_TextListIter->m_pszItemExplanation);
        g_pRenderText->RenderText(iPos_x, iPos_y, Text);
    }
    DisableAlphaBlend();

    return TRUE;
}
void CUIBuyingListBox::SetLineColorRender(const bool _LineColor)
{
    m_bRenderLineColor = _LineColor;
}
BOOL CUIBuyingListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            MouseLButtonPush = false;

            int nSelLine = m_iCurrentRenderEndLine + iLineNumber + 1;

            if (SLGetSelectLineNum() == nSelLine)
                return TRUE;

            SLSetSelectLine(nSelLine);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse

            m_TextListIter = SLGetSelectLine();
        }
    }
    return TRUE;
}

CUIPackCheckBuyingListBox::CUIPackCheckBuyingListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 3;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine     = TRUE;
    m_bUseNewUIScrollBar = TRUE;
    m_iScrollType        = UILISTBOX_SCROLL_DOWNUP;

    m_iCurrentLine = -1;

    SetSize(LISTBOX_WIDTH, LISTBOX_HEIGHT);
}
CUIPackCheckBuyingListBox::~CUIPackCheckBuyingListBox()
{
    CRadioButton::m_nIterIndex = 0;
}
void CUIPackCheckBuyingListBox::AddText(IGS_SelectBuyItem& _Item)
{
    static IGS_SelectBuyItem sItem;

    sItem.m_iPackageSeq = _Item.m_iPackageSeq;
    sItem.m_iDisplaySeq = _Item.m_iDisplaySeq;
    sItem.m_iPriceSeq   = _Item.m_iPriceSeq;
    sItem.m_wItemCode   = _Item.m_wItemCode;
    sItem.m_iCashType   = _Item.m_iCashType;

    wcsncpy(sItem.m_szItemName, _Item.m_szItemName, MAX_TEXT_LENGTH);
    wcsncpy(sItem.m_szItemPrice, _Item.m_szItemPrice, MAX_TEXT_LENGTH);
    wcsncpy(sItem.m_szItemPeriod, _Item.m_szItemPeriod, MAX_TEXT_LENGTH);
    wcsncpy(sItem.m_szAttribute, _Item.m_szAttribute, MAX_TEXT_LENGTH);

    CRadioButton::m_nIterIndex++;
    sItem.m_RadioBtn.SetRadioBtnIsEnable(CRadioButton::m_nIterIndex);

    m_TextList.push_front(sItem);

    RemoveText();
    SLSetSelectLine(0);

    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        Scrolling(-10000);
    }
}
void CUIPackCheckBuyingListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;

    m_iNumRenderLine = iLine;
}
void CUIPackCheckBuyingListBox::RenderInterface()
{
    EnableAlphaTest();
    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();

    if (GetLineNum() <= m_iNumRenderLine)
        return;

    g_pGuardWindow->RenderScrollBarFrame(m_iPos_x + m_iWidth - 8, m_fScrollBarRange_top,
                                         m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    g_pGuardWindow->RenderScrollBar(m_iPos_x + m_iWidth - 12, m_fScrollBarPos_y,
                                    (GetState() == UISTATE_SCROLL && MouseLButtonPush));
    DisableAlphaBlend();
}
BOOL CUIPackCheckBuyingListBox::RenderDataLine(int nLine)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + nLine + 1)
    {
        ::glColor4f(0.07f, 0.31f, 0.31f, 0.5f);
        RenderColor(m_iPos_x + 3, GetRenderLinePos_y(nLine) + 1, m_iWidth - m_fScrollBarWidth + 1, TEXT_HEIGHTSIZE - 6);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
    }

    g_pRenderText->SetTextColor(255, 230, 210, 255);
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 3;
    int iPos_y = GetRenderLinePos_y(nLine);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};

    if (m_TextListIter->m_szItemName != nullptr)
    {
        if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + nLine + 1)
            m_TextListIter->m_RadioBtn.UpdateActionCheck(true);
        else
            m_TextListIter->m_RadioBtn.UpdateActionCheck(false);

        m_TextListIter->m_RadioBtn.SetRadioBtnRect(iPos_x + 1, iPos_y + TEXT_HEIGHTSIZE * 0.2f);
        m_TextListIter->m_RadioBtn.RadiobuttonBoxRender();

        g_pRenderText->SetFont(g_hFontBold);
        mu_swprintf(Text, L"%ls", m_TextListIter->m_szItemName);
        g_pRenderText->RenderText(iPos_x + 20, iPos_y + 5, Text);

        g_pRenderText->SetFont(g_hFont);
        mu_swprintf(Text, L"%ls", m_TextListIter->m_szAttribute);
        g_pRenderText->RenderText(iPos_x + 20, iPos_y + 17, Text);
    }
    DisableAlphaBlend();

    return TRUE;
}
BOOL CUIPackCheckBuyingListBox::DoLineMouseAction(int nLine)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(nLine) - 3, m_iWidth - m_fScrollBarWidth + 1, TEXT_HEIGHTSIZE))
    {
        if (MouseLButtonPush)
        {
            MouseLButtonPush = false;

            int nSelLine = m_iCurrentRenderEndLine + nLine + 1;

            if (SLGetSelectLineNum() == nSelLine)
                return TRUE;

            SLSetSelectLine(nSelLine);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse

            m_TextListIter = SLGetSelectLine();
        }
    }
    return TRUE;
}
int CUIPackCheckBuyingListBox::GetRenderLinePos_y(int nLine)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * TEXT_HEIGHTSIZE - nLine * TEXT_HEIGHTSIZE +
                TEXT_HEIGHTSIZE * 0.1f);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * TEXT_HEIGHTSIZE - nLine * TEXT_HEIGHTSIZE +
                TEXT_HEIGHTSIZE * 0.1f);
}

BOOL CUIPackCheckBuyingListBox::IsChangeLine()
{
    if (m_iCurrentLine != SLGetSelectLineNum())
    {
        m_iCurrentLine = SLGetSelectLineNum();
        return TRUE;
    }

    return FALSE;
}

CRadioButton::CRadioButton()
{
    m_byMouseState      = LBTN_DEFAULT;
    m_bCheckState       = false;
    m_rtCheckBtn.top    = 0;
    m_rtCheckBtn.bottom = BTN_HEIGHT;
    m_rtCheckBtn.left   = 0;
    m_rtCheckBtn.right  = BTN_WIDTH;
    m_nRadioBtnEnable   = 0;
}
CRadioButton::~CRadioButton()
{
    // n/a
}
void CRadioButton::SetCheckState(bool _Value)
{
    m_bCheckState = _Value;
}
void CRadioButton::SetRadioBtnIsEnable(int _Value)
{
    m_nRadioBtnEnable = _Value;
}
bool CRadioButton::UpdateMouseAction()
{
    bool _Temp = IsRadioBtn(m_rtCheckBtn);

    if (SEASON3B::IsPress(VK_LBUTTON) && _Temp)
    {
        m_byMouseState = LBTN_DOWN;
        return true;
    }
    else if (SEASON3B::IsRelease(VK_LBUTTON) && _Temp)
    {
        m_bCheckState ^= 1;
        m_byMouseState = LBTN_UP;
        m_nIterIndex   = m_nRadioBtnEnable;
        return true;
    }
    else if (SEASON3B::IsRepeat(VK_LBUTTON) && _Temp)
    {
        m_byMouseState = LBTN_DOWN;
        return true;
    }

    if (m_byMouseState == LBTN_DOWN && !_Temp)
    {
        m_byMouseState = LBTN_UP;
        return false;
    }
    return false;
}

bool CRadioButton::UpdateActionCheck(int _nState)
{
    m_bCheckState = _nState;

    if (m_bCheckState)
        m_byMouseState = LBTN_UP;
    else
        m_byMouseState = LBTN_DEFAULT;

    return true;
}

void CRadioButton::SetRadioBtnRect(float _x, float _y, float _width, float _height)
{
    m_rtCheckBtn.top    = _y;
    m_rtCheckBtn.bottom = _y + _height;
    m_rtCheckBtn.left   = _x;
    m_rtCheckBtn.right  = _x + _width;
}
bool CRadioButton::IsRadioBtn(RECT _rt)
{
    if (MouseX >= _rt.left && MouseX < _rt.right && MouseY < _rt.bottom && MouseY >= _rt.top)
        return true;
    else
        return false;
    return false;
}
void CRadioButton::RadiobuttonBoxRender()
{
    switch (m_byMouseState)
    {
        case LBTN_DEFAULT:
            RenderImage(IMAGE_CHECKBTN, m_rtCheckBtn.left, m_rtCheckBtn.top, BTN_WIDTH, BTN_HEIGHT, 0, 0);
            break;
        case LBTN_UP:
            m_bCheckState
                ? RenderImage(IMAGE_CHECKBTN, m_rtCheckBtn.left, m_rtCheckBtn.top, BTN_WIDTH, BTN_HEIGHT, 0,
                              BTN_HEIGHT + BTN_SPACE)
                : RenderImage(IMAGE_CHECKBTN, m_rtCheckBtn.left, m_rtCheckBtn.top, BTN_WIDTH, BTN_HEIGHT, 0, 0);
            break;
        case LBTN_DOWN:
            RenderImage(IMAGE_CHECKBTN, m_rtCheckBtn.left, m_rtCheckBtn.top, BTN_WIDTH, BTN_HEIGHT, 0,
                        (BTN_HEIGHT + BTN_SPACE) * 2.0f);
            break;
    }
}
void CRadioButton::RenderImage(GLuint uiImageType, float x, float y, float width, float height, float su, float sv)
{
    BITMAP_t* pImage = &Bitmaps[uiImageType];

    float u, v, uw, vh;
    u  = ((su + 0.1f) / (float)pImage->Width);
    v  = ((sv + 0.1f) / (float)pImage->Height);
    uw = (width - 0.1f) / (float)pImage->Width - (0.1f / (float)pImage->Width);
    vh = (height - 0.1f) / (float)pImage->Height - (0.1f / (float)pImage->Height);

    RenderBitmap(uiImageType, x, y, width, height, u, v, uw, vh);
}
int CRadioButton::m_nIterIndex = 0;
#endif  //PBG_ADD_INGAMESHOP_UI_ITEMSHOP

CUIExtraItemListBox::CUIExtraItemListBox()
{
    m_iMaxLineCount         = 12;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 5;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine = TRUE;
}

void CUIExtraItemListBox::AddText(const wchar_t* pszPattern)
{
    if (pszPattern == nullptr || pszPattern[0] == '\0')
        return;

    static FILTERLIST_TEXT text;
    wcsncpy_s(text.m_szPattern, _countof(text.m_szPattern), pszPattern, _TRUNCATE);
    text.m_bIsSelected = FALSE;
    m_TextList.push_front(text);

    RemoveText();
    SLSetSelectLine(0);
    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        Scrolling(-10000);
    }
}

void CUIExtraItemListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIExtraItemListBox::RenderInterface()
{
    return;
}

int CUIExtraItemListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIExtraItemListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }

    EnableTexture2D();
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 8;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szPattern);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIExtraItemListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;
            MouseLButtonPush              = false;
        }
    }
    return TRUE;
}

void CUIExtraItemListBox::DeleteText(const wchar_t* pszPattern)
{
    if (pszPattern == nullptr || wcslen(pszPattern) == 0)
        return;
    auto it = m_TextList.begin();
    for (; it != m_TextList.end(); ++it)
    {
        if (wcsncmp(it->m_szPattern, pszPattern, MAX_ITEM_NAME) == 0)
            break;
    }
    if (it == m_TextList.end())
        return;

    if (m_TextList.size() == 1)
    {
        m_TextList.erase(it);
        m_iCurrentRenderEndLine = 0;
        SLSetSelectLine(0);
        m_TextListIter = m_TextList.end();
        return;
    }

    if (SLGetSelectLineNum() != 1)
        SLSelectNextLine();
    m_TextList.erase(it);
    if (m_iCurrentRenderEndLine > 0 && m_iCurrentRenderEndLine > GetLineNum() - m_iNumRenderLine)
    {
        m_iCurrentRenderEndLine = std::max(0, GetLineNum() - m_iNumRenderLine);
    }
    m_TextListIter = m_TextList.begin();
}

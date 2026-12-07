// Purpose: Text List Scrolling behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"

extern DWORD g_dwTopWindow;
extern DWORD g_dwKeyFocusUIID;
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

template <class T> CUITextListBox<T>::CUITextListBox()
{
    m_iCoordType        = COORDINATE_TYPE_LEFT_DOWN;
    m_iScrollType       = UILISTBOX_SCROLL_DOWNUP;
    m_bUseMultiline     = FALSE;
    m_bUseSelectLine    = FALSE;
    m_bPressCursorKey   = 0;
    m_bNewTypeScrollBar = TRUE;
    SLSetSelectLine(0);
    m_bUseNewUIScrollBar = FALSE;
}

template <class T> CUITextListBox<T>::~CUITextListBox()
{
    Clear();
}

template <class T> void CUITextListBox<T>::Clear()
{
    m_TextList.clear();
    ResetCheckedLine();
    SLSetSelectLine(0);
    m_iCurrentRenderEndLine = 0;
}

template <class T> void CUITextListBox<T>::ResetCheckedLine(BOOL bFlag)
{
    typename std::deque<T>::iterator EndIter = m_TextList.end();
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != EndIter; ++m_TextListIter)
    {
        m_TextListIter->m_bIsSelected = bFlag;
    }
}

template <class T> BOOL CUITextListBox<T>::HaveCheckedLine()
{
    typename std::deque<T>::iterator EndIter = m_TextList.end();
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != EndIter; ++m_TextListIter)
    {
        if (m_TextListIter->m_bIsSelected == TRUE)
            return TRUE;
    }
    return FALSE;
}

template <class T> int CUITextListBox<T>::GetCheckedLines(std::deque<T*>* pSelectLineList)
{
    int                              iSelectLineNum = 0;
    typename std::deque<T>::iterator EndIter        = m_TextList.end();
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != EndIter; ++m_TextListIter)
    {
        if (m_TextListIter->m_bIsSelected == TRUE)
        {
            ++iSelectLineNum;
            pSelectLineList->push_back(&(*m_TextListIter));
        }
    }
    return iSelectLineNum;
}

template <class T> void CUITextListBox<T>::SLSetSelectLine(int iLineNum)
{
    m_iSelectLineNum = iLineNum;
    if (m_iSelectLineNum > GetLineNum())
        m_iSelectLineNum = GetLineNum();
}

template <class T> void CUITextListBox<T>::SLSelectPrevLine(int iLineNum)
{
    if (m_TextList.empty())
    {
        m_iSelectLineNum = 0;
        return;
    }
    else if (m_iSelectLineNum == 0)
        return;

    m_iSelectLineNum += iLineNum;
    if (m_iSelectLineNum > GetLineNum())
        m_iSelectLineNum = GetLineNum();
}

template <class T> void CUITextListBox<T>::SLSelectNextLine(int iLineNum)
{
    if (m_TextList.empty())
    {
        m_iSelectLineNum = 0;
        return;
    }
    else if (m_iSelectLineNum == 0)
        return;

    m_iSelectLineNum -= iLineNum;
    if (m_iSelectLineNum < 1)
        m_iSelectLineNum = 1;
}

template <class T> typename std::deque<T>::iterator CUITextListBox<T>::SLGetSelectLine()
{
    if (m_TextList.empty())
    {
        m_iSelectLineNum = 0;
        return m_TextList.end();
    }
    else if (m_iSelectLineNum == 0)
        return m_TextList.end();

    int iLineCount = 1;
    for (typename std::deque<T>::iterator resultIter = m_TextList.begin(); resultIter != m_TextList.end();
         ++resultIter, ++iLineCount)
    {
        if (iLineCount == m_iSelectLineNum)
            return resultIter;
    }
    assert(!"SLGetSelectLine");
    return m_TextList.end();
}

template <class T> void CUITextListBox<T>::RemoveText()
{
    int iSize = m_TextList.size();
    if (iSize >= m_iMaxLineCount)
    {
        for (int i = 0; i < iSize - m_iMaxLineCount; ++i)
        {
            m_TextList.pop_back();
        }
        SLSetSelectLine(0);
    }
}

template <class T> void CUITextListBox<T>::MoveRenderLine()
{
    auto& activeList = (m_bUseMultiline == TRUE) ? m_RenderTextList : m_TextList;
    m_TextListIter   = activeList.begin();
    for (int i = 0; i < m_iCurrentRenderEndLine && m_TextListIter != activeList.end(); ++i, ++m_TextListIter)
        ;
}

template <class T> BOOL CUITextListBox<T>::CheckMouseInBox()
{
    return ::CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight, COORDINATE_TYPE_LEFT_DOWN);
}

template <class T> void CUITextListBox<T>::Render()
{
    RenderInterface();

    MoveRenderLine();

    glColor3f(1.f, 1.f, 1.f);

    g_pRenderText->SetFont(g_hFont);

    auto& activeList = (m_bUseMultiline == TRUE) ? m_RenderTextList : m_TextList;
    for (int i = 0; i < m_iNumRenderLine; ++i)
    {
        if (m_TextListIter == activeList.end())
            break;
        BOOL bResult = RenderDataLine(i);
        if (bResult < 0)
        {
            i -= bResult;
        }
        else if (bResult == FALSE)
        {
            --i;
        }
        if (m_TextListIter == activeList.end())
            break;
        ++m_TextListIter;
    }
    RenderCoveredInterface();
}

template <class T> void CUITextListBox<T>::ComputeScrollBar()
{
    if (m_bUseNewUIScrollBar == TRUE)
    {
        m_fScrollBarRange_top    = m_iPos_y - m_iHeight;
        m_fScrollBarRange_bottom = m_iPos_y;
        m_fScrollBarHeight       = 20;

        float fPosRate = 0;
        if (GetLineNum() - GetBoxSize() <= 0)
            fPosRate = 1;
        else
            fPosRate = (GetLineNum() > 0 ? (float)m_iCurrentRenderEndLine / (GetLineNum() - GetBoxSize()) : 1);
        m_fScrollBarPos_y = m_fScrollBarRange_bottom - m_fScrollBarHeight * 1.5f -
                            (m_fScrollBarRange_bottom - m_fScrollBarRange_top - m_fScrollBarHeight * 1.5f) * fPosRate;
    }
    else
    {
        if (m_bNewTypeScrollBar == TRUE)
        {
            m_fScrollBarRange_top    = m_iPos_y - m_iHeight + 12;
            m_fScrollBarRange_bottom = m_iPos_y - 12;
        }
        else
        {
            m_fScrollBarRange_top    = m_iPos_y - m_iHeight + 21;
            m_fScrollBarRange_bottom = m_iPos_y - 17;
        }

        float fLineRate    = (GetLineNum() > 0 ? (float)m_iNumRenderLine / (float)GetLineNum() : 1);
        m_fScrollBarHeight = (m_fScrollBarRange_bottom - m_fScrollBarRange_top) * (fLineRate < 1 ? fLineRate : 1);
        if (m_fScrollBarHeight < 2)
            m_fScrollBarHeight = 2;
        float fPosRate = (GetLineNum() > 0 ? (float)m_iCurrentRenderEndLine / (float)GetLineNum() : 0);
        m_fScrollBarPos_y =
            m_fScrollBarRange_bottom -
            ((m_fScrollBarRange_bottom - m_fScrollBarRange_top - (m_fScrollBarHeight > 2 ? 0 : m_fScrollBarHeight)) *
             fPosRate) -
            m_fScrollBarHeight;
    }
}

template <class T> void CUITextListBox<T>::Scrolling(int iValue)
{
    if (m_bUseMultiline == TRUE)
    {
        if (m_RenderTextList.size() < (size_t)m_iNumRenderLine)
            return;
    }
    else if (m_TextList.size() < (size_t)m_iNumRenderLine)
        return;

    m_iCurrentRenderEndLine += -1 * iValue;
    if (m_iCurrentRenderEndLine < 0)
        m_iCurrentRenderEndLine = 0;
    else if (m_iCurrentRenderEndLine > GetLineNum() - m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;
}

template <class T> void CUITextListBox<T>::Resize(int iValue)
{
    m_iNumRenderLine += iValue * 3;
    if (m_iNumRenderLine < 3)
        m_iNumRenderLine = 3;
}

template <class T> BOOL CUITextListBox<T>::HandleMessage()
{
    switch (m_WorkMessage.m_iMessage)
    {
        case UI_MESSAGE_P_RESIZE: {
            CalcLineNum();
            if (m_dwParentUIID != 0)
            {
                int iOldNumRenderLine = m_iNumRenderLine;
                SetNumRenderLine(float(m_iHeight) / 13.0f - 0.5f);

                if (m_iScrollType == UILISTBOX_SCROLL_UPDOWN && (int)m_RenderTextList.size() >= m_iNumRenderLine)
                {
                    m_iCurrentRenderEndLine += (iOldNumRenderLine - m_iNumRenderLine);
                }
                Scrolling(0);
            }
        }
        break;
        case UI_MESSAGE_LISTSCRLTOP:
            Scrolling(-1000);
            if (m_bUseSelectLine == TRUE && m_TextList.empty() == FALSE)
            {
                SLSetSelectLine(1000);
            }
            break;
        case UI_MESSAGE_LISTSELUP:
        case UI_MESSAGE_LISTSELDOWN:
            if (m_bUseSelectLine == TRUE && m_TextList.size() >= 1)
            {
                if (m_WorkMessage.m_iMessage == UI_MESSAGE_LISTSELUP)
                {
                    SLSelectPrevLine();
                }
                else if (m_WorkMessage.m_iMessage == UI_MESSAGE_LISTSELDOWN)
                {
                    SLSelectNextLine();
                }

                if ((int)m_TextList.size() <= m_iNumRenderLine)
                    break;

                int iLine   = SLGetSelectLineNum() - 1;
                int iTarget = 0;
                if (iLine >= m_iCurrentRenderEndLine + m_iNumRenderLine)
                {
                    iTarget = iLine - m_iNumRenderLine + 1;
                }
                else if (iLine < m_iCurrentRenderEndLine)
                {
                    iTarget = iLine;
                }
                else
                    break;
                Scrolling(m_iCurrentRenderEndLine - iTarget);
            }
            break;
        default:
            break;
    }

    return FALSE;
}

template <class T> BOOL CUITextListBox<T>::DoMouseAction()
{
    return DoListMouseAction(false);
}

template <class T> void CUITextListBox<T>::PollSelectionKeys()
{
    if (m_bUseSelectLine == TRUE && g_dwKeyFocusUIID == GetUIID())
    {
        BOOL bKeyPress = FALSE;

        if (Core::Input::IsKeyDown(VK_LEFT))
        {
        }
        if (Core::Input::IsKeyDown(VK_RIGHT))
        {
        }
        if (Core::Input::IsKeyDown(VK_UP))
        {
            bKeyPress = TRUE;
            if (m_bPressCursorKey == 0)
            {
                SendUIMessage(UI_MESSAGE_LISTSELUP, 0, 0);
                m_bPressCursorKey = 1;
            }
            else if (m_bPressCursorKey > 5)
                SendUIMessage(UI_MESSAGE_LISTSELUP, 0, 0);
            else
                ++m_bPressCursorKey;
        }
        if (Core::Input::IsKeyDown(VK_DOWN))
        {
            bKeyPress = TRUE;
            if (m_bPressCursorKey == 0)
            {
                SendUIMessage(UI_MESSAGE_LISTSELDOWN, 0, 0);
                m_bPressCursorKey = 1;
            }
            else if (m_bPressCursorKey > 5)
                SendUIMessage(UI_MESSAGE_LISTSELDOWN, 0, 0);
            else
                ++m_bPressCursorKey;
        }
        if (bKeyPress == FALSE)
        {
            m_bPressCursorKey = 0;
        }
    }
}

template <class T> void CUITextListBox<T>::RepeatScroll(int lines, BOOL& counter, bool clickSound)
{
    const bool advances = GetParentUIID() == 0 || g_pWindowMgr->IsRenderFrame();
    if (!clickSound && !advances)
        return;
    if (counter == 0)
    {
        Scrolling(lines);
        if (clickSound)
            PlayBuffer(SOUND_CLICK01);
        counter = TRUE;
        return;
    }
    if (counter > 15)
        Scrolling(lines);
    else if (advances)
        ++counter;
}

template <class T> void CUITextListBox<T>::CheckListScrollTrack(float x)
{
    if (GetLineNum() < m_iNumRenderLine)
        return;
    if (::CheckMouseIn(x, m_fScrollBarPos_y, m_fScrollBarWidth, m_fScrollBarHeight))
    {
        if (GetState() == UISTATE_NORMAL && g_dwActiveUIID == 0)
        {
            g_dwActiveUIID = GetUIID();
            SetState(UISTATE_SCROLL);
            m_fScrollBarClickPos_y = MouseY - m_fScrollBarPos_y;
        }
        return;
    }
    if (::CheckMouseIn(x, m_fScrollBarRange_top, m_fScrollBarWidth, m_fScrollBarPos_y - m_fScrollBarRange_top))
        RepeatScroll(-m_iNumRenderLine, m_bScrollBarClick, false);
    const auto thumbBottom = m_fScrollBarPos_y + m_fScrollBarHeight;
    if (::CheckMouseIn(x, thumbBottom, m_fScrollBarWidth, m_fScrollBarRange_bottom - thumbBottom))
        RepeatScroll(m_iNumRenderLine, m_bScrollBarClick, false);
}

template <class T> void CUITextListBox<T>::CheckLegacyScrollButtons()
{
    const int offset = m_bNewTypeScrollBar ? 8 : 0;
    const int arrowX = m_iPos_x + m_iWidth - 21 + offset;
    const int upper = m_iPos_y - m_iHeight + (m_bNewTypeScrollBar ? 0 : 8);
    const int lower = m_iPos_y - (m_bNewTypeScrollBar ? 13 : 21);
    if (::CheckMouseIn(arrowX, upper, 13, 13))
        RepeatScroll(-1, m_bScrollBtnClick, true);
    if (::CheckMouseIn(arrowX, lower, 13, 13))
        RepeatScroll(1, m_bScrollBtnClick, true);
    CheckListScrollTrack(arrowX + 2);
}

template <class T> void CUITextListBox<T>::HandlePressedList(bool externalScrollBar)
{
    g_dwKeyFocusUIID = GetUIID();
    DoSubMouseAction();
    if (externalScrollBar)
        return;
    if (m_bUseNewUIScrollBar)
        CheckListScrollTrack(m_iPos_x + m_iWidth - m_fScrollBarWidth);
    else
        CheckLegacyScrollButtons();
}

template <class T> void CUITextListBox<T>::UpdateListDrag()
{
    const auto state = GetState();
    if (state != UISTATE_SCROLL && state != UISTATE_RESIZE)
        return;
    if (!MouseLButtonPush)
    {
        SetState(UISTATE_NORMAL);
        if (g_dwActiveUIID == GetUIID())
            g_dwActiveUIID = 0;
        return;
    }
    MouseOnWindow = true;
    if (state == UISTATE_RESIZE)
    {
        m_iNumRenderLine = std::clamp((m_iPos_y - MouseY + 5) / 40 * 3, 3, 30);
        if (GetLineNum() >= m_iNumRenderLine && GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
            m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;
        return;
    }
    if (m_bUseNewUIScrollBar == TRUE)
    {
        m_fScrollBarPos_y = (float)MouseY - m_fScrollBarClickPos_y;
        if (m_fScrollBarPos_y < m_fScrollBarRange_top)
        {
            m_fScrollBarPos_y = m_fScrollBarRange_top;
        }
        else if (m_fScrollBarPos_y > m_fScrollBarRange_bottom - m_fScrollBarHeight * 1.5f)
        {
            m_fScrollBarPos_y = m_fScrollBarRange_bottom - m_fScrollBarHeight * 1.5f;
        }

        if (m_fScrollBarPos_y < m_fScrollBarRange_top)
        {
            m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;
        }
        else if (m_fScrollBarPos_y > m_fScrollBarRange_bottom - m_fScrollBarHeight)
        {
            m_iCurrentRenderEndLine = 0;
        }
        else
        {
            float fRate = (m_fScrollBarRange_bottom - m_fScrollBarPos_y - m_fScrollBarHeight * 1.5f) /
                          (m_fScrollBarRange_bottom - m_fScrollBarRange_top - m_fScrollBarHeight * 1.5f);
            m_iCurrentRenderEndLine = fRate * (float)(GetLineNum() - GetBoxSize()) + 0.5f;
        }
    }
    else
    {
        m_fScrollBarPos_y = (float)MouseY - m_fScrollBarClickPos_y;
        if (m_fScrollBarPos_y < m_fScrollBarRange_top)
            m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;
        else if (m_fScrollBarPos_y > m_fScrollBarRange_bottom - m_fScrollBarHeight)
            m_iCurrentRenderEndLine = 0;
        else
            m_iCurrentRenderEndLine =
                (m_fScrollBarRange_bottom - m_fScrollBarPos_y - m_fScrollBarHeight + 0.5f) /
                (m_fScrollBarRange_bottom - m_fScrollBarRange_top - (m_fScrollBarHeight > 2 ? 0 : 1.0f)) *
                (float)GetLineNum();
    }
}

template <class T> void CUITextListBox<T>::DispatchListRows()
{
    MoveRenderLine();
    if (g_dwTopWindow == 0)
    {
        auto& activeList = (m_bUseMultiline == TRUE) ? m_RenderTextList : m_TextList;
        for (int i = 0; i < m_iNumRenderLine; ++i)
        {
            if (m_TextListIter == activeList.end())
                break;
            BOOL bResult = DoLineMouseAction(i);
            if (bResult < 0)
            {
                i -= bResult;
            }
            else if (bResult == FALSE)
            {
                --i;
            }
            if (m_TextListIter == activeList.end())
                break;
            ++m_TextListIter;
        }
    }
}
template <class T> BOOL CUITextListBox<T>::DoListMouseAction(bool externalScrollBar)
{
    PollSelectionKeys();
    const BOOL inside = CheckMouseInBox();
    if (inside)
    {
        if (MouseWheel)
        {
            Scrolling(-3 * MouseWheel);
            MouseWheel = 0;
        }
        if (MouseLButtonPush && GetState() == UISTATE_NORMAL)
            HandlePressedList(externalScrollBar);
        else
        {
            m_bScrollBtnClick = FALSE;
            m_bScrollBarClick = FALSE;
        }
        MouseOnWindow = true;
    }
    UpdateListDrag();
    DispatchListRows();
    return inside;
}

template class CUITextListBox<GUILDLIST_TEXT>;
template class CUITextListBox<WHISPER_TEXT>;
template class CUITextListBox<LETTER_TEXT>;
template class CUITextListBox<WINDOWLIST_TEXT>;
template class CUITextListBox<LETTERLIST_TEXT>;
template class CUITextListBox<SOCKETLIST_TEXT>;
template class CUITextListBox<GUILDLOG_TEXT>;
template class CUITextListBox<UNIONGUILD_TEXT>;
template class CUITextListBox<FILTERLIST_TEXT>;
template class CUITextListBox<UNMIX_TEXT>;
template class CUITextListBox<BCDECLAREGUILD_TEXT>;
template class CUITextListBox<BCGUILD_TEXT>;
template class CUITextListBox<MOVECOMMAND_TEXT>;
template class CUITextListBox<SCurQuestItem>;
template class CUITextListBox<SQuestContents>;
template class CUITextListBox<IGS_StorageItem>;
template class CUITextListBox<IGS_BuyList>;
template class CUITextListBox<IGS_SelectBuyItem>;

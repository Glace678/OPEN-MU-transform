// Purpose: Mail And Window Lists behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"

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

CUIWindowListBox::CUIWindowListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 6;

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

void CUIWindowListBox::AddText(DWORD dwUIID, const wchar_t* pszTitle, int iStatus)
{
    static WINDOWLIST_TEXT text;
    text.m_bIsSelected = FALSE;
    text.m_dwUIID      = dwUIID;
    memset(text.m_szTitle, 0, sizeof(text.m_szTitle));
    wcsncpy(text.m_szTitle, pszTitle, 64);
    text.m_iStatus = iStatus;

    m_TextList.push_front(text);
    SLSetSelectLine(0);

    if (m_iCurrentRenderEndLine != 0)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(1);
        m_iCurrentRenderEndLine = 0;
    }
}

void CUIWindowListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIWindowListBox::RenderInterface()
{
    ComputeScrollBar();

    //if (GetLineNum() >= m_iNumRenderLine)
    {
        if (MouseLButtonPush &&
            ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - m_iHeight - 1, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);

        SetLineColor(2);
        RenderColor((float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 1, m_fScrollBarRange_top, (float)1,
                    (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        RenderColor((float)m_iPos_x + m_iWidth, m_fScrollBarRange_top, (float)1,
                    (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        EndRenderColor();

        if (GetLineNum() >= m_iNumRenderLine)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y, m_fScrollBarWidth - 2, m_fScrollBarHeight, 0.0f, 1.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y, m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y + m_fScrollBarHeight - 1, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
        }
        else
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top, m_fScrollBarWidth - 2, m_fScrollBarRange_bottom - m_fScrollBarRange_top,
                         0.0f, 1.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top, m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f,
                         1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top + m_fScrollBarHeight - 1, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
        }
    }
}

int CUIWindowListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIWindowListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        if (g_dwKeyFocusUIID == GetUIID())
            glColor4f(1.0f, 1.0f, 1.0f, 0.7f);
        else
            glColor4f(1.0f, 1.0f, 1.0f, 0.3f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }

    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 8;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szTitle);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIWindowListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            g_pWindowMgr->SendUIMessageToWindow(GetParentUIID(), UI_MESSAGE_LISTDBLCLICK, GetUIID(), 0);
            MouseLButtonPush = false;
        }
    }
    return TRUE;
}

void CUIWindowListBox::DeleteText(DWORD dwUIID)
{
    BOOL bFind = FALSE;
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != m_TextList.end(); ++m_TextListIter)
    {
        if (m_TextListIter->m_dwUIID == dwUIID)
        {
            bFind = TRUE;
            break;
        }
    }
    if (bFind == FALSE)
        return;

    if (m_TextList.size() == 1)
    {
        m_TextList.erase(m_TextListIter);
        SLSetSelectLine(0);
        return;
    }
    if (SLGetSelectLineNum() != 1)
        SLSelectNextLine();
    m_TextList.erase(m_TextListIter);
}

void RenderCheckBox(int iPos_x, int iPos_y, BOOL bFlag)
{
    DisableAlphaBlend();
    SetLineColor(0);
    RenderColor(iPos_x, iPos_y, 9, 1);
    RenderColor(iPos_x, iPos_y + 8, 9, 1);
    RenderColor(iPos_x, iPos_y, 1, 9);
    RenderColor(iPos_x + 8, iPos_y, 1, 9);
    EndRenderColor();
    EnableAlphaTest();
    if (bFlag == TRUE)
        RenderBitmap(BITMAP_INTERFACE_EX + 13, iPos_x + 2, iPos_y + 2, 5.0f, 5.0f, 0.f, 0.f, 5.f / 8.f, 5.f / 8.f);
}

CUILetterListBox::CUILetterListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 6;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine = TRUE;

    m_iColumnWidth[0] = m_iColumnWidth[1] = m_iColumnWidth[2] = m_iColumnWidth[3] = 0;
    SIZE TextSize;

    SetColumnWidth(0, 15 + 10);
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::Sender, wcslen(I18N::Game::Sender), &TextSize);
    SetColumnWidth(1, TextSize.cx / g_fScreenRate_x + 8);
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::DateRcvd, wcslen(I18N::Game::DateRcvd), &TextSize);
    SetColumnWidth(2, TextSize.cx / g_fScreenRate_x + 8);
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::Title1030, wcslen(I18N::Game::Title1030), &TextSize);
    SetColumnWidth(3, TextSize.cx / g_fScreenRate_x + 8);

    m_bForceEditList = FALSE;
}

DWORD g_dwLastLetterID = 0;

void CUILetterListBox::AddText(const wchar_t* pszID, const wchar_t* pszText, const wchar_t* pszDate,
                               const wchar_t* pszTime, BOOL bIsRead)
{
    static LETTERLIST_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy(text.m_szID, pszID, MAX_USERNAME_SIZE + 1);
    wcsncpy(text.m_szText, pszText, MAX_TEXT_LENGTH + 1);
    wcsncpy(text.m_szDate, pszDate, 16);
    wcsncpy(text.m_szTime, pszTime, 16);
    text.m_bIsRead    = bIsRead;
    text.m_dwLetterID = ++g_dwLastLetterID;

    m_TextList.push_front(text);
    SLSetSelectLine(0);

    if (m_iCurrentRenderEndLine != 0)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(1);
        m_iCurrentRenderEndLine = 0;
    }
    m_bForceEditList = FALSE;
}

void CUILetterListBox::DeleteText(DWORD dwLetterID)
{
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != m_TextList.end(); ++m_TextListIter)
    {
        if (m_TextListIter->m_dwLetterID == dwLetterID)
            break;
    }

    if (m_TextListIter == m_TextList.end())
        return;

    if (m_bForceEditList == TRUE || m_TextList.size() == 1)
    {
        m_TextList.erase(m_TextListIter);
        SLSetSelectLine(0);
        return;
    }
    if (SLGetSelectLineNum() != 1)
        SLSelectNextLine();
    m_TextList.erase(m_TextListIter);
}

void CUILetterListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUILetterListBox::RenderInterface()
{
    ComputeScrollBar();

    //if (GetLineNum() >= m_iNumRenderLine)
    {
        if (MouseLButtonPush &&
            ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - m_iHeight - 1, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);

        SetLineColor(2);
        RenderColor((float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 1, m_fScrollBarRange_top, (float)1,
                    (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        RenderColor((float)m_iPos_x + m_iWidth, m_fScrollBarRange_top, (float)1,
                    (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        EndRenderColor();

        if (GetLineNum() >= m_iNumRenderLine)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y, m_fScrollBarWidth - 2, m_fScrollBarHeight, 0.0f, 1.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y, m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y + m_fScrollBarHeight - 1, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
        }
        else
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top, m_fScrollBarWidth - 2, m_fScrollBarRange_bottom - m_fScrollBarRange_top,
                         0.0f, 1.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top, m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f,
                         1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top + m_fScrollBarHeight - 1, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
        }
    }
}

int CUILetterListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUILetterListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        if (g_dwKeyFocusUIID == GetUIID())
            glColor4f(1.0f, 1.0f, 1.0f, 0.7f);
        else
            glColor4f(1.0f, 1.0f, 1.0f, 0.3f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }

    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    RenderCheckBox(iPos_x + 1, iPos_y - 1, m_TextListIter->m_bIsSelected);
    if (m_TextListIter->m_bIsRead == TRUE)
        RenderBitmap(BITMAP_INTERFACE_EX + 14, iPos_x + 1 + 10, iPos_y - 2, 13.0f, 10.0f, 0.f, 9.f / 32.f, 13.f / 16.f,
                     10.f / 32.f);
    else
        RenderBitmap(BITMAP_INTERFACE_EX + 14, iPos_x + 1 + 10, iPos_y - 1, 13.0f, 9.0f, 0.f, 0.f, 13.f / 16.f,
                     9.f / 32.f);

    wcsncpy(Text, m_TextListIter->m_szID, MAX_TEXT_LENGTH);
    g_pRenderText->RenderText(iPos_x + 4 + GetColumnPos_x(1), iPos_y, Text, GetColumnWidth(1) - 4, 0,
                              RT3_SORT_LEFT_CLIP);
    wcsncpy(Text, m_TextListIter->m_szDate, MAX_TEXT_LENGTH);
    g_pRenderText->RenderText(iPos_x + GetColumnPos_x(2), iPos_y, Text, GetColumnWidth(2), 0, RT3_SORT_CENTER);
    int iMaxWidth = m_iWidth - m_fScrollBarWidth - GetColumnPos_x(3) - 4;
    g_pRenderText->RenderText(iPos_x + 4 + GetColumnPos_x(3), iPos_y, m_TextListIter->m_szText, iMaxWidth, 0,
                              RT3_SORT_LEFT_CLIP);
    DisableAlphaBlend();

    return TRUE;
}

BOOL CUILetterListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, 12, 13))
            {
                m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;
                LETTERLIST_TEXT* lt           = g_pLetterList->GetLetter(m_TextListIter->m_dwLetterID);
                lt->m_bIsSelected             = m_TextListIter->m_bIsSelected;
            }
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            MouseLButtonPush = false;
        }
        if (MouseLButtonDBClick && MouseX > m_iPos_x + 12)
        {
            g_pWindowMgr->SendUIMessageToWindow(GetParentUIID(), UI_MESSAGE_LISTDBLCLICK, GetUIID(), 0);
            MouseLButtonDBClick = false;
        }
    }
    return TRUE;
}

CUILetterTextListBox::CUILetterTextListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 6;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseMultiline = TRUE;
    m_iScrollType   = UILISTBOX_SCROLL_UPDOWN;
}

void CUILetterTextListBox::AddText(const wchar_t* pszText)
{
    if (pszText == nullptr || pszText[0] == '\0')
    {
        return;
    }

    static LETTER_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy(text.m_szText, pszText, MAX_LETTERTEXT_LENGTH + 1);
    m_TextList.push_front(text);
    SLSetSelectLine(0);
    CalcLineNum();
}

void CUILetterTextListBox::Render()
{
    RenderInterface();
    MoveRenderLine();

    glColor3f(1.f, 1.f, 1.f);
    g_pRenderText->SetFont(g_hFont);

    for (int i = 0; i < m_iNumRenderLine; ++i)
    {
        if (m_TextListIter == m_RenderTextList.end())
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
        ++m_TextListIter;
    }

    RenderCoveredInterface();
}

void CUILetterTextListBox::RenderInterface()
{
    ComputeScrollBar();

    {
        if (MouseLButtonPush &&
            ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - m_iHeight - 1, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);

        SetLineColor(2);
        RenderColor((float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 1, m_fScrollBarRange_top, (float)1,
                    (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        RenderColor((float)m_iPos_x + m_iWidth, m_fScrollBarRange_top, (float)1,
                    (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
        EndRenderColor();

        if (GetLineNum() >= m_iNumRenderLine)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y, m_fScrollBarWidth - 2, m_fScrollBarHeight, 0.0f, 1.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y, m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarPos_y + m_fScrollBarHeight - 1, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
        }
        else
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top, m_fScrollBarWidth - 2, m_fScrollBarRange_bottom - m_fScrollBarRange_top,
                         0.0f, 1.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top, m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f,
                         1.0f / 32.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 2,
                         m_fScrollBarRange_top + m_fScrollBarHeight - 1, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f,
                         11.0f / 16.0f, 1.0f / 32.0f);
        }
    }
}

void CUILetterTextListBox::CalcLineNum()
{
    if (m_dwParentUIID != 0)
    {
        CUIBaseWindow* pWindow = g_pWindowMgr->GetWindow(m_dwParentUIID);
        if (pWindow != nullptr)
        {
            switch (m_iResizeType)
            {
                case 0:
                    if (m_iRelativeWidth == 0 && m_iRelativeHeight == 0)
                        break;
                    else
                        SetSize(m_iRelativeWidth, m_iRelativeHeight);
                    break;
                case 1:
                    SetSize(pWindow->RWidth() + m_iRelativeWidth, m_iRelativeHeight);
                    break;
                case 2:
                    SetSize(m_iRelativeWidth, pWindow->RHeight() + m_iRelativeHeight);
                    break;
                case 3:
                    SetSize(pWindow->RWidth() + m_iRelativeWidth, pWindow->RHeight() + m_iRelativeHeight);
                    break;
                default:
                    break;
            }
        }
    }

    m_RenderTextList.clear();
    std::deque<LETTER_TEXT>::reverse_iterator iter;
    for (iter = m_TextList.rbegin(); iter != m_TextList.rend(); ++iter)
    {
        AddTextToRenderList(iter->m_szText);
    }
}

void CUILetterTextListBox::AddTextToRenderList(const wchar_t* pszText)
{
    if (pszText == nullptr)
        return;

    static LETTER_TEXT text;
    if (wcslen(pszText) >= 20)
    {
        static wchar_t Text1[80][MAX_TEXT_LENGTH + 1];
        int            iLine = CutText3(pszText, Text1[0], m_iWidth - 30, 80, MAX_TEXT_LENGTH + 1);

        for (int i = 0; i < iLine; ++i)
        {
            if (Text1[i][0] != '\0')
            {
                wcsncpy(text.m_szText, Text1[i], MAX_TEXT_LENGTH + 1);
                m_RenderTextList.push_front(text);
            }
        }
    }
    else
    {
        wcsncpy(text.m_szText, pszText, MAX_TEXT_LENGTH + 1);
        m_RenderTextList.push_front(text);
    }
}

int CUILetterTextListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUILetterTextListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();
    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    // Contents
    g_pRenderText->SetTextColor(230, 220, 200, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);

    mu_swprintf(Text, L"%ls", m_TextListIter->m_szText);
    int iPos_x = m_iPos_x + 10;
    int iPos_y = GetRenderLinePos_y(iLineNumber);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text);

    DisableAlphaBlend();

    return TRUE;
}

CUISocketListBox::CUISocketListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 6;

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

    SetPosition(275, 360);
    SetSize(160, 65);
}

void CUISocketListBox::AddText(int iSocketIndex, const wchar_t* pszText)
{
    static SOCKETLIST_TEXT text;
    text.m_bIsSelected  = FALSE;
    text.m_iSocketIndex = iSocketIndex;
    wcsncpy(text.m_szText, pszText, 64);

    m_TextList.push_front(text);
    SLSetSelectLine(0);

    if (m_iCurrentRenderEndLine != 0)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(1);
        m_iCurrentRenderEndLine = 0;
    }
}

void CUISocketListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUISocketListBox::RenderInterface()
{
    EnableAlphaTest();
    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y - m_iHeight - 1, m_iWidth + 1, m_iHeight + 2);
    EndRenderColor();

    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();

    g_pGuardWindow->RenderScrollBarFrame(m_iPos_x + m_iWidth - 8, m_fScrollBarRange_top,
                                         m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    g_pGuardWindow->RenderScrollBar(m_iPos_x + m_iWidth - 12, m_fScrollBarPos_y,
                                    (GetState() == UISTATE_SCROLL && MouseLButtonPush));
}

int CUISocketListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUISocketListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        if (g_dwKeyFocusUIID == GetUIID())
            glColor4f(1.0f, 1.0f, 1.0f, 0.7f);
        else
            glColor4f(1.0f, 1.0f, 1.0f, 0.3f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        EnableTexture2D();
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }

    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 8;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szText);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUISocketListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            g_pWindowMgr->SendUIMessageToWindow(GetParentUIID(), UI_MESSAGE_LISTDBLCLICK, GetUIID(), 0);
            MouseLButtonPush = false;
        }
    }
    return TRUE;
}

void CUISocketListBox::DeleteText(int iSocketIndex)
{
    BOOL bFind = FALSE;
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != m_TextList.end(); ++m_TextListIter)
    {
        if (m_TextListIter->m_iSocketIndex == iSocketIndex)
        {
            bFind = TRUE;
            break;
        }
    }
    if (bFind == FALSE)
        return;

    if (m_TextList.size() == 1)
    {
        m_TextList.erase(m_TextListIter);
        SLSetSelectLine(0);
        return;
    }
    if (SLGetSelectLineNum() != 1)
        SLSelectNextLine();
    m_TextList.erase(m_TextListIter);
}

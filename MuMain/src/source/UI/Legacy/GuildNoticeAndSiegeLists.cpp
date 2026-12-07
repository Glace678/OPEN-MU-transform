// Purpose: Guild Notice And Siege Lists behavior and layout.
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

CUIGuildNoticeListBox::CUIGuildNoticeListBox()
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

void CUIGuildNoticeListBox::AddText(const wchar_t* szContent)
{
    if (szContent == nullptr || szContent[0] == '\0')
        return;

    static GUILDLOG_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy_s(text.m_szContent, _countof(text.m_szContent), szContent, _TRUNCATE);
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

void CUIGuildNoticeListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIGuildNoticeListBox::RenderInterface()
{
    return;
    EnableAlphaTest();
    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y - m_iHeight - 1, m_iWidth + 1, m_iHeight + 2);
    EndRenderColor();
    ComputeScrollBar();

    //if (GetLineNum() >= m_iNumRenderLine)
    {
        if (MouseLButtonPush &&
            ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - m_iHeight - 1, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Up arrow

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Down arrow

        EnableAlphaTest();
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

int CUIGuildNoticeListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

namespace
{
int GuildColumn(float x)
{
    return UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y).TextWidth(x);
}
}

BOOL CUIGuildNoticeListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    EnableTexture2D();
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + GuildColumn(4);
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    g_pRenderText->RenderText(iPos_x, iPos_y, m_TextListIter->m_szContent, m_iWidth - GuildColumn(17), 13,
                              RT3_SORT_LEFT_FIT);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIGuildNoticeListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3,
                       m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            MouseLButtonPush              = false;
        }
    }
    return TRUE;
}

void CUIGuildNoticeListBox::DeleteText(DWORD dwGuildIndex) {}

CUINewGuildMemberListBox::CUINewGuildMemberListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 18;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine = TRUE;

    SetPosition(466, 360);
    SetSize(157, 235);
}

void CUINewGuildMemberListBox::AddText(const wchar_t* pszID, BYTE Number, BYTE Server, BYTE GuildStatus)
{
    if (pszID == nullptr || pszID[0] == '\0')
        return;

    if (GetLineNum() == 0)
    {
        if (Hero != nullptr && wcscmp(pszID, Hero->ID) == 0)
            m_bIsGuildMaster = TRUE;
        else
            m_bIsGuildMaster = FALSE;
    }

    static GUILDLIST_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy_s(text.m_szID, _countof(text.m_szID), pszID, _TRUNCATE);
    //memcpy(text.m_szID, pszID, wcslen(pszID) + 1);
    text.m_Number      = Number;
    text.m_Server      = Server;
    text.m_GuildStatus = GuildStatus;
    m_TextList.push_front(text);

    RemoveText();
    SLSetSelectLine(0);
    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    //	if (m_iCurrentRenderEndLine != 0) ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        //		m_iCurrentRenderEndLine = 0;
        Scrolling(-10000);
    }
}

void CUINewGuildMemberListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUINewGuildMemberListBox::RenderInterface()
{
    return;
    EnableAlphaTest();
    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y - m_iHeight - 1, m_iWidth + 1, m_iHeight + 2);
    EndRenderColor();
    ComputeScrollBar();

    //if (GetLineNum() >= m_iNumRenderLine)
    {
        if (MouseLButtonPush &&
            ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - m_iHeight - 1, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Up arrow

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Down arrow

        EnableAlphaTest();
        SetLineColor(2);
        RenderColor((float)m_iPos_x + m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, m_fScrollBarRange_top, (float)1,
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

    g_pRenderText->RenderText(m_iPos_x + 14, m_iPos_y - m_iHeight - 12, I18N::Game::Name);
    g_pRenderText->RenderText(m_iPos_x + 65, m_iPos_y - m_iHeight - 12, I18N::Game::Position);
    g_pRenderText->RenderText(m_iPos_x + 106, m_iPos_y - m_iHeight - 12, I18N::Game::Server);
}

int CUINewGuildMemberListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUINewGuildMemberListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    int iCharacterLevel;
    if (m_TextListIter->m_GuildStatus == 128)
        iCharacterLevel = 0;
    else if (m_TextListIter->m_GuildStatus == 64)
        iCharacterLevel = 1;
    else if (m_TextListIter->m_GuildStatus == 32)
        iCharacterLevel = 2;
    else
        iCharacterLevel = 3;

    if (iCharacterLevel == 0)
    {
        glColor4ub(255, 100, 50, 127);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13);
        glColor4f(255, 255, 255, 255);
    }
    else if (iCharacterLevel == 1)
    {
        glColor4ub(255, 150, 80, 127);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13);
        glColor4f(255, 255, 255, 255);
    }
    else if (iCharacterLevel == 2)
    {
        glColor4ub(255, 200, 100, 127);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13);
        glColor4f(255, 255, 255, 255);
    }

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    EnableTexture2D();
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + GuildColumn(8);
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szID);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text, GuildColumn(50), 13,
                              RT3_SORT_LEFT_FIT);

    if (iCharacterLevel == 0)
        g_pRenderText->RenderText(iPos_x + GuildColumn(53), iPos_y, I18N::Game::Master, GuildColumn(49), 13,
                                  RT3_SORT_CENTER_FIT);
    else if (iCharacterLevel == 1)
        g_pRenderText->RenderText(iPos_x + GuildColumn(53), iPos_y, I18N::Game::AssistM, GuildColumn(49), 13,
                                  RT3_SORT_CENTER_FIT);
    else if (iCharacterLevel == 2)
        g_pRenderText->RenderText(iPos_x + GuildColumn(53), iPos_y, I18N::Game::BattleM, GuildColumn(49), 13,
                                  RT3_SORT_CENTER_FIT);

    if (m_TextListIter->m_Server != 255 /* && m_TextListIter->m_Number != 0*/)
    {
        g_pRenderText->SetBgColor(0);
        g_pRenderText->SetTextColor(255, 196, 0, 255);

        mu_swprintf(Text, L"%d", m_TextListIter->m_Server + 1);
        g_pRenderText->RenderText(m_iPos_x + m_iWidth - GuildColumn(30), iPos_y, Text, GuildColumn(15), 13,
                              RT3_SORT_LEFT_FIT);
    }

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUINewGuildMemberListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3,
                       m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            MouseLButtonPush              = false;
        }
    }
    return TRUE;
}

void CUINewGuildMemberListBox::DeleteText(DWORD dwUIID) {}

CUIUnionGuildListBox::CUIUnionGuildListBox()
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

    SetPosition(466, 360);
    SetSize(157, 235);
}

void CUIUnionGuildListBox::AddText(BYTE* pGuildMark, const wchar_t* szGuildName, int nMemberCount)
{
    if (szGuildName == nullptr || szGuildName[0] == '\0')
        return;

    static UNIONGUILD_TEXT text;
    text.m_bIsSelected = FALSE;
    memcpy(text.GuildMark, pGuildMark, sizeof(BYTE) * 64);
    wcsncpy(text.szName, szGuildName, MAX_GUILDNAME);
    text.szName[MAX_GUILDNAME] = 0;
    text.nMemberCount          = nMemberCount;
    m_TextList.push_front(text);

    RemoveText();
    SLSetSelectLine(0);
    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    //	if (m_iCurrentRenderEndLine != 0) ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        //		m_iCurrentRenderEndLine = 0;
        Scrolling(-10000);
    }
}

void CUIUnionGuildListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIUnionGuildListBox::RenderInterface()
{
    return;

    EnableAlphaTest();
    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y - m_iHeight - 1, m_iWidth + 1, m_iHeight + 2);

    EndRenderColor();

    ComputeScrollBar();

    //if (GetLineNum() >= m_iNumRenderLine)
    {
        if (MouseLButtonPush &&
            ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - m_iHeight - 1, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - m_iHeight - 1,
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Up arrow

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Down arrow

        EnableAlphaTest();
        SetLineColor(2);
        RenderColor((float)m_iPos_x + m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, m_fScrollBarRange_top, (float)1,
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

    g_pRenderText->RenderText(m_iPos_x + 15, m_iPos_y - m_iHeight - 12, I18N::Game::NAME);
    g_pRenderText->RenderText(m_iPos_x + 113, m_iPos_y - m_iHeight - 12, I18N::Game::Members);
}

int CUIUnionGuildListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIUnionGuildListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 220, 255);
    }
    EnableTexture2D();
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + GuildColumn(4);
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    memcpy(GuildMark[MARK_EDIT].Mark, m_TextListIter->GuildMark, sizeof(BYTE) * 64);
    CreateGuildMark(MARK_EDIT);
    RenderBitmap(BITMAP_GUILD, (float)iPos_x, (float)iPos_y, GuildColumn(8), 8);
    if (Hero->GuildMarkIndex >= 0)
        memcpy(GuildMark[MARK_EDIT].Mark, GuildMark[Hero->GuildMarkIndex].Mark, sizeof(BYTE) * 64);
    else
        memset(GuildMark[MARK_EDIT].Mark, 0, 64);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->szName);
    g_pRenderText->RenderText(iPos_x + GuildColumn(12), iPos_y, Text, GuildColumn(100), 13,
                              RT3_SORT_LEFT_FIT);

    mu_swprintf(Text, L"%d", m_TextListIter->nMemberCount);
    g_pRenderText->RenderText(iPos_x + GuildColumn(138), iPos_y, Text, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIUnionGuildListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3,
                       m_iWidth - GuildColumn(m_fScrollBarWidth) + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            MouseLButtonPush              = false;
        }
    }
    return TRUE;
}

void CUIUnionGuildListBox::DeleteText(DWORD dwGuildIndex) {}

int CUIUnionGuildListBox::GetTextCount()
{
    return m_TextList.size();
}

CUIUnmixgemList::CUIUnmixgemList()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = MAX_LINE_UNMIXLIST;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine = TRUE;

    SetPosition(0, 0);
    SetSize(180, 109);
}

void CUIUnmixgemList::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

bool lessfunc(const UNMIX_TEXT& lhs, const UNMIX_TEXT& rhs)
{
    return (lhs.m_iInvenIdx > rhs.m_iInvenIdx);
}

void CUIUnmixgemList::Sort()
{
    sort(m_TextList.begin(), m_TextList.end(), lessfunc);
}

void CUIUnmixgemList::AddText(int iIndex, BYTE cComType)
{
    if (iIndex < MAX_EQUIPMENT_INDEX || iIndex >= MAX_MY_INVENTORY_EX_INDEX || cComType == COMGEM::NOCOM)
        return;

    for (unsigned int i = 0; i < m_TextList.size(); ++i)
    {
        const UNMIX_TEXT& rt = m_TextList[i];
        if (rt.m_iInvenIdx == iIndex)
            return;
    }

    UNMIX_TEXT t;
    t.m_bIsSelected = FALSE;
    t.m_cLevel      = cComType;
    t.m_iInvenIdx   = iIndex;
    m_TextList.push_back(t);

    RemoveText();
    SLSetSelectLine(0);

    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    Sort();
}

void CUIUnmixgemList::RenderInterface()
{
    EnableAlphaTest();
    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y - m_iHeight - 1, m_iWidth + 1, m_iHeight + 2);

    EndRenderColor();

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

        EnableAlphaTest();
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

BOOL CUIUnmixgemList::RenderDataLine(int iLineNumber)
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
    int iPos_x = m_iPos_x + 4;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t oText[MAX_GLOBAL_TEXT_STRING] = {
        0,
    };

    const ITEM* pItem = FindInventoryItemBySlot(m_TextListIter->m_iInvenIdx);
    if (pItem)
    {
        int nIdx = COMGEM::Check_Jewel(pItem->Type);
        mu_swprintf(oText, L"%ls,  %d", I18N::Game::Lookup(COMGEM::GetJewelIndex(nIdx, COMGEM::eGEM_NAME)),
                    (m_TextListIter->m_cLevel + 1) * 10);
    }

    g_pRenderText->RenderText(iPos_x + 2, iPos_y, oText);

    DisableAlphaBlend();
    return TRUE;
}

BOOL CUIUnmixgemList::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            MouseLButtonPush              = false;
        }

        if (MouseLButtonDBClick)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            UNMIX_TEXT* pt = GetSelectedText();

            if (pt->m_cLevel != COMGEM::NOCOM && pt->m_iInvenIdx >= MAX_EQUIPMENT_INDEX &&
                pt->m_iInvenIdx < MAX_MY_INVENTORY_EX_INDEX)
                COMGEM::SelectFromList(pt->m_iInvenIdx, pt->m_cLevel);

            MouseLButtonDBClick = false;
        }
    }
    return TRUE;
}

int CUIUnmixgemList::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

CUIBCDeclareGuildListBox::CUIBCDeclareGuildListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 18;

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

    SetPosition(465, 364);
    SetSize(160, 235);
}

void CUIBCDeclareGuildListBox::AddText(const wchar_t* szGuildName, int nMarkCount, BYTE byIsGiveUp, BYTE bySeqNum)
{
    if (szGuildName == nullptr || szGuildName[0] == '\0')
        return;

    static BCDECLAREGUILD_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy(text.szName, szGuildName, MAX_GUILDNAME);
    text.szName[MAX_GUILDNAME] = 0;
    text.nCount                = nMarkCount;
    text.byIsGiveUp            = byIsGiveUp;
    text.bySeqNum              = bySeqNum;
    m_TextList.push_front(text);

    RemoveText();
    SLSetSelectLine(0);
    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    //	if (m_iCurrentRenderEndLine != 0) ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        //		m_iCurrentRenderEndLine = 0;
        Scrolling(-10000);
    }
}

bool BCDeclareGuildSortByMark(const BCDECLAREGUILD_TEXT& lhs, const BCDECLAREGUILD_TEXT& rhs)
{
    return (lhs.nCount < rhs.nCount);
}

void CUIBCDeclareGuildListBox::Sort()
{
    sort(m_TextList.begin(), m_TextList.end(), BCDeclareGuildSortByMark);
}

void CUIBCDeclareGuildListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIBCDeclareGuildListBox::RenderInterface()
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
    g_pRenderText->RenderText(m_iPos_x + 5, m_iPos_y - m_iHeight - 12, I18N::Game::NAME);
    g_pRenderText->RenderText(m_iPos_x + 50, m_iPos_y - m_iHeight - 12, I18N::Game::NoReg);
    g_pRenderText->RenderText(m_iPos_x + 98, m_iPos_y - m_iHeight - 12, I18N::Game::Stat);
    g_pRenderText->RenderText(m_iPos_x + 123, m_iPos_y - m_iHeight - 12, I18N::Game::Order);
}

int CUIBCDeclareGuildListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIBCDeclareGuildListBox::RenderDataLine(int iLineNumber)
{
    if (!Hero || Hero->GuildMarkIndex < 0 || Hero->GuildMarkIndex >= MAX_MARKS)
    {
        return FALSE;
    }

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};

    mu_swprintf(Text, L"%ls", m_TextListIter->szName);

    if ((wcscmp(GuildMark[Hero->GuildMarkIndex].UnionName, Text) != 0 &&
         wcscmp(GuildMark[Hero->GuildMarkIndex].GuildName, Text) != 0))
    {
        return FALSE;
    }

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

    int iPos_x = m_iPos_x + 4;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    g_pRenderText->RenderText(iPos_x + 2, iPos_y, Text);

    mu_swprintf(Text, L"%d", m_TextListIter->nCount);
    g_pRenderText->RenderText(iPos_x + 70, iPos_y, Text, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    if (m_TextListIter->byIsGiveUp)
        mu_swprintf(Text, L"%ls", I18N::Game::Failed);
    else
        mu_swprintf(Text, L"%ls", I18N::Game::Processing);
    g_pRenderText->RenderText(iPos_x + 120, iPos_y, Text, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    mu_swprintf(Text, L"%u", m_TextListIter->bySeqNum);
    g_pRenderText->RenderText(iPos_x + 140, iPos_y, Text, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIBCDeclareGuildListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            MouseLButtonPush              = false;
        }
    }
    return TRUE;
}

void CUIBCDeclareGuildListBox::DeleteText(DWORD dwGuildIndex) {}

CUIBCGuildListBox::CUIBCGuildListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 15;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bUseSelectLine = TRUE;

    Select_Guild         = -1;
    m_bUseNewUIScrollBar = TRUE;

    SetPosition(465, 324);
    SetSize(160, 195);
}

void CUIBCGuildListBox::AddText(const wchar_t* szGuildName, BYTE byJoinSide, BYTE byGuildInvolved, int iGuildScore)
{
    if (szGuildName == nullptr || szGuildName[0] == '\0')
        return;

    static BCGUILD_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy(text.szName, szGuildName, MAX_GUILDNAME);
    text.szName[MAX_GUILDNAME] = 0;
    text.byJoinSide            = byJoinSide;
    text.byGuildInvolved       = byGuildInvolved;
    text.iGuildScore           = iGuildScore;
    m_TextList.push_front(text);

    RemoveText();
    SLSetSelectLine(0);
    if (GetLineNum() > m_iNumRenderLine)
        ++m_iCurrentRenderEndLine;

    //	if (m_iCurrentRenderEndLine != 0) ++m_iCurrentRenderEndLine;

    if (GetLineNum() < m_iNumRenderLine)
        ;
    else if (GetLineNum() - m_iCurrentRenderEndLine < m_iNumRenderLine)
        m_iCurrentRenderEndLine = GetLineNum() - m_iNumRenderLine;

    if (m_TextList.size() == 1)
        SLSetSelectLine(1);

    if (m_TextList.empty() == FALSE)
    {
        SLSetSelectLine(GetLineNum());
        //		m_iCurrentRenderEndLine = 0;
        Scrolling(-10000);
    }
}

void CUIBCGuildListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIBCGuildListBox::RenderInterface()
{
    EnableAlphaTest();
    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y - m_iHeight - 1, m_iWidth + 1, m_iHeight + 2);
    SetLineColor(0, 0.4f);
    RenderColor(m_iPos_x - 1, m_iPos_y + 25 - 1, m_iWidth - 100 + 1, 20);

    SetLineColor(7, 0.4f);
    RenderColor(m_iPos_x - 1 + m_iWidth - 100 + 1, m_iPos_y + 25 - 1, m_iWidth - 60, 20);
    EndRenderColor();

    if (GetState() != UISTATE_SCROLL)
        ComputeScrollBar();

    g_pGuardWindow->RenderScrollBarFrame(m_iPos_x + m_iWidth - 8, m_fScrollBarRange_top,
                                         m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    g_pGuardWindow->RenderScrollBar(m_iPos_x + m_iWidth - 12, m_fScrollBarPos_y,
                                    (GetState() == UISTATE_SCROLL && MouseLButtonPush));
    g_pRenderText->RenderText(m_iPos_x + 5, m_iPos_y - m_iHeight - 12, I18N::Game::NAME);
    g_pRenderText->RenderText(m_iPos_x + 80, m_iPos_y - m_iHeight - 12, I18N::Game::Camp);
    g_pRenderText->RenderText(m_iPos_x + 120, m_iPos_y - m_iHeight - 12, I18N::Game::Maintain);
    g_pRenderText->RenderText(m_iPos_x + 18, m_iPos_y + 31 - 1, I18N::Game::Score);
}

int CUIBCGuildListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIBCGuildListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();

    if (SLGetSelectLineNum() == m_iCurrentRenderEndLine + iLineNumber + 1)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetTextColor(0, 0, 0, 255);
    }
    else if (m_TextListIter->byJoinSide == 1)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 0.2f);
        RenderColor(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(230, 220, 200, 255);
    }
    EnableTexture2D();
    g_pRenderText->SetBgColor(0);

    int iPos_x = m_iPos_x + 4;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->szName);
    g_pRenderText->RenderText(iPos_x + 2, iPos_y, Text);

    if (m_TextListIter->byJoinSide == 1)
        mu_swprintf(Text, L"%ls", I18N::Game::DefendingTeam);
    else
        mu_swprintf(Text, L"%ls", I18N::Game::InvadingTeam);
    g_pRenderText->RenderText(iPos_x + 100, iPos_y, Text, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    if (m_TextListIter->byGuildInvolved == 1)
        mu_swprintf(Text, L"%ls", I18N::Game::Maintain);
    else
        mu_swprintf(Text, L"%ls", I18N::Game::Assist);

    g_pRenderText->RenderText(iPos_x + 137, iPos_y, Text, 0, 0, RT3_WRITE_RIGHT_TO_LEFT);

    g_pRenderText->SetTextColor(230, 220, 200, 255);
    wchar_t Dummy[300];
    if (Select_Guild == iLineNumber)
    {
        if (m_TextListIter->byJoinSide == 1)
            mu_swprintf(Dummy, L"--");
        else
            mu_swprintf(Dummy, L"%ls :     %d", m_TextListIter->szName, m_TextListIter->iGuildScore);
        g_pRenderText->RenderText(m_iPos_x + 60, m_iPos_y + 31 - 1, Dummy);
    }

    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIBCGuildListBox::DoLineMouseAction(int iLineNumber)
{
    if (::CheckMouseIn(m_iPos_x, GetRenderLinePos_y(iLineNumber) - 3, m_iWidth - m_fScrollBarWidth + 1, 13))
    {
        if (MouseLButtonPush)
        {
            Select_Guild = iLineNumber;

            SLSetSelectLine(m_iCurrentRenderEndLine + iLineNumber + 1);
            m_TextListIter->m_bIsSelected = (m_TextListIter->m_bIsSelected + 1) % 2;  // T/F Reverse
            MouseLButtonPush              = false;
        }
    }
    return TRUE;
}

void CUIBCGuildListBox::DeleteText(DWORD dwGuildIndex) {}

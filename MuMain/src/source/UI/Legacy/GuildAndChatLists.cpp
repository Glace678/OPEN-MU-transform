// Purpose: Guild And Chat Lists behavior and layout.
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

CUIGuildListBox::CUIGuildListBox()
{
    m_iMaxLineCount         = UIMAX_TEXT_LINE;
    m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine        = 24;

    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;

    m_fScrollBarPos_y  = 0;
    m_fScrollBarWidth  = 13;
    m_fScrollBarHeight = 0;

    m_fScrollBarClickPos_y = 0;
    m_bScrollBtnClick      = FALSE;
    m_bScrollBarClick      = FALSE;

    m_bIsGuildMaster    = FALSE;
    m_bNewTypeScrollBar = FALSE;

    m_iNumRenderLine = 18;
    SetPosition(460, 340);
    SetSize(170, 250);
}

void CUIGuildListBox::AddText(const wchar_t* pszID, BYTE Number, BYTE Server)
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
    text.m_Number = Number;
    text.m_Server = Server;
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

void CUIGuildListBox::RenderInterface()
{
    const int iFillImageHeight  = 40;
    const int iFrameImageHeight = 5;

    int iBlockHeight = m_iNumRenderLine / 3;
    m_iHeight        = iFillImageHeight * iBlockHeight + iFrameImageHeight * 2;

    ComputeScrollBar();

    if (GetLineNum() >= m_iNumRenderLine)
    {
        RenderBitmap(BITMAP_INTERFACE_EX + 4, (float)m_iPos_x + m_iWidth - 19, (float)m_iPos_y - m_iHeight + 8, 13.0f,
                     13.0f, 0.0f, 0.0f, 13.0f / 16.0f, 13.0f / 16.0f);
        EnableAlphaTest();
        RenderBitmap(BITMAP_INTERFACE_EX + 4, (float)m_iPos_x + m_iWidth - 19, (float)m_iPos_y - 4, 13.0f, -13.0f, 0.0f,
                     0.0f, 13.0f / 16.0f, 13.0f / 16.0f);
        DisableAlphaBlend();

        RenderBitmap(BITMAP_INTERFACE_EX + 3, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth - 6, m_fScrollBarRange_top,
                     m_fScrollBarWidth, m_fScrollBarRange_bottom - m_fScrollBarRange_top, 0.0f, 0.0f, 13.0f / 16.0f,
                     13.0f / 16.0f);

        RenderBitmap(BITMAP_INTERFACE_EX + 2, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth - 5, m_fScrollBarPos_y,
                     m_fScrollBarWidth - 2, m_fScrollBarHeight, 0.0f, 0.0f, 11.0f / 16.0f, 11.0f / 16.0f);
    }
}

BOOL CUIGuildListBox::RenderDataLine(int iLineNumber)
{
    EnableAlphaTest();
    int iPos_x = m_iPos_x + 8;
    int iPos_y;
    if (GetLineNum() > m_iNumRenderLine)
        iPos_y = m_iPos_y - 16 - iLineNumber * 13;
    else
        iPos_y = m_iPos_y - 16 - (iLineNumber - GetLineNum() + m_iNumRenderLine) * 13;

    g_pRenderText->SetFont(g_hFontBold);

    if (++m_TextListIter == m_TextList.end())
    {
        --m_TextListIter;
        g_pRenderText->SetBgColor(40, 40, 150, 255);
        if (m_TextListIter->m_Server != 255)
            g_pRenderText->SetTextColor(0xFFFFFFFF);
        else
            g_pRenderText->SetTextColor(255, 196, 196, 196);

        CreateGuildMark(Hero->GuildMarkIndex);
        RenderBitmap(BITMAP_GUILD, (float)iPos_x, (float)iPos_y, 8, 8);
        iPos_x += 13;
    }
    else
    {
        --m_TextListIter;
        g_pRenderText->SetBgColor(0x00000000);
        if (m_TextListIter->m_Server != 255)
            g_pRenderText->SetTextColor(210, 230, 255, 255);
        else
            g_pRenderText->SetTextColor(210, 196, 196, 196);
    }

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szID);
    g_pRenderText->RenderText(iPos_x, iPos_y, Text);

    if (m_TextListIter->m_Server != 255 /* && m_TextListIter->m_Number != 0*/)
    {
        g_pRenderText->SetBgColor(255, 196, 0, 255);
        g_pRenderText->SetTextColor(0x00000000);
        mu_swprintf(Text, L"(%d)", m_TextListIter->m_Server + 1);
        g_pRenderText->RenderText(m_iPos_x + m_iWidth - 60, iPos_y, Text);
    }

    if (m_bIsGuildMaster == TRUE || wcscmp(m_TextListIter->m_szID, Hero->ID) == 0)
    {
        float fWidth  = 13;
        float fHeight = 11;
        float x       = (float)m_iPos_x + m_iWidth - 22 - fWidth;
        float y       = (float)iPos_y - 1;
        RenderBitmap(BITMAP_INVENTORY_BUTTON, x, y, fWidth, fHeight, 0.f, 0.f, 24.f / 32.f, 24.f / 32.f);
        if (MouseX >= x && MouseX < x + fWidth && MouseY >= y && MouseY < y + fHeight)
        {
            if (MouseLButton)
            {
                RenderBitmap(BITMAP_INVENTORY_BUTTON + 1, x, y, fWidth, fHeight, 0.f, 0.f, 24.f / 32.f, 24.f / 32.f);
            }

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            g_pRenderText->SetBgColor(0, 0, 0, 255);

            if (wcscmp(m_TextListIter->m_szID, Hero->ID) == 0 && wcscmp(GuildList[0].Name, Hero->ID) == 0)
                RenderTipText((int)x - 20, (int)y, I18N::Game::Disband);
            else
                RenderTipText((int)x - 20, (int)y, I18N::Game::Leave);
        }
    }

    g_pRenderText->SetFont(g_hFont);
    DisableAlphaBlend();
    return TRUE;
}

void CUIGuildListBox::CheckMemberRemoval(int i)
{
    int iPos_y;
    if (GetLineNum() > m_iNumRenderLine)
        iPos_y = m_iPos_y - 16 - i * 13;
    else
        iPos_y = m_iPos_y - 16 - (i - GetLineNum() + m_iNumRenderLine) * 13;

    float fWidth  = 12;
    float fHeight = 10;
    float x       = (float)m_iPos_x + m_iWidth - 20 - fWidth;
    auto  y       = (float)iPos_y;
    if (MouseX >= x && MouseX < x + fWidth && MouseY >= y && MouseY < y + fHeight)
    {
        if (MouseLButtonPush)
        {
            MouseLButtonPush = false;
            PlayBuffer(SOUND_CLICK01);
            DeleteGuildIndex = GetLineNum() - 1 - i - m_iCurrentRenderEndLine;
            ErrorMessage     = MESSAGE_DELETE_GUILD;
            ClearInput(FALSE);
            InputEnable      = false;
            InputNumber      = 1;
            InputTextMax[0]  = g_iLengthAuthorityCode;
            InputTextHide[0] = 1;
        }
    }
}
BOOL CUIGuildListBox::DoSubMouseAction()
{
    m_TextListIter = m_TextList.begin();
    for (int i = 0; i < m_iCurrentRenderEndLine; ++i, ++m_TextListIter)
        ;

    for (int i = 0; i < m_iNumRenderLine; ++i)
    {
        if (m_TextListIter == m_TextList.end())
            break;

        if (m_bIsGuildMaster == TRUE || wcscmp(m_TextListIter->m_szID, Hero->ID) == 0)
        {
            CheckMemberRemoval(i);
        }

        ++m_TextListIter;
    }

    return TRUE;
}

CUISimpleChatListBox::CUISimpleChatListBox()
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
}

void CUISimpleChatListBox::AddText(const wchar_t* pszID, const wchar_t* pszText, int iType, int iColor)
{
    const wchar_t* safeID   = pszID ? pszID : L"";
    const wchar_t* safeText = pszText ? pszText : L"";
    if (safeID[0] == L'\0' && safeText[0] == L'\0')
    {
        return;
    }

    static WHISPER_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy_s(text.m_szID, _countof(text.m_szID), safeID, _TRUNCATE);
    //memcpy(text.m_szID, pszID, wcslen(pszID) + 1);
    text.m_iType        = iType;
    text.m_iColor       = iColor;
    text.m_uiEmptyLines = 0;

    wcsncpy_s(text.m_szText, _countof(text.m_szText), safeText, _TRUNCATE);
    //memcpy(text.m_szText, pszText, wcslen(pszText) + 1);
    m_TextList.push_front(text);
    CalcLineNum();
}

void CUISimpleChatListBox::Render()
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

void CUISimpleChatListBox::RenderInterface()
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

void CUISimpleChatListBox::CalcLineNum()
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
    std::deque<WHISPER_TEXT>::reverse_iterator iter;
    for (iter = m_TextList.rbegin(); iter != m_TextList.rend(); ++iter)
    {
        AddTextToRenderList(iter->m_szID, iter->m_szText, iter->m_iType, iter->m_iColor);
    }
}

void CUISimpleChatListBox::AddTextToRenderList(const wchar_t* pszID, const wchar_t* pszText, int iType, int iColor)
{
    if (pszID == nullptr || pszText == nullptr)
        return;

    static WHISPER_TEXT text;
    wcsncpy(text.m_szID, pszID, MAX_USERNAME_SIZE + 1);
    //memcpy(text.m_szID, pszID, wcslen(pszID) + 1);
    text.m_iType        = iType;
    text.m_iColor       = iColor;
    text.m_uiEmptyLines = 0;

    if (wcslen(pszID) + wcslen(pszText) >= 20)
    {
        SIZE nameSize;
        MuGameTextExtent(g_pRenderText->GetFontDC(), pszID, lstrlen(pszID), &nameSize);

        wchar_t Text1[10][MAX_TEXT_LENGTH + 1] = {{0}, {0}, {0}, {0}, {0}};
        int     iLine =
            CutText3(pszText, Text1[0], m_iWidth - 30, 10, MAX_TEXT_LENGTH + 1, (nameSize.cx + 5) / g_fScreenRate_x);

        if (Text1[0][0] != '\0')
        {
            wcsncpy(text.m_szText, Text1[0], MAX_TEXT_LENGTH + 1);
            //memcpy(text.m_szText, Text1[0], wcslen(Text1[0]) + 2);
            m_RenderTextList.push_front(text);
        }

        for (int i = 1; i < iLine; ++i)
        {
            if (Text1[i][0] != '\0')
            {
                text.m_szID[0] = '\0';
                //memcpy(text.m_szID, L"", 1);
                wcsncpy(text.m_szText, Text1[i], MAX_TEXT_LENGTH + 1);
                //memcpy(text.m_szText, Text1[i], wcslen(Text1[i]) + 2);
                m_RenderTextList.push_front(text);
            }
        }
    }
    else
    {
        wcsncpy(text.m_szText, pszText, MAX_TEXT_LENGTH + 1);
        //memcpy(text.m_szText, pszText, wcslen(pszText) + 1);
        m_RenderTextList.push_front(text);
    }
}

BOOL CUISimpleChatListBox::RenderDataLine(int iLineNumber)
{
    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};

    SIZE TextSize = {0, 0};
    // Name
    if (m_TextListIter->m_szID[0] != 0)
    {
        switch (m_TextListIter->m_iType)
        {
            case 0:
                g_pRenderText->SetTextColor(0, 0, 0, 255);
                g_pRenderText->SetBgColor(255, 200, 50, 0);
                break;
            case 1:
                g_pRenderText->SetTextColor(100, 150, 255, 255);
                g_pRenderText->SetBgColor(0, 0, 0, 0);
                break;
            case 2:
                g_pRenderText->SetTextColor(255, 30, 0, 255);
                g_pRenderText->SetBgColor(0, 0, 0, 0);
                break;
            case 3:
                g_pRenderText->SetTextColor(239, 220, 205, 255);
                g_pRenderText->SetBgColor(0, 0, 0, 0);
                break;
            case 4:
                g_pRenderText->SetTextColor(0, 0, 0, 255);
                g_pRenderText->SetBgColor(0, 200, 255, 0);
                break;
            case 5:
                g_pRenderText->SetTextColor(0, 0, 0, 255);
                g_pRenderText->SetBgColor(0, 255, 150, 0);
                break;
        }

        EnableAlphaTest();
        mu_swprintf(Text, L"%ls: ", m_TextListIter->m_szID);
        g_pRenderText->RenderText(m_iPos_x + 8, m_iPos_y - 16 - iLineNumber * 13, Text, 0, 0, RT3_SORT_LEFT, &TextSize);
        DisableAlphaBlend();
    }

    switch (m_TextListIter->m_iType)
    {
        case 0:
            g_pRenderText->SetTextColor(0, 0, 0, 255);
            g_pRenderText->SetBgColor(255, 200, 50, 0);
            break;
        case 1:
            g_pRenderText->SetTextColor(70, 165, 210, 255);
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            break;
        case 2:
            g_pRenderText->SetTextColor(255, 30, 0, 255);
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            break;
        case 3:
            g_pRenderText->SetTextColor(230, 220, 200, 255);
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            break;
        case 4:
            g_pRenderText->SetTextColor(0, 0, 0, 255);
            g_pRenderText->SetBgColor(0, 200, 255, 0);
            break;
        case 5:
            g_pRenderText->SetTextColor(0, 0, 0, 255);
            g_pRenderText->SetBgColor(0, 255, 150, 0);
            break;
    }

    EnableAlphaTest();
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szText);
    g_pRenderText->RenderText(m_iPos_x + 8 + TextSize.cx, m_iPos_y - 16 - iLineNumber * 13, Text);
    DisableAlphaBlend();

    return TRUE;
}

CUIChatPalListBox::CUIChatPalListBox()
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

    m_iLayoutType = 0;

    m_bUseSelectLine = TRUE;

    m_iColumnWidth[0] = m_iColumnWidth[1] = m_iColumnWidth[2] = m_iColumnWidth[3] = 0;
    SIZE TextSize;
    MuGameTextExtent(g_pRenderText->GetFontDC(), L"ZZZZZZZZZZZZZ", lstrlen(L"ZZZZZZZZZZZZZ"), &TextSize);
    SetColumnWidth(0, TextSize.cx / g_fScreenRate_x + 8);
    MuGameTextExtent(g_pRenderText->GetFontDC(), I18N::Game::Server, wcslen(I18N::Game::Server), &TextSize);
    SetColumnWidth(1, TextSize.cx / g_fScreenRate_x + 8);

    m_bForceEditList = FALSE;
}

void CUIChatPalListBox::AddText(const wchar_t* pszID, BYTE Number, BYTE Server)
{
    if (wcscmp(pszID, L"") == 0)
        return;

    static GUILDLIST_TEXT text;
    text.m_bIsSelected = FALSE;
    wcsncpy(text.m_szID, pszID, MAX_USERNAME_SIZE);
    text.m_szID[MAX_USERNAME_SIZE] = '\0';
    //memcpy(text.m_szID, pszID, wcslen(pszID) + 1);
    text.m_Number = Number;
    text.m_Server = Server;
    m_TextList.push_front(text);

    RemoveText();
    if (GetLineNum() > m_iNumRenderLine)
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

void CUIChatPalListBox::DeleteText(const wchar_t* pszID)
{
    if (pszID == nullptr || wcslen(pszID) == 0)
        return;
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != m_TextList.end(); ++m_TextListIter)
    {
        if (wcsncmp(m_TextListIter->m_szID, pszID, MAX_USERNAME_SIZE) == 0)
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

const wchar_t* CUIChatPalListBox::GetNameByNumber(BYTE byNumber)
{
    if (byNumber == 255)
        return nullptr;
    for (m_TextListIter = m_TextList.begin(); m_TextListIter != m_TextList.end(); ++m_TextListIter)
    {
        if (m_TextListIter->m_Number == byNumber)
            return m_TextListIter->m_szID;
    }
    return nullptr;
}

void CUIChatPalListBox::MakeTitleText(wchar_t* pszTitleText)
{
    if (pszTitleText == nullptr || m_TextList.empty() == TRUE)
        return;
    int                                          iNameNum = 0;
    std::deque<GUILDLIST_TEXT>::reverse_iterator riter;
    for (riter = m_TextList.rbegin(); riter != m_TextList.rend(); ++riter)
    {
        if (wcsncmp(riter->m_szID, Hero->ID, MAX_USERNAME_SIZE) != 0)
        {
            if (iNameNum > 0)
            {
                wcscat(pszTitleText, L", L");
            }

            wcsncat(pszTitleText, riter->m_szID, MAX_USERNAME_SIZE);
            ++iNameNum;

            if (iNameNum >= 3)
            {
                wcscat(pszTitleText, L"...");
                break;
            }
        }
    }
}

void CUIChatPalListBox::SetNumRenderLine(int iLine)
{
    if (iLine < m_iNumRenderLine && iLine < GetLineNum())
        ++m_iCurrentRenderEndLine;
    else if (iLine > GetLineNum())
        m_iCurrentRenderEndLine = 0;
    m_iNumRenderLine = iLine;
}

void CUIChatPalListBox::RenderInterface()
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
                         13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Up arrow

        if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - 12, m_iPos_y - 12, 13.0f, 13.0f) == TRUE)
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
        else
            RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - 12, (float)m_iPos_y - 12, 13.0f, 13.0f,
                         0.0f, 16.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // Down arrow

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

int CUIChatPalListBox::GetRenderLinePos_y(int iLineNumber)
{
    if (GetLineNum() > m_iNumRenderLine)
        return (m_iPos_y - m_iHeight + (m_iNumRenderLine - 1) * 13 - iLineNumber * 13 + 3);
    else
        return (m_iPos_y - m_iHeight + (GetLineNum() - 1) * 13 - iLineNumber * 13 + 3);
}

BOOL CUIChatPalListBox::RenderDataLine(int iLineNumber)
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

    int iPos_x = m_iPos_x + 3;
    int iPos_y = GetRenderLinePos_y(iLineNumber);

    wchar_t Text[MAX_TEXT_LENGTH + 1] = {0};
    mu_swprintf(Text, L"%ls", m_TextListIter->m_szID);
    g_pRenderText->RenderText(iPos_x + GetColumnPos_x(0), iPos_y, Text);

    if (m_iLayoutType == 1)
    {
        if (m_TextListIter->m_Server == 0xFF)
        {
            mu_swprintf(Text, I18N::Game::Offline1039);
        }
        else if (m_TextListIter->m_Server == 0xFE)
        {
            mu_swprintf(Text, I18N::Game::Offline1039);
        }
        else if (m_TextListIter->m_Server == 0xFD)
        {
            mu_swprintf(Text, I18N::Game::CannotUse);
        }
        else if (m_TextListIter->m_Server == 0xFC)
        {
            mu_swprintf(Text, I18N::Game::Offline1039);
        }
        //		else if (m_TextListIter->m_Server == 0xFB)
        //		{
        //			mu_swprintf(Text,I18N::Game::Waiting);
        //		}
        else
        {
            mu_swprintf(Text, I18N::Game::_2dServer, m_TextListIter->m_Server + 1);
        }
        g_pRenderText->RenderText(iPos_x + 4 + GetColumnPos_x(1), iPos_y, Text);
    }
    DisableAlphaBlend();

    return TRUE;
}

BOOL CUIChatPalListBox::DoLineMouseAction(int iLineNumber)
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
            g_pWindowMgr->SendUIMessageToWindow(GetParentUIID(), UI_MESSAGE_LISTDBLCLICK, GetUIID(), 0);
            MouseLButtonDBClick = false;
        }
    }
    return TRUE;
}

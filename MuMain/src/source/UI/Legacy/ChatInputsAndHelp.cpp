// Purpose: Chat Inputs And Help behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "App/TimerIds.h"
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

void CUIChatInputBox::Init(HWND hWnd)
{
    m_TextInputBox.Init(hWnd, 180, 14, 50);
    m_TextInputBox.SetPosition(193, 422);
    m_TextInputBox.SetTextColor(255, 255, 230, 210);
    m_TextInputBox.GiveFocus();

    m_BuddyInputBox.Init(hWnd, 50, 14, 10);
    m_BuddyInputBox.SetPosition(376, 422);
    m_BuddyInputBox.SetTextColor(255, 200, 200, 200);
    m_BuddyInputBox.SetBackColor(0, 25, 25, 25);

    m_CurrentHistoryLine = m_HistoryList.begin();
    m_bHistoryMode       = FALSE;
    memset(m_szTempText, 0, MAX_TEXT_LENGTH + 1);
    SetFocus(g_hWnd);

    HIMC hIMC = ImmGetContext(g_hWnd);
    ImmGetConversionStatus(hIMC, &g_dwBKConv, &g_dwBKSent);
    ImmReleaseContext(g_hWnd, hIMC);
}

void CUIChatInputBox::Reset()
{
    InputIndex = 0;
    TabMove(0);
    ClearTexts();
    RemoveHistory(TRUE);
}

void CUIChatInputBox::Render()
{
    m_TextInputBox.Render();
    m_BuddyInputBox.Render();
}

void CUIChatInputBox::TabMove(int iBoxNumber)
{
    if (GetState() == UISTATE_HIDE)
        return;
    if (iBoxNumber == 1)
        m_BuddyInputBox.GiveFocus(TRUE);
    else
        m_TextInputBox.GiveFocus(TRUE);
}

void CUIChatInputBox::GetTexts(wchar_t* pText, wchar_t* pBuddyText)
{
    m_TextInputBox.GetText(pText);
    m_BuddyInputBox.GetText(pBuddyText);
}

void CUIChatInputBox::ClearTexts()
{
    m_TextInputBox.SetText(nullptr);
    m_BuddyInputBox.SetText(nullptr);
}

void CUIChatInputBox::SetState(int iState)
{
    m_BuddyInputBox.SetState(iState);
    m_TextInputBox.SetState(iState);
    if (iState == UISTATE_NORMAL)
    {
        m_TextInputBox.GiveFocus();
    }
}

void CUIChatInputBox::SetFont(HFONT hFont)
{
    m_TextInputBox.SetFont(hFont);
    m_BuddyInputBox.SetFont(hFont);
}

void CUIChatInputBox::SetText(BOOL bSetText, const wchar_t* pText, BOOL bSetBuddyText, const wchar_t* pBuddyText)
{
    if (bSetText == TRUE)
        m_TextInputBox.SetText(pText);
    if (bSetBuddyText == TRUE)
        m_BuddyInputBox.SetText(pBuddyText);
}

BOOL CUIChatInputBox::DoMouseAction()
{
    if (m_TextInputBox.DoAction() == TRUE)
        InputIndex = 0;
    if (m_BuddyInputBox.DoAction() == TRUE)
        InputIndex = 1;
    return TRUE;
}

const int MAX_HISTORY_LINES = 10;

void CUIChatInputBox::AddHistory(const wchar_t* pszText)
{
    if (pszText == nullptr || pszText[0] == 0)
        return;

    wchar_t* pszSaveText = new wchar_t[wcslen(pszText) + 1];
    wcsncpy(pszSaveText, pszText, wcslen(pszText) + 1);
    m_HistoryList.push_front(pszSaveText);
    m_CurrentHistoryLine = m_HistoryList.begin();
    m_bHistoryMode       = FALSE;

    RemoveHistory(FALSE);
}

bool CUIChatInputBox::MoveToOlderHistory(int count)
{
    for (int i = 0; i < count; ++i)
    {
        if (m_CurrentHistoryLine != m_HistoryList.begin())
            --m_CurrentHistoryLine;
        else
        {
            if (m_bHistoryMode == TRUE)
            {
                SetText(TRUE, m_szTempText, FALSE, nullptr);
                m_TextInputBox.m_caretTimer.ResetTimer();
                m_bHistoryMode = FALSE;
            }
            return false;
        }
    }
    return true;
}

void CUIChatInputBox::MoveToNewerHistory(int iDegree)
{
    for (int i = 0; i > iDegree; --i)
    {
        if (m_CurrentHistoryLine != m_HistoryList.end())
        {
            if (m_bHistoryMode == FALSE)
            {
                m_TextInputBox.GetText(m_szTempText);
                m_bHistoryMode = TRUE;
            }
            else
                ++m_CurrentHistoryLine;
        }
    }
    if (m_CurrentHistoryLine == m_HistoryList.end())
        --m_CurrentHistoryLine;
}
void CUIChatInputBox::MoveHistory(int iDegree)
{
    if (m_HistoryList.empty() == TRUE)
        return;

    if (iDegree == 10000)
    {
        m_CurrentHistoryLine = m_HistoryList.begin();
        m_bHistoryMode       = FALSE;
    }
    else if (iDegree > 0)
    {
        PlayBuffer(SOUND_CLICK01);
        if (!MoveToOlderHistory(iDegree))
            return;
    }
    else if (iDegree < 0)
    {
        PlayBuffer(SOUND_CLICK01);
        MoveToNewerHistory(iDegree);
    }
    SetText(TRUE, *m_CurrentHistoryLine, FALSE, nullptr);
    m_TextInputBox.m_caretTimer.ResetTimer();
}

void CUIChatInputBox::RemoveHistory(BOOL bClear)
{
    if (bClear == TRUE)
    {
        for (m_HistoryListIter = m_HistoryList.begin(); m_HistoryListIter != m_HistoryList.end(); ++m_HistoryListIter)
        {
            if (*m_HistoryListIter != nullptr)
            {
                delete[] *m_HistoryListIter;
                *m_HistoryListIter = nullptr;
            }
        }
        m_HistoryList.clear();
    }
    else if (m_HistoryList.size() > MAX_HISTORY_LINES)
    {
        m_HistoryListIter = m_HistoryList.begin();
        for (int i = 0; i < MAX_HISTORY_LINES; ++i, ++m_HistoryListIter)
            ;
        for (; m_HistoryListIter != m_HistoryList.end(); ++m_HistoryListIter)
        {
            if (*m_HistoryListIter != nullptr)
            {
                delete[] *m_HistoryListIter;
                *m_HistoryListIter = nullptr;
            }
        }
        int nDelCount = m_HistoryList.size() - MAX_HISTORY_LINES;

        for (int i = 0; i < nDelCount; ++i)
            m_HistoryList.pop_back();
    }
}

void CUILoginInputBox::Init(HWND hWnd)
{
    m_TextInputBox.Init(hWnd, 100, 14, 10);
    m_TextInputBox.SetPosition(294, 300);
    m_TextInputBox.SetTextColor(255, 255, 230, 210);
    m_TextInputBox.SetBackColor(0, 45, 45, 45);
    m_TextInputBox.GiveFocus();

    m_BuddyInputBox.Init(hWnd, 100, 14, 10, TRUE);
    m_BuddyInputBox.SetPosition(294, 350);
    m_BuddyInputBox.SetTextColor(255, 255, 230, 210);
    m_BuddyInputBox.SetBackColor(0, 45, 45, 45);

    SetFocus(g_hWnd);
}

void CUIMercenaryInputBox::Init(HWND hWnd)
{
    m_TextInputBox.Init(hWnd, 100, 14, 10);
    m_TextInputBox.SetPosition(294, 300);
    m_TextInputBox.SetTextColor(255, 255, 230, 210);
    m_TextInputBox.SetBackColor(0, 45, 45, 45);
    m_TextInputBox.SetOption(UIOPTION_NUMBERONLY | UIOPTION_ENTERIMECHKOFF);
    m_TextInputBox.GiveFocus();

    m_BuddyInputBox.Init(hWnd, 100, 14, 10);
    m_BuddyInputBox.SetPosition(294, 350);
    m_BuddyInputBox.SetTextColor(255, 255, 230, 210);
    m_BuddyInputBox.SetBackColor(0, 45, 45, 45);
    m_BuddyInputBox.SetOption(UIOPTION_NUMBERONLY | UIOPTION_ENTERIMECHKOFF);

    SetFocus(g_hWnd);
}

CUISlideHelp::CUISlideHelp()
{
    m_fMaxMoveSpeed    = 2.5f;
    m_dwSlideTextColor = 0;
    m_dwTimer          = 0;
    m_hFont            = nullptr;
    m_bBlink           = FALSE;
}

CUISlideHelp::~CUISlideHelp() {}

void CUISlideHelp::Init(BOOL bBold, BOOL bBlink)
{
    if (bBold == TRUE)
    {
        m_hFont = g_hFontBold;
    }
    else
    {
        m_hFont = g_hFont;
    }

    m_bBlink = bBlink;

    m_dwCurrentSecond = 10;
    m_dwTimer         = timeGetTime();

    memset(m_szSlideTextA, 0, sizeof(m_szSlideTextA));
    memset(m_szSlideTextB, 0, sizeof(m_szSlideTextB));

    m_fMovePosition = (float)REFERENCE_WIDTH;
    m_fMoveAccel    = 1.0f;
    m_fMoveSpeed    = 0;
    m_iCutLength    = 0;
    m_iCutSize      = 0;
    m_pszSlideText  = m_szSlideTextA;
    m_iFontHeight   = 0;
    m_iAlphaRate    = 0;
}

BOOL CUISlideHelp::DoMouseAction()
{
    return FALSE;
}

BOOL CUISlideHelp::HaveText()
{
    return (m_pszSlideText[0] == '\0' || (int)wcslen(m_pszSlideText) < m_iCutLength);
}

int g_iNoticeInverse = 0;

void CUISlideHelp::DrawSlideBackground()
{
    EnableAlphaTest();
    glColor4ub(0, 0, 0, (m_iAlphaRate > 180 ? m_iAlphaRate : (std::max)(0.f, m_iAlphaRate - 25.f)));

    RenderColor(0, m_iPos_y - 3, WindowWidth, 1);
    RenderColor(0, m_iPos_y + m_iFontHeight + 2, WindowWidth, 1);
    glColor4ub(0, 0, 0, (std::max)(0.f, m_iAlphaRate - 25.f));
    RenderColor(0, m_iPos_y - 2, WindowWidth, m_iFontHeight + 4);

    EndRenderColor();
}
void CUISlideHelp::Render(BOOL bForceFadeOut)
{
    if (g_pOption->IsSlideHelp() == false)
    {
        return;
    }

    BOOL bFadeOut = FALSE;

    if (m_pszSlideText[0] == '\0' || (int)wcslen(m_pszSlideText) < m_iCutLength)
    {
        bFadeOut = TRUE;
    }
    else if (bForceFadeOut == TRUE)
    {
        bFadeOut = TRUE;
    }

    if (bFadeOut == FALSE)
    {
        m_iAlphaRate += 30.f * FPS_ANIMATION_FACTOR;
        m_iAlphaRate = std::min<float>(m_iAlphaRate, 205.f);
    }
    else
    {
        m_iAlphaRate -= 30 * FPS_ANIMATION_FACTOR;
        m_iAlphaRate = std::max<float>(m_iAlphaRate, 0.f);
    }

    if (m_iAlphaRate <= 0)
    {
        return;
    }

    DrawSlideBackground();

    if (bFadeOut == TRUE && bForceFadeOut == FALSE)
    {
        DisableAlphaBlend();
        return;
    }

    g_pRenderText->SetFont(m_hFont);
    SlideMove();

    if (m_iFontHeight == 0)
    {
        SIZE TextSize = {0, 0};
        MuGameTextExtent(g_pRenderText->GetFontDC(), L"Z", 1, &TextSize);
        m_iFontHeight = TextSize.cy /= g_fScreenRate_y;

        if (GetPosition_y() >= m_iFontHeight)
        {
            SetPosition(GetPosition_x(), GetPosition_y() - m_iFontHeight);
        }
    }

    g_pRenderText->SetTextColor(m_dwSlideTextColor & 0x00FFFFFF);

    BYTE byAlpha = m_dwSlideTextColor >> 24;
    byAlpha      = static_cast<float>(byAlpha) *
              ((m_iAlphaRate > 180 ? m_iAlphaRate : (std::max)(0.f, m_iAlphaRate - 25.f)) + 50) / 255.0f;
    if (const auto frac = WorldTime - static_cast<long>(WorldTime); m_bBlink == TRUE && frac < 0.5)
    {
        byAlpha /= 2;
    }

    g_pRenderText->SetTextColor(g_pRenderText->GetTextColor() + (byAlpha << 24));
    g_pRenderText->SetBgColor(0);
    g_pRenderText->RenderText(static_cast<int>(m_fMovePosition), m_iPos_y, m_pszSlideText);
    DisableAlphaBlend();

    ComputeSpeed();

    ++g_iNoticeInverse;
}

void CUISlideHelp::SlideMove()
{
    if (m_iCutSize == 0)
    {
        m_iCutSize = CheckCutSize(m_pszSlideText, 4);
        m_iCutSize /= g_fScreenRate_x;
    }

    if (m_fMovePosition < m_iCutSize * -1)
    {
        memset(m_pszSlideText, 0, sizeof(wchar_t) * SLIDE_TEXT_LENGTH);
        m_fMovePosition = (float)REFERENCE_WIDTH;
        m_iCutSize      = CheckCutSize(m_pszSlideText, 4);
        m_iCutSize /= g_fScreenRate_x;
    }
}

void CUISlideHelp::ComputeSpeed()
{
    if (::CheckMouseIn(0, m_iPos_y - 3, WindowWidth, m_iFontHeight + 6) == FALSE)
    {
        m_fMoveAccel = 1.0f;
    }
    else
    {
        m_fMoveAccel = -1.0f;
    }

    m_fMoveSpeed += m_fMoveAccel * FPS_ANIMATION_FACTOR;
    if (m_fMoveSpeed >= m_fMaxMoveSpeed)
    {
        m_fMoveSpeed = m_fMaxMoveSpeed;
    }
    else if (m_fMoveSpeed < 0)
    {
        m_fMoveSpeed = 0;
    }

    m_fMovePosition -= m_fMoveSpeed * FPS_ANIMATION_FACTOR;
}

BOOL CUISlideHelp::AddSlideText(const wchar_t* pszNewText, DWORD dwTextColor)
{
    if (pszNewText == nullptr || pszNewText[0] == L'\0')
        return TRUE;
    if (m_pszSlideText == nullptr)
        return FALSE;

    const size_t curLen = wcslen(m_pszSlideText);
    const size_t newLen = wcslen(pszNewText);
    if (curLen > 0 && curLen + newLen >= SLIDE_TEXT_LENGTH)
        return FALSE;

    m_dwSlideTextColor = dwTextColor;
    g_pRenderText->SetFont(m_hFont);
    wcsncat_s(m_pszSlideText, SLIDE_TEXT_LENGTH, pszNewText, _TRUNCATE);
    return TRUE;
}

int CUISlideHelp::CheckCutSize(const wchar_t* pszSource, int iNeedValue)
{
    if (pszSource == nullptr || pszSource[0] == L'\0')
        return 0;

    auto iLength   = wcslen(pszSource);
    int  iMove     = 2;  // might be 4, too
    int  iTextSize = 0;
    for (int i = 0; i < iLength;)
    {
        iTextSize = i;
        if (i + iMove > iNeedValue)
        {
            break;
        }
        else
        {
            i += iMove;
        }
    }
    m_iCutLength = iTextSize;

    SIZE TextSize = {0, 0};
    MuGameTextExtent(g_pRenderText->GetFontDC(), pszSource, m_iCutLength, &TextSize);
    return TextSize.cx;
}

void CUISlideHelp::SetScrollSpeed(float fSpeed)
{
    if (fSpeed <= 0)
    {
        fSpeed = 2.5f;
    }

    m_fMaxMoveSpeed = fSpeed * g_fScreenRate_x;
}

void CUISlideHelp::AddSlide(int iLoopCount, int iLoopDelay, const wchar_t* pszText, int iType, float fSpeed,
                            DWORD dwTextColor)
{
    if (SceneFlag != MAIN_SCENE)
        return;
    if (pszText == nullptr || pszText[0] == '\0')
        return;
    if (iLoopCount <= 0 || iLoopCount > 30)
        return;
    size_t iLength = wcslen(pszText);

    SLIDE_QUEUE_DATA slidedata;
    slidedata.m_iType   = iType;
    slidedata.m_pszText = new wchar_t[iLength + 1]();
    wcsncpy_s(slidedata.m_pszText, iLength + 1, pszText, _TRUNCATE);
    slidedata.m_fSpeed      = fSpeed;
    slidedata.m_dwTextColor = dwTextColor;
    slidedata.m_bLastData   = FALSE;

    for (int i = 0; i < iLoopCount; ++i)
    {
        if (i + 1 == iLoopCount)
        {
            slidedata.m_bLastData = TRUE;
        }

        if (iType == 1)
        {
            m_SlideQueue.insert(std::pair<DWORD, SLIDE_QUEUE_DATA>(0, slidedata));
        }
        else
        {
            m_SlideQueue.insert(std::pair<DWORD, SLIDE_QUEUE_DATA>(m_dwCurrentSecond + i * iLoopDelay, slidedata));
        }
    }
}

void CUISlideHelp::CheckTime()
{
    DWORD dwCheckTime = timeGetTime();
    if (dwCheckTime > m_dwTimer + 1000)
    {
        m_dwTimer = timeGetTime();
        ++m_dwCurrentSecond;
    }
}

void CUISlideHelp::ManageSlide()
{
    BOOL bFadeOut = FALSE;

    if (m_pszSlideText[0] == '\0' || (int)wcslen(m_pszSlideText) < m_iCutLength)
    {
        bFadeOut = TRUE;
    }
    if (bFadeOut == FALSE)
    {
        return;
    }

    CheckTime();
    for (m_SlideQueueIter = m_SlideQueue.begin(); m_SlideQueueIter != m_SlideQueue.end(); ++m_SlideQueueIter)
    {
        if (m_SlideQueueIter->first > m_dwCurrentSecond)
            break;
        else
        {
            if (m_SlideQueueIter->second.m_iType == -1 && m_SlideQueueIter->first + 60 < m_dwCurrentSecond)
                ;
            else if (AddSlideText(m_SlideQueueIter->second.m_pszText, m_SlideQueueIter->second.m_dwTextColor) == FALSE)
                break;

            SetScrollSpeed(m_SlideQueueIter->second.m_fSpeed);
            if (m_SlideQueueIter->second.m_bLastData == TRUE)
            {
                delete[] m_SlideQueueIter->second.m_pszText;
                m_SlideQueueIter->second.m_pszText = nullptr;
            }
            m_SlideQueue.erase(m_SlideQueueIter);
            break;
        }
    }
}

CSlideHelpMgr::CSlideHelpMgr()
{
    m_iCreateDelay    = 10;
    m_fHelpSlideSpeed = 2.5f;
}

CSlideHelpMgr::~CSlideHelpMgr()
{
    // The slide-help timer's callback captures this; kill it so it cannot fire
    // on a destroyed instance.
    Core::Time::FrameTimerScheduler::Instance().Kill(SLIDEHELP_TIMER);
    ClearSlideText();
}

void CSlideHelpMgr::Init()
{
    m_HelpSlide.Init();
    m_NoticeSlide.Init(TRUE, FALSE);

    m_HelpSlide.SetPosition(0, 0);
    m_NoticeSlide.SetPosition(0, 0);
    //m_HelpSlide.SetPosition(0, 429);
    //m_NoticeSlide.SetPosition(0, 429);

    extern bool g_bWndActive;
    Core::Time::FrameTimerScheduler::Instance().SetRepeating(SLIDEHELP_TIMER, m_iCreateDelay * 1000, [this] {
        if (g_bWndActive)
            CreateSlideText();
    });
    CreateSlideText();
}

void CSlideHelpMgr::Render()
{
    if (m_NoticeSlide.HaveText() == FALSE)
    {
        m_HelpSlide.Render(TRUE);
    }
    else if (m_NoticeSlide.GetAlphaRate() <= 0)
    {
        m_HelpSlide.Render();
    }

    if (m_HelpSlide.GetAlphaRate() <= 0)
    {
        m_NoticeSlide.Render();
    }
}

void CSlideHelpMgr::CreateSlideText()
{
    if (SceneFlag != MAIN_SCENE)
        return;
    if (g_pOption->IsSlideHelp() == false)
    {
        return;
    }
    if (m_HelpSlide.GetAlphaRate() > 0)
        return;

    int iLevel = CharacterMachine->Character.Level;

    const wchar_t* pszNewText = GetSlideText(iLevel);

    AddSlide(1, 0, pszNewText, 1, m_fHelpSlideSpeed);
}

void CSlideHelpMgr::OpenSlideTextFile(const wchar_t* szFileName)
{
    for (int i = 0; i < SLIDE_LEVEL_MAX; ++i)
    {
        if (!m_SlideTextList[i].empty())
        {
            ClearSlideText();
            break;
        }
    }

    FILE* fp = _wfopen(szFileName, L"rb");
    if (fp == nullptr)
    {
        wchar_t Text[256];
        mu_swprintf(Text, L"%ls - File not exist.", szFileName);
        g_ErrorReport.Write(Text);
        MessageBox(g_hWnd, Text, nullptr, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return;
    }

    SLIDEHELP SlideHelp = {};
    if (fread(&SlideHelp, sizeof(SLIDEHELP), 1, fp) != 1)
    {
        fclose(fp);
        return;
    }
    BuxConvert((BYTE*)&SlideHelp, sizeof(SLIDEHELP));
    fclose(fp);

    SetCreateDelay(SlideHelp.iCreateDelay);
    m_fHelpSlideSpeed = SlideHelp.fSpeed;

    for (int i = 0; i < SLIDE_LEVEL_MAX; ++i)
    {
        m_iLevelCap[i]   = SlideHelp.SlideHelp[i].iLevel;
        m_iTextNumber[i] = SlideHelp.SlideHelp[i].iNumber;
        if (m_iTextNumber[i] < 0 || m_iTextNumber[i] >= 32)
            m_iTextNumber[i] = 0;  // #MG-09: clamp count to szSlideHelpText[32]
        for (int j = 0; j < m_iTextNumber[i]; ++j)
        {
            auto& charText                        = SlideHelp.SlideHelp[i].szSlideHelpText[j];
            charText[_countof(charText) - 1]      = '\0';
            int iLength                           = MultiByteToWideChar(CP_UTF8, 0, charText, -1, 0, 0);
            if (iLength <= 0)
                continue;
            auto pszText = new wchar_t[iLength + 1]();
            MultiByteToWideChar(CP_UTF8, 0, charText, -1, pszText, iLength);
            m_SlideTextList[i].push_back(pszText);
        }
    }
}

void CSlideHelpMgr::ClearSlideText()
{
    for (int i = 0; i < SLIDE_LEVEL_MAX; ++i)
    {
        m_iLevelCap[i]   = 0;
        m_iTextNumber[i] = 0;
        for (m_SlideTextListIter = m_SlideTextList[i].begin(); m_SlideTextListIter != m_SlideTextList[i].end();
             ++m_SlideTextListIter)
        {
            if (*m_SlideTextListIter != nullptr)
            {
                delete[] *m_SlideTextListIter;
                *m_SlideTextListIter = nullptr;
            }
        }
        m_SlideTextList[i].clear();
    }
}

const wchar_t* CSlideHelpMgr::GetSlideText(int iLevel)
{
    int iHelpType = -1;
    for (int i = 0; i < SLIDE_LEVEL_MAX; ++i)
    {
        if (iLevel <= m_iLevelCap[i])
        {
            iHelpType = i;
            break;
        }
    }
    if (iHelpType == -1)
        return nullptr;
    if (m_iTextNumber[iHelpType] == 0)
        return nullptr;

    int iRandom = rand() % m_iTextNumber[iHelpType];

    if ((unsigned int)iRandom >= m_SlideTextList[iHelpType].size())
        return nullptr;

    m_SlideTextListIter = m_SlideTextList[iHelpType].begin();
    for (int i = 0; i < iRandom; ++i)
        ++m_SlideTextListIter;

    return *m_SlideTextListIter;
}

void CSlideHelpMgr::AddSlide(int iLoopCount, int iLoopDelay, const wchar_t* pszText, int iType, float fSpeed,
                             DWORD dwTextColor)
{
    if (SceneFlag != MAIN_SCENE)
        return;
    if (pszText == nullptr || pszText[0] == '\0')
        return;
    if (iLoopCount > 30)
        return;

    switch (iType)
    {
        case 2:
        case 1:
        case 0:
            m_HelpSlide.AddSlide(iLoopCount, iLoopDelay, pszText, iType - 1, fSpeed, dwTextColor);
            break;
        case 5:
        case 4:
        case 3:
            m_NoticeSlide.AddSlide(iLoopCount, iLoopDelay, pszText, iType - 4, fSpeed, dwTextColor);
            break;
        default:
            break;
    };
}

void CSlideHelpMgr::ManageSlide()
{
    m_NoticeSlide.ManageSlide();
    m_HelpSlide.ManageSlide();
}

BOOL CSlideHelpMgr::IsIdle()
{
    return (m_NoticeSlide.HaveText() && m_HelpSlide.HaveText());
}

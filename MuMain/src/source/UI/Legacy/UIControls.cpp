// Purpose: UI Controls behavior and layout.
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
#include "UI/Legacy/TextInputComposition.h"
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

DWORD g_dwBKConv      = IME_CMODE_ALPHANUMERIC;
DWORD g_dwBKSent      = IME_SMODE_NONE;
BOOL  g_bForceIMEConv = FALSE;
BOOL  g_bForceIMESent = FALSE;
BOOL  g_bBKOpenState  = TRUE;
BOOL  g_bIMEBlock     = FALSE;

void SaveIMEStatus()
{
    HIMC hIMC = ImmGetContext(g_hWnd);
    ImmGetConversionStatus(hIMC, &g_dwBKConv, &g_dwBKSent);
    ImmSetConversionStatus(hIMC, IME_CMODE_ALPHANUMERIC, IME_SMODE_NONE);
    ImmReleaseContext(g_hWnd, hIMC);
}

void RestoreIMEStatus()
{
    HIMC hIMC = ImmGetContext(g_hWnd);
    ImmSetConversionStatus(hIMC, g_dwBKConv, g_dwBKSent);
    ImmReleaseContext(g_hWnd, hIMC);
}

void CheckTextInputBoxIME(int iMode)
{
    if (g_bIMEBlock == FALSE)
        return;
    if (iMode & IME_CONVERSIONMODE)
    {
        if (/*InputEnable == false && */ g_bForceIMEConv == TRUE)
        {
            g_bForceIMEConv = FALSE;
            return;
        }

        HIMC hIMC = ImmGetContext(g_hWnd);

        DWORD dwConv, dwSent;
        ImmGetConversionStatus(hIMC, &dwConv, &dwSent);
        if (dwConv != IME_CMODE_ALPHANUMERIC)
        {
            g_dwBKConv      = dwConv;
            g_bForceIMEConv = TRUE;
            ImmSetConversionStatus(hIMC, IME_CMODE_ALPHANUMERIC, IME_SMODE_NONE);
        }

        ImmReleaseContext(g_hWnd, hIMC);
        //		g_bForceIMEConv = FALSE;
    }
    if (iMode & IME_SENTENCEMODE)
    {
        if (/*InputEnable == false && */ g_bForceIMESent == TRUE)
        {
            g_bForceIMESent = FALSE;
            return;
        }

        HIMC  hIMC = ImmGetContext(g_hWnd);
        DWORD dwConv, dwSent;
        ImmGetConversionStatus(hIMC, &dwConv, &dwSent);
        if (dwSent != IME_SMODE_NONE)
        {
            g_dwBKSent      = dwSent;
            g_bForceIMESent = TRUE;
            ImmSetConversionStatus(hIMC, IME_CMODE_ALPHANUMERIC, IME_SMODE_NONE);
        }
        ImmReleaseContext(g_hWnd, hIMC);
        //		g_bForceIMESent = FALSE;
    }
}

CUITextInputBox* CUITextInputBox::s_pFocusedPortable    = nullptr;
bool             CUITextInputBox::s_bTextInputRequested = false;

CUITextInputBox::CUITextInputBox()
{
    m_hParentWnd = nullptr;

    m_dwTextColor       = _ARGB(255, 255, 255, 255);
    m_dwBackColor       = _ARGB(255, 0, 0, 0);
    m_dwSelectBackColor = _ARGB(255, 150, 150, 150);

    m_caretTimer.ResetTimer();

    m_bLock          = FALSE;
    m_bPasswordInput = FALSE;

    SetPosition(193, 422);

    m_pTabTarget             = nullptr;
    m_bUseMultiLine          = FALSE;
    m_bScrollBtnClick        = FALSE;
    m_bScrollBarClick        = FALSE;
    m_iNumLines              = 0;
    m_fScrollBarWidth        = 0;
    m_fScrollBarRange_top    = 0;
    m_fScrollBarRange_bottom = 0;
    m_fScrollBarHeight       = 0;
    m_fScrollBarPos_y        = 0;
    m_fScrollBarClickPos_y   = 0;
}

CUITextInputBox::~CUITextInputBox()
{
    if (s_pFocusedPortable == this)
        ReleaseFocus();
}

void CUITextInputBox::GetText(wchar_t* pszText, int iGetLength)
{
    if (pszText == nullptr || iGetLength <= 0)
        return;
    // Copy only as many characters as the text actually has (capped at the
    // caller's length), then terminate right after. The previous wcsncpy form
    // zero-padded all the way to iGetLength-1 and wrote the terminator at
    // [iGetLength-1], so it always touched iGetLength wchar_t even for a short
    // string - overflowing every caller whose buffer is smaller than the default
    // iGetLength (MAX_TEXT_LENGTH = 255). That smashed the stack on Linux, where
    // wchar_t is 4 bytes (e.g. guild creation's tempText[100], #462).
    size_t copyLen = m_portableText.size();
    if (copyLen > static_cast<size_t>(iGetLength - 1))
        copyLen = static_cast<size_t>(iGetLength - 1);
    wmemcpy(pszText, m_portableText.c_str(), copyLen);
    pszText[copyLen] = L'\0';
}

void CUITextInputBox::SetText(const wchar_t* pszText)
{
    std::wstring wstrText = (pszText != nullptr) ? std::wstring(pszText) : std::wstring();
    if (wstrText.length() > MAX_TEXT_LENGTH)
        return;

    if (m_iMaxLength > 0 && static_cast<int>(wstrText.length()) > m_iMaxLength)
        wstrText.resize(m_iMaxLength);
    m_portableText  = wstrText;
    m_iCaret        = static_cast<int>(m_portableText.length());
    m_iSelAnchor    = m_iCaret;
    m_iFirstVisible = 0;
}

void CUITextInputBox::SetTextLimit(int iLimit)
{
    m_iMaxLength = iLimit;
}

void CUITextInputBox::SetSize(int iWidth, int iHeight)
{
    if (iWidth == 0 || iHeight == 0)
        return;

    // The field renders through g_pRenderText, so size is the only state to keep.
    m_iWidth  = iWidth;
    m_iHeight = iHeight;
}

void CUITextInputBox::Init(HWND hWnd, int iWidth, int iHeight, int iMaxLength, BOOL bIsPassword)
{
    m_hParentWnd     = hWnd;
    m_bPasswordInput = bIsPassword;
    m_iMaxLength     = iMaxLength;
    m_portableText.clear();
    m_iCaret        = 0;
    m_iSelAnchor    = 0;
    m_iFirstVisible = 0;
    SetSize(iWidth, iHeight);
    m_caretTimer.ResetTimer();
#ifdef PBG_ADD_INGAMESHOPMSGBOX
    m_bUseScrollbarRender = true;
#endif  //PBG_ADD_INGAMESHOPMSGBOX
}

void CUITextInputBox::SetState(int iState)
{
    m_iState = iState;
    // A hidden or disabled box must not keep keyboard focus, or the SDL loop would keep
    // routing input to an invisible field.
    if ((m_iState == UISTATE_HIDE || m_iState == UISTATE_DISABLE) && s_pFocusedPortable == this)
    {
        m_composition.clear();
        ReleaseFocus();
    }
}

void CUITextInputBox::GiveFocus(BOOL SelectText, bool requestKeyboard)
{
    if (m_bLock || m_iState == UISTATE_HIDE || m_iState == UISTATE_DISABLE)
        return;

    if (s_pFocusedPortable != nullptr && s_pFocusedPortable != this)
        UI::TextInputComposition::ClearPreedit(s_pFocusedPortable->m_composition);

    s_pFocusedPortable    = this;
    s_bTextInputRequested = requestKeyboard;
    g_dwKeyFocusUIID      = GetUIID();
    UI::TextInputComposition::ClearPreedit(m_composition);
    m_caretTimer.ResetTimer();

    const int iLength = static_cast<int>(m_portableText.length());
    if (SelectText == TRUE)
    {
        m_iSelAnchor = 0;
        m_iCaret     = iLength;
    }
    else
    {
        m_iCaret     = iLength;
        m_iSelAnchor = iLength;
    }
}

// Symmetric counterpart to GiveFocus(): drops keyboard focus from the focused
// portable text field without hiding or destroying it. GiveFocus() sets both
// s_pFocusedPortable and g_dwKeyFocusUIID, so release both here (clearing the
// key-focus id only while it still points at this field, to avoid stomping
// another widget), letting the field hand focus back to the game window while
// staying visible.
void CUITextInputBox::ReleaseFocus()
{
    s_bTextInputRequested = false;
    if (s_pFocusedPortable != nullptr)
    {
        UI::TextInputComposition::ClearPreedit(s_pFocusedPortable->m_composition);
        if (g_dwKeyFocusUIID == s_pFocusedPortable->GetUIID())
        {
            g_dwKeyFocusUIID = 0;
        }
        s_pFocusedPortable = nullptr;
    }
}

bool CUITextInputBox::ConsumeTextInputRequest()
{
    const bool requested  = s_bTextInputRequested;
    s_bTextInputRequested = false;
    return requested;
}

void CUITextInputBox::Render()
{
    if (m_iState == UISTATE_HIDE)
        return;
    RenderPortable();
}

void CUITextInputBox::RenderPortableScrollbar(int iTotalLines, int iVisibleLines)
{
    const float fLineNum  = (iTotalLines > 0) ? static_cast<float>(iTotalLines) : 1.0f;
    const float fLineRate = static_cast<float>(iVisibleLines) / fLineNum;
    const float fPosRate  = static_cast<float>(m_iScrollLine) / fLineNum;

    m_fScrollBarWidth        = 13;
    m_fScrollBarRange_top    = m_iPos_y + 9;
    m_fScrollBarRange_bottom = m_iPos_y + m_iHeight - 9;
    m_fScrollBarHeight       = (m_fScrollBarRange_bottom - m_fScrollBarRange_top) * (fLineRate > 1 ? 1 : fLineRate);
    m_fScrollBarPos_y =
        m_fScrollBarRange_top + (m_fScrollBarRange_bottom - m_fScrollBarRange_top) * (fPosRate > 1 ? 1 : fPosRate);

    if (MouseLButtonPush && ::CheckMouseIn(m_iPos_x + m_iWidth - m_fScrollBarWidth, m_iPos_y - 4, 13.0f, 13.0f) == TRUE)
        RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth, (float)m_iPos_y - 4,
                     13.0f, 13.0f, 13.0f / 16.0f, 29.0f / 32.0f, -13.0f / 16.0f, -13.0f / 32.0f);
    else
        RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth, (float)m_iPos_y - 4,
                     13.0f, 13.0f, 0.0f, 3.0f / 32.0f, 13.0f / 16.0f, 13.0f / 32.0f);  // up

    if (MouseLButtonPush &&
        ::CheckMouseIn(m_iPos_x + m_iWidth - m_fScrollBarWidth, m_iPos_y + m_iHeight - 9, 13.0f, 13.0f) == TRUE)
        RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth,
                     (float)m_iPos_y + m_iHeight - 9, 13.0f, 13.0f, 13.0f / 16.0f, 16.0f / 32.0f, -13.0f / 16.0f,
                     -13.0f / 32.0f);
    else
        RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth,
                     (float)m_iPos_y + m_iHeight - 9, 13.0f, 13.0f, 0.0f, 16.0f / 32.0f, 13.0f / 16.0f,
                     13.0f / 32.0f);  // down

    EnableAlphaTest();
    SetLineColor(2);
    RenderColor((float)m_iPos_x + m_iWidth - m_fScrollBarWidth, m_fScrollBarRange_top, 1.0f,
                (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    RenderColor((float)m_iPos_x + m_iWidth - 1, m_fScrollBarRange_top, 1.0f,
                (float)m_fScrollBarRange_bottom - m_fScrollBarRange_top);
    EndRenderColor();
    DisableAlphaBlend();

    RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 1, m_fScrollBarPos_y,
                 m_fScrollBarWidth - 1, m_fScrollBarHeight, 0.0f, 1.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
    RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 1, m_fScrollBarPos_y,
                 m_fScrollBarWidth - 2, 1, 0.0f, 0.0f / 32.0f, 11.0f / 16.0f, 1.0f / 32.0f);
    RenderBitmap(BITMAP_INTERFACE_EX + 12, (float)m_iPos_x + m_iWidth - m_fScrollBarWidth + 1,
                 m_fScrollBarPos_y + m_fScrollBarHeight, m_fScrollBarWidth - 2, 1, 0.0f, 2.0f / 32.0f, 11.0f / 16.0f,
                 1.0f / 32.0f);
}

void CUITextInputBox::SetFont(HFONT hFont)
{
    if (hFont == nullptr)
        return;

    if (hFont == g_hFontBold)
        m_fontKind = PortableFontKind::Bold;
    else if (hFont == g_hFontBig)
        m_fontKind = PortableFontKind::Big;
    else if (hFont == g_hFixFont)
        m_fontKind = PortableFontKind::Fix;
    else
        m_fontKind = PortableFontKind::Default;
}

BOOL CUITextInputBox::DoPortableMouse()
{
    g_pRenderText->SetFont(CurrentFont());
    const int iLineHeight = LineHeightPx();

    // Thumb drag in progress: track the mouse until the button is released.
    if (m_bUseMultiLine && GetState() == UISTATE_SCROLL)
    {
        if (MouseLButtonPush)
        {
            MouseOnWindow = true;
            std::vector<PortableLine> lines;
            LayoutLines(BuildDisplay(), lines);
            const float range  = m_fScrollBarRange_bottom - m_fScrollBarRange_top;
            const float rel    = (float)MouseY - m_fScrollBarClickPos_y - m_fScrollBarRange_top;
            int         target = (range > 0.f) ? static_cast<int>((rel / range) * lines.size() + 0.5f) : 0;
            const int   iMaxScroll =
                (static_cast<int>(lines.size()) > m_iNumLines) ? (static_cast<int>(lines.size()) - m_iNumLines) : 0;
            if (target < 0)
                target = 0;
            if (target > iMaxScroll)
                target = iMaxScroll;
            m_iScrollLine = target;
        }
        else
        {
            SetState(UISTATE_NORMAL);
            if (g_dwActiveUIID == GetUIID())
                g_dwActiveUIID = 0;
        }
        return TRUE;
    }

    if (::CheckMouseIn(m_iPos_x, m_iPos_y - 4, m_iWidth, m_iHeight + 8) == FALSE)
        return FALSE;

    MouseOnWindow = true;
    if (GetState() != UISTATE_NORMAL)
        return TRUE;

    // Mouse wheel scrolls a multiline box.
    if (m_bUseMultiLine && MouseWheel != 0)
    {
        m_iScrollLine -= MouseWheel;
        if (m_iScrollLine < 0)
            m_iScrollLine = 0;
    }

    if (!MouseLButtonPush)
        return TRUE;

    // Scrollbar hit testing (multiline only; geometry set during render).
    if (m_bUseMultiLine)
    {
        if (::CheckMouseIn(m_iPos_x + m_iWidth - 15, m_iPos_y - 4, 13, 13))
        {
            if (m_iScrollLine > 0)
                --m_iScrollLine;
            return TRUE;
        }
        if (::CheckMouseIn(m_iPos_x + m_iWidth - 15, m_iPos_y + m_iHeight - 9, 13, 13))
        {
            ++m_iScrollLine;  // clamped on next render
            return TRUE;
        }
        if (::CheckMouseIn(m_iPos_x + m_iWidth - 14, m_fScrollBarPos_y, m_fScrollBarWidth, m_fScrollBarHeight))
        {
            if (g_dwActiveUIID == 0)
            {
                g_dwActiveUIID = GetUIID();
                SetState(UISTATE_SCROLL);
                m_fScrollBarClickPos_y = MouseY - m_fScrollBarPos_y;
            }
            return TRUE;
        }
    }

    // Click in the text area: focus and place the caret at the click.
    GiveFocus(FALSE);
    MouseUpdateTime    = 0;
    MouseUpdateTimeMax = 6;

    const std::wstring display = BuildDisplay();
    const int          targetX = MouseX - m_iPos_x;
    int                idx;
    if (m_bUseMultiLine)
    {
        std::vector<PortableLine> lines;
        LayoutLines(display, lines);
        int li = (iLineHeight > 0) ? m_iScrollLine + (MouseY - m_iPos_y) / iLineHeight : 0;
        if (li < 0)
            li = 0;
        if (li >= static_cast<int>(lines.size()))
            li = static_cast<int>(lines.size()) - 1;
        idx = IndexAtLineX(display, lines[li], targetX);
    }
    else
    {
        // Single line scrolls horizontally; map against the visible window.
        const PortableLine line{m_iFirstVisible, static_cast<int>(display.length())};
        idx = IndexAtLineX(display, line, targetX);
    }
    m_iCaret     = idx;
    m_iSelAnchor = idx;
    return TRUE;
}

BOOL CUITextInputBox::DoMouseAction()
{
    if (m_bLock || GetState() == UISTATE_HIDE || GetState() == UISTATE_DISABLE)
        return FALSE;

    if (GetState() == UISTATE_NORMAL)
    {
        Core::Input::FocusNavigator::Instance().Register(this, GetUIID(), static_cast<float>(m_iPos_x),
                                                         static_cast<float>(m_iPos_y - 4), static_cast<float>(m_iWidth),
                                                         static_cast<float>(m_iHeight + 8));
    }
    return DoPortableMouse();
}

namespace
{
constexpr int CARET_BLINK_MS = 530;  // half-period of the caret blink
constexpr int CARET_WIDTH_PX = 2;    // caret bar width in reference pixels
}

HFONT CUITextInputBox::CurrentFont() const
{
    switch (m_fontKind)
    {
        case PortableFontKind::Bold:
            return g_hFontBold;
        case PortableFontKind::Big:
            return g_hFontBig;
        case PortableFontKind::Fix:
            return g_hFixFont;
        default:
            return g_hFont;
    }
}

int CUITextInputBox::MeasureWidth(const wchar_t* pszText, int iLength) const
{
    if (pszText == nullptr || iLength <= 0)
        return 0;
    g_pRenderText->SetFont(CurrentFont());

    SIZE sz = {0, 0};
    MuGameTextExtent(g_pRenderText->GetFontDC(), pszText, iLength, &sz);
    return (g_fScreenRate_x > 0.f) ? static_cast<int>(sz.cx / g_fScreenRate_x) : sz.cx;
}

void CUITextInputBox::MoveCaret(int iNewCaret, bool bExtendSelection)
{
    const int iLength = static_cast<int>(m_portableText.length());
    if (iNewCaret < 0)
        iNewCaret = 0;
    if (iNewCaret > iLength)
        iNewCaret = iLength;

    m_iCaret = iNewCaret;
    if (!bExtendSelection)
        m_iSelAnchor = m_iCaret;

    m_caretTimer.ResetTimer();
}

void CUITextInputBox::InsertChar(wchar_t ch)
{
    if (HasSelection())
        DeleteSelection();

    if (m_iMaxLength > 0 && static_cast<int>(m_portableText.length()) >= m_iMaxLength)
        return;

    m_portableText.insert(m_portableText.begin() + m_iCaret, ch);
    ++m_iCaret;
    m_iSelAnchor = m_iCaret;
    m_caretTimer.ResetTimer();
}

void CUITextInputBox::DeleteSelection()
{
    if (!HasSelection())
        return;

    const int iStart = SelectionStart();
    const int iEnd   = SelectionEnd();
    m_portableText.erase(m_portableText.begin() + iStart, m_portableText.begin() + iEnd);
    m_iCaret     = iStart;
    m_iSelAnchor = iStart;
    if (m_iFirstVisible > static_cast<int>(m_portableText.length()))
        m_iFirstVisible = 0;
}

void CUITextInputBox::SelectAll()
{
    m_iSelAnchor = 0;
    m_iCaret     = static_cast<int>(m_portableText.length());
}

std::wstring CUITextInputBox::GetSelectedText() const
{
    if (m_iSelAnchor == m_iCaret)
        return std::wstring();
    const int iStart = (m_iSelAnchor < m_iCaret) ? m_iSelAnchor : m_iCaret;
    const int iEnd   = (m_iSelAnchor < m_iCaret) ? m_iCaret : m_iSelAnchor;
    return m_portableText.substr(iStart, iEnd - iStart);
}

void CUITextInputBox::OnTextEditing(const wchar_t* pszText)
{
    // IME preedit: stored for display only, bounded and never committed to the buffer.
    UI::TextInputComposition::SetPreedit(m_composition, pszText);
    m_caretTimer.ResetTimer();
}

bool CUITextInputBox::GetCaretArea(int& x, int& y, int& w, int& h) const
{
    if (s_pFocusedPortable != this || m_iCaretAreaH <= 0)
        return false;
    x = m_iCaretAreaX;
    y = m_iCaretAreaY;
    w = CARET_WIDTH_PX;
    h = m_iCaretAreaH;
    return true;
}

void CUITextInputBox::OnTextInput(const wchar_t* pszText)
{
    if (pszText == nullptr)
        return;

    // Committed text supersedes any active IME composition.
    m_composition.clear();

    for (const wchar_t* p = pszText; *p != L'\0'; ++p)
    {
        wchar_t ch = static_cast<wchar_t>(g_pMultiLanguage->ConvertFulltoHalfWidthChar(*p));
        if (ch < 0x20)
            continue;  // drop control characters

        if (CheckOption(UIOPTION_NUMBERONLY))
        {
            if (ch < L'0' || ch > L'9')
                continue;
        }
        else if (CheckOption(UIOPTION_SERIALNUMBER))
        {
            if (ch >= L'0' && ch <= L'9')
            {
            }
            else if (ch >= L'A' && ch <= L'Z')
            {
            }
            else if (ch >= L'a' && ch <= L'z')
                ch -= 32;  // force uppercase
            else
                continue;
        }
#ifdef LJH_ADD_RESTRICTION_ON_ID
        else if (CheckOption(UIOPTION_NOLOCALIZEDCHARACTERS))
        {
            if (ch < 33 || ch > 126)
                continue;
        }
#endif  // LJH_ADD_RESTRICTION_ON_ID

        InsertChar(ch);
    }
}

void CUITextInputBox::OnEditKey(int iVirtualKey, bool bCtrl, bool bShift)
{
    // While IME preedit is active, let the IME own navigation/erase/submit keys;
    // only Escape cancels the active preedit cleanly.
    const auto preeditAction =
        UI::TextInputComposition::GuardEditKey(m_composition, iVirtualKey, VK_ESCAPE);
    if (preeditAction != UI::TextInputComposition::PreeditKeyAction::PassThrough)
    {
        if (preeditAction == UI::TextInputComposition::PreeditKeyAction::CancelPreedit)
            m_caretTimer.ResetTimer();
        return;
    }

    m_caretTimer.ResetTimer();

    switch (iVirtualKey)
    {
        case VK_LEFT:
            MoveCaret(m_iCaret - 1, bShift);
            break;
        case VK_RIGHT:
            MoveCaret(m_iCaret + 1, bShift);
            break;
        case VK_HOME:
            if (m_bUseMultiLine)
            {
                std::vector<PortableLine> lines;
                LayoutLines(BuildDisplay(), lines);
                MoveCaret(lines[CaretToLine(lines, m_iCaret)].start, bShift);
            }
            else
            {
                MoveCaret(0, bShift);
            }
            break;
        case VK_END:
            if (m_bUseMultiLine)
            {
                std::vector<PortableLine> lines;
                LayoutLines(BuildDisplay(), lines);
                MoveCaret(lines[CaretToLine(lines, m_iCaret)].end, bShift);
            }
            else
            {
                MoveCaret(static_cast<int>(m_portableText.length()), bShift);
            }
            break;
        case VK_UP:
        case VK_DOWN:
            if (m_bUseMultiLine)
            {
                const std::wstring        display = BuildDisplay();
                std::vector<PortableLine> lines;
                LayoutLines(display, lines);
                const int cur    = CaretToLine(lines, m_iCaret);
                const int target = cur + (iVirtualKey == VK_UP ? -1 : 1);
                if (target >= 0 && target < static_cast<int>(lines.size()))
                {
                    const int caretX = MeasureWidth(display.c_str() + lines[cur].start, m_iCaret - lines[cur].start);
                    MoveCaret(IndexAtLineX(display, lines[target], caretX), bShift);
                }
            }
            break;
        case VK_BACK:
            if (HasSelection())
                DeleteSelection();
            else if (m_iCaret > 0)
            {
                m_portableText.erase(m_portableText.begin() + m_iCaret - 1);
                --m_iCaret;
                m_iSelAnchor = m_iCaret;
            }
            break;
        case VK_DELETE:
            if (HasSelection())
                DeleteSelection();
            else if (m_iCaret < static_cast<int>(m_portableText.length()))
            {
                m_portableText.erase(m_portableText.begin() + m_iCaret);
                m_iSelAnchor = m_iCaret;
            }
            break;
        case VK_RETURN:
            if (IsLocked() == TRUE)
                break;
            // A multiline box inserts a hard line break; a single-line, unlocked box
            // notifies its owning UI window so Enter confirms (e.g. submits the
            // dialog). The login screen instead reads Enter from the global key
            // poll, so the parentless single-line case needs nothing here.
            if (UseMultiline() == TRUE)
            {
                InsertChar(L'\n');
                break;
            }
            if (g_pFriendMenu->IsHotkeyEnable() == TRUE)
                break;
            if (GetParentUIID() != 0)
                g_pWindowMgr->SendUIMessageToWindow(GetParentUIID(), UI_MESSAGE_TEXTINPUT, 0, 0);
            break;
        case VK_TAB:
            if (GetTabTarget() != nullptr && GetTabTarget()->GetState() == UISTATE_NORMAL)
                GetTabTarget()->GiveFocus(TRUE);
            break;
        default:
            break;
    }
}

int CUITextInputBox::LineHeightPx() const
{
    SIZE qSize = {0, 0};
    MuGameTextExtent(g_pRenderText->GetFontDC(), L"Q", 1, &qSize);
    int iLineHeight = (g_fScreenRate_y > 0.f) ? static_cast<int>(qSize.cy / g_fScreenRate_y) : qSize.cy;
    if (iLineHeight <= 0)
        iLineHeight = 1;
    return iLineHeight;
}

int CUITextInputBox::VisibleLineCount(int iLineHeight) const
{
    int n = (iLineHeight > 0) ? (m_iHeight / iLineHeight) : 1;
    return (n < 1) ? 1 : n;
}

// Break the text into displayed lines: a new line starts after every hard '\n'
// and wherever a paragraph exceeds the box width (wrapped at the last space, or
// mid-word when a single word is too long). Each span is [start, end) in buffer
// indices; end excludes the wrapped space or newline.
void CUITextInputBox::LayoutLines(const std::wstring& display, std::vector<PortableLine>& lines) const
{
    lines.clear();
    const int      n = static_cast<int>(display.length());
    const wchar_t* p = display.c_str();

    int paraStart = 0;
    for (int i = 0; i <= n; ++i)
    {
        if (i != n && display[i] != L'\n')
            continue;

        // Wrap the paragraph [paraStart, i).
        int lineStart = paraStart;
        int lastSpace = -1;
        for (int j = paraStart; j < i; ++j)
        {
            if (display[j] == L' ')
                lastSpace = j;
            if (j > lineStart && MeasureWidth(p + lineStart, j + 1 - lineStart) > m_iWidth)
            {
                if (lastSpace > lineStart)
                {
                    lines.push_back({lineStart, lastSpace});
                    lineStart = lastSpace + 1;
                }
                else
                {
                    lines.push_back({lineStart, j});
                    lineStart = j;
                }
                lastSpace = -1;
            }
        }
        lines.push_back({lineStart, i});

        paraStart = i + 1;
    }

    if (lines.empty())
        lines.push_back({0, 0});
}

int CUITextInputBox::CaretToLine(const std::vector<PortableLine>& lines, int iCaret) const
{
    // The caret belongs to the last line whose start is <= caret.
    int result = 0;
    for (int i = 0; i < static_cast<int>(lines.size()); ++i)
    {
        if (lines[i].start <= iCaret)
            result = i;
        else
            break;
    }
    return result;
}

int CUITextInputBox::IndexAtLineX(const std::wstring& display, const PortableLine& line, int targetX) const
{
    int best      = line.start;
    int bestDelta = targetX;  // distance from x=0 at line start
    if (bestDelta < 0)
        bestDelta = -bestDelta;

    const wchar_t* p = display.c_str() + line.start;
    for (int k = line.start + 1; k <= line.end; ++k)
    {
        int x     = MeasureWidth(p, k - line.start);
        int delta = x - targetX;
        if (delta < 0)
            delta = -delta;
        if (delta < bestDelta)
        {
            bestDelta = delta;
            best      = k;
        }
    }
    return best;
}

std::wstring CUITextInputBox::BuildDisplay() const
{
    if (m_bPasswordInput)
        return std::wstring(m_portableText.length(), L'*');
    return m_portableText;
}

void CUITextInputBox::RenderPortable()
{
    if (CurrentFont() == nullptr)
        return;
    g_pRenderText->SetFont(CurrentFont());

    const std::wstring base     = BuildDisplay();
    const int          iBaseLen = static_cast<int>(base.length());
    // Clamp both ends before the substr splice below: a negative index would
    // wrap to a huge size_t and throw std::out_of_range.
    if (m_iCaret < 0)
        m_iCaret = 0;
    else if (m_iCaret > iBaseLen)
        m_iCaret = iBaseLen;
    if (m_iSelAnchor < 0)
        m_iSelAnchor = 0;
    else if (m_iSelAnchor > iBaseLen)
        m_iSelAnchor = iBaseLen;

    // Splice the IME composition (if any) into the displayed text at the caret.
    // It is not committed to m_portableText; the caret and scroll follow its end,
    // and the preview span is underlined. Password fields don't preview.
    const bool   bFocused  = (s_pFocusedPortable == this);
    std::wstring display   = base;
    int          iCaret    = m_iCaret;
    int          compStart = -1, compEnd = -1;
    if (bFocused && !m_composition.empty() && !m_bPasswordInput)
    {
        display   = base.substr(0, m_iCaret) + m_composition + base.substr(m_iCaret);
        compStart = m_iCaret;
        compEnd   = m_iCaret + static_cast<int>(m_composition.length());
        iCaret    = compEnd;
    }

    int iLineHeight = LineHeightPx();
    if (!m_bUseMultiLine && iLineHeight > m_iHeight)
        iLineHeight = m_iHeight;

    // Background fill (shared by both layouts).
    if (CheckOption(UIOPTION_PAINTBACK))
    {
        EnableAlphaTest();
        glColor4f(0.f, 0.f, 0.f, 1.f);
        RenderColor(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight);
        EndRenderColor();
    }
    else if (GetAlpha(m_dwBackColor) > 0)
    {
        EnableAlphaTest();
        glColor4ub(GetRed(m_dwBackColor), GetGreen(m_dwBackColor), GetBlue(m_dwBackColor), GetAlpha(m_dwBackColor));
        RenderColor(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight);
        EndRenderColor();
    }

    if (m_bUseMultiLine)
        RenderPortableMultiline(display, iCaret, iLineHeight, compStart, compEnd);
    else
        RenderPortableSingleLine(display, iCaret, iLineHeight, compStart, compEnd);
}

void CUITextInputBox::RenderPortableSingleLine(const std::wstring& display, int iCaret, int iLineHeight, int compStart,
                                               int compEnd)
{
    const int iLength = static_cast<int>(display.length());
    if (iCaret < 0)
        iCaret = 0;
    else if (iCaret > iLength)
        iCaret = iLength;

    // Horizontal scroll: never start past the caret, advance until it fits, then
    // recede left so deleting / moving left brings hidden text back into view.
    if (m_iFirstVisible > iCaret)
        m_iFirstVisible = iCaret;
    if (m_iFirstVisible < 0)
        m_iFirstVisible = 0;
    while (m_iFirstVisible < iCaret &&
           MeasureWidth(display.c_str() + m_iFirstVisible, iCaret - m_iFirstVisible) > m_iWidth)
    {
        ++m_iFirstVisible;
    }
    while (m_iFirstVisible > 0 &&
           MeasureWidth(display.c_str() + m_iFirstVisible - 1, iLength - (m_iFirstVisible - 1)) <= m_iWidth)
    {
        --m_iFirstVisible;
    }

    // Selection highlight (suppressed while an IME composition is active).
    if (compStart < 0 && HasSelection())
    {
        const int iSelStart = SelectionStart();
        const int iSelEnd   = SelectionEnd();
        if (iSelEnd > m_iFirstVisible)
        {
            const int iVisStart = (iSelStart > m_iFirstVisible) ? iSelStart : m_iFirstVisible;
            int       x0        = MeasureWidth(display.c_str() + m_iFirstVisible, iVisStart - m_iFirstVisible);
            int       x1        = MeasureWidth(display.c_str() + m_iFirstVisible, iSelEnd - m_iFirstVisible);
            if (x0 < 0)
                x0 = 0;
            if (x1 > m_iWidth)
                x1 = m_iWidth;
            if (x1 > x0)
            {
                EnableAlphaTest();
                glColor4ub(GetRed(m_dwSelectBackColor), GetGreen(m_dwSelectBackColor), GetBlue(m_dwSelectBackColor),
                           GetAlpha(m_dwSelectBackColor));
                RenderColor(m_iPos_x + x0, m_iPos_y, x1 - x0, iLineHeight);
                EndRenderColor();
            }
        }
    }

    // Visible text.
    const int iVisibleLen = iLength - m_iFirstVisible;
    if (iVisibleLen > 0)
    {
        g_pRenderText->SetBgColor(0);
        g_pRenderText->SetTextColor(m_dwTextColor);
        g_pRenderText->RenderText(m_iPos_x, m_iPos_y, display.c_str() + m_iFirstVisible, m_iWidth, m_iHeight,
                                  RT3_SORT_LEFT);
    }

    // IME composition underline.
    if (compStart >= 0)
    {
        const int a  = (compStart > m_iFirstVisible) ? compStart : m_iFirstVisible;
        int       x0 = MeasureWidth(display.c_str() + m_iFirstVisible, a - m_iFirstVisible);
        int       x1 = MeasureWidth(display.c_str() + m_iFirstVisible, compEnd - m_iFirstVisible);
        if (x1 > m_iWidth)
            x1 = m_iWidth;
        if (x1 > x0)
        {
            EnableAlphaTest();
            glColor4ub(GetRed(m_dwTextColor), GetGreen(m_dwTextColor), GetBlue(m_dwTextColor), 255);
            RenderColor(m_iPos_x + x0, m_iPos_y + iLineHeight - 1, x1 - x0, 1);
            EndRenderColor();
        }
    }

    // Caret: store its rect for IME positioning, draw the bar on the blink.
    int iCaretX = MeasureWidth(display.c_str() + m_iFirstVisible, iCaret - m_iFirstVisible);
    if (iCaretX > m_iWidth)
        iCaretX = m_iWidth;
    m_iCaretAreaX = m_iPos_x + iCaretX;
    m_iCaretAreaY = m_iPos_y;
    m_iCaretAreaH = iLineHeight;

    const bool bFocused = (s_pFocusedPortable == this);
    const bool bBlinkOn = (static_cast<int>(m_caretTimer.GetTimeElapsed()) / CARET_BLINK_MS) % 2 == 0;
    if (bFocused && bBlinkOn)
    {
        EnableAlphaTest();
        glColor4ub(GetRed(m_dwTextColor), GetGreen(m_dwTextColor), GetBlue(m_dwTextColor), 255);
        RenderColor(m_iPos_x + iCaretX, m_iPos_y, CARET_WIDTH_PX, iLineHeight);
        EndRenderColor();
    }
}

void CUITextInputBox::RenderPortableMultiline(const std::wstring& display, int iCaret, int iLineHeight, int compStart,
                                              int compEnd)
{
    std::vector<PortableLine> lines;
    LayoutLines(display, lines);

    const int iTotalLines   = static_cast<int>(lines.size());
    const int iVisibleLines = VisibleLineCount(iLineHeight);
    m_iNumLines             = iVisibleLines;

    // Vertical scroll: keep the caret line within the visible window.
    const int iCaretLine = CaretToLine(lines, iCaret);
    if (iCaretLine < m_iScrollLine)
        m_iScrollLine = iCaretLine;
    if (iCaretLine >= m_iScrollLine + iVisibleLines)
        m_iScrollLine = iCaretLine - iVisibleLines + 1;
    const int iMaxScroll = (iTotalLines > iVisibleLines) ? (iTotalLines - iVisibleLines) : 0;
    if (m_iScrollLine > iMaxScroll)
        m_iScrollLine = iMaxScroll;
    if (m_iScrollLine < 0)
        m_iScrollLine = 0;

    const bool bFocused   = (s_pFocusedPortable == this);
    const bool bBlinkOn   = (static_cast<int>(m_caretTimer.GetTimeElapsed()) / CARET_BLINK_MS) % 2 == 0;
    const bool bSelection = (compStart < 0) && HasSelection();
    const int  iSelStart  = SelectionStart();
    const int  iSelEnd    = SelectionEnd();

    g_pRenderText->SetBgColor(0);

    const int iLast = m_iScrollLine + iVisibleLines;
    for (int li = m_iScrollLine; li < iLast && li < iTotalLines; ++li)
    {
        const PortableLine& line     = lines[li];
        const int           y        = m_iPos_y + (li - m_iScrollLine) * iLineHeight;
        const wchar_t*      lineText = display.c_str() + line.start;
        const int           lineLen  = line.end - line.start;

        // Selection highlight for the part of this line inside the selection.
        if (bSelection && iSelEnd > line.start && iSelStart <= line.end)
        {
            const int a = (iSelStart > line.start) ? iSelStart : line.start;
            const int b = (iSelEnd < line.end) ? iSelEnd : line.end;
            if (b >= a)
            {
                int x0 = MeasureWidth(lineText, a - line.start);
                int x1 = MeasureWidth(lineText, b - line.start);
                if (x1 > m_iWidth)
                    x1 = m_iWidth;
                if (x1 > x0)
                {
                    EnableAlphaTest();
                    glColor4ub(GetRed(m_dwSelectBackColor), GetGreen(m_dwSelectBackColor), GetBlue(m_dwSelectBackColor),
                               GetAlpha(m_dwSelectBackColor));
                    RenderColor(m_iPos_x + x0, y, x1 - x0, iLineHeight);
                    EndRenderColor();
                }
            }
        }

        if (lineLen > 0)
        {
            const std::wstring lineStr(lineText, lineLen);
            g_pRenderText->SetTextColor(m_dwTextColor);
            g_pRenderText->RenderText(m_iPos_x, y, lineStr.c_str(), m_iWidth, iLineHeight, RT3_SORT_LEFT);
        }

        // IME composition underline for the part of the preview on this line.
        if (compStart >= 0 && compEnd > line.start && compStart < line.end)
        {
            const int a  = (compStart > line.start) ? compStart : line.start;
            const int b  = (compEnd < line.end) ? compEnd : line.end;
            int       x0 = MeasureWidth(lineText, a - line.start);
            int       x1 = MeasureWidth(lineText, b - line.start);
            if (x1 > m_iWidth)
                x1 = m_iWidth;
            if (x1 > x0)
            {
                EnableAlphaTest();
                glColor4ub(GetRed(m_dwTextColor), GetGreen(m_dwTextColor), GetBlue(m_dwTextColor), 255);
                RenderColor(m_iPos_x + x0, y + iLineHeight - 1, x1 - x0, 1);
                EndRenderColor();
            }
        }

        // Caret on this line: store its rect for IME positioning, draw on blink.
        if (iCaretLine == li && iCaret >= line.start)
        {
            int iCaretX = MeasureWidth(lineText, iCaret - line.start);
            if (iCaretX > m_iWidth)
                iCaretX = m_iWidth;
            m_iCaretAreaX = m_iPos_x + iCaretX;
            m_iCaretAreaY = y;
            m_iCaretAreaH = iLineHeight;
            if (bFocused && bBlinkOn)
            {
                EnableAlphaTest();
                glColor4ub(GetRed(m_dwTextColor), GetGreen(m_dwTextColor), GetBlue(m_dwTextColor), 255);
                RenderColor(m_iPos_x + iCaretX, y, CARET_WIDTH_PX, iLineHeight);
                EndRenderColor();
            }
        }
    }

    if (iTotalLines > iVisibleLines)
        RenderPortableScrollbar(iTotalLines, iVisibleLines);
}

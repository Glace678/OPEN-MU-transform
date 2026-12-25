// Legacy pointer frames and double-click state. Key transitions are injected by the application.

#include "Core/Platform/WinUser.h"
#include "Core/Input/Input.h"

#include <cstdlib>
#include <cstring>
#include <SDL3/SDL.h>

#include "Core/Utilities/UsefulDef.h"

#if defined(__ANDROID__) || defined(__OHOS__)
namespace
{
void LogMobileInput(CInput& input)
{
    const char* diagnostics = std::getenv("MU_INPUT_DIAGNOSTICS");
    if (diagnostics == nullptr || std::strcmp(diagnostics, "1") != 0 ||
        (!Core::Input::KeyMatches(Core::Input::FrameKeySource().press, VK_LBUTTON) &&
         !Core::Input::KeyMatches(Core::Input::FrameKeySource().release, VK_LBUTTON)))
        return;
    SDL_Log("[Input] cursor=%ld,%ld screen=%ld,%ld focus=%d down=%d up=%d", input.GetCursorX(), input.GetCursorY(),
            static_cast<long>(input.GetScreenWidth()), static_cast<long>(input.GetScreenHeight()),
            GetActiveWindow() != nullptr, input.IsLBtnDn(), input.IsLBtnUp());
}
}
#endif

CInput::CInput() {}

CInput::~CInput() {}

CInput& CInput::Instance()
{
    static CInput s_Input;
    return s_Input;
}

bool CInput::Create(HWND hWnd, long lScreenWidth, long lScreenHeight)
{
#ifdef _WIN32
    // A null window handle is a genuine error on Windows. On the SDL path
    // (issue #462) there is no Win32 HWND, so hWnd is legitimately null; bailing
    // here would leave the screen size unset (0), which makes every centered UI
    // window compute a negative position and pile up in the top-left corner.
    if (hWnd == NULL)
        return false;
#endif

    m_hWnd          = hWnd;
    m_lScreenWidth  = lScreenWidth;
    m_lScreenHeight = lScreenHeight;

    ::GetCursorPos(&m_ptCursor);
    ::ScreenToClient(m_hWnd, &m_ptCursor);
    m_ptFormerCursor = m_ptCursor;

    m_bLeftHand = false;

    m_dDoubleClickTime = static_cast<double>(::GetDoubleClickTime());

    m_dBtn0LastClickTime = 0.0;
    m_dBtn1LastClickTime = 0.0;
    m_dBtn2LastClickTime = 0.0;

    m_bFormerBtn0Dn = false;
    m_bFormerBtn1Dn = false;
    m_bFormerBtn2Dn = false;

    m_bLBtnHeldDn = false;
    m_bRBtnHeldDn = false;
    m_bMBtnHeldDn = false;

    m_bTextEditMode = false;

    return true;
}

void CInput::Update()
{
    m_lDX = m_lDY = 0L;
    m_bLBtnUp = m_bRBtnUp = m_bMBtnUp = false;
    m_bLBtnDn = m_bRBtnDn = m_bMBtnDn = false;
    m_bLBtnDbl = m_bRBtnDbl = m_bMBtnDbl = false;

    bool forceAcceptanceFocus = false;
#if defined(MU_ENABLE_VIRTUAL_GAMEPAD_TESTS)
    const char* value = std::getenv("MU_VIRTUAL_GAMEPAD_FORCE_FOCUS");
    forceAcceptanceFocus = value != nullptr && std::strcmp(value, "1") == 0;
#endif
    if (GetActiveWindow() == NULL && !forceAcceptanceFocus)
    {
        m_bHasCursorOverride = false;
        m_bLBtnHeldDn = m_bRBtnHeldDn = m_bMBtnHeldDn = false;
        m_bFormerBtn0Dn = m_bFormerBtn1Dn = m_bFormerBtn2Dn = false;
        m_ptCursor.x = m_ptCursor.y = 0;
        m_ptFormerCursor = m_ptCursor;
#if defined(__ANDROID__) || defined(__OHOS__)
        LogMobileInput(*this);
#endif
        return;
    }

    if (m_bHasCursorOverride)
    {
        m_ptCursor           = m_ptCursorOverride;
        m_bHasCursorOverride = false;
    }
    else
    {
        ::GetCursorPos(&m_ptCursor);
        ::ScreenToClient(m_hWnd, &m_ptCursor);
    }

    m_ptCursor.x = LIMIT(m_ptCursor.x, 0, m_lScreenWidth - 1);
    m_ptCursor.y = LIMIT(m_ptCursor.y, 0, m_lScreenHeight - 1);

    m_lDX = m_ptCursor.x - m_ptFormerCursor.x;
    m_lDY = m_ptCursor.y - m_ptFormerCursor.y;

    if (m_lDX != 0 || m_lDY != 0)
        m_bFormerBtn0Dn = m_bFormerBtn1Dn = m_bFormerBtn2Dn = false;

    m_ptFormerCursor = m_ptCursor;

    using Core::Input::AdvanceMouseButton;
    using Core::Input::MouseButtonEdges;
    MouseButtonEdges left{m_bLBtnDn, m_bLBtnHeldDn, m_bLBtnUp, m_bLBtnDbl, m_bFormerBtn0Dn, m_dBtn0LastClickTime};
    MouseButtonEdges right{m_bRBtnDn, m_bRBtnHeldDn, m_bRBtnUp, m_bRBtnDbl, m_bFormerBtn1Dn, m_dBtn1LastClickTime};
    if (m_bLeftHand)
    {
        // Physical buttons keep their own double-click history when their UI actions are swapped.
        AdvanceMouseButton(VK_LBUTTON, {right.down, right.held, right.up, right.twice, left.previous, left.lastTimeMs},
                           m_dDoubleClickTime);
        AdvanceMouseButton(VK_RBUTTON, {left.down, left.held, left.up, left.twice, right.previous, right.lastTimeMs},
                           m_dDoubleClickTime);
    }
    else
    {
        AdvanceMouseButton(VK_LBUTTON, left, m_dDoubleClickTime);
        AdvanceMouseButton(VK_RBUTTON, right, m_dDoubleClickTime);
    }
    AdvanceMouseButton(VK_MBUTTON, {m_bMBtnDn, m_bMBtnHeldDn, m_bMBtnUp, m_bMBtnDbl, m_bFormerBtn2Dn,
                                    m_dBtn2LastClickTime}, m_dDoubleClickTime);

#if defined(__ANDROID__) || defined(__OHOS__)
    LogMobileInput(*this);
#endif
}

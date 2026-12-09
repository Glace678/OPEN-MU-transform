// Entry points for legacy IME; only the host supplies viewport dimensions and overlay drawing.
#include "Core/Input/ImeInput.h"
#include "Core/Input/ImeHost.h"
#include "Core/Platform/Imm.h"
#include "Core/Platform/WinUser.h"

namespace Input::IME
{
namespace
{
Host activeHost{};
DWORD savedConversion = IME_CMODE_ALPHANUMERIC;
DWORD savedSentence = IME_SMODE_AUTOMATIC;
}

void RegisterHost(Host host)
{
    activeHost = host;
}

void SetCompositionWindow(float x, float y)
{
    if (!activeHost.window)
        return;
    const auto window = activeHost.window();
    if (window.referenceWidth <= 0 || window.referenceHeight <= 0)
        return;
    COMPOSITIONFORM form{};
    form.dwStyle = CFS_POINT;
    form.ptCurrentPos.x = static_cast<LONG>(window.width * (x / window.referenceWidth));
    form.ptCurrentPos.y = static_cast<LONG>(window.height * (y / window.referenceHeight));
    SetRect(&form.rcArea, 0, 0, window.width, window.height);
    const auto imeWindow = ImmGetDefaultIMEWnd(window.handle);
    ::SendMessage(imeWindow, WM_IME_CONTROL, IMC_SETCOMPOSITIONWINDOW, reinterpret_cast<LPARAM>(&form));
}

void SaveStatus()
{
    if (!activeHost.window)
        return;
    const auto window = activeHost.window();
    HIMC context = ::ImmGetContext(window.handle);
    ::ImmGetConversionStatus(context, &savedConversion, &savedSentence);
    ::ImmReleaseContext(window.handle, context);
}

void SetStatus(bool halfShape)
{
    if (!activeHost.window)
        return;
    const auto window = activeHost.window();
    if (window.bypassConversion)
        return;
    HIMC context = ::ImmGetContext(window.handle);
    ::ImmSetConversionStatus(context, halfShape ? IME_CMODE_ALPHANUMERIC : savedConversion,
                             halfShape ? IME_SMODE_NONE : savedSentence);
    ::ImmReleaseContext(window.handle, context);
}

bool CheckStatus(bool change, int mode)
{
    if (!activeHost.window)
        return false;
    const auto window = activeHost.window();
    if (window.bypassConversion)
        return false;
    HIMC context = ::ImmGetContext(window.handle);
    DWORD conversion{}, sentence{};
    ::ImmGetConversionStatus(context, &conversion, &sentence);
    const bool active = conversion != IME_CMODE_ALPHANUMERIC || sentence != IME_SMODE_NONE;
    if (active)
    {
        if (mode & RememberConversion)
            savedConversion = conversion;
        if (mode & RememberSentence)
            savedSentence = sentence;
        if (change)
            ::ImmSetConversionStatus(context, IME_CMODE_ALPHANUMERIC, IME_SMODE_NONE);
    }
    ::ImmReleaseContext(window.handle, context);
    return active;
}

void RenderStatus()
{
    if (!activeHost.window || !activeHost.drawStatus)
        return;
    const auto window = activeHost.window();
    HIMC context = ::ImmGetContext(window.handle);
    DWORD conversion{}, sentence{};
    ::ImmGetConversionStatus(context, &conversion, &sentence);
    ::ImmReleaseContext(window.handle, context);
    activeHost.drawStatus(sentence, savedSentence);
}
}

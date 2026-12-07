// Purpose: Apply and confirm display and locale changes.
// Entry points: CNewUIOptionWindow display option and rollback methods.
// Collaborators: The options layout, bindings, and game settings.
// Invariant: Temporary resolution and mode changes remain reversible.
#include "stdafx.h"
#include "Core/Platform/BundledFonts.h"
#include "UI/NewUI/Options/OptionsSkin.h"
#include "UI/NewUI/Options/OptionLabels.h"
#include "Core/Time/DisplayFrameRates.h"
#include "Core/Platform/PlatformDetect.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "Render/Textures/ZzzTexture.h"
#include "Audio/DSPlaySound.h"
#include "Data/GameConfig/GameConfig.h"
#include "Audio/AudioPlayer.h"
#include "App/Platform/Windows/Winmain.h"
#include "Core/Platform/NativeModal.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Input/GamepadService.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Scenes/SceneManager.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cwchar>
#include "I18N/All.h"

extern int          m_MusicOnOff;
extern int          m_SoundOnOff;
extern unsigned int WindowWidth, WindowHeight;
extern BOOL         g_bUseWindowMode;
void                ReinitializeFonts();
void                MuApplyWindowResolution(unsigned int width, unsigned int height, bool windowed);
float               ConvertX(float x);
float               ConvertY(float y);

using namespace SEASON3B;

#include "UI/NewUI/Options/OptionsDisplayModes.h"
#include "UI/NewUI/Options/OptionsControlContract.h"

using namespace UI::Options;
using namespace Core::Input;

int SEASON3B::CNewUIOptionWindow::FindCurrentLanguageIndex()
{
    const char* current = I18N::GetCurrentLocale();
    if (current == nullptr)
        return 0;
    for (int i = 0; i < s_NumLanguages; ++i)
    {
        if (std::strcmp(s_Languages[i].code, current) == 0)
            return i;
    }
    return 0;  // default to English
}
int SEASON3B::CNewUIOptionWindow::FindCurrentResolutionIndex()
{
    const int listed = FindListedResolutionIndex((int)WindowWidth, (int)WindowHeight);
    return listed >= 0 ? listed : s_DefaultResolutionIndex;
}
void SEASON3B::CNewUIOptionWindow::ApplyResolution()
{
    const unsigned int newWidth  = s_Resolutions[m_iResolutionIndex].width;
    const unsigned int newHeight = s_Resolutions[m_iResolutionIndex].height;

    // SDL owns the window on every platform, so resize through SDL. The old
    // Windows path drove Win32 SetWindowPos/ChangeDisplaySettings on g_hWnd,
    // which SDL clamped straight back to the current size for a non-resizable
    // window \u2014 the resolution only "took" when a windowed/fullscreen toggle
    // reset the window style first (issue #462). MuApplyWindowResolution
    // resizes via SDL regardless of the resizable flag and updates
    // WindowWidth/Height synchronously through HandleWindowResize, so the
    // Save() below records the size the user actually got.
    BeginDisplayChange(newWidth, newHeight, g_bUseWindowMode != FALSE);
}
void SEASON3B::CNewUIOptionWindow::SyncResolutionComboToWindow()
{
    const int listed = FindListedResolutionIndex((int)WindowWidth, (int)WindowHeight);
    if (listed < 0)
        return;
    m_iResolutionIndex = listed;
    m_ResolutionCombo.SetSelectedIndex(listed);
}
void SEASON3B::CNewUIOptionWindow::ApplyWindowModeToggle()
{
    BeginDisplayChange(WindowWidth, WindowHeight, m_bWindowedMode);

    // Consume the in-flight VK_LBUTTON press so the same click doesn't
    // toggle again next frame; the user must release and click again.
    g_pNewKeyInput->SetKeyState(VK_LBUTTON, SEASON3B::CNewKeyInput::KEY_NONE);
}
void SEASON3B::CNewUIOptionWindow::PersistCurrentDisplaySettings()
{
    GameConfig::GetInstance().SetWindowMode(m_bWindowedMode);
    GameConfig::GetInstance().SetWindowSize(WindowWidth, WindowHeight);
    GameConfig::GetInstance().Save();
    ApplyFrameTimingConfiguration();
}
void SEASON3B::CNewUIOptionWindow::AcceptRestartForLanguage()
{
    m_bRestartPromptPending = false;
#if defined(_WIN32)
    // Re-execute ourselves with the original command line (the /u /p connect
    // arguments and the auto-login environment are inherited by the child),
    // then quit so all language-dependent BMD data reloads on the next start.
    wchar_t modulePath[MAX_PATH] = {};
    DWORD   modulePathLen        = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (modulePathLen == 0 || modulePathLen >= MAX_PATH)  // #MG-28: detect truncation; do not launch a broken target
        return;

    std::wstring commandLine        = GetCommandLineW();
    STARTUPINFOW startupInfo        = {};
    startupInfo.cb                  = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo = {};
    if (CreateProcessW(modulePath, commandLine.empty() ? nullptr : commandLine.data(), nullptr, nullptr, FALSE, 0,
                       nullptr, nullptr, &startupInfo, &processInfo))
    {
        ::CloseHandle(processInfo.hThread);
        ::CloseHandle(processInfo.hProcess);
        ::PostMessage(g_hWnd, WM_DESTROY, 0, 0);
    }
#endif
}
void SEASON3B::CNewUIOptionWindow::ApplyLanguage()
{
    const auto& selected = s_Languages[m_iLanguageIndex];
    const char* code     = selected.code;

    // Persist as wide string so it round-trips cleanly through the existing
    // GameConfig string-IO. Locale codes are ASCII so the conversion is safe.
    std::wstring uiWide(code, code + std::strlen(code));

    // The UI (resx) layer and the BMD data layer are selected independently:
    // [UI] Locale drives I18N, [LOGIN] Language names the Data\Local\<dir>
    // folder loaded at startup.
    const bool         uiChanged      = GameConfig::GetInstance().GetUILocale() != uiWide;
    const std::wstring currentDataDir = GameConfig::GetInstance().GetLanguageSelection();
    const bool         dataChanged    = _wcsicmp(currentDataDir.c_str(), selected.dataDir) != 0;

    // Re-selecting the active combination is a no-op; skip work and disk write.
    if (!uiChanged && !dataChanged)
        return;

    if (uiChanged)
    {
        I18N::SetLocale(code);
        GameConfig::GetInstance().SetUILocale(uiWide);
    }
    if (dataChanged)
    {
        GameConfig::GetInstance().SetLanguageSelection(selected.dataDir);
    }
    mu::pixel::SetRegion(mu::pixel::SelectRegion(uiWide, selected.dataDir));
    GameConfig::GetInstance().Save();
    InitCombos();
    PublishSettingHaptic();

    if (dataChanged)
    {
        // Show the in-game, controller-navigable restart prompt; Yes re-execs
        // the client (AcceptRestartForLanguage), No keeps the session.
        m_bRestartPromptPending = true;
        m_focusNext             = Select(Control::Later);
    }
}
void SEASON3B::CNewUIOptionWindow::BeginDisplayChange(unsigned int width, unsigned int height, bool windowed)
{
    if (m_bDisplayChangePending || width == 0 || height == 0)
        return;

    m_bPreviousWindowedMode = (g_bUseWindowMode != FALSE);
    m_uPreviousWindowWidth  = WindowWidth;
    m_uPreviousWindowHeight = WindowHeight;

    g_bUseWindowMode = windowed ? TRUE : FALSE;
    m_bWindowedMode  = windowed;
    MuApplyWindowResolution(width, height, windowed);
    SyncResolutionComboToWindow();
    ApplyFrameTimingConfiguration();

    m_uDisplayChangeDeadlineMs = SDL_GetTicks() + ConfirmationMs;
    m_bDisplayChangePending    = true;
    m_focusNext                = Select(Control::Revert);
    PublishSettingHaptic();
}
void SEASON3B::CNewUIOptionWindow::AcceptDisplayChange()
{
    if (!m_bDisplayChangePending)
        return;

    m_bDisplayChangePending = false;
    m_focusNext             = m_focusBeforeModal;
    PersistCurrentDisplaySettings();
    Core::Input::GamepadService::Instance().PublishHaptic(Core::Haptics::HapticEvent::Confirmed,
                                                          static_cast<double>(SDL_GetTicks()));
}
void SEASON3B::CNewUIOptionWindow::RevertDisplayChange()
{
    if (!m_bDisplayChangePending)
        return;

    m_bDisplayChangePending = false;
    m_focusNext             = m_focusBeforeModal;
    g_bUseWindowMode        = m_bPreviousWindowedMode ? TRUE : FALSE;
    m_bWindowedMode         = m_bPreviousWindowedMode;
    MuApplyWindowResolution(m_uPreviousWindowWidth, m_uPreviousWindowHeight, m_bPreviousWindowedMode);
    SyncResolutionComboToWindow();
    PersistCurrentDisplaySettings();
    Core::Input::GamepadService::Instance().PublishHaptic(Core::Haptics::HapticEvent::Cancelled,
                                                          static_cast<double>(SDL_GetTicks()));
}
void SEASON3B::CNewUIOptionWindow::UpdateDisplayChange()
{
    if (!m_bDisplayChangePending)
        return;

    if (SDL_GetTicks() >= m_uDisplayChangeDeadlineMs)
        RevertDisplayChange();
}

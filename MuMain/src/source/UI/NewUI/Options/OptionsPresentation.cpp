// Purpose: Paint option pages, sliders, dialogs, and focus rings.
// Entry points: CNewUIOptionWindow render and row presentation.
// Collaborators: The options layout, bindings, and game settings.
// Invariant: Only shared layout rectangles define control placement.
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

namespace
{
const wchar_t* TabCaption(int i)
{
    const wchar_t* names[] = {I18N::Game::OptionsDisplay, I18N::Game::OptionsInterface,
                              Touch ? static_cast<const wchar_t*>(I18N::Game::Haptics)
                                    : static_cast<const wchar_t*>(I18N::Game::OptionsController),
                              I18N::Game::OptionsBindings};
    return names[i];
}
const wchar_t* Badge(GamepadControl c)
{
    using namespace I18N::Game;
    constexpr const wchar_t* xbox[] = {L"A",  L"B",  L"X", L"Y", L"View", L"Menu", L"LS", L"RS",
                                       L"LB", L"RB", L"\u2191", L"\u2193", L"\u2190",    L"\u2192",    L"LT", L"RT"};
    constexpr const wchar_t* ps[]   = {L"\u00d7",  L"\u25cb",  L"\u25a1", L"\u25b3", L"Share", L"Options", L"L3", L"R3",
                                       L"L1", L"R1", L"\u2191", L"\u2193",
                                       L"\u2190", L"\u2192", L"L2", L"R2"};
    constexpr const wchar_t* nin[]  = {L"B", L"A", L"Y", L"X", L"\u2212", L"+", L"LS", L"RS",
                                       L"L", L"R", L"\u2191", L"\u2193", L"\u2190", L"\u2192", L"ZL", L"ZR"};
    const wchar_t* generic[] = {
        GamepadCtrlShortSouth, GamepadCtrlShortEast, GamepadCtrlShortWest,
        GamepadCtrlShortNorth, GamepadCtrlShortBack, GamepadCtrlShortStart,
        GamepadCtrlShortLeftStick, GamepadCtrlShortRightStick, GamepadCtrlShortLeftShoulder,
        GamepadCtrlShortRightShoulder, GamepadCtrlShortDpadUp, GamepadCtrlShortDpadDown,
        GamepadCtrlShortDpadLeft, GamepadCtrlShortDpadRight, GamepadCtrlShortLeftTrigger,
        GamepadCtrlShortRightTrigger,
    };
    static_assert(std::size(xbox) == static_cast<size_t>(GamepadControl::Count));
    const size_t i = static_cast<size_t>(c);
    if (i >= std::size(xbox))
        return L"?";
    switch (GamepadService::Instance().GetIconFamily())
    {
        case GamepadIconFamily::Xbox:
            return xbox[i];
        case GamepadIconFamily::PlayStation:
            return ps[i];
        case GamepadIconFamily::Nintendo:
            return nin[i];
        default:
            return generic[i];
    }
}
auto GamepadActionLabels()
{
    constexpr auto Count = static_cast<std::size_t>(RemappableGamepadAction::Count);
    return std::array<const wchar_t*, Count>{
        I18N::Game::GamepadActionConfirm,
        I18N::Game::GamepadActionCancel,
        I18N::Game::GamepadActionPrimaryAttack,
        I18N::Game::GamepadActionContext,
        I18N::Game::GamepadActionUseSkill,
        I18N::Game::GamepadActionLockTarget,
        I18N::Game::GamepadActionPreviousSkill,
        I18N::Game::GamepadActionNextSkill,
        I18N::Game::GamepadActionQuickItem1,
        I18N::Game::GamepadActionQuickItem2,
        I18N::Game::GamepadActionQuickItem3,
        I18N::Game::GamepadActionQuickItem4,
        I18N::Game::GamepadActionMap,
        I18N::Game::GamepadActionMenu,
        I18N::Game::GamepadActionHelper,
        I18N::Game::GamepadActionNextTarget,
    };
}

}

void CNewUIOptionWindow::DrawRows()
{
    for (const auto& item : OptionItems)
    {
        if (!OnTab(item, m_tab))
            continue;
        const auto r = row(item.index);
        Skin::fill(at(r), item.index % 2 ? Skin::Panel : Skin::Row);
        Skin::text(at(label(r)), Caption(item.id));
        const auto v = value(r);
        if (item.kind == Kind::Check)
        {
            const Rect mark{v.x + v.w - 18, v.y + 2, 16, 16};
            Skin::box(at(mark), Checked(item.id) ? Skin::Gold : Skin::Edge, Skin::Dark);
            if (Checked(item.id))
                Skin::fill(at(mark.inset(4)), Skin::Gold);
        }
        else if (item.kind == Kind::Slider)
        {
            const auto t     = track(r);
            const auto range = GetRange(item.id);
            const int  pos   = (range.value - range.min) * (t.w - 5) / std::max(1, range.max - range.min);
            const int  y     = t.y + t.h / 2;
            Skin::fill(at({t.x, y - 1, t.w, 3}), Skin::Edge);
            if (pos > 0)
                Skin::fill(at({t.x, y - 1, pos, 3}), Skin::Accent);
            Skin::box(at({t.x + pos, y - 5, 5, 11}), Skin::Gold, Skin::Ivory);
            wchar_t    buf[24]{};
            const bool percent =
                item.id == Control::Stick || item.id == Control::Trigger || item.id == Control::Intensity;
            const int displayValue = item.id == Control::Effects ? 5 + range.value * 2 : range.value;
            std::swprintf(buf, std::size(buf), percent ? L"%d%%" : L"%d", displayValue);
            Skin::box(at(readout(r)), Skin::Edge, Skin::Dark);
            Skin::text(at(readout(r).inset(2)), buf, Skin::Ivory, true);
        }
    }
    if (m_tab == Tab::Controller)
    {
        for (auto c : {Control::ShortTest, Control::LongTest})
            Skin::button(at(controlButton(c)), Caption(c));
        if (!Touch && GamepadService::Instance().IsConnected() && !GamepadService::Instance().SupportsRumble())
            Skin::text(at({Margin, 365, 285, 22}), I18N::Game::RumbleUnsupported, Skin::Gold);
    }
}
void CNewUIOptionWindow::DrawDiagnostics()
{
    const auto&    p       = GetEffectiveFramePolicy();
    const auto     stats   = GetFrameStatistics();
    const wchar_t* names[] = {I18N::Game::RequestedFrameRate, I18N::Game::EffectiveFrameRate,
                              I18N::Game::DisplayRefreshRate, I18N::Game::ActualFrameRate,
                              I18N::Game::AverageFrameRate,   I18N::Game::OnePercentLow};
    const double   vals[]  = {p.requestedFrameRate, p.effectiveFrameRate, p.displayRefreshRate.hertz,
                              stats.actualFps,      stats.averageFps,     stats.onePercentLowFps};
    Skin::box(at({Margin, 231, Width - 2 * Margin, 112}), Skin::Edge, Skin::Dark);
    for (int i = 0; i < 6; ++i)
    {
        const int x = Margin + 8 + i % 2 * 198, y = 238 + i / 2 * 23;
        wchar_t   num[24];
        std::swprintf(num, std::size(num), L"%.2f", vals[i]);
        Skin::text(at({x, y, 140, 19}), names[i], Skin::Muted);
        Skin::text(at({x + 142, y, 46, 19}), num, Skin::Ivory, true);
    }
    const wchar_t* reason = I18N::Game::FrameLimitFrameLimiter;
    if (stats.sampleCount >= 60 && stats.averageFps > 0 && stats.averageFps < p.effectiveFrameRate * 0.95)
        reason = I18N::Game::FrameLimitPerformanceOrExternal;
    else if (p.reason == Core::Time::FrameLimitReason::VerticalSync)
        reason = I18N::Game::FrameLimitVerticalSync;
    else if (p.reason == Core::Time::FrameLimitReason::DisplayRefreshFallback)
        reason = I18N::Game::FrameLimitDisplayFallback;
    else if (p.reason == Core::Time::FrameLimitReason::Background)
        reason = I18N::Game::FrameLimitBackground;
    else if (Core::Time::HasUnevenVSyncCadence(p))
        reason = I18N::Game::FrameLimitUnevenVSync;
    Skin::text(at({Margin + 8, 311, 125, 22}), I18N::Game::LimitReason, Skin::Muted);
    Skin::text(at({Margin + 137, 311, 245, 22}), reason, Skin::Gold);
}
void CNewUIOptionWindow::DrawBindings()
{
    const auto& map     = GameConfig::GetInstance().GetGamepadSettings().bindings;
    const auto actions = GamepadActionLabels();
    const bool  swapped = SDL_GetTicks() < m_swapUntil;
    const wchar_t* bindingStatus = I18N::Game::CurrentMapping;
    if (m_list.capture >= 0)
        bindingStatus = I18N::Game::OptionsCapture;
    else if (swapped)
        bindingStatus = I18N::Game::OptionsSwapped;
    Skin::text(at({Margin + 4, 58, Width - 2 * Margin, 19}), bindingStatus, Skin::Gold);
    for (int i = 0; i < VisibleBindings; ++i)
    {
        const int  index    = m_list.first + i;
        const auto r        = binding(i);
        const bool selected = index == m_list.capture || (swapped && index == m_swappedRow);
        const auto alternatingFill = i % 2 ? Skin::Panel : Skin::Row;
        const auto rowFill = hit(r) ? Skin::Hot : alternatingFill;
        const auto rowEdge = selected ? Skin::Gold : Skin::Row;
        Skin::box(at(r), rowEdge, rowFill);
        Skin::text(at({r.x + 8, r.y + 2, r.w - 115, r.h - 4}), actions[index], selected ? Skin::Gold : Skin::Ivory);
        Rect badge{r.x + r.w - 97, r.y + 3, 90, r.h - 6};
        Skin::box(at(badge), Skin::Edge, Skin::Dark);
        Skin::text(at(badge.inset(1)), Badge(map[index]), Skin::Accent, true);
    }
    Skin::button(at(scrollButton(false)), L"\u25B2");
    Skin::button(at(scrollButton(true)), L"\u25BC");
    const bool trackActive = m_draggingBindingScroll || hit(scrollTrack());
    constexpr int trackTopPx = 105;
    constexpr int trackHeightPx = 197;
    constexpr int trackWidthPx = 4;
    const int trackX = Width - Margin - 10;
    const int extentPx = trackHeightPx * VisibleBindings / BindingCount;
    const int travelPx = trackHeightPx - extentPx;
    const int thumbTopPx = trackTopPx + m_list.first * travelPx / (BindingCount - VisibleBindings);
    Skin::fill(at({trackX, trackTopPx, trackWidthPx, trackHeightPx}), trackActive ? Skin::Hot : Skin::Row);
    Skin::fill(at({trackX, thumbTopPx, trackWidthPx, extentPx}), Skin::Gold);
    Skin::button(at(controlButton(Control::Reset)), Caption(Control::Reset));
    if (m_offlineChoice)
    {
        Skin::frame(at({34, 101, Width - 68, 166}));
        Skin::text(at({41, 107, Width - 82, 22}), I18N::Game::PhysicalControl, Skin::Gold, true);
        for (int i = 0; i < BindingCount; ++i)
            Skin::button(at(choice(i)), Badge(static_cast<GamepadControl>(i)));
    }
}
void CNewUIOptionWindow::DrawDialog()
{
    if (!m_bDisplayChangePending && !m_bRestartPromptPending)
        return;
    Skin::frame(at(Dialog));
    if (m_bDisplayChangePending)
    {
        const auto now     = SDL_GetTicks();
        unsigned   seconds = now < m_uDisplayChangeDeadlineMs
                                 ? static_cast<unsigned>((m_uDisplayChangeDeadlineMs - now + 999) / 1000)
                                 : 0;
        wchar_t    msg[256]{};
        mu_swprintf_s(msg, I18N::Game::DisplaySettingsConfirmation, seconds);
        Skin::text(at({Dialog.x + 12, 151, Dialog.w - 24, 33}), msg, Skin::Gold, true);
        for (auto c : {Control::Keep, Control::Revert})
            Skin::button(at(controlButton(c)), Caption(c));
    }
    else
    {
        Skin::text(at({Dialog.x + 8, 141, Dialog.w - 16, 23}), I18N::Game::RestartRequiredTitle, Skin::Gold, true);
        Skin::text(at({Dialog.x + 12, 167, Dialog.w - 24, 29}), I18N::Game::RestartLanguageMessage, Skin::Ivory, true);
        for (auto c : {Control::Restart, Control::Later})
            Skin::button(at(controlButton(c)), Caption(c));
    }
}
void CNewUIOptionWindow::UpdateFocus()
{
    if (!GamepadService::Instance().IsConnected())
        return;
    auto current = FocusNavigator::Instance().Current();
    if (!current)
        return;
    if (FindOpenCombo())
        return;
    auto r = Rect{static_cast<int>(current->x), static_cast<int>(current->y), static_cast<int>(current->width),
                  static_cast<int>(current->height)};
    if (!at({0, 0, Width, Height}).contains(r.x, r.y))
        return;
    Skin::fill({r.x, r.y, r.w, 1}, Skin::Gold);
    Skin::fill({r.x, r.y + r.h - 1, r.w, 1}, Skin::Gold);
    Skin::fill({r.x, r.y, 1, r.h}, Skin::Gold);
    Skin::fill({r.x + r.w - 1, r.y, 1, r.h}, Skin::Gold);
}
bool CNewUIOptionWindow::Render()
{
    PlaceCombos();
    EnableAlphaTest();
    Skin::frame(at({0, 0, Width, Height}));
    Skin::text(at({Margin, 5, Width - 2 * Margin, 22}), I18N::Game::Option385, Skin::Gold, true, true);
    for (int i = 0; i < TabCount; ++i)
        Skin::button(at(tab(i, TabCount)), TabCaption(i), static_cast<int>(m_tab) == i);
    Skin::fill(at({Margin, Footer.y - 3, Footer.w, 1}), Skin::Edge);
    Skin::button(at(controlButton(Control::Close)), Caption(Control::Close));
    if (m_tab == Tab::Bindings)
        DrawBindings();
    else
    {
        DrawRows();
        if (m_tab == Tab::Display)
            DrawDiagnostics();
        auto* open = FindOpenCombo();
        for (auto& item : OptionItems)
            if (OnTab(item, m_tab) && item.kind == Kind::Combo && Combo(item.id) != open)
                Combo(item.id)->Render();
        if (open)
            open->Render();  // opaque popup above all controls, including readouts
    }
    DrawDialog();
    UpdateFocus();
    glColor4f(1, 1, 1, 1);
    g_pRenderText->SetFont(g_hFont);
    DisableAlphaBlend();
    return true;
}

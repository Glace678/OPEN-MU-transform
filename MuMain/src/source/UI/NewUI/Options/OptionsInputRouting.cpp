// Purpose: Route pointer, gamepad, and binding gestures.
// Entry points: Row updates, focus registration, and input entry points.
// Collaborators: The options layout, bindings, and game settings.
// Invariant: Focus and hit areas are derived from the same row descriptors.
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

bool CNewUIOptionWindow::UpdateRows()
{
    for (const auto& item : OptionItems)
    {
        if (!OnTab(item, m_tab) || item.kind == Kind::Combo)
            continue;
        const auto r = row(item.index);
        if (item.kind == Kind::Check)
        {
            if (hit(r) && IsPress(VK_LBUTTON))
            {
                Toggle(item.id);
                return true;
            }
            continue;
        }
        const auto t     = track(r);
        const auto range = GetRange(item.id);
        if (hit(t) && IsPress(VK_LBUTTON))
            m_drag = item.id;
        if (m_drag == item.id)
        {
            const auto mapped = at(t);
            const auto offset = MouseX - mapped.x;
            const double fraction = std::clamp(offset / static_cast<double>(std::max(1, mapped.w - 1)), 0., 1.);
            SetValue(item.id, range.min + static_cast<int>(std::lround(fraction * (range.max - range.min))));
            return true;
        }
        if (hit(r) && MouseWheel)
        {
            const int dir = MouseWheel > 0 ? 1 : -1;
            MouseWheel    = 0;
            SetValue(item.id, range.value + dir * range.step);
            FinishEdit();
            return true;
        }
    }
    return false;
}

void CNewUIOptionWindow::RegisterNode(int id, Rect r)
{
    auto& nav = FocusNavigator::Instance();
    r         = at(r);
    nav.Register(this, id, r.x, r.y, r.w, r.h);
    if (id != m_focusNext)
        return;
    if (nav.SetCurrent(this, id))
    {
        m_focusNext = -1;
        auto& controller = GamepadService::Instance();
        if (!controller.IsConnected() || !controller.IsInputEnabled())
            return;
        // A focus default must not redirect a physical click before UpdateDialog/UpdateRows consumes it.
        const auto physicalButtons = SDL_GetMouseState(nullptr, nullptr);
        if ((physicalButtons & SDL_BUTTON_MASK(SDL_BUTTON_LEFT)) != 0)
            return;
        MouseX = r.x + r.w / 2;
        MouseY = r.y + r.h / 2;
        controller.SetPointerPosition(static_cast<float>(MouseX), static_cast<float>(MouseY));
    }
}
void CNewUIOptionWindow::RegisterFocusNodes()
{
    if (m_bDisplayChangePending || m_bRestartPromptPending)
    {
        const auto a = m_bDisplayChangePending ? Control::Keep : Control::Restart;
        const auto b = m_bDisplayChangePending ? Control::Revert : Control::Later;
        RegisterNode(Select(a), controlButton(a));
        RegisterNode(Select(b), controlButton(b));
        return;
    }
    if (m_list.capture >= 0)
    {
        if (m_offlineChoice)
            for (int i = 0; i < BindingCount; ++i)
                RegisterNode(ChoiceBase + i, choice(i));
        else
            RegisterNode(BindingBase + m_list.capture, binding(m_list.capture - m_list.first));
        return;
    }
    if (auto* combo = FindOpenCombo())
    {
        combo->RegisterFocusNodes();
        return;
    }
    for (const auto& item : OptionItems)
        if (OnTab(item, m_tab) && item.kind == Kind::Combo && Combo(item.id)->IsFocusRestorePending())
        {
            Combo(item.id)->RegisterFocusNodes();
            return;
        }
    for (int i = 0; i < TabCount; ++i)
        RegisterNode(TabBase + i, tab(i, TabCount));
    if (m_tab == Tab::Bindings)
    {
        for (int i = 0; i < VisibleBindings; ++i)
            RegisterNode(BindingBase + m_list.first + i, binding(i));
        RegisterNode(Select(Control::Reset), controlButton(Control::Reset));
    }
    for (const auto& item : OptionItems)
    {
        if (!OnTab(item, m_tab))
            continue;
        const auto line = row(item.index);
        if (item.kind != Kind::Combo)
        {
            const auto target = item.kind == Kind::Slider ? track(line) : line;
            RegisterNode(Select(item.id), target);
            continue;
        }

        auto* combo = Combo(item.id);
        combo->RegisterFocusNodes();
        if (m_focusNext != Select(item.id))
            continue;
        const auto field = at(value(line));
        FocusNavigator::Instance().SetCurrent(combo, ComboBoxNavigation::FieldFocusId);
        if (GamepadService::Instance().IsConnected())
        {
            MouseX = field.x + field.w / 2;
            MouseY = field.y + field.h / 2;
            GamepadService::Instance().SetPointerPosition(MouseX, MouseY);
        }
        m_focusNext = -1;
    }
    if (m_tab == Tab::Controller)
        for (auto c : {Control::ShortTest, Control::LongTest})
            RegisterNode(Select(c), controlButton(c));
    RegisterNode(Select(Control::Close), controlButton(Control::Close));
}
// Called by the same directional repeater as FocusNavigator (D-pad and left stick).
// Scroll a row into view before the next frame registers its focus rectangle.
bool CNewUIOptionWindow::NavigateList(FocusDirection direction)
{
    if (m_bDisplayChangePending || m_bRestartPromptPending || m_list.capture >= 0 || FindOpenCombo())
        return false;
    const auto focused = FocusNavigator::Instance().Current();
    if (!focused || focused->owner != reinterpret_cast<std::uintptr_t>(this))
        return false;
    if (direction == FocusDirection::Left || direction == FocusDirection::Right)
    {
        for (const auto& item : OptionItems)
        {
            if (!OnTab(item, m_tab) || item.kind != Kind::Slider || static_cast<int>(focused->id) != Select(item.id))
                continue;
            const auto range = GetRange(item.id);
            SetValue(item.id, range.value + (direction == FocusDirection::Right ? range.step : -range.step));
            FinishEdit();
            return true;
        }
        return false;
    }
    const int index = static_cast<int>(focused->id) - BindingBase;
    if (m_tab != Tab::Bindings || index < 0 || index >= BindingCount)
        return false;
    const int next = index + (direction == FocusDirection::Down ? 1 : -1);
    if (next < 0 || next >= BindingCount)
        return false;
    m_list.reveal(next);
    m_focusNext = BindingBase + next;
    return true;
}
void CNewUIOptionWindow::BeginBinding(int index)
{
    m_list.arm(index);
    auto& pad       = GamepadService::Instance();
    m_offlineChoice = !pad.IsConnected() || !pad.IsInputEnabled();
    if (m_offlineChoice)
        m_focusNext = ChoiceBase + static_cast<int>(GameConfig::GetInstance().GetGamepadSettings().bindings[index]);
    else
        pad.BeginControlCapture(GamepadControl::Count);  // Esc cancels; all 16 physical controls are assignable.
}
void CNewUIOptionWindow::CancelBinding()
{
    int old = m_list.cancel();
    if (old >= 0)
    {
        m_focusNext = BindingBase + old;
        GamepadService::Instance().RequireNeutralInput();
    }
    m_offlineChoice = false;
    GamepadService::Instance().CancelControlCapture();
}
void CNewUIOptionWindow::ApplyCapturedMapping(int index, GamepadControl control)
{
    auto&     cfg       = GameConfig::GetInstance();
    auto      pad       = cfg.GetGamepadSettings();
    auto      displaced = std::find(pad.bindings.begin(), pad.bindings.end(), control);
    const int other     = static_cast<int>(displaced - pad.bindings.begin());
    CancelBinding();
    if (!RebindGamepadAction(pad.bindings, static_cast<RemappableGamepadAction>(index), control))
        return;
    cfg.SetGamepadSettings(pad);
    GamepadService::Instance().SetGamepadSettings(pad);
    if (other != index && other < BindingCount)
    {
        m_swappedRow = other;
        m_swapUntil  = SDL_GetTicks() + 2500;
    }
    m_commit.changed();
    FinishEdit();
    PublishSettingHaptic();
}
void CNewUIOptionWindow::ResetGamepadBindings()
{
    auto& cfg    = GameConfig::GetInstance();
    auto  pad    = cfg.GetGamepadSettings();
    pad.bindings = DefaultGamepadBindings();
    cfg.SetGamepadSettings(pad);
    GamepadService::Instance().SetGamepadSettings(pad);
    m_swapUntil = 0;
    m_commit.changed();
    FinishEdit();
    m_focusNext = Select(Control::Reset);
    PublishSettingHaptic();
}
bool CNewUIOptionWindow::UpdateBindings()
{
    if (m_tab != Tab::Bindings)
        return false;
    auto& gamepad = GamepadService::Instance();
    if (m_list.capture >= 0)
    {
        if (IsPress(VK_RBUTTON))
        {
            CancelBinding();
            return true;
        }
        if (m_offlineChoice)
        {
            if (!IsPress(VK_LBUTTON))
                return true;
            for (int i = 0; i < BindingCount; ++i)
                if (hit(choice(i)))
                {
                    ApplyCapturedMapping(m_list.capture, static_cast<GamepadControl>(i));
                    return true;
                }
            if (!hit({34, 101, Width - 68, 166}))
                CancelBinding();
        }
        else if (auto result = gamepad.ConsumeCapturedControl())
            ApplyCapturedMapping(m_list.capture, *result);
        else if (!gamepad.IsConnected() || !gamepad.IsCapturingControl())
            CancelBinding();
        return true;
    }
    if (MouseWheel && hit({Margin, 76, Width - 2 * Margin, 256}))
    {
        m_list.scroll(MouseWheel > 0 ? -1 : 1);
        MouseWheel = 0;
        return true;
    }
    if (!IsPress(VK_LBUTTON))
        return false;
    for (int i = 0; i < VisibleBindings; ++i)
        if (hit(binding(i)))
        {
            BeginBinding(m_list.first + i);
            return true;
        }
    for (bool down : {false, true})
        if (hit(scrollButton(down)))
        {
            m_list.scroll(down ? 1 : -1);
            return true;
        }
    if (hit(scrollTrack()))
    {
        m_draggingBindingScroll = true;
        const auto bar          = at(scrollTrack());
        m_list.dragTo(MouseY, bar.y, bar.h);
        return true;
    }
    if (hit(controlButton(Control::Reset)))
    {
        ResetGamepadBindings();
        return true;
    }
    return false;
}
bool CNewUIOptionWindow::UpdateDialog()
{
    if (!m_bDisplayChangePending && !m_bRestartPromptPending)
        return false;
    if (!IsPress(VK_LBUTTON))
        return true;
    if (m_bDisplayChangePending)
    {
        if (hit(controlButton(Control::Keep)))
            AcceptDisplayChange();
        else if (hit(controlButton(Control::Revert)))
            RevertDisplayChange();
    }
    else if (hit(controlButton(Control::Restart)))
    {
        AcceptRestartForLanguage();
        m_focusNext = m_focusBeforeModal;
    }
    else if (hit(controlButton(Control::Later)))
    {
        m_bRestartPromptPending = false;
        m_focusNext             = m_focusBeforeModal;
    }
    return true;
}
bool CNewUIOptionWindow::UpdateMouseEvent()
{
    UpdateDisplayChange();
    RefreshRates();
    PlaceCombos();
    if ((m_drag != Control::Count || m_draggingBindingScroll) &&
        ((!IsRepeat(VK_LBUTTON) && !IsPress(VK_LBUTTON)) || !g_bWndActive))
    {
        FinishEdit();
    }
    RegisterFocusNodes();
    if (UpdateDialog() || (m_list.capture >= 0 && UpdateBindings()))
        return false;
    if (m_draggingBindingScroll)
    {
        const auto bar = at(scrollTrack());
        m_list.dragTo(MouseY, bar.y, bar.h);
        return false;
    }
    if (m_drag != Control::Count)
    {
        UpdateRows();
        return false;
    }
    if (UpdateCombos())
        return false;
    if (IsPress(VK_LBUTTON))
    {
        for (int i = 0; i < TabCount; ++i)
            if (hit(tab(i, TabCount)))
            {
                ChooseTab(static_cast<Tab>(i));
                return false;
            }
        if (hit(controlButton(Control::Close)))
        {
            g_pNewUISystem->Hide(INTERFACE_OPTION);
            return false;
        }
        if (m_tab == Tab::Controller)
            for (auto c : {Control::ShortTest, Control::LongTest})
                if (hit(controlButton(c)))
                {
                    GamepadService::Instance().PublishHaptic(c == Control::ShortTest
                                                                 ? Core::Haptics::HapticEvent::ShortTest
                                                                 : Core::Haptics::HapticEvent::LongTest,
                                                             SDL_GetTicks());
                    return false;
                }
    }
    if (UpdateBindings() || UpdateRows())
        return false;
    return !hit({0, 0, Width, Height});
}
bool CNewUIOptionWindow::UpdateKeyEvent()
{
    if (!g_pNewUISystem->IsVisible(INTERFACE_OPTION))
        return true;
    if (!IsPress(VK_ESCAPE) && !IsPress(VK_RETURN))
        return true;
    const bool escape = IsPress(VK_ESCAPE);
    if (m_bDisplayChangePending)
    {
        if (escape)
            RevertDisplayChange();
        else
            AcceptDisplayChange();
        return false;
    }
    if (!escape)
        return true;
    if (m_list.capture >= 0)
    {
        CancelBinding();
        return false;
    }
    if (m_bRestartPromptPending)
    {
        m_bRestartPromptPending = false;
        m_focusNext             = m_focusBeforeModal;
        return false;
    }
    if (auto* combo = FindOpenCombo())
    {
        combo->CloseAndRestoreFocus();
        return false;
    }
    g_pNewUISystem->Hide(INTERFACE_OPTION);
    PlayBuffer(SOUND_CLICK01);
    return false;
}

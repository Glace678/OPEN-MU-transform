// Opt-in test entry after the real Main has initialized SDL, GL and packaged fonts.
// A blank generated texture is only the writable font scratch atlas, not a UI mock.
#include "stdafx.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/Dialogs/NewUIHelpWindow.h"
#include "UI/NewUI/Options/OptionsLayout.h"
#include "Core/Platform/PlatformDetect.h"
#include "UI/NewUI/Options/OptionsControlContract.h"
#include "UI/Legacy/UIControls.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Input/GamepadService.h"
#include "Data/GameConfig/GameConfig.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/RHI/RHI.h"
#include "Render/Core/ImmediateRenderer.h"
#include "App/Platform/Windows/Winmain.h"
#include "I18N/All.h"

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <filesystem>
#include <fstream>
#include <vector>

namespace
{
using namespace UI::Options;
constexpr int PanelX = (640 - Width) / 2, PanelY = (430 - Height) / 2;
void          input(SEASON3B::CNewUIOptionWindow& option, Rect r, SEASON3B::CNewKeyInput::KEY_STATE state)
{
    const auto canvas = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y);
    const auto target = ScreenRect(r, PanelX, PanelY, canvas);
    MouseX = target.x + target.w / 2;
    MouseY = target.y + target.h / 2;
    g_pNewKeyInput->SetKeyState(VK_LBUTTON, state);
    auto& nav = Core::Input::FocusNavigator::Instance();
    nav.BeginFrame();
    option.UpdateMouseEvent();
    nav.EndFrame(MouseX, MouseY);
}
void click(SEASON3B::CNewUIOptionWindow& option, Rect r)
{
    input(option, r, SEASON3B::CNewKeyInput::KEY_PRESS);
    input(option, r, SEASON3B::CNewKeyInput::KEY_RELEASE);
}
bool disabledControllerKeepsPointer(SEASON3B::CNewUIOptionWindow& options)
{
    SDL_VirtualJoystickDesc description{};
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    description.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1u;
    description.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
    description.name = "Options pointer ownership regression";
    const auto id = SDL_AttachVirtualJoystick(&description);
    if (id == 0)
        return false;

    auto& controller = Core::Input::GamepadService::Instance();
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_ADDED;
    event.gdevice.which = id;
    controller.HandleEvent(event);
    const auto saved = GameConfig::GetInstance().GetGamepadSettings();
    auto disabled = saved;
    disabled.enabled = false;
    controller.SetGamepadSettings(disabled);
    options.OpenningProcess();
    input(options, controlButton(Control::Close), SEASON3B::CNewKeyInput::KEY_NONE);
    const auto canvas = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y);
    const auto expected = ScreenRect(controlButton(Control::Close), PanelX, PanelY, canvas);
    const bool preserved = controller.IsConnected() && !controller.IsInputEnabled()
        && MouseX == expected.x + expected.w / 2 && MouseY == expected.y + expected.h / 2;

    if (!preserved)
        std::fprintf(stderr, "disabled controller: connected=%d enabled=%d pointer=%d,%d expected=%d,%d\n",
                     controller.IsConnected(), controller.IsInputEnabled(), MouseX, MouseY,
                     expected.x + expected.w / 2, expected.y + expected.h / 2);
    controller.SetGamepadSettings(saved);
    SDL_DetachVirtualJoystick(id);
    event.type = SDL_EVENT_GAMEPAD_REMOVED;
    controller.HandleEvent(event);
    return preserved;
}

// The reported failure left a panel outline but missing labels or leaked the world for one frame.
// Compare the static, ink-bearing part of the panel on *every* present, not just before and after.
bool stressDrag(SEASON3B::CNewUIOptionWindow& options, int sliderRow)
{
    const char* ini = std::getenv("MU_CONFIG_FILE");
    if (!ini)
        return false;
    const auto fileContents = [ini] {
        std::ifstream file(ini, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    };
    const auto                 diskBefore = fileContents();
    const auto                 stamp      = std::filesystem::last_write_time(ini);
    const auto                 slider     = track(row(sliderRow));
    const auto canvas = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y);
    const auto probe = ScreenRect({Margin + 3, 68, 202, 279}, PanelX, PanelY, canvas);
    const int x = probe.x * g_fScreenRate_x, top = probe.y * g_fScreenRate_y;
    const int w = probe.w * g_fScreenRate_x, h = probe.h * g_fScreenRate_y;
    std::vector<unsigned char> reference, pixels(static_cast<size_t>(w) * h * 3);
    int                        transitions = 0, previous = -1;
    for (int n = 0; n < 96; ++n)
    {
        const int dx = (slider.w - 1) * n / 95;
        input(options, {slider.x + dx, slider.y, 1, slider.h},
              n == 0 ? SEASON3B::CNewKeyInput::KEY_PRESS : SEASON3B::CNewKeyInput::KEY_REPEAT);
        const auto& cfg   = GameConfig::GetInstance();
        const int   value = sliderRow == 6 ? cfg.GetHapticSettings().intensityPercent
                                           : static_cast<int>(cfg.GetGamepadSettings().pointerSpeed);
        transitions += value != previous;
        previous = value;
        if (std::filesystem::last_write_time(ini) != stamp || fileContents() != diskBefore)
            return false;
        RHI::BeginFrame();
        glClearColor(.12f, .23f, .35f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginBitmap();
        options.Render();
        EndBitmap();
        IR::Flush();
        if (!RHI::ReadColorFramebuffer(x, static_cast<int>(WindowHeight) - top - h, w, h, pixels.data()))
            return false;
        if (n == 0)
        {
            reference = pixels;
            if (std::count_if(pixels.begin(), pixels.end(), [](unsigned char v) { return v > 180; }) < 100)
                return false;
        }
        else if (pixels != reference)
            return false;
        PlatformSwapBuffers(true);
    }
    input(options, {slider.x + slider.w - 1, slider.y, 1, slider.h}, SEASON3B::CNewKeyInput::KEY_RELEASE);
    return transitions >= 60 && fileContents() != diskBefore;
}
template <class Draw> bool snapshot(const char* label, Draw draw)
{
    RHI::BeginFrame();
    glClearColor(0.12f, 0.23f, 0.35f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    DisableDepthTest();
    BeginBitmap();
    draw();
    EndBitmap();
    IR::Flush();
    const size_t               w = WindowWidth, h = WindowHeight;
    std::vector<unsigned char> rgb(w * h * 3);
    if (!RHI::ReadWindowBackbuffer(static_cast<int>(w), static_cast<int>(h), rgb.data()))
        return false;
    std::ofstream out(std::string(label) + ".ppm", std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()), rgb.size());
    GrabEnable = true;
    PlatformSwapBuffers(true);
    std::error_code ec;
    std::filesystem::rename(GrabFileName, std::string(label) + ".jpg", ec);
    return out.good() && !ec;
}
}
int RunOptionsRenderProof()
{
#if defined(MU_MODAL_FRAME_PROOF)
    if (std::getenv("MU_MODAL_FRAME_PROOF"))
    {
        extern int RunModalFramebufferProof();
        return RunModalFramebufferProof();
    }
#endif
    if (!Bitmaps.LoadImage(BITMAP_FONT, L"Scratch.tga", GL_NEAREST, GL_CLAMP_TO_EDGE) || !g_pRenderText->Create(g_hDC))
        return 21;
    g_bWndActive = true;
    SEASON3B::CNewUIOptionWindow options;
    options.SetPos(PanelX, PanelY);
    options.OpenningProcess();
    input(options, controlButton(Control::Close), SEASON3B::CNewKeyInput::KEY_NONE);
    auto& navigator = Core::Input::FocusNavigator::Instance();
    const auto openedFocus = navigator.Current();
    if (!openedFocus || openedFocus->owner != reinterpret_cast<std::uintptr_t>(&options)
        || openedFocus->id != TabBase)
        return 33;
    if (!navigator.SetCurrent(&options, TabBase + 1))
        return 34;
    input(options, tab(0), SEASON3B::CNewKeyInput::KEY_NONE);
    const auto retainedFocus = navigator.Current();
    if (!retainedFocus || retainedFocus->id != TabBase + 1)
        return 35;
    if (!disabledControllerKeepsPointer(options))
        return 36;
    if (!snapshot("display", [&] { options.Render(); }))
        return 22;
    click(options, value(row(1)));
    if (!snapshot("dropdown", [&] { options.Render(); }))
        return 23;
    click(options, tab(1));  // dismiss dropdown first
    click(options, tab(1));
    if (!snapshot("interface", [&] { options.Render(); }))
        return 24;
    click(options, tab(2));
    input(options, track(row(6)), SEASON3B::CNewKeyInput::KEY_PRESS);
    if (!snapshot("drag", [&] { options.Render(); }))
        return 25;
    input(options, track(row(6)), SEASON3B::CNewKeyInput::KEY_RELEASE);
    if (std::getenv("MU_OPTIONS_DRAG_STRESS") && (!stressDrag(options, 3) || !stressDrag(options, 6)))
        return 30;
    click(options, tab(3));
    if (!snapshot("bindings", [&] { options.Render(); }))
        return 26;
    click(options, binding(2));
    if (!snapshot("picker", [&] { options.Render(); }))
        return 27;
    SEASON3B::CNewUIHelpWindow help;
    help.Show(true);
    help.OpenningProcess();
    if (!snapshot("help", [&] { help.Render(); }))
        return 28;
    help.NextPage();
    if (!snapshot("help-2", [&] { help.Render(); }))
        return 31;
    help.NextPage();
    if (!snapshot("help-3", [&] { help.Render(); }))
        return 32;
    help.StartTutorial();
    if (!snapshot("tutorial", [&] { help.Render(); }))
        return 29;
    return 0;
}

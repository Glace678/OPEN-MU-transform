// Opt-in test entry after the real Main has initialized SDL, GL and packaged fonts.
// A blank generated texture is only the writable font scratch atlas, not a UI mock.
#include "stdafx.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/Dialogs/NewUIHelpWindow.h"
#include "UI/NewUI/Options/OptionsLayout.h"
#include "UI/Legacy/UIControls.h"
#include "Core/Input/FocusNavigator.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/RHI/RHI.h"
#include "Render/Core/ImmediateRenderer.h"
#include "App/Platform/Windows/Winmain.h"
#include "I18N/All.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace
{
using namespace UI::Options;
constexpr int PanelX = (640 - Width) / 2, PanelY = (430 - Height) / 2;
void          input(SEASON3B::CNewUIOptionWindow& option, Rect r, SEASON3B::CNewKeyInput::KEY_STATE state)
{
    MouseX = PanelX + r.x + r.w / 2;
    MouseY = PanelY + r.y + r.h / 2;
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
    if (!Bitmaps.LoadImage(BITMAP_FONT, L"Scratch.tga", GL_NEAREST, GL_CLAMP_TO_EDGE) || !g_pRenderText->Create(g_hDC))
        return 21;
    g_bWndActive = true;
    SEASON3B::CNewUIOptionWindow options;
    options.SetPos(PanelX, PanelY);
    options.OpenningProcess();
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
    click(options, tab(3));
    if (!snapshot("bindings", [&] { options.Render(); }))
        return 26;
    click(options, binding(2));
    if (!snapshot("picker", [&] { options.Render(); }))
        return 27;
    SEASON3B::CNewUIHelpWindow help;
    help.OpenningProcess();
    if (!snapshot("help", [&] { help.Render(); }))
        return 28;
    help.StartTutorial();
    if (!snapshot("tutorial", [&] { help.Render(); }))
        return 29;
    return 0;
}

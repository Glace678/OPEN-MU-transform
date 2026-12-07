// Render actual client dialogs, legacy widgets and font surfaces without connecting to a server.
// The harness supplies flat diagnostic skins; layout, hit routing, drawing and teardown are production.
#include "stdafx.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/NewUISystem.h"
#include "Core/Input/FocusNavigator.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Sprites/GlobalBitmap.h"
#include <cstdio>
#include <cmath>
#include <string_view>
#include <vector>

namespace
{
using namespace SEASON3B;
using UI::Dialogs::DialogRect;
bool IsRed(const unsigned char* p) { return p[0] > 140 && p[1] < 80 && p[2] < 90; }

bool CheckFrameEdges(const std::vector<unsigned char>& pixels, DialogRect frame)
{
    const int w = int(WindowWidth), h = int(WindowHeight);
    const int row = int((frame.y + 8) * g_fScreenRate_y), col = int((frame.x + 4) * g_fScreenRate_x);
    const auto at = [&](int x, int y) { return pixels.data() + (std::size_t(y) * w + x) * 3; };
    int left = w, right = 0, top = h, bottom = 0;
    for (int x = 0; x < w; ++x)
        if (IsRed(at(x, row))) { left = std::min(left, x); right = x + 1; }
    for (int y = 0; y < h; ++y)
        if (IsRed(at(col, y))) { top = std::min(top, y); bottom = y + 1; }
    // Rasterizing an edge between physical pixels rounds to a sample center.
    const auto edge = [](float measured, float logical, float scale) {
        return std::abs(measured - logical * scale) <= 1.f;
    };
    const bool centered = edge(left, frame.x, g_fScreenRate_x) && edge(right, frame.x + frame.width, g_fScreenRate_x)
        && edge(top, frame.y, g_fScreenRate_y) && edge(bottom, frame.y + frame.height, g_fScreenRate_y)
        && std::abs(left + right - w) <= 1 && std::abs(top + bottom - h) <= 1;
    if (!centered)
        std::fprintf(stderr, "Modal edges %d..%d x %d..%d; expected center %d x %d\n", left, right, top, bottom, w, h);
    return centered;
}
bool Capture(CUIButton& legacy, CNewUIMessageBoxMng& boxes, DialogRect frame)
{
    RHI::BeginFrame();
    glClearColor(.02f, .03f, .04f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBitmap();
    legacy.Render();
    const bool rendered = boxes.Render();
    EndBitmap();
    IR::Flush();
    const auto error = glGetError();
    if (!rendered || error != GL_NO_ERROR)
    {
        std::fprintf(stderr, "Native modal draw returned %d, GL error 0x%x\n", int(rendered), unsigned(error));
        return false;
    }
    std::vector<unsigned char> pixels(static_cast<std::size_t>(WindowWidth) * WindowHeight * 3);
    if (!RHI::ReadWindowBackbuffer(WindowWidth, WindowHeight, pixels.data()))
        return false;
    const auto rgb = [&](int x, int y) {
        const int col = static_cast<int>(x * g_fScreenRate_x), row = static_cast<int>(y * g_fScreenRate_y);
        return pixels.data() + (static_cast<std::size_t>(row) * WindowWidth + col) * 3;
    };
    // The synthetic top panel is red and the separately drawn legacy button is green.
    const auto* panel = rgb(320, 198);
    const auto* widget = rgb(37, 27);
    const auto* outside = rgb(193, 198);
    if (!IsRed(panel) || widget[1] <= 120 || widget[0] >= 80 || outside[0] >= 50)
    {
        std::fprintf(stderr, "Panel RGB %u/%u/%u, widget %u/%u/%u, outside %u/%u/%u\n",
                     panel[0], panel[1], panel[2], widget[0], widget[1], widget[2], outside[0], outside[1], outside[2]);
        return false;
    }
    return CheckFrameEdges(pixels, frame);
}
}
int RunModalFramebufferProof()
{
    const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    if (!renderer || std::string_view(renderer).find("llvmpipe") == std::string_view::npos)
        return 101;
    if (!Bitmaps.LoadImage(BITMAP_FONT, L"Scratch.tga", GL_NEAREST, GL_CLAMP_TO_EDGE) ||
        !Bitmaps.LoadImage(BITMAP_INTERFACE_EX + 9, L"LegacyButton.tga", GL_NEAREST, GL_CLAMP_TO_EDGE) ||
        !g_pRenderText->Create(g_hDC))
        return 102;
    CNewUIManager ui;
    auto& boxes = *g_MessageBox;
    if (!boxes.Create(&ui))
        return 103;
    CUIButton legacy;
    legacy.Init(7, L"");
    legacy.SetSize(64, 16);
    legacy.SetPosition(32, 24);
    auto* common = boxes.NewMessageBox(MSGBOX_CLASS(CNewUICommonMessageBox));
    if (!common || !common->Create(MSGBOX_COMMON_TYPE_OKCANCEL) || !Capture(legacy, boxes, common->FrameRect()))
        return 104;
    auto& nav = Core::Input::FocusNavigator::Instance();
    if (nav.Size() != 2)
        return 105;
    boxes.PopMessageBox();
    if (nav.Size() || nav.Current())
        return 106;
    auto* entry = boxes.NewMessageBox(MSGBOX_CLASS(CNewUITextInputMsgBox));
    if (!entry || !entry->Create(MSGBOX_COMMON_TYPE_OKCANCEL, INPUTBOX_TYPE_TEXT))
        return 107;
    entry->AddMsg(L"First row");
    entry->AddMsg(L"Second row");
    auto* field = CUITextInputBox::GetFocusedPortable();
    if (!field || !Capture(legacy, boxes, entry->FrameRect()) || nav.Size() != 3 || !nav.SetCurrent(entry, 1))
        return 107;
    const auto expected = UI::Dialogs::MessageBoxLayoutSpec::Place(
        entry->FrameRect(), UI::Dialogs::ButtonPreset::TextInput, field->GetWidth(), field->GetHeight()).input;
    const auto focused = nav.Current();
    if (!focused || focused->x != expected.x || focused->y != expected.y || focused->width != expected.width ||
        focused->height != expected.height || field->GetPosition_x() != expected.x ||
        field->GetPosition_y() != expected.y)
        return 109;
    boxes.Release();
    if (nav.Size() || nav.Current() || CUITextInputBox::GetFocusedPortable() || glGetError() != GL_NO_ERROR)
        return 108;
    std::printf("%s: %ux%u modal frames, legacy widget, centered paint, GL_NO_ERROR, both focus owners cleared\n",
                renderer, WindowWidth, WindowHeight);
    return 0;
}

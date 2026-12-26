#include "stdafx.h"
#include "doctest.h"
#include "UI/Widgets/Win.h"
#include "UI/Widgets/WinEx.h"
#include "Character/CharacterFooterLayout.h"
#include "UI/NewUI/HUD/HudHeartbeatCadence.h"
#include "Core/Input/Input.h"
#include <array>
#include <cmath>

namespace
{
struct ResolutionScope
{
    ResolutionScope(float x, float y)
    {
        g_fScreenRate_x = x;
        g_fScreenRate_y = y;
    }
    ~ResolutionScope()
    {
        g_fScreenRate_x = 1.0f;
        g_fScreenRate_y = 1.0f;
    }
};

constexpr int LoginWidth   = 329;
constexpr int LoginHeight  = 245;
constexpr int NoBackground = -2;
}

TEST_CASE("CWin Create scales its actual device hit region for desktop and mobile")
{
    for (float scale : std::array{1.0f, 1.5f, 2.0f, 4.5f})
    {
        ResolutionScope resolution(scale, scale);
        CWin            window;
        window.Create(LoginWidth, LoginHeight, NoBackground);
        window.SetPositionArt(110, 90);
        window.Show(true);
        CHECK(window.GetWidth() == int(LoginWidth * scale));
        CHECK(window.GetHeight() == int(LoginHeight * scale));
        const LONG right  = window.GetXPos() + window.GetWidth();
        const LONG bottom = window.GetYPos() + window.GetHeight();
        CInput::Instance().SetCursorDevice(right - 1, bottom - 1);
        CHECK(window.CursorInWin(WA_ALL));
        CInput::Instance().SetCursorDevice(right, bottom - 1);
        CHECK_FALSE(window.CursorInWin(WA_ALL));
        CInput::Instance().SetCursorDevice(right - 1, bottom);
        CHECK_FALSE(window.CursorInWin(WA_ALL));
    }
}

TEST_CASE("CWin accepts the lower login button center at the Android drawable scale")
{
    ResolutionScope resolution(4.5f, 2.25f);
    constexpr float LoginArtX       = (640.0f - LoginWidth) / 2;
    constexpr float LoginArtY       = (480.0f - LoginHeight) / 2;
    constexpr float OkButtonCenterX = 150.0f + 54.0f / 2;
    constexpr float OkButtonCenterY = 200.0f + 30.0f / 2;
    CWin            window;
    window.Create(LoginWidth, LoginHeight, NoBackground);
    window.SetPositionArt(LoginArtX, LoginArtY);
    window.Show(true);
    CInput::Instance().SetCursorDevice(LONG((LoginArtX + OkButtonCenterX) * g_fScreenRate_x),
                                       LONG((LoginArtY + OkButtonCenterY) * g_fScreenRate_y));
    CHECK(window.CursorInWin(WA_ALL));
    window.Show(false);
    CHECK_FALSE(window.CursorInWin(WA_ALL));
}

TEST_CASE("CWin nonuniform keyboard viewport size keeps scene centering in device pixels")
{
    ResolutionScope resolution(4.5f, 1.5f);
    CWin            window;
    window.Create(LoginWidth, LoginHeight, NoBackground);
    window.SetPosition(int((640 - window.GetWidth() / g_fScreenRate_x) / 2 * g_fScreenRate_x),
                       int((480 - window.GetHeight() / g_fScreenRate_y) / 2 * g_fScreenRate_y));
    CHECK(window.GetWidth() == 1480);
    CHECK(window.GetHeight() == 367);
    // CWin's integer device coordinates can truncate a half-pixel center.
    CHECK(std::abs(window.GetXPos() - (640 * g_fScreenRate_x - window.GetWidth()) / 2.0f) <= 1.0f);
    CHECK(std::abs(window.GetYPos() - (480 * g_fScreenRate_y - window.GetHeight()) / 2.0f) <= 1.0f);
}

TEST_CASE("CWin recreation applies the new scale exactly once")
{
    CWin window;
    for (auto scale : std::array{POINT{1, 1}, POINT{4, 2}, POINT{2, 1}})
    {
        ResolutionScope resolution(float(scale.x), float(scale.y));
        window.Create(LoginWidth, LoginHeight, NoBackground);
        CHECK(window.GetWidth() == LoginWidth * scale.x);
        CHECK(window.GetHeight() == LoginHeight * scale.y);
        CHECK_FALSE(window.IsShow());
    }
}

TEST_CASE("CWin Create and art size setters use the same device units")
{
    ResolutionScope resolution(3.0f, 2.0f);
    CWin            window;
    window.Create(LoginWidth, LoginHeight, NoBackground);
    window.SetSize(LoginWidth, LoginHeight);
    CHECK(window.GetWidth() == LoginWidth * 3);
    CHECK(window.GetHeight() == LoginHeight * 2);
    window.SetSizeArt(400, 500, X);
    CHECK(window.GetWidth() == 1200);
    CHECK(window.GetHeight() == LoginHeight * 2);
    window.SetSizeArt(400, 500, Y);
    CHECK(window.GetHeight() == 1000);
}

TEST_CASE("CWin description device height is converted before composing an art size")
{
    for (float scale : std::array{1.0f, 2.0f, 4.5f})
    {
        ResolutionScope resolution(scale, scale);
        constexpr int   DescriptionArtHeight = 52;
        constexpr int   ButtonsArtHeight     = 290;
        CWin            description;
        description.Create(512, DescriptionArtHeight, NoBackground);
        CWin serverList;
        serverList.Create(0, 0, NoBackground);
        serverList.SetSizeArt(446, ButtonsArtHeight + description.GetHeight() / scale);
        CHECK(serverList.GetHeight() == int((ButtonsArtHeight + DescriptionArtHeight) * scale));
    }
}

TEST_CASE("character footer is anchored, compact and aspect-correct after every resize")
{
    using UI::CharacterSelection::FooterRect;
    using UI::CharacterSelection::LayoutFooter;

    // Include the reported screenshot, high DPI, ultrawide, portrait and odd dimensions.
    for (auto size : std::array{POINT{640, 480}, POINT{800, 600}, POINT{1280, 1024}, POINT{1920, 1080},
                                POINT{2047, 1142}, POINT{2560, 1080}, POINT{3840, 2160}, POINT{1080, 2400},
                                POINT{320, 240}, POINT{1001, 701}, POINT{640, 480}})
    {
        CAPTURE(size.x);
        CAPTURE(size.y);
        const float scaleX = size.x / 640.f, scaleY = size.y / 480.f;
        const auto  layout = LayoutFooter(size.x, size.y, (std::min)(scaleX, scaleY));
        auto checkInside = [size](const FooterRect& r) {
            CHECK(r.x >= 0);
            CHECK(r.y >= 0);
            CHECK(r.width > 0);
            CHECK(r.height > 0);
            CHECK(r.x + r.width <= size.x);
            CHECK(r.y + r.height <= size.y);
        };
        checkInside(layout.info);
        checkInside(layout.decoration);
        checkInside(layout.bar);
        CHECK(layout.decoration.x + layout.decoration.width == size.x);
        CHECK(layout.decoration.y + layout.decoration.height == size.y);
        // CWin uses a device-space parent rectangle before dispatch to the
        // button sprite. All four visual centers must pass that outer gate.
        ResolutionScope resolution(scaleX, scaleY);
        CWin            parent;
        parent.Create(0, 0, NoBackground);
        parent.SetSizeArt(layout.bar.width / scaleX, layout.bar.height / scaleY);
        parent.SetPosition(layout.bar.x, layout.bar.y);
        parent.Show(true);
        const auto& b = layout.buttons;
        for (const auto& button : b)
        {
            checkInside(button);
            CInput::Instance().SetCursorDevice(button.x + button.width / 2, button.y + button.height / 2);
            CHECK(parent.CursorInWin(WA_ALL));
            CHECK(button.y == layout.bar.y);
            CHECK(button.y + button.height == layout.bar.y + layout.bar.height);
            CHECK(button.x >= layout.bar.x);
            CHECK(button.x + button.width <= layout.bar.x + layout.bar.width);
            CHECK(button.width < 43 * scaleX);
            CHECK(button.height < 24 * scaleY);
            CHECK(std::abs(button.width - button.height * 54.f / 30.f) <= 1.5f);
        }
        CHECK(b[0].x == size.x - b[3].x - b[3].width);
        CHECK(b[0].x + b[0].width < b[1].x);
        CHECK(b[1].x + b[1].width < layout.info.x);
        CHECK(layout.info.x + layout.info.width < b[2].x);
        CHECK(b[2].x + b[2].width < b[3].x);
    }
}

TEST_CASE("centered legacy panels keep device-space aspect and half-open pointer bounds")
{
    constexpr float left = (640.f - LoginWidth) * 0.5f;
    constexpr float top = (480.f - LoginHeight) * 0.5f;
    constexpr std::array sizes{POINT{1280, 720}, POINT{1920, 1080}, POINT{2560, 1440},
                               POINT{3840, 2160}, POINT{3440, 1440}};
    for (const auto size : sizes)
    {
        CAPTURE(size.x);
        CAPTURE(size.y);
        const float sx = size.x / 640.f, sy = size.y / 480.f;
        ResolutionScope resolution(sx, sy);
        CWin panel;
        panel.SetCenteredArt(true);
        panel.Create(LoginWidth, LoginHeight, NoBackground);
        panel.SetPositionArt(left, top);
        panel.Show(true);

        CHECK(std::abs(panel.GetWidth() - LoginWidth * sy) <= 1.f);
        CHECK(std::abs(panel.GetHeight() - LoginHeight * sy) <= 1.f);
        CHECK(std::abs(panel.GetXPos() * 2 + panel.GetWidth() - size.x) <= 2);
        CHECK(std::abs(panel.GetYPos() * 2 + panel.GetHeight() - size.y) <= 2);

        const LONG x = panel.GetXPos(), y = panel.GetYPos();
        const LONG right = x + panel.GetWidth(), bottom = y + panel.GetHeight();
        constexpr auto active = WA_ALL;
        for (const auto edge : std::array{POINT{x, y}, POINT{right - 1, bottom - 1}})
        {
            CInput::Instance().SetCursorDevice(edge.x, edge.y);
            CHECK(panel.CursorInWin(active));
        }
        for (const auto edge : std::array{POINT{x - 1, y}, POINT{x, y - 1}, POINT{right, y}, POINT{x, bottom}})
        {
            CInput::Instance().SetCursorDevice(edge.x, edge.y);
            CHECK_FALSE(panel.CursorInWin(active));
        }
        const auto canvas = UI::Layout::PanelCanvas::ForRates(sx, sy);
        CHECK(canvas.TextX(left + 2) * sx > x);
        CHECK((canvas.TextX(left + 2) + canvas.TextWidth(LoginWidth - 5)) * sx < right);
        CHECK(canvas.InverseX(canvas.X(left)) == doctest::Approx(left));
    }
}

TEST_CASE("all footer widths fit even when DPI and aspect ratio vary independently")
{
    using namespace UI::CharacterSelection;
    unsigned invalid{};
    for (int width = 320; width <= 3840; ++width)
        for (int height : {0, 1, 37, 240, 800, 2160})
            for (float scale : {0.f, .75f, 1.25f, 2.f, 6.5f, 1500.f})
            {
                const auto frame = LayoutFooter(width, height, scale);
                auto inside = [width, height](FooterRect r) {
                    return r.x >= 0 && r.y >= 0 && r.width >= 0 && r.height >= 0 &&
                           r.x + r.width <= width && r.y + r.height <= height;
                };
                const std::array sequence{frame.buttons[0], frame.buttons[1], frame.info, frame.buttons[2], frame.buttons[3]};
                int previousRight = 0;
                for (auto r : sequence)
                {
                    invalid += !inside(r) || previousRight > r.x;
                    previousRight = r.x + r.width;
                }
                invalid += !inside(frame.bar) || !inside(frame.decoration);
            }
    CHECK(invalid == 0);
}

TEST_CASE("HUD heartbeat is a single update event, independent of frames and tick wrap")
{
    UI::HUD::HeartbeatCadence beat;
    CHECK_FALSE(beat.Update(0, 20, 100));
    CHECK(beat.Update(0xfffffff0u, 19, 100));
    for (unsigned i = 0; i < 1000; ++i)
        REQUIRE_FALSE(beat.Update(0xfffffff0u + i, 1, 100));
    CHECK(beat.Update(0xfffffff0u + 1000u, 1, 100));
    CHECK_FALSE(beat.Update(1001u, 0, 100));
    CHECK(beat.Update(1001u, 19, 100));
    CHECK_FALSE(beat.Update(2001u, 0, 0));
}

namespace
{
struct InputButtonScope
{
    ~InputButtonScope() { CInput::Instance().SetLBtnState(false, false); }
};

struct DisplayMode
{
    int   width;
    int   height;
    float dpiScale;
};

constexpr std::array HighDpiDisplayModes = {
    DisplayMode{800, 600, 1.0f},   DisplayMode{1280, 720, 1.0f}, DisplayMode{1920, 1080, 1.0f},
    DisplayMode{2560, 1440, 1.0f}, DisplayMode{3840, 2160, 1.0f}, DisplayMode{3840, 2160, 2.0f},
};

class InspectableWinEx : public CWinEx
{
public:
    int GetLineCount() const { return m_nBgSideNow; }
    int SideDeviceHeight() const { return GetSideDeviceHeight(); }
};

void CreateResizableTestWinEx(InspectableWinEx& win, int sideTexId = 13, int sideTexHeight = 4)
{
    SImgInfo imgInfo[WE_BG_MAX] = {
        {11, 0, 0, 4, 4},
        {12, 0, 0, 512, 6},
        {12, 0, 6, 512, 6},
        {sideTexId, 0, 0, 3, sideTexHeight},
        {sideTexId, 3, 0, 3, sideTexHeight},
    };
    win.Create(imgInfo, 1, 25);
}
}  // namespace

TEST_CASE("CWinEx SetSize preserves exact 10-line count across desktop and High-DPI scales")
{
    for (const auto& mode : HighDpiDisplayModes)
    {
        const float scaleX = (mode.width * mode.dpiScale) / 640.0f;
        const float scaleY = (mode.height * mode.dpiScale) / 480.0f;
        CAPTURE(mode.width);
        CAPTURE(mode.height);
        CAPTURE(mode.dpiScale);
        ResolutionScope  resolution(scaleX, scaleY);
        InspectableWinEx win;
        CreateResizableTestWinEx(win);
        win.SetPositionArt(64.0f, 120.0f);
        win.SetLine(10);
        const int targetHeightPx = win.GetHeight();

        win.SetLine(1);
        win.SetSize(targetHeightPx);
        CHECK(win.GetLineCount() == 10);
        CHECK(win.GetHeight() == targetHeightPx);
    }
}

TEST_CASE("CWinEx drag extends by one line per scaled side step across High-DPI scales")
{
    InputButtonScope inputGuard;
    for (const auto& mode : HighDpiDisplayModes)
    {
        const float scaleX = (mode.width * mode.dpiScale) / 640.0f;
        const float scaleY = (mode.height * mode.dpiScale) / 480.0f;
        CAPTURE(mode.width);
        CAPTURE(mode.height);
        CAPTURE(mode.dpiScale);
        ResolutionScope  resolution(scaleX, scaleY);
        InspectableWinEx win;
        CreateResizableTestWinEx(win);
        win.SetPositionArt(64.0f, 120.0f);
        win.SetLine(10);
        win.Show(true);
        win.Active(true);

        const int  sideStepPx = win.SideDeviceHeight();
        const LONG centerX    = win.GetXPos() + win.GetWidth() / 2;
        const LONG bottomY    = win.GetYPos() + win.GetHeight();

        CInput::Instance().SetCursorDevice(centerX, bottomY - 1);
        CInput::Instance().SetLBtnState(true, false);
        win.Update(0.0);
        CHECK(win.GetState() == WS_EXTEND_DN);
        CHECK(win.GetLineCount() == 10);

        CInput::Instance().SetCursorDevice(centerX, bottomY - 1 + sideStepPx);
        CInput::Instance().SetLBtnState(false, false);
        win.Update(0.0);
        CHECK(win.GetLineCount() == 11);

        CInput::Instance().SetLBtnState(false, true);
        win.Update(0.0);
        CHECK(win.GetState() == WS_NORMAL);

        win.SetLine(10);
        win.SetPositionArt(64.0f, 120.0f);
        const LONG topY = win.GetYPos();

        CInput::Instance().SetCursorDevice(centerX, topY + 1);
        CInput::Instance().SetLBtnState(true, false);
        win.Update(0.0);
        CHECK(win.GetState() == WS_EXTEND_UP);
        CHECK(win.GetLineCount() == 10);

        CInput::Instance().SetCursorDevice(centerX, topY + 1 - sideStepPx);
        CInput::Instance().SetLBtnState(false, false);
        win.Update(0.0);
        CHECK(win.GetLineCount() == 11);
        CHECK(std::abs((topY - win.GetYPos()) - sideStepPx) <= 1);

        CInput::Instance().SetLBtnState(false, true);
        win.Update(0.0);
        CHECK(win.GetState() == WS_NORMAL);
    }
}

TEST_CASE("CWin and CWinEx scale move and resize hit strips consistently in art space")
{
    for (const auto& mode : HighDpiDisplayModes)
    {
        const float scaleX = (mode.width * mode.dpiScale) / 640.0f;
        const float scaleY = (mode.height * mode.dpiScale) / 480.0f;
        CAPTURE(mode.width);
        CAPTURE(mode.height);
        CAPTURE(mode.dpiScale);
        ResolutionScope  resolution(scaleX, scaleY);
        InspectableWinEx win;
        CreateResizableTestWinEx(win);
        win.SetPositionArt(64.0f, 120.0f);
        win.SetLine(10);
        win.Show(true);

        const LONG centerX = win.GetXPos() + win.GetWidth() / 2;
        const LONG topY    = win.GetYPos();
        const LONG bottomY = topY + win.GetHeight();

        const int moveStripPx = static_cast<int>(std::lround(26.0f * scaleY));
        const int downStripPx = static_cast<int>(std::lround(5.0f * scaleY));
        const int upStripPx   = static_cast<int>(std::lround(4.0f * scaleY));

        CInput::Instance().SetCursorDevice(centerX, topY + moveStripPx - 1);
        CHECK(win.CursorInWin(WA_MOVE));
        CInput::Instance().SetCursorDevice(centerX, topY + moveStripPx);
        CHECK_FALSE(win.CursorInWin(WA_MOVE));
        CHECK(moveStripPx / scaleY == doctest::Approx(26.0f).epsilon(0.05));

        CInput::Instance().SetCursorDevice(centerX, bottomY - downStripPx);
        CHECK(win.CursorInWin(WA_EXTEND_DN));
        CInput::Instance().SetCursorDevice(centerX, bottomY - downStripPx - 1);
        CHECK_FALSE(win.CursorInWin(WA_EXTEND_DN));
        CHECK(downStripPx / scaleY == doctest::Approx(5.0f).epsilon(0.1));

        CInput::Instance().SetCursorDevice(centerX, topY + upStripPx - 1);
        CHECK(win.CursorInWin(WA_EXTEND_UP));
        CInput::Instance().SetCursorDevice(centerX, topY + upStripPx);
        CHECK_FALSE(win.CursorInWin(WA_EXTEND_UP));
        CHECK(upStripPx / scaleY == doctest::Approx(4.0f).epsilon(0.1));
    }
}

TEST_CASE("CWinEx guards zero side texture height and clamps tiny scale strips to 1px")
{
    InputButtonScope inputGuard;
    {
        ResolutionScope  resolution(2.0f, 2.0f);
        InspectableWinEx win;
        CreateResizableTestWinEx(win, -1, 0);
        win.SetPositionArt(64.0f, 120.0f);
        win.Show(true);
        win.Active(true);
        CHECK(win.SideDeviceHeight() == 0);

        const int linesBefore = win.GetLineCount();
        win.SetSize(200);
        CHECK(win.GetLineCount() == linesBefore);

        CInput::Instance().SetCursorDevice(win.GetXPos() + 10, win.GetYPos() + 1);
        CInput::Instance().SetLBtnState(true, false);
        win.Update(0.0);
        CHECK(win.GetLineCount() == linesBefore);
    }

    {
        ResolutionScope  resolution(0.05f, 0.05f);
        InspectableWinEx win;
        CreateResizableTestWinEx(win, 13, 4);
        win.SetPositionArt(100.0f, 100.0f);
        win.SetLine(10);
        win.Show(true);
        CHECK(win.SideDeviceHeight() == 1);

        const LONG centerX = win.GetXPos() + win.GetWidth() / 2;
        const LONG topY    = win.GetYPos();
        const LONG bottomY = topY + win.GetHeight();

        CInput::Instance().SetCursorDevice(centerX, topY);
        CHECK(win.CursorInWin(WA_MOVE));
        CHECK(win.CursorInWin(WA_EXTEND_UP));
        CInput::Instance().SetCursorDevice(centerX, bottomY - 1);
        CHECK(win.CursorInWin(WA_EXTEND_DN));
    }
}

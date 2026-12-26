#include "stdafx.h"
#include "doctest.h"
#include "UI/Widgets/GaugeBar.h"
#include "UI/Widgets/Win.h"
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

TEST_CASE("CGaugeBar hitboxes and getters match live PanelCanvas device coords across widescreen and art scales")
{
    struct GaugeCase
    {
        int   screenWidthPx;
        int   screenHeightPx;
        float artScale;
    };

    constexpr std::array cases{
        GaugeCase{800, 600, 1.0f},   GaugeCase{1280, 720, 1.0f},  GaugeCase{1920, 1080, 1.0f},
        GaugeCase{2560, 1440, 1.0f}, GaugeCase{3440, 1440, 1.0f}, GaugeCase{3840, 2160, 1.0f},
        GaugeCase{3840, 2160, 2.0f},
    };
    constexpr int   gaugeArtWidth  = 160;
    constexpr int   gaugeArtHeight = 4;
    constexpr float originArtX     = 240.0f;
    constexpr float originArtY     = 180.0f;

    for (const auto& tc : cases)
    {
        CAPTURE(tc.screenWidthPx);
        CAPTURE(tc.screenHeightPx);
        CAPTURE(tc.artScale);

        const float rateX = static_cast<float>(tc.screenWidthPx) / 640.0f;
        const float rateY = static_cast<float>(tc.screenHeightPx) / 480.0f;
        ResolutionScope resolution(rateX, rateY);

        CGaugeBar gauge;
        gauge.Create(gaugeArtWidth, gaugeArtHeight, -1, nullptr, 0, 0, -1, true, tc.artScale, tc.artScale);
        gauge.SetCenteredArt(true);
        gauge.SetPositionArt(originArtX, originArtY);
        gauge.Show(true);

        CGaugeBar spriteBacked;
        spriteBacked.Create(gaugeArtWidth, gaugeArtHeight, -1, nullptr, gaugeArtWidth, gaugeArtHeight, 1, true,
                            tc.artScale, tc.artScale);
        spriteBacked.SetCenteredArt(true);
        spriteBacked.SetPositionArt(originArtX, originArtY);
        spriteBacked.Show(true);

        const int left   = gauge.GetXPos();
        const int top    = gauge.GetYPos();
        const int right  = left + gauge.GetWidth();
        const int bottom = top + gauge.GetHeight();

        // Gauge-only mode must match CSprite-backed geometry to 0 px on every ABI.
        CHECK(left == spriteBacked.GetXPos());
        CHECK(top == spriteBacked.GetYPos());
        CHECK(gauge.GetWidth() == spriteBacked.GetWidth());
        CHECK(gauge.GetHeight() == spriteBacked.GetHeight());

        // Allow 1 px truncation slack between compile-time binary32 folding and runtime x87 on non-dyadic aspects.
        const auto canvas        = UI::Layout::PanelCanvas::ForRates(rateX, rateY);
        const int  expectedLeft  = static_cast<int>(canvas.X(originArtX * tc.artScale) * rateX);
        const int  expectedRight = static_cast<int>(canvas.X((originArtX + gaugeArtWidth) * tc.artScale) * rateX);
        const int  expectedTop   = static_cast<int>(originArtY * tc.artScale * rateY);
        const int  expectedBot   = static_cast<int>((originArtY + gaugeArtHeight) * tc.artScale * rateY);
        CHECK(std::abs(left - expectedLeft) <= 1);
        CHECK(top == expectedTop);
        CHECK(std::abs(right - expectedRight) <= 1);
        CHECK(bottom == expectedBot);

        for (const auto inside : std::array{POINT{left, top}, POINT{right - 1, bottom - 1}})
        {
            CInput::Instance().SetCursorDevice(inside.x, inside.y);
            CHECK(gauge.CursorInObject());
            CHECK(spriteBacked.CursorInObject());
        }
        for (const auto outside : std::array{POINT{left - 1, top}, POINT{left, top - 1},
                                             POINT{right, top}, POINT{left, bottom}})
        {
            CInput::Instance().SetCursorDevice(outside.x, outside.y);
            CHECK_FALSE(gauge.CursorInObject());
            CHECK_FALSE(spriteBacked.CursorInObject());
        }
    }
}

TEST_CASE("CGaugeBar has zero drift after 1280x720 to 3840x2160 resize across all gauge modes")
{
    constexpr float originArtX     = 240.0f;
    constexpr float originArtY     = 180.0f;
    constexpr int   gaugeArtWidth  = 160;
    constexpr int   gaugeArtHeight = 12;

    ResolutionScope resolution(1280.0f / 640.0f, 720.0f / 480.0f);

    // Mode 1: gauge-only (matches CServerSelWin::m_aServerGauge)
    CGaugeBar gaugeOnly;
    gaugeOnly.Create(gaugeArtWidth, gaugeArtHeight, -1);
    gaugeOnly.SetCenteredArt(true);
    gaugeOnly.SetPositionArt(originArtX, originArtY);
    gaugeOnly.Show(true);

    // Mode 2: response-size fallback (nBackTexID < 0, nBackWidth/Height > 0)
    CGaugeBar responseBar;
    responseBar.SetCenteredArt(true);
    responseBar.Create(gaugeArtWidth, gaugeArtHeight, -1, nullptr, 180, 20, -1);
    responseBar.SetPositionArt(originArtX, originArtY);
    responseBar.Show(true);

    // Mode 3: background sprite (nBackTexID >= 0)
    CGaugeBar backgroundBar;
    backgroundBar.SetCenteredArt(true);
    backgroundBar.Create(gaugeArtWidth, gaugeArtHeight, -1, nullptr, 180, 20, 1);
    backgroundBar.SetPositionArt(originArtX, originArtY);
    backgroundBar.Show(true);

    // Resize 1280x720 -> 3840x2160 without calling SetPositionArt again.
    g_fScreenRate_x = 3840.0f / 640.0f;
    g_fScreenRate_y = 2160.0f / 480.0f;
    CSprite::RefreshAllResolutionScales();

    const auto canvas       = UI::Layout::PanelCanvas::ForRates(g_fScreenRate_x, g_fScreenRate_y);
    const int  expectedX    = static_cast<int>(canvas.X(originArtX) * g_fScreenRate_x);
    const int  expectedY    = static_cast<int>(originArtY * g_fScreenRate_y);
    const int  expectedW160 = static_cast<int>(canvas.X(originArtX + gaugeArtWidth) * g_fScreenRate_x) - expectedX;
    const int  expectedH12  = static_cast<int>((originArtY + gaugeArtHeight) * g_fScreenRate_y) - expectedY;
    const int  expectedW180 = static_cast<int>(canvas.X(originArtX + 180.0f) * g_fScreenRate_x) - expectedX;
    const int  expectedH20  = static_cast<int>((originArtY + 20.0f) * g_fScreenRate_y) - expectedY;

    CHECK(gaugeOnly.GetXPos() == expectedX);
    CHECK(gaugeOnly.GetYPos() == expectedY);
    CHECK(gaugeOnly.GetWidth() == expectedW160);
    CHECK(gaugeOnly.GetHeight() == expectedH12);
    CInput::Instance().SetCursorDevice(expectedX + expectedW160 - 1, expectedY + expectedH12 - 1);
    CHECK(gaugeOnly.CursorInObject());
    CInput::Instance().SetCursorDevice(expectedX + expectedW160, expectedY);
    CHECK_FALSE(gaugeOnly.CursorInObject());

    CHECK(responseBar.GetXPos() == expectedX);
    CHECK(responseBar.GetYPos() == expectedY);
    CHECK(responseBar.GetWidth() == expectedW180);
    CHECK(responseBar.GetHeight() == expectedH20);
    CHECK(backgroundBar.GetXPos() == expectedX);
    CHECK(backgroundBar.GetYPos() == expectedY);
    CHECK(backgroundBar.GetWidth() == expectedW180);
    CHECK(backgroundBar.GetHeight() == expectedH20);

    CInput::Instance().SetCursorDevice(expectedX + expectedW180 - 1, expectedY + expectedH20 - 1);
    CHECK(responseBar.CursorInObject());
    CHECK(backgroundBar.CursorInObject());
    CInput::Instance().SetCursorDevice(expectedX + expectedW180, expectedY);
    CHECK_FALSE(responseBar.CursorInObject());
    CHECK_FALSE(backgroundBar.CursorInObject());
}

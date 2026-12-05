#include <doctest.h>
#include "UI/NewUI/Options/OptionsLayout.h"
#include "UI/NewUI/Dialogs/HelpPanelLayout.h"
#include "Core/Time/DisplayFrameRates.h"
#include "Core/Time/FrameClock.h"
#include "Core/Text/UIFontMetrics.h"
#include "Core/Input/GamepadTypes.h"
#include <utility>
#include <limits>

using namespace UI::Options;
TEST_CASE("physical display presets include the nominal maximum exactly once and never exceed it")
{
    for (double hz : {24., 60., 75., 90., 100., 119.88, 143.98, 144., 165., 170., 240., 360., 480., 600.})
    {
        auto      rates = Core::Time::DisplayFrameRates(hz);
        const int limit = static_cast<int>(std::lround(hz));
        REQUIRE_FALSE(rates.empty());
        CHECK(rates.back() == limit);
        CHECK(std::adjacent_find(rates.begin(), rates.end(), std::greater_equal<int>()) == rates.end());
        CHECK(std::all_of(rates.begin(), rates.end(), [=](int r) { return r <= limit; }));
        CHECK(std::binary_search(rates.begin(), rates.end(), 180) == (limit >= 180));
        CHECK(std::binary_search(rates.begin(), rates.end(), 240) == (limit >= 240));
    }
    CHECK(Core::Time::DisplayFrameRates(0) == Core::Time::DisplayFrameRates(60));
    CHECK(Core::Time::DisplayFrameRates(std::numeric_limits<double>::quiet_NaN()).back() == 60);
    const auto saved = Core::Time::DisplayFrameRates(170, 87);
    CHECK(std::count(saved.begin(), saved.end(), 87) == 1);
    Core::Time::FrameTimingSettings s;
    s.mode           = Core::Time::FrameRateMode::Fixed;
    s.fixedFrameRate = 240;
    s.verticalSync   = false;
    for (double rate : {240., 143.98, 60., 240.})
    {
        auto p = Core::Time::ResolveFramePolicy(s, {rate, true}, true, false, {rate, true});
        CHECK(p.effectiveFrameRate == doctest::Approx(rate));
        CHECK(s.fixedFrameRate == 240);
    }
}
TEST_CASE("each localized label, value, hitbox and binding lives inside a distinct row")
{
    for (const auto [w, h] : {std::pair{800, 600}, {1024, 768}, {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440}})
    {
        const float x = w / 640.f, y = h / 480.f;
        const auto canvas = UI::Layout::PanelCanvas::ForRates(x, y);
        constexpr auto panelX = (640 - Width) / 2, panelY = (430 - Height) / 2;
        const auto frame = ScreenRect({0, 0, Width, Height}, panelX, panelY, canvas);
        CHECK(std::abs(frame.w * x - Width * y) <= x);
        CHECK(std::abs((frame.x * 2 + frame.w) * x - w) <= x * 2);
        const auto button = ScreenRect(controlButton(Control::Close), panelX, panelY, canvas);
        CHECK(button.contains(button.x, button.y));
        CHECK(button.contains(button.x + button.w - 1, button.y + button.h - 1));
        CHECK_FALSE(button.contains(button.x + button.w, button.y));
        CHECK_FALSE(button.contains(button.x, button.y + button.h));
        for (int preset : {0, 1, 2})
        {
            const int ink = Core::Text::UIPixelHeight(preset, y);
            CHECK(((640 - Width) / 2 + Width) * x <= w);
            CHECK(((430 - Height) / 2 + Height) * y <= h);
            for (int i = 0; i < 9; ++i)
            {
                auto a = row(i), b = row(i + 1);
                CHECK(std::lround((b.y - a.y) * y) >= static_cast<int>(std::ceil(ink * 1.45)));
                CHECK(a.y + a.h <= b.y);
                const auto caption = ScreenRect(label(a), panelX, panelY, canvas);
                const auto slider = ScreenRect(track(a), panelX, panelY, canvas);
                const auto valueBox = ScreenRect(readout(a), panelX, panelY, canvas);
                CHECK(caption.x + caption.w < slider.x);
                CHECK(slider.x + slider.w < valueBox.x);
                auto u = binding(i), v = binding(i + 1);
                CHECK(u.y + u.h < v.y);
                CHECK(u.h * y >= ink);
            }
            for (int section = 0; section < static_cast<int>(UI::Help::ReferenceCounts.size()); ++section)
                for (int card = 0; card < UI::Help::cardCount(section); ++card)
                {
                    const int count = UI::Help::entriesOnCard(section, card);
                    CHECK(count > 0);
                    CHECK(count <= 10);
                    if (card + 1 == UI::Help::cardCount(section))
                        CHECK(card * UI::Help::EntriesPerCard + count == UI::Help::ReferenceCounts[section]);
                    CHECK(UI::Help::Width * UI::Help::referenceHeight(count) <= 264 * 119);
                    const auto first = UI::Help::entry(0, count), next = UI::Help::entry(1, count);
                    CHECK(std::lround((next.y - first.y) * y) >= std::ceil(ink * 1.45));
                    CHECK(first.y + first.h < next.y);
                    CHECK(first.x + first.w < UI::Help::entry((count + 1) / 2, count).x);
                    CHECK(UI::Help::Top + UI::Help::referenceHeight(count) < 430);
                }
            CHECK(binding(VisibleBindings - 1).y + binding(VisibleBindings - 1).h < Footer.y);
            CHECK(controlButton(Control::LongTest).y + controlButton(Control::LongTest).h < Footer.y);
        }
    }
}
TEST_CASE("navigate past the scroll edge, capture and swap, cancel then restore defaults")
{
    BindingList list;
    auto        map = Core::Input::DefaultGamepadBindings();
    for (int row = 0; row < BindingCount; ++row)
    {
        list.reveal(row);
        CHECK(row >= list.first);
        CHECK(row < list.first + VisibleBindings);
    }
    CHECK(list.first == BindingCount - VisibleBindings);
    list.arm(15);
    CHECK(list.capture == 15);
    const auto previous = map[15], target = map[2];
    REQUIRE(Core::Input::RebindGamepadAction(map, static_cast<Core::Input::RemappableGamepadAction>(list.cancel()),
                                             target));
    CHECK(map[15] == target);
    CHECK(map[2] == previous);
    list.arm(0);
    auto after = map;
    CHECK(list.cancel() == 0);
    CHECK(list.capture == -1);
    CHECK(map == after);
    list.scroll(-500);
    CHECK(list.first == 0);
    list.scroll(500);
    CHECK(list.first == BindingCount - VisibleBindings);
    const auto bar = scrollTrack();
    list.dragTo(bar.y, bar.y, bar.h);
    CHECK(list.first == 0);
    list.dragTo(bar.y + bar.h / 2, bar.y, bar.h);
    CHECK(list.first == (BindingCount - VisibleBindings) / 2);
    list.dragTo(bar.y + bar.h, bar.y, bar.h);
    CHECK(list.first == BindingCount - VisibleBindings);
    map = Core::Input::DefaultGamepadBindings();
    CHECK(map[15] == previous);
    CHECK(map[2] == target);
}
TEST_CASE("a drag previews every change and commits once on release, blur, or close")
{
    SettingsCommit edit;
    int            saves = 0;
    auto           save  = [&] { ++saves; };
    for (int event = 0; event < 100; ++event)
    {
        edit.changed();
        edit.finish(true, save);
    }
    CHECK(saves == 0);
    edit.finish(false, save);
    CHECK(saves == 1);
    edit.finish(false, save);
    CHECK(saves == 1);
    edit.changed();
    edit.finish(false, save);
    edit.finish(false, save);
    CHECK(saves == 2);
}

TEST_CASE("right-docked side panels stay in their own column with transformed close hotspots")
{
    constexpr std::array sizes{std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{2560, 1440},
                               std::pair{3840, 2160}, std::pair{3440, 1440}};
    for (const auto [w, h] : sizes)
    {
        CAPTURE(w);
        CAPTURE(h);
        const float sx = w / 640.f, sy = h / 480.f;
        for (const int right : {640, 450, 260})
        {
            const auto canvas = UI::Layout::PanelCanvas::ForRates(sx, sy).AtRightEdge(right);
            const auto panel = ScreenRect({right - 190, 0, 190, 429}, 0, 0, canvas);
            const auto close = ScreenRect({right - 21, 7, 13, 12}, 0, 0, canvas);
            CHECK(panel.x >= right - 190);
            CHECK(panel.x + panel.w == right);
            CHECK(std::abs(panel.w * sx - 190 * sy) <= sx);
            CHECK(panel.contains(close.x, close.y));
            CHECK(panel.contains(close.x + close.w - 1, close.y + close.h - 1));
            CHECK_FALSE(close.contains(close.x + close.w, close.y));
            CHECK_FALSE(close.contains(close.x - 1, close.y));
        }
    }
}

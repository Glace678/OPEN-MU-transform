// Purpose: Verify reusable NewUI presentation geometry and dirty text extents.
// Entry points: Doctest frames, resize/reflow, scrolling, and HUD edge checks.
// Collaborators: Uses production layout helpers and a deterministic font mock.
// Invariant: Read-only frames make no text measurements or history mutations.
#include <doctest.h>

#include "UI/NewUI/HUD/ChatRowLayoutCache.h"
#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
#include "UI/NewUI/HUD/LowLifeHeartbeatGate.h"
#include "UI/NewUI/Character/CharacterPanelLayout.h"
#include "UI/NewUI/Options/OptionsLayout.h"

#include <array>
#include <ostream>
#include <utility>

TEST_CASE("chat layout reuses measured row bounds for 200 frames and whisper hit-testing")
{
    using namespace UI::Chat;
    ChatRowLayoutCache cache;
    ChatRowLayoutKey key{1, 1.f, 100};
    int calls = 0;
    int rasters = 0;
    const auto measure = [&](const wchar_t*, std::size_t size) {
        ++calls;
        return static_cast<int>(size * 5);
    };
    const auto layout = [&](const ChatSource& source, ChatRowLayoutKey epoch) {
        auto rows = ChatRowLayoutCache::Prepare(source.sender, source.text, source.style, epoch, measure);
        for (auto& row : rows)
        {
            row.glyphs = std::make_shared<ChatGlyphRun>();
            ++rasters;
        }
        return rows;
    };
    REQUIRE(cache.RefreshLayout(key, layout));
    const ChatSource sample{L"Cat", L"wide text", 1};
    for (int row = 0; row < 20; ++row)
        cache.Append(sample, layout(sample, key));
    const int warmupCalls = calls;
    REQUIRE(warmupCalls > 0);
    const auto firstGlyph = cache.Rows().front().glyphs;
    REQUIRE(rasters == 20);

    for (int frame = 0; frame < 200; ++frame)
    {
        CHECK_FALSE(cache.RefreshLayout(key, layout));
        const ChatViewport viewport{9, 460, 230, 4, 4, 15, 3, 15, 19};
        CHECK(viewport.FirstRow() == 5);
        for (int i = viewport.FirstRow(); i <= viewport.lastRow; ++i)
        {
            const auto& row = cache.Rows()[i];
            const auto draw = viewport.RowRect(i, row.width);
            const auto hit = viewport.RowRect(i, cache.Rows()[i].width);
            CHECK(draw.Contains(hit.x, hit.y));
            CHECK(draw.Contains(hit.x + hit.width - 1, hit.y + hit.height - 1));
            CHECK_FALSE(draw.Contains(hit.x + hit.width, hit.y));
            CHECK_FALSE(draw.Contains(hit.x, hit.y + hit.height));
        }
    }
    CHECK(calls == warmupCalls);
    CHECK(rasters == 20);
    CHECK(cache.Rows().front().glyphs == firstGlyph);
    const int beforeAppend = calls;
    cache.Append(sample, layout(sample, key));
    CHECK(calls > beforeAppend);
    CHECK(rasters == 21);
    CHECK(calls - beforeAppend < warmupCalls);
    CHECK_FALSE(cache.RefreshLayout(key, layout));

    auto resizedKey = key;
    resizedKey.availableWidth = 40;
    CHECK(cache.RefreshLayout(resizedKey, layout));
    REQUIRE(cache.Rows().size() >= 42);
    CHECK(cache.Rows().front().width <= resizedKey.availableWidth);
    CHECK(cache.Rows().front().glyphs != firstGlyph);
    const int afterResize = calls;
    CHECK_FALSE(cache.RefreshLayout(resizedKey, layout));
    CHECK(calls == afterResize);

    resizedKey.scaleX += .01f;
    CHECK(cache.RefreshLayout(resizedKey, layout));
    CHECK(calls > afterResize);
    const int afterScale = calls;
    ++resizedKey.fontGeneration;
    CHECK(cache.RefreshLayout(resizedKey, layout));
    CHECK(calls > afterScale);
    ++resizedKey.boldHeight;
    CHECK(cache.RefreshLayout(resizedKey, layout));
}

TEST_CASE("bounded chat rows retain newest data and thumb endpoints")
{
    using namespace UI::Chat;
    ChatRowLayoutCache cache;
    const auto layout = [](const ChatSource& source, ChatRowLayoutKey) {
        return std::vector<ChatRow>{{source.sender, source.text, source.style, 20}};
    };
    for (int i = 0; i < 415; ++i)
    {
        const ChatSource source{L"", std::to_wstring(i), 1};
        cache.Append(source, layout(source, {}));
    }
    REQUIRE(cache.Rows().size() == ChatRowLayoutCache::MaxRows);
    CHECK(cache.Rows().front().displayText == L"215");
    CHECK(cache.Rows().back().displayText == L"414");
    CHECK(cache.RefreshLayout({1, 1.f, 800}, layout));
    REQUIRE(cache.Rows().size() == ChatRowLayoutCache::MaxRows);
    CHECK(cache.Rows().front().displayText == L"215");
    CHECK(cache.Rows().back().displayText == L"414");
    const ChatScrollRail rail{10, 95, 6, 200};
    CHECK(rail.ThumbTop(5) == 10);
    CHECK(rail.ThumbTop(199) == 95);
    CHECK(rail.RowAtThumb(10) == 5);
    CHECK(rail.RowAtThumb(95) == 199);
}

TEST_CASE("snapped HUD menu and skill rectangles use identical half-open bounds")
{
    using UI::HUD::HudBarLayoutSpec;
    constexpr std::array resolutions{
        std::pair{640, 480}, std::pair{800, 600}, std::pair{1280, 720}, std::pair{1680, 1050},
        std::pair{1920, 1080}, std::pair{2560, 1440}, std::pair{3440, 1440}};
    for (const auto [width, height] : resolutions)
    {
        const auto hud = HudBarLayoutSpec::ForDisplay(height, width / 640.f, height / 480.f);
        const auto bar = hud.Bar();
        CHECK(bar.Contains(bar.left, bar.top));
        CHECK_FALSE(bar.Contains(bar.right, bar.top));
        for (int index = 0; index < 5; ++index)
        {
            const auto rect = hud.MenuButton(index);
            CHECK(rect.Contains(rect.left, rect.top));
            CHECK(rect.Contains(rect.right - 1, rect.bottom - 1));
            CHECK_FALSE(rect.Contains(rect.right, rect.top));
            if (index < 4)
                CHECK(rect.right == hud.MenuButton(index + 1).left);
        }
        for (int i = 0; i < 10; ++i)
        {
            const auto cell = hud.Rect(220 + i * 16.f, 443, 16, 27);
            CHECK(cell.Contains(cell.left, cell.top));
            CHECK_FALSE(cell.Contains(cell.right, cell.top));
            CHECK_FALSE(cell.Contains(cell.left, cell.bottom));
        }
        CHECK(hud.InverseX(hud.X(225.f)) == doctest::Approx(225.f));
        CHECK(hud.InverseY(hud.Y(452.f)) == doctest::Approx(452.f));
    }
}

TEST_CASE("character stat buttons and option controls use snapped, half-open rects")
{
    using UI::CharacterInfo::CharacterPanelLayout;
    using UI::Layout::PanelCanvas;
    constexpr std::array sizes{
        std::pair{640, 480}, std::pair{800, 600}, std::pair{1280, 720}, std::pair{1920, 1080},
        std::pair{2560, 1440}, std::pair{3440, 1440}};
    for (const auto [w, h] : sizes)
    {
        using namespace UI::Options;
        const auto canvas = PanelCanvas::ForRates(w / 640.f, h / 480.f);
        const CharacterPanelLayout panel{450, 5, canvas};
        for (int i = 0; i < CharacterPanelLayout::StatCount; ++i)
        {
            const auto stat = panel.Stat(i);
            CHECK(stat.Contains(stat.x, stat.y));
            CHECK(stat.Contains(stat.x + stat.width - 1, stat.y + stat.height - 1));
            CHECK_FALSE(stat.Contains(stat.x + stat.width, stat.y));
            CHECK_FALSE(stat.Contains(stat.x, stat.y + stat.height));
        }
        for (int i = 0; i < 4; ++i)
        {
            const auto r = ScreenRect(tab(i), 100, 20, canvas);
            CHECK(r.contains(r.x, r.y));
            CHECK_FALSE(r.contains(r.x + r.w, r.y));
        }
        for (int i = 0; i < 10; ++i)
        {
            const auto r = row(i);
            const auto trackBounds = ScreenRect(track(r), 100, 20, canvas);
            const auto rowBounds = ScreenRect(r, 100, 20, canvas);
            CHECK(rowBounds.contains(trackBounds.x, trackBounds.y));
            CHECK(rowBounds.contains(trackBounds.x + trackBounds.w - 1, trackBounds.y + trackBounds.h - 1));
            CHECK_FALSE(trackBounds.contains(trackBounds.x + trackBounds.w, trackBounds.y));
            const auto toggle = ScreenRect(value(r), 100, 20, canvas);
            CHECK(rowBounds.contains(toggle.x, toggle.y));
            CHECK_FALSE(toggle.contains(toggle.x + toggle.w, toggle.y));
        }
    }
}

TEST_CASE("low-life heartbeat gate throttles high-FPS ticks to one-second intervals and rearms on recovery")
{
    UI::HUD::LowLifeHeartbeatGate gate;
    CHECK_FALSE(gate.Step(20, 100, 1000)); // Exact 20% boundary stays silent.
    CHECK_FALSE(gate.Step(0, 100, 1000));  // Dead character stays silent.

    int triggers = 0;
    for (std::uint64_t t = 1000; t < 4000; t += 4) // 250 Hz ticks across 3 seconds.
        triggers += gate.Step(19, 100, t) ? 1 : 0;
    CHECK(triggers == 3); // Fires at 1000, 2000, 3000 ms only.

    // Healing to >= 20% disarms immediately so a new drop below 20% fires without waiting.
    CHECK_FALSE(gate.Step(25, 100, 3200));
    CHECK(gate.Step(15, 100, 3300));
    CHECK_FALSE(gate.Step(15, 100, 4299));
    CHECK(gate.Step(15, 100, 4300));
}

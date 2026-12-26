// Purpose: Verify reusable NewUI presentation geometry and dirty text extents.
// Entry points: Doctest frames, resize/reflow, scrolling, and HUD edge checks.
// Collaborators: Uses production layout helpers and a deterministic font mock.
// Invariant: Read-only frames make no text measurements or history mutations.
#include <doctest.h>

#include "UI/NewUI/HUD/ChatGlyphPainter.h"
#include "UI/NewUI/HUD/ChatRowLayoutCache.h"
#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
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

namespace
{
std::shared_ptr<const UI::Chat::ChatGlyphRun> BuildDeterministicGlyphRun(std::wstring_view text,
                                                                         Core::Text::LabelFont font, int inkWidth,
                                                                         int pixelBoxWidth, int pixelBoxHeight)
{
    if (text.empty() || text.front() == L'\n' || pixelBoxWidth <= 0 || pixelBoxHeight <= 0)
        return {};
    const int widthPx = std::min(pixelBoxWidth, std::max(1, inkWidth));
    const int heightPx = std::clamp(font.height, 1, pixelBoxHeight);
    const int stride = widthPx * 3;
    std::vector<std::uint8_t> coverage(std::size_t(stride) * heightPx, 0);
    std::uint32_t seed = font.bold ? 0x9e3779b9u : 0x517cc1b7u;
    for (wchar_t ch : text)
        seed = seed * 131u + static_cast<std::uint32_t>(ch);
    for (int y = 0; y < heightPx; ++y)
    {
        for (int x = 0; x < widthPx; ++x)
        {
            const auto value = static_cast<std::uint8_t>((seed + unsigned(x) * 17u + unsigned(y) * 31u) & 0xffu);
            const auto base = std::size_t(y) * stride + std::size_t(x) * 3u;
            coverage[base] = value;
            coverage[base + 1] = value;
            coverage[base + 2] = value;
        }
    }
    return UI::Chat::PackChatGlyphRun(coverage, widthPx, heightPx);
}
}  // namespace

TEST_CASE("lazy chat reflow performs zero off-screen rasterizations on resize")
{
    using namespace UI::Chat;
    std::array<ChatRowLayoutCache, 9> channels;
    ChatRowLayoutKey key{1, 1.5f, 240, 1.5f, 16, 18};
    const auto measure = [](const wchar_t*, std::size_t size) { return static_cast<int>(size * 8); };
    const auto lazyLayout = [&](const ChatSource& source, ChatRowLayoutKey epoch) {
        return ChatRowLayoutCache::Prepare(source.sender, source.text, source.style, epoch, measure);
    };
    for (auto& channel : channels)
    {
        REQUIRE(channel.RefreshLayout(key, lazyLayout));
        for (int i = 0; i < 40; ++i)
        {
            const ChatSource source{L"Hero", L"channel message " + std::to_wstring(i), 1};
            channel.Append(source, lazyLayout(source, key));
        }
    }

    int rasterizations = 0;
    const auto countingBuilder = [&](std::wstring_view text, Core::Text::LabelFont font, int ink, int boxW, int boxH) {
        ++rasterizations;
        return BuildDeterministicGlyphRun(text, font, ink, boxW, boxH);
    };

    ChatGlyphLruCache glyphCache;
    auto resizedKey = key;
    resizedKey.scaleX = 2.0f;
    resizedKey.scaleY = 2.0f;
    resizedKey.availableWidth = 180;
    for (auto& channel : channels)
        CHECK(channel.RefreshLayout(resizedKey, lazyLayout));
    glyphCache.InvalidateIfLayoutChanged(resizedKey);

    CHECK(rasterizations == 0);
    for (const auto& channel : channels)
        for (const auto& row : channel.Rows())
            CHECK_FALSE(row.glyphs);

    const auto& activeRows = channels[0].Rows();
    const ChatViewport viewport{9, 460, 230, 4, 4, 15, 3, 6, static_cast<int>(activeRows.size()) - 1};
    const int pixelHeight = static_cast<int>(11 * resizedKey.scaleY);
    for (int frame = 0; frame < 50; ++frame)
    {
        for (int i = viewport.FirstRow(); i <= viewport.lastRow; ++i)
        {
            const auto& row = activeRows[i];
            const Core::Text::LabelFont font{resizedKey.regularHeight, false};
            const int boxWidth = static_cast<int>(row.width * resizedKey.scaleX);
            const auto run = glyphCache.Acquire(resizedKey, row.displayText, font, row.inkPixels, boxWidth,
                                                pixelHeight, countingBuilder);
            REQUIRE(run);
        }
    }
    CHECK(rasterizations == 6);
    CHECK(glyphCache.Size() == 6);
}

TEST_CASE("bounded chat glyph LRU caps memory over 200 scrolled rows and invalidates on layout key changes")
{
    using namespace UI::Chat;
    ChatGlyphLruCache cache;
    REQUIRE(cache.Capacity() == ChatGlyphLruCache::DefaultCapacity);
    ChatRowLayoutKey key{1, 1.5f, 240, 1.5f, 16, 18};
    int rasterizations = 0;
    const auto builder = [&](std::wstring_view text, Core::Text::LabelFont font, int ink, int boxW, int boxH) {
        ++rasterizations;
        return BuildDeterministicGlyphRun(text, font, ink, boxW, boxH);
    };

    for (int i = 0; i < 200; ++i)
    {
        const std::wstring line = L"scrolled row #" + std::to_wstring(i);
        const auto run = cache.Acquire(key, line, {16, false}, 120, 180, 22, builder);
        REQUIRE(run);
        CHECK(cache.Size() <= ChatGlyphLruCache::DefaultCapacity);
    }
    CHECK(cache.Size() == ChatGlyphLruCache::DefaultCapacity);
    CHECK(rasterizations == 200);

    // Promote the oldest resident entry (168) to MRU, then insert a new entry so 169 is evicted instead.
    const int beforeHit = rasterizations;
    const auto promoted = cache.Acquire(key, L"scrolled row #168", {16, false}, 120, 180, 22, builder);
    REQUIRE(promoted);
    CHECK(rasterizations == beforeHit);
    REQUIRE(cache.Acquire(key, L"scrolled row #200", {16, false}, 120, 180, 22, builder));
    CHECK(rasterizations == beforeHit + 1);
    CHECK(cache.Size() == ChatGlyphLruCache::DefaultCapacity);
    REQUIRE(cache.Acquire(key, L"scrolled row #168", {16, false}, 120, 180, 22, builder) == promoted);
    CHECK(rasterizations == beforeHit + 1);
    REQUIRE(cache.Acquire(key, L"scrolled row #169", {16, false}, 120, 180, 22, builder));
    CHECK(rasterizations == beforeHit + 2);

    // Distinct bold flag, height, or box dimensions do not collide.
    const int beforeVariants = rasterizations;
    REQUIRE(cache.Acquire(key, L"scrolled row #168", {16, true}, 120, 180, 22, builder));
    REQUIRE(cache.Acquire(key, L"scrolled row #168", {18, false}, 120, 180, 22, builder));
    REQUIRE(cache.Acquire(key, L"scrolled row #168", {16, false}, 120, 200, 22, builder));
    CHECK(rasterizations == beforeVariants + 3);

    // Any ChatRowLayoutKey mutation (fontGeneration/locale, scaleX/Y, width, heights) invalidates the LRU.
    const std::array<ChatRowLayoutKey, 6> mutations{{
        {2, 1.5f, 240, 1.5f, 16, 18},
        {2, 2.0f, 240, 1.5f, 16, 18},
        {2, 2.0f, 200, 1.5f, 16, 18},
        {2, 2.0f, 200, 2.0f, 16, 18},
        {2, 2.0f, 200, 2.0f, 20, 18},
        {2, 2.0f, 200, 2.0f, 20, 22},
    }};
    for (const auto& mutated : mutations)
    {
        const int before = rasterizations;
        const auto run = cache.Acquire(mutated, L"scrolled row #168", {16, false}, 120, 180, 22, builder);
        REQUIRE(run);
        CHECK(cache.Size() == 1);
        CHECK(rasterizations == before + 1);
    }
}

TEST_CASE("lazy LRU visible-row RGBA32 slices match eager rasterization byte-for-byte")
{
    using namespace UI::Chat;
    ChatRowLayoutCache layoutCache;
    ChatRowLayoutKey key{3, 2.0f, 260, 2.0f, 18, 20};
    const auto measure = [](const wchar_t*, std::size_t size) { return static_cast<int>(size * 12); };
    const auto lazyLayout = [&](const ChatSource& source, ChatRowLayoutKey epoch) {
        return ChatRowLayoutCache::Prepare(source.sender, source.text, source.style, epoch, measure);
    };
    REQUIRE(layoutCache.RefreshLayout(key, lazyLayout));
    for (int i = 0; i < 30; ++i)
    {
        const int style = (i % 5 == 0) ? 9 : 1;
        const ChatSource source{L"Knight", L"Wide chat row exceeding 256px slice boundary #" + std::to_wstring(i),
                                style};
        layoutCache.Append(source, lazyLayout(source, key));
    }

    ChatGlyphLruCache glyphCache;
    const auto& rows = layoutCache.Rows();
    const ChatViewport viewport{9, 460, 230, 4, 4, 15, 3, 10, static_cast<int>(rows.size()) - 1};
    const int pixelHeight = static_cast<int>(11 * key.scaleY);
    bool sawMultiSlice = false;
    for (int i = viewport.FirstRow(); i <= viewport.lastRow; ++i)
    {
        const auto& row = rows[i];
        const bool bold = row.style == 9;
        const Core::Text::LabelFont font{bold ? key.boldHeight : key.regularHeight, bold};
        const int pixelBoxWidth = static_cast<int>(row.width * key.scaleX);
        const auto eager = BuildDeterministicGlyphRun(row.displayText, font, row.inkPixels, pixelBoxWidth, pixelHeight);
        const auto lazy = glyphCache.Acquire(key, row.displayText, font, row.inkPixels, pixelBoxWidth, pixelHeight,
                                             BuildDeterministicGlyphRun);
        REQUIRE(eager);
        REQUIRE(lazy);
        CHECK(lazy->height == eager->height);
        REQUIRE(lazy->slices.size() == eager->slices.size());
        if (lazy->slices.size() > 1)
            sawMultiSlice = true;
        for (std::size_t s = 0; s < eager->slices.size(); ++s)
        {
            CHECK(lazy->slices[s].width == eager->slices[s].width);
            CHECK(lazy->slices[s].rgba == eager->slices[s].rgba);
        }
    }
    CHECK(sawMultiSlice);
}

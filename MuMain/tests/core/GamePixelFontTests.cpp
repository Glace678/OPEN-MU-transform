#include "doctest.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Text/GamePixelFont.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
thread_local bool        g_countHeapAllocs = false;
thread_local std::size_t g_heapAllocCount  = 0;

struct ScopedAllocCounter
{
    ScopedAllocCounter() noexcept
    {
        g_heapAllocCount  = 0;
        g_countHeapAllocs = true;
    }
    ~ScopedAllocCounter() noexcept { g_countHeapAllocs = false; }
    std::size_t count() const noexcept { return g_heapAllocCount; }
};
}  // namespace

#if defined(__GNUC__) || defined(__clang__)
#define MU_TEST_NOINLINE __attribute__((noinline))
#else
#define MU_TEST_NOINLINE
#endif

MU_TEST_NOINLINE void* operator new(std::size_t size)
{
    if (g_countHeapAllocs)
        ++g_heapAllocCount;
    if (void* ptr = std::malloc(size == 0 ? 1u : size))
        return ptr;
    throw std::bad_alloc();
}

MU_TEST_NOINLINE void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    if (g_countHeapAllocs)
        ++g_heapAllocCount;
    return std::malloc(size == 0 ? 1u : size);
}

MU_TEST_NOINLINE void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

MU_TEST_NOINLINE void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

MU_TEST_NOINLINE void operator delete(void* ptr, const std::nothrow_t&) noexcept
{
    std::free(ptr);
}

namespace
{
using namespace mu::pixel;

bool refBit(Glyph g, int x, int y)
{
    return (g.rows[y * (g.width / 8) + x / 8] & (128 >> (x % 8))) != 0;
}

std::uint8_t refSample(Glyph g, int dx, int dy, int widthPx, int heightPx)
{
    if (widthPx >= g.width && heightPx >= 16)
        return refBit(g, ((2 * dx + 1) * g.width) / (2 * widthPx), ((2 * dy + 1) * 16) / (2 * heightPx)) ? 255 : 0;
    int x0 = dx * g.width, x1 = x0 + g.width, y0 = dy * 16, y1 = y0 + 16, area = 0;
    for (int sy = y0 / heightPx; sy <= (y1 - 1) / heightPx; ++sy)
    {
        int cy = (std::min)(y1, (sy + 1) * heightPx) - (std::max)(y0, sy * heightPx);
        for (int sx = x0 / widthPx; sx <= (x1 - 1) / widthPx; ++sx)
        {
            if (refBit(g, sx, sy))
                area += cy * ((std::min)(x1, (sx + 1) * widthPx) - (std::max)(x0, sx * widthPx));
        }
    }
    return static_cast<std::uint8_t>((area * 255 + 8 * g.width) / (16 * g.width));
}

int refPx(std::int64_t units, int heightPx)
{
    return static_cast<int>(std::clamp<std::int64_t>((units * heightPx + 8) / 16, 0, 0x3fffffff));
}

void referencePaint(const Atlas& atlas, Region region, std::wstring_view text, int heightPx, bool bold, Surface dst,
                    int x, int y, Color ink, Color paper)
{
    heightPx = std::clamp(heightPx, 1, 256);
    if (!atlas.valid() || !dst.data || dst.width <= 0 || dst.height <= 0 || !dst.stride)
        return;
    if (y >= dst.height || std::int64_t(y) + heightPx <= 0)
        return;

    const int width = Measure(atlas, region, text, heightPx);
    auto      clip  = [](std::int64_t n, int end) { return int(std::clamp<std::int64_t>(n, 0, end)); };
    int       top = clip(y, dst.height), bottom = clip(std::int64_t(y) + heightPx, dst.height);
    int       left = clip(x, dst.width), right = clip(std::int64_t(x) + width, dst.width);
    for (int i = top; i < bottom; ++i)
    {
        auto* row = dst.data + std::ptrdiff_t(i) * dst.stride;
        for (int j = left; j < right; ++j)
            std::memcpy(row + std::ptrdiff_t(j) * 3, paper.data(), 3);
    }

    std::int64_t pen = 0;
    for (std::size_t idx = 0; idx < text.size(); ++idx)
    {
        const auto cp = static_cast<std::uint32_t>(text[idx]);
        if (cp == '\t')
        {
            pen = ((pen / 32) + 1) * 32;
            continue;
        }
        if (cp < 32 || (cp >= 0x7f && cp < 0xa0) || cp == 0x200b || cp == 0x200c || cp == 0x200d || cp == 0xfeff ||
            (cp >= 0xfe00 && cp <= 0xfe0f))
            continue;
        const auto g = atlas.find(cp, region);
        if (!g.rows)
            continue;
        const auto         leftUnits = (std::max)(std::int64_t(0), pen - g.back);
        const int          x0 = refPx(leftUnits, heightPx), x1 = refPx(leftUnits + g.width, heightPx);
        const int          w      = (std::max)(1, x1 - x0);
        const std::int64_t origin = std::int64_t(x) + x0;
        const int          l = clip(origin, dst.width), rr = clip(origin + w, dst.width);
        if (l < rr)
        {
            const int shoulderWeight = g.width == 16 ? 105 : 155;
            for (int i = top; i < bottom; ++i)
            {
                auto* row       = dst.data + std::ptrdiff_t(i) * dst.stride;
                int   preceding = 0;
                for (int gx = 0; gx < w; ++gx)
                {
                    const int a             = refSample(g, gx, i - y, w, heightPx);
                    const int shoulderAlpha = preceding * shoulderWeight / 255;
                    const int outputAlpha   = bold ? (std::max)(a, shoulderAlpha) : a;
                    preceding               = a;
                    const int j             = static_cast<int>(origin) + gx;
                    if (j < l || j >= rr || !outputAlpha)
                        continue;
                    auto* p = row + std::ptrdiff_t(j) * 3;
                    for (unsigned k = 0; k < 3; ++k)
                        p[k] = static_cast<std::uint8_t>((p[k] * (255u - outputAlpha) + ink[k] * outputAlpha + 127u) /
                                                         255u);
                }
            }
        }
        if (!g.mark)
            pen += g.width;
    }
}
}  // namespace

TEST_CASE("GamePixelFont SplitMix32 hash balances CJK U+4E00..U+9FFF across even and odd sets")
{
    REQUIRE(InitializePack());
    const auto& atlas = GameAtlas();
    REQUIRE(atlas.valid());

    for (bool bold : {false, true})
    {
        std::array<std::size_t, detail::kRasterCacheSets> histogram{};
        std::size_t                                       total = 0;
        std::size_t                                       even  = 0;
        std::size_t                                       odd   = 0;

        for (std::uint32_t cp = 0x4E00u; cp <= 0x9FFFu; ++cp)
        {
            if (!atlas.contains(cp, Region::Common))
                continue;
            const Glyph g = atlas.find(cp, Region::Common);
            REQUIRE(g.rows != nullptr);
            const std::size_t setIdx = detail::RasterCacheSet(g.rows, 16, 16, bold);
            REQUIRE(setIdx < detail::kRasterCacheSets);
            ++histogram[setIdx];
            ++total;
            if ((setIdx & 1u) == 0u)
                ++even;
            else
                ++odd;
        }

        REQUIRE(total > 20000u);
        CHECK(even + odd == total);
        const double evenRatio = static_cast<double>(even) / static_cast<double>(total);
        CHECK(evenRatio >= 0.45);
        CHECK(evenRatio <= 0.55);

        const auto [minIt, maxIt] = std::minmax_element(histogram.begin(), histogram.end());
        CHECK(*minIt > total / (detail::kRasterCacheSets * 2));
        CHECK(*maxIt < total / (detail::kRasterCacheSets / 2));
    }
}

TEST_CASE("GamePixelFont raster cache performs zero steady-state heap allocations")
{
    REQUIRE(InitializePack());
    const auto& atlas = GameAtlas();
    REQUIRE(atlas.valid());

    // Collect 640 distinct CJK glyphs (exceeds 128x4 = 512 slots to force LRU evictions).
    std::vector<std::wstring> lines;
    std::wstring              current;
    for (std::uint32_t cp = 0x4E00u; cp <= 0x9FFFu && lines.size() < 40u; ++cp)
    {
        if (!atlas.contains(cp, Region::Common))
            continue;
        current.push_back(static_cast<wchar_t>(cp));
        if (current.size() == 16u)
        {
            lines.push_back(current);
            current.clear();
        }
    }
    REQUIRE(lines.size() == 40u);

    constexpr int             kSurfW = 320;
    constexpr int             kSurfH = 24;
    std::vector<std::uint8_t> surfaceBuf(static_cast<std::size_t>(kSurfW) * kSurfH * 3u, 0);
    Surface                   surface{surfaceBuf.data(), kSurfW, kSurfH, kSurfW * 3};

    // Warm up every cache slot across multiple passes so each slot owns a >= 16x16 alpha buffer.
    for (int pass = 0; pass < 3; ++pass)
    {
        for (const auto& line : lines)
            Paint(atlas, Region::Common, line, 16, false, surface, 0, 0, {255, 255, 255}, {0, 0, 0});
    }

    // Case 1: Steady-state working set fitting within 4-way cache (256 glyphs, zero misses).
    {
        ScopedAllocCounter counter;
        for (int frame = 0; frame < 5; ++frame)
        {
            for (std::size_t i = 0; i < 16u; ++i)
                Paint(atlas, Region::Common, lines[i], 16, false, surface, 0, 0, {255, 255, 255}, {0, 0, 0});
        }
        CHECK(counter.count() == 0u);
    }

    // Case 2: Eviction-heavy working set (>512 unique glyphs) reuses Cell::alpha with zero allocs.
    {
        ScopedAllocCounter counter;
        for (int frame = 0; frame < 3; ++frame)
        {
            for (const auto& line : lines)
                Paint(atlas, Region::Common, line, 16, false, surface, 0, 0, {255, 255, 255}, {0, 0, 0});
        }
        CHECK(counter.count() == 0u);
    }
}

TEST_CASE("GamePixelFont Paint produces pixel-exact BGR24 output across styles, heights and edge cases")
{
    REQUIRE(InitializePack());
    const auto& atlas = GameAtlas();
    REQUIRE(atlas.valid());

    constexpr int kSurfW = 280;
    constexpr int kSurfH = 72;
    const Color   ink{220, 195, 130};
    const Color   paper{14, 22, 36};

    const std::array<std::wstring_view, 4> samples = {
        L"HUD 1234567890",
        L"勇者大陆 血色城堡 恶魔广场",
        L"A\u200b\u200c\u200d\ufe0fe\u0301 骨直返",
        L"",
    };
    const std::array<int, 10> heights = {-5, 0, 1, 7, 9, 11, 13, 16, 21, 31};

    std::vector<std::uint8_t> actual(static_cast<std::size_t>(kSurfW) * kSurfH * 3u);
    std::vector<std::uint8_t> expected(actual.size());

    for (int h : heights)
    {
        for (bool bold : {false, true})
        {
            for (std::wstring_view text : samples)
            {
                std::fill(actual.begin(), actual.end(), std::uint8_t{42});
                std::fill(expected.begin(), expected.end(), std::uint8_t{42});

                Surface actualSurf{actual.data(), kSurfW, kSurfH, kSurfW * 3};
                Surface expectedSurf{expected.data(), kSurfW, kSurfH, kSurfW * 3};

                Paint(atlas, Region::Common, text, h, bold, actualSurf, 3, 2, ink, paper);
                referencePaint(atlas, Region::Common, text, h, bold, expectedSurf, 3, 2, ink, paper);
                CHECK(actual == expected);
            }
        }
    }

    // Bottom-up DIB (negative stride) and left/top clipped origin.
    std::fill(actual.begin(), actual.end(), std::uint8_t{19});
    std::fill(expected.begin(), expected.end(), std::uint8_t{19});
    const int rowBytes = kSurfW * 3;
    Surface   bottomUpActual{actual.data() + std::ptrdiff_t(kSurfH - 1) * rowBytes, kSurfW, kSurfH, -rowBytes};
    Surface   bottomUpExpected{expected.data() + std::ptrdiff_t(kSurfH - 1) * rowBytes, kSurfW, kSurfH, -rowBytes};
    Paint(atlas, Region::Japanese, L"骨直返 9999", 19, true, bottomUpActual, -6, -4, ink, paper);
    referencePaint(atlas, Region::Japanese, L"骨直返 9999", 19, true, bottomUpExpected, -6, -4, ink, paper);
    CHECK(actual == expected);
}

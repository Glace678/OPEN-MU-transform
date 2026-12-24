// Purpose: Headless unit tests for single-pass OutlineText layout and persistent GlyphAtlas packing.
// Entry points: doctest TEST_CASEs verifying layout parity, padding, caching, eviction, and reset.
// Collaborators: Core::Text::OutlineText, mu::pixel::GameAtlas, and Render::Text::GlyphAtlas.
// Invariant: Software-composited atlas quads match CPU PaintLabel + TintCoverage pixel-for-pixel.
#include "doctest.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Text/OutlineText.h"
#include "Render/Textures/GlyphAtlas.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace
{
using Core::Text::LabelFont;
using Core::Text::LabelLayout;
using Core::Text::LayoutLabel;
using Core::Text::MeasureLabel;
using Core::Text::PaintLabel;
using Core::Text::TintCoverage;
using Render::Text::AtlasOps;
using Render::Text::GlyphAtlas;
using mu::pixel::Region;

struct FakeGpuAtlas
{
    int                       maxTexSize{1024};
    int                       width{};
    int                       height{};
    std::uint32_t             nextHandle{1};
    std::uint32_t             liveHandle{};
    int                       createCalls{};
    int                       updateCalls{};
    int                       destroyCalls{};
    int                       flushCalls{};
    std::vector<std::uint8_t> pixels;

    AtlasOps MakeOps()
    {
        AtlasOps ops;
        ops.maxTextureSize = [this]() { return maxTexSize; };
        ops.createTexture  = [this](const RHI::TextureDesc& desc, const void* initPixels) {
            ++createCalls;
            width      = desc.width;
            height     = desc.height;
            liveHandle = nextHandle++;
            pixels.assign(static_cast<std::size_t>(width) * height * 4u, 0u);
            if (initPixels)
                std::memcpy(pixels.data(), initPixels, pixels.size());
            return RHI::TextureHandle{liveHandle};
        };
        ops.updateTexture = [this](RHI::TextureHandle h, int x, int y, int w, int hPx, const void* src) {
            REQUIRE(h.id == liveHandle);
            REQUIRE(x >= 0);
            REQUIRE(y >= 0);
            REQUIRE(x + w <= width);
            REQUIRE(y + hPx <= height);
            ++updateCalls;
            const auto* srcBytes = static_cast<const std::uint8_t*>(src);
            for (int row = 0; row < hPx; ++row)
            {
                const std::size_t dstOff = (static_cast<std::size_t>(y + row) * width + x) * 4u;
                const std::size_t srcOff = static_cast<std::size_t>(row) * w * 4u;
                std::memcpy(pixels.data() + dstOff, srcBytes + srcOff, static_cast<std::size_t>(w) * 4u);
            }
        };
        ops.destroyTexture = [this](RHI::TextureHandle h) {
            if (h.id == liveHandle)
                liveHandle = 0;
            ++destroyCalls;
        };
        ops.flushBatches = [this]() { ++flushCalls; };
        return ops;
    }
};

std::vector<std::uint8_t> RenderExpectedCpu(std::wstring_view text, LabelFont font, int canvasW, int canvasH, int dstX,
                                            int dstY, int clipX, int clipW, std::uint32_t rgbaColor)
{
    std::vector<std::uint8_t> scratch(static_cast<std::size_t>(canvasW) * canvasH * 3u, 0u);
    PaintLabel(text, font, {scratch.data(), canvasW, canvasH, canvasW * 3}, dstX - clipX, dstY, {255, 255, 255},
               {0, 0, 0});

    std::vector<std::uint8_t> out(static_cast<std::size_t>(canvasW) * canvasH * 4u, 0u);
    const int                 x0 = std::max(0, dstX);
    const int                 x1 = std::min(canvasW, dstX + clipW);
    const int                 y0 = std::max(0, dstY);
    const int                 y1 = std::min(canvasH, dstY + font.height);
    for (int y = y0; y < y1; ++y)
    {
        for (int x = x0; x < x1; ++x)
        {
            const std::uint8_t cov  = scratch[(static_cast<std::size_t>(y) * canvasW + x) * 3u];
            const std::uint32_t pix = TintCoverage(rgbaColor, cov);
            if ((pix >> 24) == 0u)
                continue;
            const std::size_t off = (static_cast<std::size_t>(y) * canvasW + x) * 4u;
            std::memcpy(out.data() + off, &pix, sizeof(pix));
        }
    }
    return out;
}

std::vector<std::uint8_t> RenderAtlasSoftware(const LabelLayout& layout, GlyphAtlas& atlas, const FakeGpuAtlas& gpu,
                                              int canvasW, int canvasH, int dstX, int dstY, int clipX, int clipW,
                                              int heightPx, std::uint32_t rgbaColor)
{
    std::vector<std::uint8_t> out(static_cast<std::size_t>(canvasW) * canvasH * 4u, 0u);
    const int                 clipL = std::max(0, dstX);
    const int                 clipR = std::min(canvasW, dstX + clipW);
    const int                 clipT = std::max(0, dstY);
    const int                 clipB = std::min(canvasH, dstY + heightPx);
    const std::uint8_t        r     = static_cast<std::uint8_t>(rgbaColor & 0xffu);
    const std::uint8_t        g     = static_cast<std::uint8_t>((rgbaColor >> 8) & 0xffu);
    const std::uint8_t        b     = static_cast<std::uint8_t>((rgbaColor >> 16) & 0xffu);
    const std::uint8_t        a     = static_cast<std::uint8_t>((rgbaColor >> 24) & 0xffu);

    for (const auto& glyph : layout.glyphs)
    {
        const int gx0 = dstX + glyph.x - clipX;
        const int gy0 = dstY + glyph.y;
        const int vx0 = std::max(gx0, clipL);
        const int vx1 = std::min(gx0 + glyph.width, clipR);
        const int vy0 = std::max(gy0, clipT);
        const int vy1 = std::min(gy0 + glyph.height, clipB);
        if (vx0 >= vx1 || vy0 >= vy1)
            continue;

        const auto* slot = atlas.Acquire(glyph.key, glyph.width, glyph.height);
        REQUIRE(slot != nullptr);

        for (int y = vy0; y < vy1; ++y)
        {
            for (int x = vx0; x < vx1; ++x)
            {
                const int         ax     = slot->xPx + (x - gx0);
                const int         ay     = slot->yPx + (y - gy0);
                const std::size_t texOff = (static_cast<std::size_t>(ay) * gpu.width + ax) * 4u;
                // Verify white RGB contract in atlas storage.
                REQUIRE(gpu.pixels[texOff + 0u] == 255u);
                REQUIRE(gpu.pixels[texOff + 1u] == 255u);
                REQUIRE(gpu.pixels[texOff + 2u] == 255u);
                const unsigned cov   = gpu.pixels[texOff + 3u];
                const unsigned srcA  = (a * cov + 127u) / 255u;
                if (srcA == 0u)
                    continue;
                const std::size_t dstOff = (static_cast<std::size_t>(y) * canvasW + x) * 4u;
                const unsigned    dstA   = out[dstOff + 3u];
                const unsigned    outA   = srcA + (dstA * (255u - srcA) + 127u) / 255u;
                out[dstOff + 0u]         = r;
                out[dstOff + 1u]         = g;
                out[dstOff + 2u]         = b;
                out[dstOff + 3u]         = static_cast<std::uint8_t>(outA);
            }
        }
    }
    return out;
}
}  // namespace

TEST_CASE("single-pass LayoutLabel and GlyphAtlas match CPU PaintLabel pixel-for-pixel")
{
    FakeGpuAtlas gpu;
    GlyphAtlas   atlas(1024, gpu.MakeOps());

    const std::array<std::wstring_view, 5> samples = {
        L"AV Wa To Webzen 0123",
        L"骨直返 账号戰盟あ한",
        L"力量\t+122",
        L"Fallback \U0010ffff ok",
        L"Clipped Long Label 987654",
    };

    for (const auto region : {Region::Common, Region::Japanese, Region::Traditional, Region::Korean})
    {
        mu::pixel::SetRegion(region);
        for (bool bold : {false, true})
        {
            const LabelFont font{22, bold};
            for (const auto text : samples)
            {
                LabelLayout layout{};
                LayoutLabel(text, font, layout);
                CHECK(layout.widthPx == MeasureLabel(text, font));
                CHECK(layout.heightPx == font.height);

                const int           clipX    = text.starts_with(L"Clipped") ? 17 : 0;
                const int           clipW    = text.starts_with(L"Clipped") ? 90 : layout.widthPx;
                const std::uint32_t opaqueC  = 0xff44cc88u;
                const auto          expected = RenderExpectedCpu(text, font, 320, 40, 6, 4, clipX, clipW, opaqueC);
                const auto actual =
                    RenderAtlasSoftware(layout, atlas, gpu, 320, 40, 6, 4, clipX, clipW, font.height, opaqueC);
                CHECK(actual == expected);
            }
        }
    }
}

TEST_CASE("LayoutLabel flags overlapping combining marks for semi-transparent CPU fallback")
{
    mu::pixel::SetRegion(Region::Common);
    LabelLayout combined{};
    LayoutLabel(L"e\u0301", {24, false}, combined);
    CHECK(combined.hasOverlap);

    LabelLayout plain{};
    LayoutLabel(L"HP 1234", {24, false}, plain);
    CHECK_FALSE(plain.hasOverlap);
}

TEST_CASE("GlyphAtlas pads slots with transparent 1px border and performs zero uploads on warmed dynamic strings")
{
    mu::pixel::SetRegion(Region::Common);
    FakeGpuAtlas gpu;
    GlyphAtlas   atlas(512, gpu.MakeOps());

    LabelLayout layout{};
    LayoutLabel(L"HP: 0123456789 / MP: XY", {20, false}, layout);
    for (const auto& g : layout.glyphs)
    {
        const auto* slot = atlas.Acquire(g.key, g.width, g.height);
        REQUIRE(slot != nullptr);
        // Verify 1px transparent border around every allocated glyph slot.
        const int x0 = slot->xPx - 1;
        const int y0 = slot->yPx - 1;
        const int x1 = slot->xPx + slot->widthPx;
        const int y1 = slot->yPx + slot->heightPx;
        for (int x = x0; x <= x1; ++x)
        {
            CHECK(gpu.pixels[(static_cast<std::size_t>(y0) * gpu.width + x) * 4u + 3u] == 0u);
            CHECK(gpu.pixels[(static_cast<std::size_t>(y1) * gpu.width + x) * 4u + 3u] == 0u);
        }
        for (int y = y0; y <= y1; ++y)
        {
            CHECK(gpu.pixels[(static_cast<std::size_t>(y) * gpu.width + x0) * 4u + 3u] == 0u);
            CHECK(gpu.pixels[(static_cast<std::size_t>(y) * gpu.width + x1) * 4u + 3u] == 0u);
        }
    }

    const int warmedUploads = gpu.updateCalls;
    CHECK(warmedUploads > 0);

    // Dynamic changing numbers and coordinates reuse cached glyphs with zero new uploads.
    atlas.BeginFrame();
    for (const auto* dynamicStr : {L"HP: 9876 / 5432", L"MP: 1024 / 2048", L"X: 120 Y: 245"})
    {
        LayoutLabel(dynamicStr, {20, false}, layout);
        for (const auto& g : layout.glyphs)
            REQUIRE(atlas.Acquire(g.key, g.width, g.height) != nullptr);
    }
    CHECK(gpu.updateCalls == warmedUploads);
}

TEST_CASE("GlyphAtlas respects maxTextureSize, rejects oversized glyphs, and flushes before eviction or reset")
{
    mu::pixel::SetRegion(Region::Common);
    FakeGpuAtlas gpu;
    gpu.maxTexSize = 64;
    GlyphAtlas atlas(1024, gpu.MakeOps());

    LabelLayout small{};
    LayoutLabel(L"A", {18, false}, small);
    REQUIRE_FALSE(small.glyphs.empty());
    REQUIRE(atlas.Acquire(small.glyphs[0].key, small.glyphs[0].width, small.glyphs[0].height) != nullptr);
    CHECK(atlas.WidthPx() == 64);
    CHECK(atlas.HeightPx() == 64);
    CHECK(atlas.MaxGlyphDimPx() == 62);

    // Oversized glyph (> MaxGlyphDimPx) is rejected cleanly for CPU fallback.
    LabelLayout huge{};
    LayoutLabel(L"W", {160, false}, huge);
    REQUIRE_FALSE(huge.glyphs.empty());
    CHECK(atlas.Acquire(huge.glyphs[0].key, huge.glyphs[0].width, huge.glyphs[0].height) == nullptr);

    // Advance generation and fill the tiny 64x64 atlas until eviction/reset triggers IR::Flush.
    atlas.BeginFrame();
    LabelLayout many{};
    LayoutLabel(L"BCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", {18, false}, many);
    for (const auto& g : many.glyphs)
        REQUIRE(atlas.Acquire(g.key, g.width, g.height) != nullptr);

    CHECK((atlas.EvictionCount() + atlas.ResetCount()) > 0u);
    CHECK(gpu.flushCalls >= static_cast<int>(atlas.EvictionCount() + atlas.ResetCount()));
}

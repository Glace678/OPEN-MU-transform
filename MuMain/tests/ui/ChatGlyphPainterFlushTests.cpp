// Purpose: Verify ChatGlyphPainter flushes ImmediateRenderer around BITMAP_FONT (0,0) updates.
// Entry points: Doctest cases linking production ChatGlyphPainter.cpp against recording RHI/IR stubs.
// Collaborators: ChatGlyphPainter.cpp, ImmediateRenderer stub, and RHI UpdateTexture stub.
// Invariant: No pending BITMAP_FONT quad remains unflushed when (0,0) is overwritten or after a row finishes.
#include "stdafx.h"
#include "UI/NewUI/HUD/ChatGlyphPainter.h"

#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "UI/Legacy/UIControls.h"

#include <cstring>
#include <ostream>
#include <vector>
#include <doctest.h>

unsigned int WindowWidth = 1280;
unsigned int WindowHeight = 720;
float g_fScreenRate_x = 1.f;
float g_fScreenRate_y = 1.f;
StubBitmapRegistry Bitmaps;
StubRenderText g_stubRenderText;
StubRenderText* g_pRenderText = &g_stubRenderText;

namespace
{
struct PendingQuad
{
    int texture{};
    float x{};
    float y{};
    float width{};
    float height{};
};

struct CommittedQuad
{
    float x{};
    float y{};
    float width{};
    std::uint8_t sampledOriginAlpha{};
};

std::vector<std::uint8_t> g_atlasRgba(256u * 64u * 4u, 0);
std::vector<PendingQuad> g_pendingQuads;
std::vector<CommittedQuad> g_committedQuads;
int g_textureFlushes = 0;
int g_unflushedOverwriteViolations = 0;

void ResetPipelineState()
{
    std::fill(g_atlasRgba.begin(), g_atlasRgba.end(), std::uint8_t{0});
    g_pendingQuads.clear();
    g_committedQuads.clear();
    g_textureFlushes = 0;
    g_unflushedOverwriteViolations = 0;
    Bitmaps.fontAtlas = {7u, 256.f, 64.f};
}
} // namespace

void glColor4ub(std::uint8_t, std::uint8_t, std::uint8_t, std::uint8_t) {}
void glColor4f(float, float, float, float) {}
void EnableAlphaTest() {}
void EnableAlphaBlend3() {}
void RenderColor(float, float, float, float, float, int) {}
void EndRenderColor() {}

void RenderBitmap(int texture, float x, float y, float width, float height, float, float, float, float, bool, bool,
                  float)
{
    g_pendingQuads.push_back({texture, x, y, width, height});
}

namespace IR
{
void Flush(FlushCause cause)
{
    if (cause == FlushCause::Texture)
        ++g_textureFlushes;
    for (const auto& q : g_pendingQuads)
    {
        const std::uint8_t alpha = q.texture == BITMAP_FONT ? g_atlasRgba[3] : 0;
        g_committedQuads.push_back({q.x, q.y, q.width, alpha});
    }
    g_pendingQuads.clear();
}
} // namespace IR

namespace RHI
{
void UpdateTexture(TextureHandle handle, int x, int y, int w, int h, const void* pixelsRGBA)
{
    if (handle.id == Bitmaps.fontAtlas.TextureNumber)
    {
        for (const auto& q : g_pendingQuads)
            if (q.texture == BITMAP_FONT)
                ++g_unflushedOverwriteViolations;
    }
    if (x == 0 && y == 0 && w > 0 && h > 0 && pixelsRGBA != nullptr)
    {
        const auto* bytes = static_cast<const std::uint8_t*>(pixelsRGBA);
        std::memcpy(g_atlasRgba.data(), bytes, 4u);
    }
}
} // namespace RHI

namespace Core::Text
{
int MeasureLabel(std::wstring_view text, LabelFont)
{
    return static_cast<int>(text.size()) * 16;
}

LabelFont FitLabel(std::wstring_view, LabelFont font, int, int maxHeight)
{
    font.height = (std::min)(font.height, (std::max)(1, maxHeight));
    return font;
}

void PaintLabel(std::wstring_view text, LabelFont, mu::pixel::Surface dest, int, int, mu::pixel::Color,
                mu::pixel::Color)
{
    if (!dest.data || dest.width <= 0 || dest.height <= 0)
        return;
    const std::uint8_t baseAlpha = text.empty() ? 0 : static_cast<std::uint8_t>(40 + (text.front() % 120));
    for (int y = 0; y < dest.height; ++y)
    {
        for (int x = 0; x < dest.width; ++x)
        {
            const std::uint8_t sliceTag = static_cast<std::uint8_t>(baseAlpha + (x >= 256 ? 50 : 0));
            auto* px = dest.data + std::size_t(y) * dest.stride + std::size_t(x) * 3u;
            px[0] = px[1] = px[2] = sliceTag;
        }
    }
}
} // namespace Core::Text

TEST_CASE("consecutive chat rows and trailing label updates never trample pending BITMAP_FONT slices")
{
    using namespace UI::Chat;
    ResetPipelineState();

    ChatRow rowA{L"Alice", L"Hello", 1, 80, 64, BuildChatGlyphRun(L"AAAA", {14, false}, 64, 120, 18)};
    ChatRow rowB{L"Bob", L"World", 1, 80, 64, BuildChatGlyphRun(L"ZZZZ", {14, false}, 64, 120, 18)};
    REQUIRE(rowA.glyphs != nullptr);
    REQUIRE(rowB.glyphs != nullptr);

    // Simulate a prior legacy label quad still queued in ImmediateRenderer before chat painting starts.
    g_atlasRgba[3] = 77;
    RenderBitmap(BITMAP_FONT, 4.f, 4.f, 32.f, 14.f);

    DrawCachedChatRow(rowA, {10, 400, 120, 18});
    DrawCachedChatRow(rowB, {10, 420, 120, 18});

    // Simulate a subsequent UI label overwriting BITMAP_FONT (0,0) after DrawCachedChatRow returns.
    const std::uint8_t trailingLabelPixel[4] = {255, 255, 255, 19};
    RHI::UpdateTexture(RHI::TextureHandle{Bitmaps.fontAtlas.TextureNumber}, 0, 0, 1, 1, trailingLabelPixel);

    CHECK(g_unflushedOverwriteViolations == 0);
    CHECK(g_pendingQuads.empty());
    REQUIRE(g_committedQuads.size() == 3);
    CHECK(g_committedQuads[0].sampledOriginAlpha == 77);
    CHECK(g_committedQuads[1].sampledOriginAlpha != g_committedQuads[2].sampledOriginAlpha);
    CHECK(g_committedQuads[2].sampledOriginAlpha != 19);
}

TEST_CASE("multi-slice wide chat row flushes between slices and after final slice")
{
    using namespace UI::Chat;
    ResetPipelineState();

    // 20 glyphs * 16 px = 320 px -> 2 slices (256 px + 64 px) sharing BITMAP_FONT (0,0).
    ChatRow wide{L"System", L"WideAnnouncementLine", 1, 320, 320,
                 BuildChatGlyphRun(L"WWWWWWWWWWWWWWWWWWWW", {14, false}, 320, 340, 18)};
    REQUIRE(wide.glyphs != nullptr);
    REQUIRE(wide.glyphs->slices.size() == 2);

    DrawCachedChatRow(wide, {12, 360, 340, 18});

    CHECK(g_unflushedOverwriteViolations == 0);
    CHECK(g_pendingQuads.empty());
    CHECK(g_textureFlushes >= 3);
    REQUIRE(g_committedQuads.size() == 2);
    CHECK(g_committedQuads[0].width == doctest::Approx(256.f));
    CHECK(g_committedQuads[1].width == doctest::Approx(64.f));
    CHECK(g_committedQuads[1].sampledOriginAlpha == g_committedQuads[0].sampledOriginAlpha + 50);
}

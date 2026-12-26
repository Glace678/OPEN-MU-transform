// Purpose: Paint prepared chat masks with the same texture path as game labels.
// Entry points: BuildChatGlyphRun, ChatGlyphLruCache::Acquire, and DrawCachedChatRow.
// Collaborators: OutlineText, the shared BITMAP_FONT viewport, and the UI renderer.
// Invariant: Only visible chat rows are rasterized on demand through a bounded LRU invalidated on layout-key change.
#include "stdafx.h"
#include "UI/NewUI/HUD/ChatGlyphPainter.h"

#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "UI/Legacy/UIControls.h"
#include <cmath>

namespace UI::Chat
{
namespace
{
void FillBackground(ChatRect bounds)
{
    const auto color = g_pRenderText->GetBgColor();
    if (!color)
        return;

    EnableAlphaTest();
    glColor4ub(GetRed(color), GetGreen(color), GetBlue(color), GetAlpha(color));
    RenderColor(bounds.x, bounds.y, bounds.width, bounds.height);
    EndRenderColor();
}

void DrawTextureSlice(const BITMAP_t& atlas, const ChatGlyphSlice& slice, int offset, int height, float x, float y)
{
    const float clippedX = std::max(0.f, x);
    const float clippedY = std::max(0.f, y);
    const float width = std::min(float(WindowWidth), x + slice.width) - clippedX;
    const float shownHeight = std::min(float(WindowHeight), y + height) - clippedY;
    if (width <= 0.f || shownHeight <= 0.f)
        return;

    const auto* pixels = slice.rgba.data() + std::size_t(offset) * slice.width * 4u;
    RHI::UpdateTexture(RHI::TextureHandle{atlas.TextureNumber}, 0, 0, slice.width, height, pixels);
    const float u = (clippedX - x) / atlas.Width;
    const float v = (clippedY - y) / atlas.Height;
    RenderBitmap(BITMAP_FONT, clippedX, clippedY, width, shownHeight, u, v, width / atlas.Width,
                 shownHeight / atlas.Height, false, false);
}

void DrawGlyphRun(const BITMAP_t& atlas, const ChatGlyphRun& run, float x, float y)
{
    const int atlasHeight = static_cast<int>(atlas.Height);
    for (const auto& slice : run.slices)
    {
        for (int offset = 0; offset < run.height; offset += atlasHeight)
        {
            const int height = std::min(atlasHeight, run.height - offset);
            DrawTextureSlice(atlas, slice, offset, height, x, y + offset);
        }
        x += slice.width;
    }
}
}

std::shared_ptr<const ChatGlyphRun> ChatGlyphLruCache::Acquire(ChatRowLayoutKey layoutKey, std::wstring_view text,
                                                               Core::Text::LabelFont font, int inkWidth,
                                                               int pixelBoxWidth, int pixelBoxHeight)
{
    return Acquire(layoutKey, text, font, inkWidth, pixelBoxWidth, pixelBoxHeight, BuildChatGlyphRun);
}

std::shared_ptr<const ChatGlyphRun> BuildChatGlyphRun(std::wstring_view text, Core::Text::LabelFont font,
                                                     int inkWidth, int pixelBoxWidth, int pixelBoxHeight)
{
    if (text.empty() || text.front() == L'\n' || pixelBoxWidth <= 0 || pixelBoxHeight <= 0)
        return {};

    const bool fits = inkWidth <= pixelBoxWidth && font.height <= pixelBoxHeight;
    if (!fits)
        font = Core::Text::FitLabel(text, font, pixelBoxWidth, pixelBoxHeight);
    const int width = std::min(pixelBoxWidth, fits ? inkWidth : Core::Text::MeasureLabel(text, font));
    if (width <= 0)
        return {};

    const int stride = width * 3;
    std::vector<std::uint8_t> coverage(std::size_t(stride) * font.height);
    Core::Text::PaintLabel(text, font, {coverage.data(), width, font.height, stride}, 0, 0, {255, 255, 255}, {});
    return PackChatGlyphRun(coverage, width, font.height);
}

void DrawCachedChatRow(ChatRect bounds, const std::shared_ptr<const ChatGlyphRun>& glyphs)
{
    FillBackground(bounds);
    if (!glyphs)
        return;
    const auto* atlas = Bitmaps.FindTexture(BITMAP_FONT);
    if (!atlas || !atlas->TextureNumber || atlas->Width < ChatGlyphSliceWidth || atlas->Height < 1.f)
        return;

    const auto color = g_pRenderText->GetTextColor();
    EnableAlphaBlend3();
    glColor4ub(GetRed(color), GetGreen(color), GetBlue(color), GetAlpha(color));
    const float x = std::round(bounds.x * g_fScreenRate_x);
    const float y = std::round(bounds.y * g_fScreenRate_y +
                               (bounds.height * g_fScreenRate_y - glyphs->height) * .5f);
    DrawGlyphRun(*atlas, *glyphs, x, y);
    glColor4f(1.f, 1.f, 1.f, 1.f);
}

void DrawCachedChatRow(const ChatRow& row, ChatRect bounds)
{
    DrawCachedChatRow(bounds, row.glyphs);
}
}

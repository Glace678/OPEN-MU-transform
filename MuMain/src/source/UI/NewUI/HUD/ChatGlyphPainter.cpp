// Purpose: Paint prepared chat masks with the same texture path as game labels.
// Entry points: Build a fitted, tinted-at-draw-time run and paint a cached row.
// Collaborators: OutlineText, the shared BITMAP_FONT viewport, and the UI renderer.
// Invariant: Rendering does no label measurement, font fitting, or glyph rasterization.
#include "stdafx.h"
#include "UI/NewUI/HUD/ChatGlyphPainter.h"

#include "Render/Core/ImmediateRenderer.h"
#include "Render/RHI/RHI.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "UI/Legacy/UIControls.h"
#include <cmath>

namespace UI::Chat
{
namespace
{
constexpr int SliceWidth = 256;

ChatGlyphSlice MakeSlice(const std::vector<std::uint8_t>& coverage, int stride, int left, int width, int height)
{
    ChatGlyphSlice slice{width, std::vector<std::uint8_t>(std::size_t(width) * height * 4u, 255)};
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const auto src = std::size_t(y) * stride + (left + x) * 3u;
            const auto dst = (std::size_t(y) * width + x) * 4u + 3u;
            slice.rgba[dst] = coverage[src];
        }
    }
    return slice;
}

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
    IR::Flush(IR::FlushCause::Texture);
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
    auto run = std::make_shared<ChatGlyphRun>();
    run->height = font.height;
    for (int left = 0; left < width; left += SliceWidth)
    {
        const int section = std::min(SliceWidth, width - left);
        run->slices.push_back(MakeSlice(coverage, stride, left, section, font.height));
    }
    return run;
}

void DrawCachedChatRow(const ChatRow& row, ChatRect bounds)
{
    FillBackground(bounds);
    if (!row.glyphs)
        return;
    const auto* atlas = Bitmaps.FindTexture(BITMAP_FONT);
    if (!atlas || !atlas->TextureNumber || atlas->Width < SliceWidth || atlas->Height < 1.f)
        return;

    const auto color = g_pRenderText->GetTextColor();
    EnableAlphaBlend3();
    glColor4ub(GetRed(color), GetGreen(color), GetBlue(color), GetAlpha(color));
    const float x = std::round(bounds.x * g_fScreenRate_x);
    const float y = std::round(bounds.y * g_fScreenRate_y +
                               (bounds.height * g_fScreenRate_y - row.glyphs->height) * .5f);
    DrawGlyphRun(*atlas, *row.glyphs, x, y);
    IR::Flush(IR::FlushCause::Texture);
    glColor4f(1.f, 1.f, 1.f, 1.f);
}
}

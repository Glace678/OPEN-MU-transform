#pragma once

#include "Core/Text/GamePixelFont.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Core::Text
{
struct LabelFont
{
    int  height{16};
    bool bold{};
};

struct GlyphKey
{
    std::uintptr_t source{};  // Face* for outline glyphs, Glyph::rows for pixel fallback
    std::uint32_t  id{};      // stbtt glyph index (outline) or scaled pixel width (fallback)
    std::uint16_t  height{};  // Clamped line height in device pixels
    std::uint8_t   kind{};    // 0 = outline; non-zero = pixel fallback flags

    bool operator==(const GlyphKey&) const = default;
};

struct GlyphKeyHash
{
    std::size_t operator()(const GlyphKey& k) const noexcept
    {
        std::size_t h = static_cast<std::size_t>(k.source) >> 4;
        h ^= static_cast<std::size_t>(k.id) * 2654435761u + 0x9e3779b9u + (h << 6) + (h >> 2);
        h ^= (static_cast<std::size_t>(k.height) << 8) | k.kind;
        return h;
    }
};

struct PositionedGlyph
{
    GlyphKey key{};
    int      x{};       // Left edge in device pixels relative to label origin (0)
    int      y{};       // Top edge in device pixels relative to label top (0)
    int      width{};   // Rasterized glyph bitmap width in pixels
    int      height{};  // Rasterized glyph bitmap height in pixels
    bool     isMark{};  // Combining/modifier mark
};

struct LabelLayout
{
    int                          widthPx{};
    int                          heightPx{};
    int                          boundsLeft{};
    bool                         hasOverlap{};
    std::vector<PositionedGlyph> glyphs;
};

// Shared by measurement, line breaking, both OS adapters, and the CPU side of the GL path.
int MeasureLabel(std::wstring_view text, LabelFont font);
// Single-pass metrics layout returning label bounds and positioned glyph descriptors without rasterizing.
void LayoutLabel(std::wstring_view text, LabelFont font, LabelLayout& outLayout);
// Rasterize one glyph identified by GlyphKey into an 8-bit coverage mask on atlas miss.
bool RasterizeGlyph(const GlyphKey& key, std::vector<std::uint8_t>& outCoverage, int& outWidth, int& outHeight);
// Largest native cell that fits. No non-integral resampling of an already-rasterized mask.
LabelFont FitLabel(std::wstring_view text, LabelFont font, int maxWidth, int maxHeight);
void PaintLabel(std::wstring_view text, LabelFont font, mu::pixel::Surface dest, int x, int y, mu::pixel::Color ink,
                mu::pixel::Color paper);
bool HasOutline(char32_t scalar, bool bold, mu::pixel::Region region);
constexpr std::uint32_t TintCoverage(std::uint32_t rgba, unsigned coverage)
{
    return (rgba & 0x00ffffffu) | ((((rgba >> 24) * coverage + 127u) / 255u) << 24);
}
}

#pragma once

#include "Core/Text/GamePixelFont.h"

namespace Core::Text
{
struct LabelFont
{
    int  height{16};
    bool bold{};
};

struct GlyphCacheStats
{
    std::uint64_t selectMisses{};
    std::uint64_t cellMisses{};
    std::uint64_t rasterizations{};
};

// Shared by measurement, line breaking, both OS adapters, and the CPU side of the GL path.
int MeasureLabel(std::wstring_view text, LabelFont font);
// Largest native cell that fits. No non-integral resampling of an already-rasterized mask.
LabelFont FitLabel(std::wstring_view text, LabelFont font, int maxWidth, int maxHeight);
void PaintLabel(std::wstring_view text, LabelFont font, mu::pixel::Surface dest, int x, int y, mu::pixel::Color ink,
                mu::pixel::Color paper);
bool HasOutline(char32_t scalar, bool bold, mu::pixel::Region region);
GlyphCacheStats ThreadGlyphCacheStats();
constexpr std::uint32_t TintCoverage(std::uint32_t rgba, unsigned coverage)
{
    return (rgba & 0x00ffffffu) | ((((rgba >> 24) * coverage + 127u) / 255u) << 24);
}
}

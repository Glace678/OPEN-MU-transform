#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace Core::Text
{
// The baked atlas inks the entire cell, unlike the old GDI face with internal leading.
// Keep proportions in the same 480-high art space as the controls, not desktop DPI.
inline constexpr int StandardUISize = 1;
inline int           UIPixelHeight(int preset, float verticalScale, bool fixed = false)
{
    constexpr std::array<float, 3> reference = {8.f, 9.f, 10.5f};
    const auto                     index     = static_cast<std::size_t>(std::clamp(preset, 0, 2));
    const float                    height    = reference[index] + (fixed ? 1.f : 0.f);
    return std::max(8, static_cast<int>(std::lround(height * (verticalScale > 0.f ? verticalScale : 1.f))));
}
}

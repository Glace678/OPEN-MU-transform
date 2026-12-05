#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace Core::Text
{
// Line boxes in the 480-high artwork space. Advances and ink are measured at the final device size.
enum class FontRole : unsigned
{
    Auxiliary,
    Body,
    Heading,
    Banner
};
inline constexpr int StandardUISize = 1;
inline int           UIPixelHeight(int preset, float scale, FontRole role = FontRole::Body)
{
    constexpr std::array<std::array<float, 4>, 3> sizes{
        {{6.75f, 7.75f, 8.75f, 11.25f}, {7.5f, 8.5f, 9.5f, 12.5f}, {8.5f, 9.75f, 11.f, 14.25f}}};
    const auto points = sizes[static_cast<unsigned>(std::clamp(preset, 0, 2))][static_cast<unsigned>(role)];
    return std::clamp(static_cast<int>(std::lround(points * (scale > 0.f ? scale : 1.f))), 7, 256);
}
}

// 把美术坐标系中的字体角色与字号档位换算为设备像素。
// UIPixelHeight 由 UI 字体选择层调用，返回行框而不是字距。
// 四类字的基准来自 480 高度，设备比例只乘一次。
// 档位索引裁到表范围，设备像素范围是 7 到 256。
// 不能用预览区缩放代替最终缓冲区缩放。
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
    constexpr int minimumDevicePx = 7;
    constexpr int maximumDevicePx = 256;
    const auto presetIndex = static_cast<unsigned>(std::clamp(preset, 0, 2));
    const auto roleIndex = static_cast<unsigned>(role);
    const float referenceHeight = sizes[presetIndex][roleIndex];
    const float deviceScale = scale > 0.f ? scale : 1.f;
    const int devicePx = static_cast<int>(std::lround(referenceHeight * deviceScale));
    return std::clamp(devicePx, minimumDevicePx, maximumDevicePx);
}
}

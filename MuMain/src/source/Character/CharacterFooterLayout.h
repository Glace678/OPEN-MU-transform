#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace UI::CharacterSelection
{
struct FooterRect
{
    int x, y, width, height; // Device pixels, top-left origin.
};

struct FooterLayout
{
    FooterRect                bar;
    std::array<FooterRect, 4> buttons; // Create, Menu, Connect, Delete.
    FooterRect                info;
    FooterRect                decoration;
};

inline constexpr int kButtonSourceWidth = 54, kButtonSourceHeight = 30;
inline constexpr int kDecoSourceWidth = 189, kDecoSourceHeight = 103;

// Scale the art uniformly by the limiting axis (not independently by X and Y).
// Anchor the two button pairs to opposite edges; only the space between them grows.
inline FooterLayout LayoutFooter(int width, int height, float scale)
{
    constexpr double CompactScale = 0.625;
    constexpr double MinWidth = 2 * 10. + 4 * (kButtonSourceWidth * CompactScale + 3.);
    width = (std::max)(0, width);
    height = (std::max)(0, height);
    const double requested = std::isfinite(scale) ? (std::max)(0., static_cast<double>(scale)) : 0.;
    const double fit = (std::min)({requested, width / MinWidth, height / (kDecoSourceHeight * CompactScale)});
    auto px = [fit](double units) { return static_cast<int>(std::lround(units * fit)); };
    const int inset = px(10.), gap = (std::min)(px(3.), (width - 2 * inset) / 4);
    const int w = (std::min)(px(kButtonSourceWidth * CompactScale), (width - 2 * inset - 4 * gap) / 4);
    const int h = px(kButtonSourceHeight * CompactScale);
    const int y = height - inset - h, right = width - inset;
    const int infoLeft = inset + 2 * (w + gap), infoRight = right - 2 * (w + gap);
    const int infoHeight = px(12.f);
    const int decoW = px(kDecoSourceWidth * CompactScale), decoH = px(kDecoSourceHeight * CompactScale);
    return {{inset, y, right - inset, h},
            {{{inset, y, w, h}, {inset + w + gap, y, w, h}, {right - 2 * w - gap, y, w, h}, {right - w, y, w, h}}},
            {infoLeft, y + (h - infoHeight) / 2, (std::max)(0, infoRight - infoLeft), infoHeight},
            {width - decoW, height - decoH, decoW, decoH}};
}
}

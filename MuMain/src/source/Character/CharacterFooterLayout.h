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
// Anchor the two button pairs to opposite edges; clamp on ultra-narrow widths so buttons never overlap.
inline FooterLayout LayoutFooter(int width, int height, float scale)
{
    const int safeW = (std::max)(4, width);
    const int safeH = (std::max)(1, height);
    const float safeScale = scale > 0.f ? scale : 0.f;
    auto px = [safeScale](float units) { return static_cast<int>(std::lround(units * safeScale)); };
    constexpr float CompactScale = 0.625f;

    int inset = px(10.f);
    int gap = (std::max)(1, px(3.f));
    int w = (std::max)(1, px(kButtonSourceWidth * CompactScale));
    int h = (std::max)(1, px(kButtonSourceHeight * CompactScale));
    if (2 * inset + 4 * w + 3 * gap > safeW)
    {
        inset = (std::min)(inset, (std::max)(0, (safeW - 4) / 10));
        const int inner = safeW - 2 * inset;
        gap = (std::min)(gap, (std::max)(0, (inner - 4) / 3));
        w = (std::max)(1, (inner - 3 * gap) / 4);
        h = std::clamp(static_cast<int>(std::lround(w * float(kButtonSourceHeight) / kButtonSourceWidth)), 1, safeH);
    }
    if (inset + h > safeH)
    {
        inset = (std::min)(inset, (std::max)(0, safeH - 1));
        h = (std::max)(1, (std::min)(h, safeH - inset));
    }

    const int y = (std::max)(0, safeH - inset - h);
    const int right = safeW - inset;
    const int b0x = inset;
    const int b1x = b0x + w + gap;
    const int b3x = right - w;
    const int b2x = (std::max)(b1x + w + gap, b3x - w - gap);
    const int infoGap = (2 * inset + 4 * w + 4 * gap <= safeW) ? gap : 0;
    const int infoLeft = b1x + w + infoGap;
    const int infoRight = (std::max)(infoLeft, b2x - infoGap);
    const int infoHeight = std::clamp(px(12.f), 0, h);
    const int decoW = std::clamp(px(kDecoSourceWidth * CompactScale), 0, safeW);
    const int decoH = std::clamp(px(kDecoSourceHeight * CompactScale), 0, safeH);
    return {{inset, y, (std::max)(0, right - inset), h},
            {{{b0x, y, w, h}, {b1x, y, w, h}, {b2x, y, w, h}, {b3x, y, w, h}}},
            {infoLeft, y + (h - infoHeight) / 2, infoRight - infoLeft, infoHeight},
            {safeW - decoW, safeH - decoH, decoW, decoH}};
}
}

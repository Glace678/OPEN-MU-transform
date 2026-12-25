#pragma once

#include <algorithm>
#include <cmath>

namespace UI::CharacterSelection
{
struct BalloonLayout
{
    int width, height, centerX, bottomY, textTop, lineHeight;
};

// All measurements and the projected anchor are device pixels. Neighbor
// spacing bounds the text panel; long labels are fitted by RenderText.
inline BalloonLayout LayoutBalloon(int screenWidth, int screenHeight, float scaleX, float scaleY, int centerX,
                                   int bottomY, int textWidth, int textHeight, int nearestNeighborDistance)
{
    if (screenWidth <= 0 || screenHeight <= 0)
        return {0, 0, 0, 0, 0, 0};

    constexpr int   LineCount       = 3;
    constexpr float MinimumArtWidth = 32.f;
    constexpr float Padding         = 3.f;
    constexpr float LineGap         = 2.f;
    constexpr float NeighborGap     = 4.f;
    const float     safeScaleX      = (std::isfinite(scaleX) && scaleX > 0.f) ? scaleX : 1.f;
    const float     safeScaleY      = (std::isfinite(scaleY) && scaleY > 0.f) ? scaleY : 1.f;
    const int       safeTextWidth   = std::max(0, textWidth);
    const int       safeTextHeight  = std::max(0, textHeight);
    const int       textTop         = static_cast<int>(std::ceil(Padding * safeScaleY));
    const int       lineHeight      = safeTextHeight + static_cast<int>(std::ceil(LineGap * safeScaleY));
    const int       desiredWidth =
        static_cast<int>(std::ceil(std::max(MinimumArtWidth * safeScaleX, safeTextWidth + Padding * 2.f * safeScaleX)));
    const int neighborGapPx = static_cast<int>(std::ceil(NeighborGap * safeScaleX));
    const int availableWidth =
        std::max(1, std::min(screenWidth, nearestNeighborDistance - neighborGapPx));
    const int width  = std::clamp(std::min(desiredWidth, availableWidth), 1, screenWidth);
    const int height = std::clamp(LineCount * lineHeight + 2 * textTop, 0, screenHeight);
    return {width,
            height,
            std::clamp(centerX, width / 2, screenWidth - (width + 1) / 2),
            std::clamp(bottomY, height, screenHeight),
            textTop,
            lineHeight};
}
}

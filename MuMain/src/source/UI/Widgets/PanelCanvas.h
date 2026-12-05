#pragma once

#include <algorithm>
#include <cmath>

namespace UI::Layout
{
// Map a 640 x 480 layout to the old full-screen reference coordinate system.
// Geometry passed to legacy text, sprites and pointer handlers stays in that
// coordinate system; only horizontal panel geometry is adjusted.
struct PanelCanvas
{
    static constexpr int Width = 640;
    static constexpr int Height = 480;

    float scaleX = 1.f;
    float insetX = 0.f;

    static constexpr PanelCanvas ForRates(float screenX, float screenY)
    {
        const float x = screenX > 0.f ? screenX : 1.f;
        const float y = screenY > 0.f ? screenY : 1.f;
        const float aspect = (std::min)(1.f, y / x);
        return {aspect, (1.f - aspect) * Width / 2.f};
    }

    constexpr PanelCanvas AtRightEdge(float right) const
    {
        return {scaleX, (1.f - scaleX) * right};
    }

    constexpr float X(float x) const { return insetX + x * scaleX; }
    constexpr float W(float width) const { return width * scaleX; }
    constexpr float InverseX(float x) const { return (x - insetX) / scaleX; }

    int TextX(float x) const { return static_cast<int>(std::lround(X(x))); }
    int TextWidth(float width) const { return (std::max)(1, static_cast<int>(std::lround(W(width)))); }
};
}

// Purpose: Resolve the bottom HUD and skill cells on the reference canvas.
// Entry points: ForDisplay, Rect, Bar, and inverse pointer coordinates.
// Collaborators: Renderers and pointer tests consume the same snapped edges.
// Invariant: Adjacent controls share their common half-open boundary.
#pragma once

#include <algorithm>
#include <cmath>

namespace UI::HUD
{
struct HudBounds
{
    int left{};
    int top{};
    int right{};
    int bottom{};

    int Width() const { return right - left; }
    int Height() const { return bottom - top; }

    bool Contains(int x, int y) const
    {
        return x >= left && x < right && y >= top && y < bottom;
    }
};

class HudBarLayoutSpec
{
public:
    static constexpr float ReferenceWidth = 640.f;
    static constexpr float ReferenceHeight = 480.f;
    static constexpr float BarHeight = 51.f;
    static constexpr float MenuButtonWidth = 30.f;
    static constexpr float MenuButtonHeight = 41.f;
    static constexpr float MenuFirstLeft = 489.f;

    static HudBarLayoutSpec ForDisplay(int height, float rateX, float rateY)
    {
        if (!(rateX > 0.f) || !(rateY > 0.f))
            return ForDisplay(height, 1.f, 1.f);
        constexpr int CompactThreshold = 768;
        constexpr float CompactRatio = .78f;
        const float scale = height > CompactThreshold ? CompactRatio : 1.f;
        return {scale * std::min(1.f, rateY / rateX), scale};
    }

    float X(float x) const { return CenterX + (x - CenterX) * m_scaleX; }
    float Y(float y) const { return ReferenceHeight + (y - ReferenceHeight) * m_scaleY; }
    float Width(float w) const { return w * m_scaleX; }
    float Height(float h) const { return h * m_scaleY; }
    float InverseX(float x) const { return CenterX + (x - CenterX) / m_scaleX; }
    float InverseY(float y) const { return ReferenceHeight + (y - ReferenceHeight) / m_scaleY; }

    HudBounds Rect(float x, float y, float width, float height) const
    {
        return {Round(X(x)), Round(Y(y)), Round(X(x + width)), Round(Y(y + height))};
    }

    HudBounds Bar() const { return Rect(0.f, ReferenceHeight - BarHeight, ReferenceWidth, BarHeight); }

    HudBounds MenuButton(int index) const
    {
        return Rect(MenuFirstLeft + index * MenuButtonWidth, ReferenceHeight - BarHeight,
                    MenuButtonWidth, MenuButtonHeight);
    }

private:
    HudBarLayoutSpec(float scaleX, float scaleY) : m_scaleX(scaleX), m_scaleY(scaleY) {}
    static int Round(float coordinate) { return static_cast<int>(std::lround(coordinate)); }
    static constexpr float CenterX = ReferenceWidth / 2.f;
    float m_scaleX;
    float m_scaleY;
};
}

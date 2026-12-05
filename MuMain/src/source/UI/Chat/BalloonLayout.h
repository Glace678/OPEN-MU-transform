#pragma once
#include "Core/Text/OutlineText.h"
#include "Core/Text/TextLineWrap.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace UI::Chat
{
// Projected world anchors and pointer positions are already expressed on 640x480.
// Font advances are in framebuffer pixels. Convert exactly once at this boundary.
struct BalloonBounds
{
    int                  x, y, w, h;
    static BalloonBounds Constrain(int x, int y, int w, int h)
    {
        w = std::clamp(w, 1, 636);
        h = std::clamp(h, 1, 476);
        return {std::clamp(x, 2, 638 - w), std::clamp(y, 2, 478 - h), w, h};
    }
    bool Hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
struct BalloonLines
{
    std::wstring              text;
    std::vector<std::wstring> lines;
    int                       width{}, budget{}, cell{};
    std::uint32_t             revision{};

    void Set(std::wstring_view value)
    {
        if (value != text)
        {
            text   = value;
            budget = 0;
        }
    }
    void Reflow(Core::Text::LabelFont font, int maxWidth, std::uint32_t current)
    {
        if (budget == maxWidth && cell == font.height && revision == current)
            return;
        budget   = maxWidth;
        cell     = font.height;
        revision = current;
        width    = 0;
        lines    = WrapTextToWidth(
            text, maxWidth, [font](const wchar_t* p, std::size_t n) { return Core::Text::MeasureLabel({p, n}, font); });
        for (const auto& line : lines)
            width = (std::max)(width, Core::Text::MeasureLabel(line, font));
    }
};
}

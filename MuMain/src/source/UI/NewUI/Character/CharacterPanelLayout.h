// Purpose: Produce one geometry contract for character-panel stat controls.
// Entry points: CharacterPanelLayout::Stat and the shared panel anchors.
// Collaborators: Character window buttons and the stock panel canvas.
// Invariant: Stat button drawing and hit-testing use identical snapped edges.
#pragma once

#include <array>
#include <cstddef>

#include "UI/Widgets/PanelCanvas.h"

namespace UI::CharacterInfo
{
struct CharacterStatButton
{
    int x{};
    int y{};
    int width{};
    int height{};

    bool Contains(int px, int py) const
    {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};

struct CharacterPanelLayout
{
    static constexpr int Width = 190;
    static constexpr int ArtButtonWidth = 16;
    static constexpr int ButtonHeight = 15;
    static constexpr int StatCount = 5;
    static constexpr std::array StatY{120, 175, 240, 295, 350};

    int x{};
    int y{};
    UI::Layout::PanelCanvas canvas{};

    CharacterStatButton Stat(std::size_t index) const
    {
        if (index >= StatY.size())
            return {};
        constexpr int ButtonX = 160;
        constexpr int ButtonYInset = 2;
        const auto panel = canvas.AtRightEdge(x + Width);
        const int left = panel.TextX(x + ButtonX);
        const int right = panel.TextX(x + ButtonX + ArtButtonWidth);
        return {left, y + StatY[index] + ButtonYInset, (std::max)(1, right - left), ButtonHeight};
    }
};
}

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include "UI/Widgets/PanelCanvas.h"

namespace UI::Options
{
enum class Tab : int
{
    Display,
    Interface,
    Controller,
    Bindings
};
enum class Control : int
{
    Resolution,
    FrameLimit,
    VSync,
    Windowed,
    Effects,
    AllEffects,
    Language,
    Font,
    Sound,
    Music,
    AutoAttack,
    Whisper,
    SlideHelp,
    Pad,
    Stick,
    Trigger,
    Speed,
    Invert,
    Haptic,
    Intensity,
    Combat,
    UIHaptic,
    Trade,
    ShortTest,
    LongTest,
    Reset,
    Close,
    Keep,
    Revert,
    Restart,
    Later,
    Count
};
struct Rect
{
    int            x, y, w, h;
    constexpr Rect offset(int dx, int dy) const { return {x + dx, y + dy, w, h}; }
    constexpr Rect inset(int n) const { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
    constexpr bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
inline Rect ScreenRect(Rect r, int panelX, int panelY, UI::Layout::PanelCanvas canvas)
{
    const int left = canvas.TextX(panelX + r.x);
    const int right = canvas.TextX(panelX + r.x + r.w);
    return {left, panelY + r.y, (std::max)(1, right - left), r.h};
}
inline constexpr int  Width = 440, Height = 398, RowHeight = 22, Gap = 3, Margin = 17;
inline constexpr Rect Footer{Margin, 361, Width - 2 * Margin, 28};
inline constexpr Rect Dialog{50, 132, Width - 100, 112};
inline constexpr int  BindingCount = 16, VisibleBindings = 10, BindingPitch = 25;
constexpr Rect        tab(int index, int count = 4)
{
    const int slot = (Width - 2 * Margin) / count;
    return {Margin + slot * index, 31, slot - 2, 25};
}
constexpr Rect row(int index)
{
    return {Margin, 69 + index * (RowHeight + Gap), Width - 2 * Margin, RowHeight};
}
constexpr Rect label(Rect r)
{
    return {r.x + 6, r.y, 205, r.h};
}
constexpr Rect value(Rect r)
{
    return {r.x + 222, r.y + 1, r.w - 229, r.h - 2};
}
constexpr Rect track(Rect r)
{
    auto v = value(r);
    return {v.x, v.y, v.w - 49, v.h};
}
constexpr Rect readout(Rect r)
{
    auto v = value(r);
    return {v.x + v.w - 43, v.y, 43, v.h};
}
constexpr Rect binding(int viewIndex)
{
    return {Margin, 80 + viewIndex * BindingPitch, Width - 2 * Margin - 18, BindingPitch - 2};
}
constexpr Rect scrollButton(bool down)
{
    return {Width - Margin - 16, down ? 307 : 80, 16, 21};
}
constexpr Rect scrollTrack()
{
    return {Width - Margin - 16, 105, 16, 197};
}
constexpr Rect controlButton(Control c)
{
    switch (c)
    {
        case Control::Keep:
        case Control::Restart:
            return {70, 206, 139, 24};
        case Control::Revert:
        case Control::Later:
            return {230, 206, 139, 24};
        case Control::ShortTest:
            return {Margin, 326, 144, 23};
        case Control::LongTest:
            return {Margin + 150, 326, 144, 23};
        case Control::Reset:
            return {Margin, 365, 198, 22};
        default:
            return {Width - Margin - 86, 365, 86, 22};
    }
}
struct BindingList
{
    int  first = 0, capture = -1;
    void scroll(int step) { first = std::clamp(first + step, 0, BindingCount - VisibleBindings); }
    void dragTo(int pointerY, int trackTop, int trackHeight)
    {
        const int extent = trackHeight * VisibleBindings / BindingCount;
        const int travel = (std::max)(1, trackHeight - extent);
        const int pos    = std::clamp(pointerY - trackTop - extent / 2, 0, travel);
        first            = (pos * (BindingCount - VisibleBindings) + travel / 2) / travel;
    }
    void reveal(int row)
    {
        first =
            std::clamp(first, (std::max)(0, row - VisibleBindings + 1), (std::min)(row, BindingCount - VisibleBindings));
    }
    void arm(int row)
    {
        if (row >= 0 && row < BindingCount)
        {
            capture = row;
            reveal(row);
        }
    }
    int cancel()
    {
        const int old = capture;
        capture       = -1;
        return old;
    }
};
// Live updates may run per input sample; only the end of an edit writes the file.
struct SettingsCommit
{
    bool                       dirty = false;
    void                       changed() { dirty = true; }
    template <class Save> void finish(bool stillEditing, Save save)
    {
        if (dirty && !stillEditing)
        {
            dirty = false;
            save();
        }
    }
};
}

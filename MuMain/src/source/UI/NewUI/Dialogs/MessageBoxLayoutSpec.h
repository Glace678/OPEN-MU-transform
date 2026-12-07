// Purpose: derive the modal frame, content and action geometry in one virtual coordinate space.
// Entry points: CenteredFrame and MessageBoxLayoutSpec::Place.
// Collaborators: modal widgets, legacy pointer callbacks, FocusNavigator and UI tests.
// Invariant: the draw quad itself is registered for both hit tests and focus.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>

namespace UI::Dialogs
{
struct DialogRect
{
    float x{}, y{}, width{}, height{};
    bool Contains(float px, float py) const
    {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};
enum class ButtonPreset { Ok, OkCancel, YesNo, Three, TextInput };
inline DialogRect CenteredFrame(float canvasWidth, float canvasHeight, float width, float height)
{
    return {std::max(0.f, (canvasWidth - width) * .5f), std::max(0.f, (canvasHeight - height) * .5f), width, height};
}
inline float CenteredX(DialogRect frame, float width)
{
    return std::floor(frame.x + (frame.width - width) * .5f);
}

struct MessageBoxLayoutSpec
{
    DialogRect frame{}, text{}, input{};
    std::array<DialogRect, 3> actions{};
    unsigned count{};

    static MessageBoxLayoutSpec Place(DialogRect frame, ButtonPreset preset, float inputWidth = 0,
                                      float inputHeight = 0)
    {
        MessageBoxLayoutSpec spec{};
        spec.frame = frame;
        spec.count = preset == ButtonPreset::Ok ? 1u : 2u;
        const bool three = preset == ButtonPreset::Three;
        if (three)
            spec.count = 3;
        constexpr float bottomInset = 20, textInsetX = 25, textInsetY = 35;
        const float buttonWidth = three ? 64.f : 54.f;
        const float buttonHeight = three ? 29.f : 30.f;
        const float cellWidth = frame.width / static_cast<float>(spec.count);
        const float buttonY = std::floor(frame.y + frame.height - bottomInset - buttonHeight);
        for (unsigned i = 0; i < spec.count; ++i)
        {
            const float center = frame.x + (static_cast<float>(i) + .5f) * cellWidth;
            spec.actions[i] = {std::floor(center - buttonWidth * .5f), buttonY, buttonWidth, buttonHeight};
        }
        spec.text = {frame.x + textInsetX, frame.y + textInsetY, frame.width - textInsetX * 2,
                     std::max(0.f, buttonY - frame.y - textInsetY)};
        if (inputWidth > 0 && inputHeight > 0)
            spec.input = {CenteredX(frame, inputWidth), buttonY - inputHeight - 5, inputWidth,
                          inputHeight};
        return spec;
    }
};
} // namespace UI::Dialogs

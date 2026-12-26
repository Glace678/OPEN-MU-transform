// Purpose: Bounded IME preedit state and edit-key guard for portable text inputs.
// Entry points: UI::TextInputComposition::{SetPreedit, ClearPreedit, GuardEditKey}.
// Collaborators: CUITextInputBox (UIControls.cpp) and ui_text_input_ime_tests.
// Invariant: active preedit never exceeds kMaxPreeditLength and blocks edit/submit keys except Escape.
#pragma once

#include <cstddef>
#include <string>

namespace UI::TextInputComposition
{
inline constexpr std::size_t kMaxPreeditLength = 64;
inline constexpr int         kEscapeVirtualKey = 0x1B;

enum class PreeditKeyAction
{
    PassThrough,
    Consume,
    CancelPreedit
};

inline void SetPreedit(std::wstring& composition, const wchar_t* text)
{
    if (text == nullptr)
    {
        composition.clear();
        return;
    }

    std::size_t length = 0;
    while (length < kMaxPreeditLength && text[length] != L'\0')
    {
        ++length;
    }
    composition.assign(text, length);
}

inline void ClearPreedit(std::wstring& composition)
{
    composition.clear();
}

inline PreeditKeyAction GuardEditKey(std::wstring& composition, int virtualKey,
                                     int escapeVirtualKey = kEscapeVirtualKey)
{
    if (composition.empty())
    {
        return PreeditKeyAction::PassThrough;
    }

    if (virtualKey == escapeVirtualKey)
    {
        composition.clear();
        return PreeditKeyAction::CancelPreedit;
    }

    return PreeditKeyAction::Consume;
}
}  // namespace UI::TextInputComposition

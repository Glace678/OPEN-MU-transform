// Purpose: Deterministic IME preedit boundary regression tests for portable text input.
// Entry points: doctest TEST_CASE definitions below.
// Collaborators: UI::TextInputComposition (UI/Legacy/TextInputComposition.h).
// Invariant: active preedit blocks edit/submit keys except Escape, clears on focus loss, and stays bounded.
#include <doctest.h>

#include <cstddef>
#include <string>

#include "UI/Legacy/TextInputComposition.h"

namespace
{
constexpr int kVkBack   = 0x08;
constexpr int kVkTab    = 0x09;
constexpr int kVkReturn = 0x0D;
constexpr int kVkEscape = 0x1B;
constexpr int kVkEnd    = 0x23;
constexpr int kVkHome   = 0x24;
constexpr int kVkLeft   = 0x25;
constexpr int kVkUp     = 0x26;
constexpr int kVkRight  = 0x27;
constexpr int kVkDown   = 0x28;
constexpr int kVkDelete = 0x2E;

// Minimal portable-field harness mirroring CUITextInputBox's delegation to
// UI::TextInputComposition so replay tests cover edit keys, commit, and focus loss.
struct PortableFieldHarness
{
    std::wstring committed;
    std::wstring composition;
    int          caret           = 0;
    int          submitCount     = 0;
    int          dialogCloseHits = 0;
    bool         focused         = true;

    void OnTextEditing(const wchar_t* text)
    {
        UI::TextInputComposition::SetPreedit(composition, text);
    }

    void OnTextInput(const wchar_t* text)
    {
        if (text == nullptr)
        {
            return;
        }
        UI::TextInputComposition::ClearPreedit(composition);
        const std::wstring incoming(text);
        committed.insert(static_cast<std::size_t>(caret), incoming);
        caret += static_cast<int>(incoming.size());
    }

    void OnEditKey(int virtualKey)
    {
        const auto action = UI::TextInputComposition::GuardEditKey(composition, virtualKey, kVkEscape);
        if (action != UI::TextInputComposition::PreeditKeyAction::PassThrough)
        {
            return;
        }
        ApplyUncomposedKey(virtualKey);
    }

    void ApplyUncomposedKey(int virtualKey)
    {
        if (virtualKey == kVkLeft && caret > 0)
        {
            --caret;
        }
        else if (virtualKey == kVkBack && caret > 0)
        {
            committed.erase(static_cast<std::size_t>(caret - 1), 1);
            --caret;
        }
        else if (virtualKey == kVkReturn)
        {
            ++submitCount;
        }
        else if (virtualKey == kVkEscape)
        {
            ++dialogCloseHits;
        }
    }

    void ReleaseFocus()
    {
        if (!focused)
        {
            return;
        }
        UI::TextInputComposition::ClearPreedit(composition);
        focused = false;
    }
};
}  // namespace

TEST_CASE("active IME preedit gates Backspace, Left, and Enter without corrupting committed text")
{
    PortableFieldHarness field;
    field.OnTextInput(L"Hello");
    REQUIRE(field.committed == L"Hello");
    REQUIRE(field.caret == 5);

    field.OnTextEditing(L"nihao");
    CHECK_FALSE(field.composition.empty());

    field.OnEditKey(kVkBack);
    field.OnEditKey(kVkLeft);
    field.OnEditKey(kVkReturn);

    CHECK(field.committed == L"Hello");
    CHECK(field.caret == 5);
    CHECK(field.submitCount == 0);
    CHECK(field.composition == L"nihao");

    field.OnTextInput(L"X");
    CHECK(field.committed == L"HelloX");
    CHECK(field.caret == 6);
    CHECK(field.composition.empty());
    CHECK(field.submitCount == 0);
}

TEST_CASE("all navigation, erase, tab, and submit keys are consumed while preedit is active")
{
    std::wstring composition = L"zhong";
    const int    guardedKeys[] = {kVkBack, kVkTab, kVkReturn, kVkEnd, kVkHome, kVkLeft, kVkUp, kVkRight, kVkDown,
                                  kVkDelete};
    for (const int key : guardedKeys)
    {
        const auto action = UI::TextInputComposition::GuardEditKey(composition, key, kVkEscape);
        CHECK(action == UI::TextInputComposition::PreeditKeyAction::Consume);
        CHECK(composition == L"zhong");
    }
}

TEST_CASE("Escape cancels active preedit cleanly without closing parent dialog")
{
    PortableFieldHarness field;
    field.OnTextInput(L"Hello");
    field.OnTextEditing(L"nihao");

    field.OnEditKey(kVkEscape);
    CHECK(field.composition.empty());
    CHECK(field.committed == L"Hello");
    CHECK(field.dialogCloseHits == 0);

    // Second Escape with empty preedit passes through to the parent dialog.
    field.OnEditKey(kVkEscape);
    CHECK(field.dialogCloseHits == 1);
}

TEST_CASE("ReleaseFocus clears active preedit to prevent stale leaks")
{
    PortableFieldHarness field;
    field.OnTextInput(L"Hello");
    field.OnTextEditing(L"stale");
    REQUIRE_FALSE(field.composition.empty());

    field.ReleaseFocus();
    CHECK_FALSE(field.focused);
    CHECK(field.composition.empty());
    CHECK(field.committed == L"Hello");
}

TEST_CASE("OnTextEditing bounds oversized preedit strings to kMaxPreeditLength")
{
    std::wstring composition;

    UI::TextInputComposition::SetPreedit(composition, nullptr);
    CHECK(composition.empty());

    UI::TextInputComposition::SetPreedit(composition, L"");
    CHECK(composition.empty());

    const std::wstring exactLimit(UI::TextInputComposition::kMaxPreeditLength, L'a');
    UI::TextInputComposition::SetPreedit(composition, exactLimit.c_str());
    CHECK(composition.size() == UI::TextInputComposition::kMaxPreeditLength);
    CHECK(composition == exactLimit);

    const std::wstring oversized(4096, L'\u4e2d');
    UI::TextInputComposition::SetPreedit(composition, oversized.c_str());
    CHECK(composition.size() == UI::TextInputComposition::kMaxPreeditLength);
    CHECK(composition == std::wstring(UI::TextInputComposition::kMaxPreeditLength, L'\u4e2d'));
}

TEST_CASE("empty preedit preserves normal ASCII editing and submit path")
{
    PortableFieldHarness field;
    field.OnTextInput(L"Hello");
    field.OnEditKey(kVkBack);
    field.OnEditKey(kVkLeft);
    field.OnTextInput(L"X");
    field.OnEditKey(kVkReturn);

    CHECK(field.committed == L"HelXl");
    CHECK(field.caret == 4);
    CHECK(field.submitCount == 1);
}

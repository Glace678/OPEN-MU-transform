#pragma once

#include "Core/Text/GamePixelFont.h"

// The old [UI] Font values selected unrelated native families. They no longer choose
// glyphs. Region selects the bundled Japanese/Korean/Chinese Han outlines and fallback forms.
namespace mu::pixel
{
constexpr Region SelectRegion(std::wstring_view uiLocale, std::wstring_view dataLanguage)
{
    if (uiLocale == L"ko")
        return Region::Korean;
    if (uiLocale == L"ja")
        return Region::Japanese;
    if (uiLocale == L"zh-TW")
        return Region::Traditional;
    if (uiLocale == L"zh-CN")
        return Region::Common;
    if (dataLanguage == L"Kor")
        return Region::Korean;
    if (dataLanguage == L"Jpn")
        return Region::Japanese;
    if (dataLanguage == L"Cht")
        return Region::Traditional;
    return Region::Common;
}
}  // namespace mu::pixel

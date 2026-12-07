// Purpose: Describe the supported resolution and locale choices.
// Entry points: ResolutionLabels, LanguageLabels and exact resolution lookup.
// Collaborators: The option combos and display-confirmation workflow.
// Invariant: Mode captions are immutable data with the same index as the mode.
#pragma once

#include <array>
#include <cstddef>

namespace UI::Options
{
struct ResolutionMode
{
    int            width;
    int            height;
    const wchar_t* label;
};
inline constexpr ResolutionMode s_Resolutions[] = {
    {640, 480, L"640 x 480"},     {800, 600, L"800 x 600"},     {1024, 768, L"1024 x 768"},
    {1280, 720, L"1280 x 720"},   {1280, 1024, L"1280 x 1024"}, {1600, 900, L"1600 x 900"},
    {1600, 1200, L"1600 x 1200"}, {1680, 1050, L"1680 x 1050"}, {1920, 1080, L"1920 x 1080"},
    {2560, 1440, L"2560 x 1440"}, {3840, 2160, L"3840 x 2160"},
};
inline constexpr int s_NumResolutions         = sizeof(s_Resolutions) / sizeof(s_Resolutions[0]);
inline constexpr int s_DefaultResolutionIndex = 8;  // the 1920 x 1080 entry above

// Index into s_Resolutions of an exact size match, or -1 when the size is not
// a listed mode (e.g. borderless desktop on an unlisted display size).
inline int FindListedResolutionIndex(int width, int height)
{
    for (int i = 0; i < s_NumResolutions; ++i)
    {
        if (s_Resolutions[i].width == width && s_Resolutions[i].height == height)
            return i;
    }
    return -1;
}

// I18N locale codes (ASCII) paired with the language's display name in that
// language. The set mirrors what ResxGen emits and what I18N::GetAvailableLocales()
// returns at runtime; held here as wide strings so the CNewUIComboBox can show
// them without per-frame UTF-8 -> wide conversions.
// dataDir names the Data\Local\<dir> folder whose BMD game data (NPC names,
// quests, items, skills, ...) is loaded for the locale at process startup.
// Switching it only takes effect after a restart, which ApplyLanguage() offers.
struct LanguageMode
{
    const char*    code;
    const wchar_t* label;
    const wchar_t* dataDir;
};
inline constexpr LanguageMode s_Languages[] = {
    {"en", L"English", L"Eng"},
    // Non-ASCII characters use universal-character-name escapes so MSVC reads
    // the wide-string literals correctly regardless of source charset.
    {"de", L"Deutsch", L"Ger"},
    {"es", L"Espa\u00f1ol", L"Spn"},  // Espa\u00f1ol
    // These UI locales intentionally reuse the English Data/Local package
    // until language-specific BMD data is shipped. ResxGen still exposes the
    // locale, while missing resource values fall back to English.
    {"fr", L"Fran\u00e7ais", L"Eng"},  // Fran\u00e7ais
    {"id", L"Bahasa Indonesia", L"Ind"},
    {"ja", L"\u65E5\u672C\u8A9E", L"Jpn"},  // \u65e5\u672c\u8a9e
    {"ko", L"\ud55c\uad6d\uc5b4", L"Eng"},  // \ud55c\uad6d\uc5b4 (Data/Local fallback)
    {"pl", L"Polski", L"Pol"},
    {"pt", L"Portugu\u00eas", L"Por"},                              // Portugu\u00eas
    {"ru", L"\u0420\u0443\u0441\u0441\u043a\u0438\u0439", L"Rus"},  // \u0420\u0443\u0441\u0441\u043a\u0438\u0439
    {"tl", L"Tagalog", L"Tgl"},
    {"uk", L"\u0423\u043a\u0440\u0430\u0457\u043d\u0441\u044c\u043a\u0430", L"Ukr"},  // \u0423\u043a\u0440\u0430\u0457\u043d\u0441\u044c\u043a\u0430
    {"vi", L"Ti\u1ebfng Vi\u1ec7t", L"Eng"},         // Ti\u1ebfng Vi\u1ec7t (Data/Local fallback)
    {"zh-CN", L"\u7b80\u4f53\u4e2d\u6587", L"Chs"},  // \u7b80\u4f53\u4e2d\u6587
    {"zh-TW", L"\u7e41\u9ad4\u4e2d\u6587", L"Cht"},  // \u7e41\u9ad4\u4e2d\u6587
};
inline constexpr int s_NumLanguages = sizeof(s_Languages) / sizeof(s_Languages[0]);

template <typename Mode, std::size_t Size>
constexpr auto ModeLabels(const Mode (&modes)[Size])
{
    std::array<const wchar_t*, Size> labels{};
    for (std::size_t i = 0; i < Size; ++i)
        labels[i] = modes[i].label;
    return labels;
}

inline constexpr auto ResolutionLabels = ModeLabels(s_Resolutions);
inline constexpr auto LanguageLabels = ModeLabels(s_Languages);
}

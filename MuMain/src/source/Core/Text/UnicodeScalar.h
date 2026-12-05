#pragma once
#include <cstdint>
#include <string_view>

namespace Core::Text
{
// Win32 and wire input use UTF-16. Portable UI strings can also contain native UTF-32.
inline char32_t NextScalar(std::wstring_view text, std::size_t& pos)
{
    auto c = static_cast<std::uint32_t>(text[pos++]);
    if (c >= 0xd800 && c <= 0xdbff && pos < text.size())
    {
        const auto low = static_cast<std::uint32_t>(text[pos]);
        if (low >= 0xdc00 && low <= 0xdfff)
        {
            ++pos;
            return 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
        }
    }
    return c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff) ? 0xfffd : c;
}
inline bool IsTextModifier(char32_t cp)
{
    return (cp >= 0x0300 && cp <= 0x036f) || (cp >= 0x1ab0 && cp <= 0x1aff) || (cp >= 0x1dc0 && cp <= 0x1dff) ||
           (cp >= 0x20d0 && cp <= 0x20ff) || (cp >= 0xfe20 && cp <= 0xfe2f) || (cp >= 0x3099 && cp <= 0x309a);
}
inline bool IsVariation(char32_t cp)
{
    return (cp >= 0xfe00 && cp <= 0xfe0f) || (cp >= 0xe0100 && cp <= 0xe01ef);
}
inline std::size_t ClusterEnd(std::wstring_view text, std::size_t start)
{
    auto       pos         = start;
    const auto first       = NextScalar(text, pos);
    bool       afterJoiner = false;
    bool       pairFlag    = first >= 0x1f1e6 && first <= 0x1f1ff;
    while (pos < text.size())
    {
        auto       next = pos;
        const auto cp   = NextScalar(text, next);
        const bool flag = pairFlag && cp >= 0x1f1e6 && cp <= 0x1f1ff;
        if (!afterJoiner && cp != 0x200d && !flag && !IsTextModifier(cp) && !IsVariation(cp) &&
            !(cp >= 0x1f3fb && cp <= 0x1f3ff))
            break;
        pos         = next;
        afterJoiner = cp == 0x200d;
        pairFlag    = false;
    }
    return pos;
}

}

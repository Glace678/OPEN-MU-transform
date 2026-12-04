#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace GameLogic::Shop::Text
{
inline std::vector<std::wstring> SplitUtf16LeLines(std::string_view content)
{
    const auto readCodeUnit = [content](std::size_t pos) {
        return static_cast<wchar_t>(
            static_cast<unsigned char>(content[pos]) |
            (static_cast<unsigned char>(content[pos + 1]) << 8));
    };

    std::vector<std::wstring> lines;
    std::wstring current;
    const bool hasBom = content.size() >= 2 && readCodeUnit(0) == L'\uFEFF';
    for (std::size_t pos = hasBom ? 2 : 0; pos + 1 < content.size(); pos += 2)
    {
        const wchar_t ch = readCodeUnit(pos);
        if (ch == L'\0')
        {
            break;
        }

        if (ch == L'\r' || ch == L'\n')
        {
            lines.push_back(current);
            current.clear();
            if (ch == L'\r' && pos + 3 < content.size() && readCodeUnit(pos + 2) == L'\n')
            {
                pos += 2;
            }
            continue;
        }

        current.push_back(ch);
    }

    if (!current.empty())
    {
        lines.push_back(current);
    }
    return lines;
}
}

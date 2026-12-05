#include "TextLineWrap.h"
#include "Core/Text/UnicodeScalar.h"

#include <string>
#include <string_view>
#include <cwchar>
#include <cstring>
#include <algorithm>
#include "Core/Platform/SecureCrt.h"  // wcsncpy_s / _TRUNCATE on non-Windows (#462)

namespace
{
// True for codepoints drawn at twice the width of a half-width glyph (CJK
// ideographs, kana, Hangul, full-width Latin/punctuation, ...). A naive
// `c > 255` test misclassifies Cyrillic/Greek/Hebrew/Arabic, which sit above
// U+00FF but render at single width.
bool IsFullWidthCharacter(wchar_t c)
{
    return (c >= 0x1100 && c <= 0x115F)      // Hangul Jamo
           || (c >= 0x2E80 && c <= 0x9FFF)   // CJK radicals / ideographs / kana
           || (c >= 0xA000 && c <= 0xA4CF)   // Yi
           || (c >= 0xAC00 && c <= 0xD7A3)   // Hangul syllables
           || (c >= 0xF900 && c <= 0xFAFF)   // CJK compatibility ideographs
           || (c >= 0xFE30 && c <= 0xFE4F)   // CJK compatibility forms
           || (c >= 0xFF00 && c <= 0xFF60)   // full-width Latin / punctuation
           || (c >= 0xFFE0 && c <= 0xFFE6);  // full-width signs
}
}

int SeparateTextIntoLines(const wchar_t* lpszText, wchar_t* lpszSeparated, int iMaxLine, int iLineSize)
{
    if (!lpszText || !lpszSeparated || iMaxLine <= 0 || iLineSize <= 0)
        return 0;

    int            iLine               = 0;
    const int      iVisualLimit        = iLineSize - 1;
    const wchar_t* lpSeek              = lpszText;
    const wchar_t* lpLastSpaceInSource = nullptr;
    wchar_t*       lpDstInCurrentRow   = nullptr;

    int      iCurrentWidth = 0;
    wchar_t* lpWrite       = lpszSeparated;

    while (*lpSeek && iLine < iMaxLine)
    {
        int iCharWidth = IsFullWidthCharacter(*lpSeek) ? 2 : 1;

        if (*lpSeek == L' ')
        {
            lpLastSpaceInSource = lpSeek;
            lpDstInCurrentRow   = lpWrite;
        }

        if (iCurrentWidth + iCharWidth > iVisualLimit)
        {
            // Wrap at the preceding space whenever one was seen on this line.
            // Works for the overflow being half-width or full-width — important
            // for mixed strings like "Hello 你好" where the CJK char triggers
            // the overflow but breaking at the space gives cleaner output.
            if (lpLastSpaceInSource && *lpSeek != L' ')
            {
                *lpDstInCurrentRow = L'\0';
                lpSeek             = lpLastSpaceInSource + 1;
            }
            else
            {
                // Forward-progress guard: at the start of a line with no space
                // to wrap at, a character whose width exceeds the visual limit
                // would otherwise loop forever (iLine increments, lpSeek does
                // not). Place the character on its own row anyway — when there
                // is room for any payload — and advance past it so the loop
                // makes progress.
                if (iCurrentWidth == 0)
                {
                    if (iLineSize > 1)
                    {
                        *lpWrite++ = *lpSeek;
                    }
                    ++lpSeek;
                }
                *lpWrite = L'\0';
            }

            iLine++;
            if (iLine >= iMaxLine)
                break;

            lpWrite             = lpszSeparated + (iLine * iLineSize);
            iCurrentWidth       = 0;
            lpLastSpaceInSource = nullptr;
            lpDstInCurrentRow   = nullptr;

            while (*lpSeek == L' ')
                lpSeek++;
            continue;
        }

        *lpWrite++ = *lpSeek++;
        iCurrentWidth += iCharWidth;
    }

    if (iLine < iMaxLine)
    {
        *lpWrite = L'\0';
        return iLine + 1;
    }

    return iMaxLine;
}

namespace
{
// Drops the spaces a line ends with, so that they don't count against the
// width of a line which was broken at one of them.
void TrimTrailingSpaces(std::wstring& line)
{
    while (!line.empty() && line.back() == L' ')
    {
        line.pop_back();
    }
}
}

std::vector<std::wstring> WrapTextToWidth(const std::wstring& text, int maxWidth, const MeasureTextWidth& measureWidth)
{
    return WrapTextToWidth(text, maxWidth, measureWidth, 0);
}

std::vector<std::wstring> WrapTextToWidth(const std::wstring& text, int maxWidth, const MeasureTextWidth& measureWidth,
                                          int firstLineInset)
{
    std::vector<std::wstring> lines;
    if (text.empty() || maxWidth <= 0 || !measureWidth)
    {
        return lines;
    }

    std::wstring line;
    if (firstLineInset >= maxWidth)
        lines.emplace_back();
    // Where the current line may be broken, which is behind the last space it
    // has seen. npos while it has none.
    size_t breakAt = std::wstring::npos;

    for (std::size_t pos = 0; pos < text.size();)
    {
        const auto start = pos;
        pos = Core::Text::ClusterEnd(text, start);
        const wchar_t character = text[start];
        if (character == L'\n')
        {
            TrimTrailingSpaces(line);
            lines.push_back(line);
            line.clear();
            breakAt = std::wstring::npos;
            continue;
        }

        const auto clusterStart = line.size();
        line.append(text, start, pos - start);
        if (character == L' ')
        {
            breakAt = line.size();
            continue;
        }

        const int availableWidth = lines.empty() ? maxWidth - std::max(0, firstLineInset) : maxWidth;
        if (measureWidth(line.c_str(), line.size()) <= availableWidth)
        {
            continue;
        }

        if (breakAt != std::wstring::npos)
        {
            std::wstring rest = line.substr(breakAt);
            line.erase(breakAt);
            TrimTrailingSpaces(line);
            if (!line.empty())
                lines.push_back(line);
            line = std::move(rest);
        }
        else if (clusterStart > 0)
        {
            // A single word which is wider than a whole line. It has to be
            // broken somewhere, otherwise it would never fit.
            size_t split = clusterStart;
            // Keep closing CJK punctuation with a preceding glyph. Likewise do
            // not leave an opening bracket at the end of an otherwise full row.
            constexpr std::wstring_view noStart = L"。，、；：？！）》】」』〉〕”’";
            constexpr std::wstring_view noEnd   = L"（《【「『〈〔“‘";
            while (split > 1 &&
                   (noStart.find(line[split]) != noStart.npos || noEnd.find(line[split - 1]) != noEnd.npos) &&
                   measureWidth(line.data() + split - 1, line.size() - split + 1) <= maxWidth)
            {
                std::size_t previous = 0;
                for (std::size_t i = 0; i < split; i = Core::Text::ClusterEnd(line, i)) previous = i;
                if (previous == 0 || measureWidth(line.data() + previous, line.size() - previous) > maxWidth)
                    break;
                split = previous;
            }
            lines.push_back(line.substr(0, split));
            line.erase(0, split);
        }

        breakAt = std::wstring::npos;
    }

    TrimTrailingSpaces(line);
    if (!line.empty())
    {
        lines.push_back(line);
    }

    return lines;
}

namespace
{
std::wstring NormalizeParagraphs(const wchar_t* text, bool indentParagraphs, wchar_t paragraphSeparator)
{
    std::wstring normalized;
    bool         paragraphStart = true;
    for (const wchar_t* cursor = text; *cursor != L'\0'; ++cursor)
    {
        if (*cursor == paragraphSeparator || *cursor == L'\n')
        {
            normalized += L'\n';
            paragraphStart = true;
        }
        else if (*cursor != L'\r')
        {
            if (paragraphStart && indentParagraphs)
                normalized += L' ';
            normalized += *cursor;
            paragraphStart = false;
        }
    }

    return normalized;
}
}

int WrapTextToBuffer(const wchar_t* text, wchar_t* output, int rows, int columns, int maxWidth,
                     const MeasureTextWidth& measureWidth, bool indentParagraphs, wchar_t paragraphSeparator,
                     int firstLineInset)
{
    if (text == nullptr || output == nullptr || rows <= 0 || columns <= 1 || maxWidth <= 0 || !measureWidth)
        return 0;
    std::fill_n(output, static_cast<std::size_t>(rows) * columns, L'\0');
    const auto normalized = NormalizeParagraphs(text, indentParagraphs, paragraphSeparator);

    int written = 0;
    for (const auto& line : WrapTextToWidth(normalized, maxWidth, measureWidth, firstLineInset))
    {
        std::size_t offset = 0;
        do
        {
            if (written == rows)
                return written;
            const auto limit = std::min(line.size(), offset + static_cast<std::size_t>(columns - 1));
            auto end = offset;
            while (end < limit)
            {
                const auto next = Core::Text::ClusterEnd(line, end);
                if (next > limit) break;
                end = next;
            }
            if (end == offset && end < line.size())
            {
                output[static_cast<std::size_t>(written++) * columns] = L'\ufffd';
                offset = Core::Text::ClusterEnd(line, offset);
                continue;
            }
            const auto count = end - offset;
            std::copy_n(line.data() + offset, count, output + static_cast<std::size_t>(written++) * columns);
            offset += count;
        } while (offset < line.size());
    }
    return written;
}

void CutText(const wchar_t* Text, wchar_t* Text1, wchar_t* Text2, size_t maxLength)
{
    auto   sourceText  = std::wstring(Text);
    auto   halfLength  = sourceText.length() / 2;
    size_t splitOffset = sourceText.find_last_of(L' ', halfLength);

    if (splitOffset == std::wstring::npos)
    {
        splitOffset = sourceText.find_first_of(L' ', halfLength);
    }

    if (splitOffset != std::wstring::npos)
    {
        wcsncpy_s(Text1, maxLength, sourceText.substr(0, splitOffset).c_str(), _TRUNCATE);
        wcsncpy_s(Text2, maxLength, sourceText.substr(splitOffset + 1).c_str(), _TRUNCATE);
    }
    else
    {
        // No spaces found, assign everything to Text1
        wcsncpy_s(Text1, maxLength, sourceText.c_str(), _TRUNCATE);
        Text2[0] = L'\0';  // Empty Text2
    }
}

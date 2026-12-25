// 把逻辑字符串折成旧 UI 行缓冲或按字形测量的现代段落。
// SeparateTextIntoLines 使用固定容量；每行预留结尾 NUL。
// WrapTextToWidth 接受像素度量回调，用 Unicode 簇边界决定换行。
// 单个超宽字也必须消耗输入，避免固定缓冲区无进展。
// 传统等宽槽位与新排版的实测像素不是同一种单位。
#include "TextLineWrap.h"
#include "Core/Text/UnicodeScalar.h"

#include <algorithm>
#include <cwchar>
#include <string>
#include <string_view>

namespace
{
// True for codepoints drawn at twice the width of a half-width glyph (CJK
// ideographs, kana, Hangul, full-width Latin/punctuation, ...). A naive
// `c > 255` test misclassifies Cyrillic/Greek/Hebrew/Arabic, which sit above
// U+00FF but render at single width.
bool IsFullWidthScalar(char32_t cp)
{
    return (cp >= 0x1100 && cp <= 0x115F)       // Hangul Jamo
           || (cp >= 0x2E80 && cp <= 0x9FFF)    // CJK radicals / ideographs / kana
           || (cp >= 0xA000 && cp <= 0xA4CF)    // Yi
           || (cp >= 0xAC00 && cp <= 0xD7A3)    // Hangul syllables
           || (cp >= 0xF900 && cp <= 0xFAFF)    // CJK compatibility ideographs
           || (cp >= 0xFE30 && cp <= 0xFE4F)    // CJK compatibility forms
           || (cp >= 0xFF00 && cp <= 0xFF60)    // full-width Latin / punctuation
           || (cp >= 0xFFE0 && cp <= 0xFFE6)    // full-width signs
           || (cp >= 0x20000 && cp <= 0x3FFFD); // CJK Extension B-I
}

bool IsPlainSpaceCluster(std::wstring_view text, std::size_t start, std::size_t end)
{
    return end == start + 1 && text[start] == L' ';
}

struct ClippedRowState
{
    std::size_t pos          = 0;
    std::size_t clusterEnd   = 0;
    std::size_t currentUnits = 0;
    std::size_t unitLimit    = 0;
    std::size_t lastSpacePos = std::wstring_view::npos;
    wchar_t*    lastSpaceDst = nullptr;
    wchar_t*    writeCursor  = nullptr;
};

void FinishClippedClusterRow(std::wstring_view text, ClippedRowState& row)
{
    const bool atPlainSpace = IsPlainSpaceCluster(text, row.pos, row.clusterEnd);
    if (row.lastSpacePos != std::wstring_view::npos && !atPlainSpace)
    {
        *row.lastSpaceDst = L'\0';
        row.pos           = row.lastSpacePos + 1;
        return;
    }

    // Even a cluster wider than the row must advance input to guarantee progress.
    if (row.currentUnits == 0)
    {
        const std::size_t clusterUnits = row.clusterEnd - row.pos;
        if (clusterUnits <= row.unitLimit)
        {
            std::copy_n(text.data() + row.pos, clusterUnits, row.writeCursor);
            row.writeCursor += clusterUnits;
        }
        else if (row.unitLimit > 0)
        {
            *row.writeCursor++ = L'\ufffd';
        }
        row.pos = row.clusterEnd;
    }
    *row.writeCursor = L'\0';
}

std::size_t SkipLeadingPlainSpaces(std::wstring_view text, std::size_t pos)
{
    while (pos < text.size() && text[pos] == L' ' && Core::Text::ClusterEnd(text, pos) == pos + 1)
    {
        ++pos;
    }
    return pos;
}

std::size_t ClusterSliceEnd(std::wstring_view text, std::size_t offset, std::size_t limit)
{
    std::size_t end = offset;
    while (end < limit)
    {
        const std::size_t next = Core::Text::ClusterEnd(text, end);
        if (next > limit)
            break;
        end = next;
    }
    return end;
}

// Drops the spaces a line ends with, so that they don't count against the
// width of a line which was broken at one of them.
void TrimTrailingSpaces(std::wstring& line)
{
    while (!line.empty() && line.back() == L' ')
    {
        line.pop_back();
    }
}

std::size_t PreviousClusterStart(std::wstring_view text, std::size_t pos)
{
    std::size_t previous = 0;
    for (std::size_t cursor = 0; cursor < pos;)
    {
        previous = cursor;
        cursor   = Core::Text::ClusterEnd(text, cursor);
    }
    return previous;
}

std::size_t FindPunctuationBreak(const std::wstring& line, std::size_t split, int maxWidth,
                                 const MeasureTextWidth& measureWidth)
{
    // Keep closing CJK punctuation with a preceding glyph. Likewise do
    // not leave an opening bracket at the end of an otherwise full row.
    constexpr std::wstring_view noStart = L"。，、；：？！）》】」』〉〕”’";
    constexpr std::wstring_view noEnd   = L"（《【「『〈〔“‘";
    while (split > 0 && split < line.size())
    {
        const std::size_t previous = PreviousClusterStart(line, split);
        if (previous == 0)
            break;
        const bool forbidden = noStart.find(line[split]) != noStart.npos || noEnd.find(line[previous]) != noEnd.npos;
        if (!forbidden || measureWidth(line.data() + previous, line.size() - previous) > maxWidth)
            break;
        split = previous;
    }
    return split;
}

struct WrapStreamOptions
{
    int     maxWidth           = 0;
    int     firstLineInset     = 0;
    bool    indentParagraphs   = false;
    wchar_t paragraphSeparator = L'\n';
};

template <typename EmitFn>
bool EmitOverflowedLine(std::wstring& line, std::size_t& breakAt, std::size_t clusterStart, int maxWidth,
                        const MeasureTextWidth& measureWidth, EmitFn& emitLine)
{
    if (breakAt != std::wstring::npos)
    {
        std::wstring rest = line.substr(breakAt);
        line.erase(breakAt);
        TrimTrailingSpaces(line);
        breakAt = std::wstring::npos;
        if (!line.empty() && !emitLine(line))
            return false;
        line = std::move(rest);
        return true;
    }

    if (clusterStart > 0)
    {
        // A single word wider than a full line must break at a cluster boundary.
        const std::size_t split = FindPunctuationBreak(line, clusterStart, maxWidth, measureWidth);
        const bool        keep  = emitLine(std::wstring_view(line.data(), split));
        line.erase(0, split);
        breakAt = std::wstring::npos;
        return keep;
    }

    breakAt = std::wstring::npos;
    return true;
}

template <typename LineSink>
void WrapParagraphStream(std::wstring_view text, const WrapStreamOptions& options,
                         const MeasureTextWidth& measureWidth, LineSink&& lineSink)
{
    if (text.empty() || options.maxWidth <= 0 || !measureWidth)
        return;

    bool hasEmittedLine = false;
    auto emitLine       = [&](std::wstring_view emittedLine) -> bool {
        hasEmittedLine = true;
        return lineSink(emittedLine);
    };

    if (options.firstLineInset >= options.maxWidth && !emitLine(std::wstring_view{}))
        return;

    std::wstring line;
    std::size_t  breakAt        = std::wstring::npos;
    bool         paragraphStart = true;

    for (std::size_t pos = 0; pos < text.size();)
    {
        const std::size_t start = pos;
        const wchar_t     lead  = text[start];
        if (lead == L'\n' || lead == options.paragraphSeparator)
        {
            ++pos;
            TrimTrailingSpaces(line);
            if (!emitLine(line))
                return;
            line.clear();
            breakAt        = std::wstring::npos;
            paragraphStart = true;
            continue;
        }
        pos = Core::Text::ClusterEnd(text, start);

        if (paragraphStart && options.indentParagraphs)
        {
            line.push_back(L' ');
            breakAt = line.size();
        }
        paragraphStart = false;

        const std::size_t clusterStart = line.size();
        line.append(text.data() + start, pos - start);
        if (lead == L' ' && pos == start + 1)
        {
            breakAt = line.size();
            continue;
        }

        const int availableWidth =
            hasEmittedLine ? options.maxWidth : options.maxWidth - std::max(0, options.firstLineInset);
        if (measureWidth(line.c_str(), line.size()) <= availableWidth)
            continue;

        if (!EmitOverflowedLine(line, breakAt, clusterStart, options.maxWidth, measureWidth, emitLine))
            return;
    }

    TrimTrailingSpaces(line);
    if (!line.empty())
        emitLine(line);
}

bool WriteLineToBuffer(std::wstring_view line, wchar_t* output, int rows, int columns, int& written)
{
    std::size_t offset = 0;
    do
    {
        if (written == rows)
            return false;
        const std::size_t limit = std::min(line.size(), offset + static_cast<std::size_t>(columns - 1));
        const std::size_t end   = ClusterSliceEnd(line, offset, limit);
        if (end == offset && end < line.size())
        {
            output[static_cast<std::size_t>(written++) * columns] = L'\ufffd';
            offset                                                = Core::Text::ClusterEnd(line, offset);
            continue;
        }
        const std::size_t count = end - offset;
        std::copy_n(line.data() + offset, count, output + static_cast<std::size_t>(written++) * columns);
        offset += count;
    } while (offset < line.size());
    return written < rows;
}

void CopyClusterBounded(wchar_t* destination, std::size_t maxLength, std::wstring_view source)
{
    if (destination == nullptr || maxLength == 0)
        return;

    const std::size_t unitLimit = maxLength - 1;
    const std::size_t copyUnits = ClusterSliceEnd(source, 0, std::min(source.size(), unitLimit));
    std::copy_n(source.data(), copyUnits, destination);
    destination[copyUnits] = L'\0';
}
}  // namespace

int SeparateTextIntoLines(const wchar_t* lpszText, wchar_t* lpszSeparated, int iMaxLine, int iLineSize)
{
    if (!lpszText || !lpszSeparated || iMaxLine <= 0 || iLineSize <= 0)
        return 0;

    const std::wstring_view text(lpszText);
    const int               visualLimit = iLineSize - 1;
    const std::size_t       unitLimit   = static_cast<std::size_t>(iLineSize - 1);
    int                     lineIndex   = 0;
    int                     widthCols   = 0;
    ClippedRowState         row{};
    row.unitLimit   = unitLimit;
    row.writeCursor = lpszSeparated;

    while (row.pos < text.size() && lineIndex < iMaxLine)
    {
        std::size_t    scalarPos    = row.pos;
        const char32_t leadScalar   = Core::Text::NextScalar(text, scalarPos);
        row.clusterEnd              = Core::Text::ClusterEnd(text, row.pos);
        const std::size_t unitCount = row.clusterEnd - row.pos;
        const int         charWidth = IsFullWidthScalar(leadScalar) ? 2 : 1;

        if (IsPlainSpaceCluster(text, row.pos, row.clusterEnd))
        {
            row.lastSpacePos = row.pos;
            row.lastSpaceDst = row.writeCursor;
        }

        if (widthCols + charWidth > visualLimit || row.currentUnits + unitCount > unitLimit)
        {
            FinishClippedClusterRow(text, row);
            ++lineIndex;
            if (lineIndex >= iMaxLine)
                break;

            row.writeCursor  = lpszSeparated + (static_cast<std::size_t>(lineIndex) * iLineSize);
            row.currentUnits = 0;
            row.lastSpacePos = std::wstring_view::npos;
            row.lastSpaceDst = nullptr;
            widthCols        = 0;
            row.pos          = SkipLeadingPlainSpaces(text, row.pos);
            continue;
        }

        std::copy_n(text.data() + row.pos, unitCount, row.writeCursor);
        row.writeCursor += unitCount;
        row.currentUnits += unitCount;
        row.pos = row.clusterEnd;
        widthCols += charWidth;
    }

    if (lineIndex < iMaxLine)
    {
        *row.writeCursor = L'\0';
        return lineIndex + 1;
    }
    return iMaxLine;
}

std::vector<std::wstring> WrapTextToWidth(const std::wstring& text, int maxWidth, const MeasureTextWidth& measureWidth)
{
    return WrapTextToWidth(text, maxWidth, measureWidth, 0);
}

std::vector<std::wstring> WrapTextToWidth(const std::wstring& text, int maxWidth, const MeasureTextWidth& measureWidth,
                                          int firstLineInset)
{
    std::vector<std::wstring> lines;
    const WrapStreamOptions   options{maxWidth, firstLineInset, false, L'\n'};
    WrapParagraphStream(text, options, measureWidth, [&lines](std::wstring_view wrappedLine) {
        lines.emplace_back(wrappedLine);
        return true;
    });
    return lines;
}

int WrapTextToBuffer(const wchar_t* text, wchar_t* output, int rows, int columns, int maxWidth,
                     const MeasureTextWidth& measureWidth, bool indentParagraphs, wchar_t paragraphSeparator,
                     int firstLineInset)
{
    if (text == nullptr || output == nullptr || rows <= 0 || columns <= 1 || maxWidth <= 0 || !measureWidth)
        return 0;

    std::fill_n(output, static_cast<std::size_t>(rows) * columns, L'\0');
    std::wstring_view inputView(text);
    std::wstring      strippedInput;
    if (paragraphSeparator != L'\r' && inputView.find(L'\r') != std::wstring_view::npos)
    {
        strippedInput.reserve(inputView.size());
        for (wchar_t ch : inputView)
        {
            if (ch != L'\r')
                strippedInput.push_back(ch);
        }
        inputView = strippedInput;
    }

    int                     written = 0;
    const WrapStreamOptions options{maxWidth, firstLineInset, indentParagraphs, paragraphSeparator};
    WrapParagraphStream(inputView, options, measureWidth, [&](std::wstring_view wrappedLine) {
        return WriteLineToBuffer(wrappedLine, output, rows, columns, written);
    });
    return written;
}

void CutText(const wchar_t* Text, wchar_t* Text1, wchar_t* Text2, size_t maxLength)
{
    if (maxLength == 0)
        return;

    if (Text == nullptr)
    {
        if (Text1 != nullptr)
            Text1[0] = L'\0';
        if (Text2 != nullptr)
            Text2[0] = L'\0';
        return;
    }

    const std::wstring_view sourceText(Text);
    const std::size_t       halfLength  = sourceText.size() / 2;
    std::size_t             splitOffset = sourceText.find_last_of(L' ', halfLength);
    if (splitOffset == std::wstring_view::npos)
        splitOffset = sourceText.find_first_of(L' ', halfLength);

    if (splitOffset != std::wstring_view::npos)
    {
        CopyClusterBounded(Text1, maxLength, sourceText.substr(0, splitOffset));
        CopyClusterBounded(Text2, maxLength, sourceText.substr(splitOffset + 1));
        return;
    }

    CopyClusterBounded(Text1, maxLength, sourceText);
    if (Text2 != nullptr)
        Text2[0] = L'\0';
}

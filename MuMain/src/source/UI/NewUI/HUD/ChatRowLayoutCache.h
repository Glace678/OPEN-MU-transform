// Purpose: Keep measured chat glyph widths and bounded, prewrapped display rows.
// Entry points: Prepare, Append, Rows, and the shared row/scroll geometry helpers.
// Collaborators: Chat windows supply font metrics and keep source messages for reflow.
// Invariant: A row's painted rectangle is also its hit area, with no work to remeasure.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "Core/Text/TextLineWrap.h"

namespace UI::Chat
{
struct ChatRowLayoutKey
{
    std::uint32_t fontGeneration{};
    float scaleX{};
    int availableWidth{};
    float scaleY{1.f};
    int regularHeight{};
    int boldHeight{};
    bool operator==(const ChatRowLayoutKey&) const = default;
};

struct ChatGlyphSlice
{
    int width{};
    std::vector<std::uint8_t> rgba;
};

struct ChatGlyphRun
{
    int height{};
    std::vector<ChatGlyphSlice> slices;
};

struct ChatRow
{
    std::wstring sender;
    std::wstring displayText;
    int style{};
    int width{};
    int inkPixels{};
    std::shared_ptr<const ChatGlyphRun> glyphs{};
};

struct ChatSource
{
    std::wstring sender;
    std::wstring text;
    int style{};
};

class ChatRowLayoutCache
{
public:
    static constexpr int MaxRows = 200;
    using RowList = std::deque<ChatRow>;
    using LayoutSource = std::function<std::vector<ChatRow>(const ChatSource&, ChatRowLayoutKey)>;

    static std::vector<ChatRow> Prepare(const std::wstring& sender, const std::wstring& message, int style,
                                       ChatRowLayoutKey key, const MeasureTextWidth& measure);
    int Append(const ChatSource& source, std::span<const ChatRow> prepared);
    bool RefreshLayout(ChatRowLayoutKey key, const LayoutSource& layout);
    void Clear();
    const ChatRowLayoutKey& LayoutKey() const { return m_key; }
    const RowList& Rows() const { return m_rows; }

private:
    static int StoreRows(RowList& destination, std::span<const ChatRow> rows);

    ChatRowLayoutKey m_key;
    std::deque<ChatSource> m_sources;
    RowList m_rows;
};

struct ChatRect
{
    int x{};
    int y{};
    int width{};
    int height{};

    bool Contains(int px, int py) const
    {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};

struct ChatViewport
{
    int left{};
    int bottom{};
    int height{};
    int edge{};
    int leading{};
    int pitch{};
    int topPadding{};
    int showing{};
    int lastRow{};

    int FirstRow() const;
    ChatRect RowRect(int index, int inkWidth) const;
};

struct ChatScrollRail
{
    int top{};
    int bottom{};
    int showing{};
    int rowCount{};

    int ThumbTop(int lastRow) const;
    int RowAtThumb(int thumbTop) const;
};
}

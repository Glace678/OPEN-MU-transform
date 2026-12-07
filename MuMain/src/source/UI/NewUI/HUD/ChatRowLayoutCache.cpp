// Purpose: Prepare wrapped chat rows and scroll positions outside drawing hot paths.
// Entry points: ChatRowLayoutCache::Prepare/Append and ChatViewport::RowRect.
// Collaborators: Shared text wrapper preserves existing line-break decisions.
// Invariant: Only changes to text or font/viewport metrics require measurements.
#include "UI/NewUI/HUD/ChatRowLayoutCache.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace UI::Chat
{
std::vector<ChatRow> ChatRowLayoutCache::Prepare(const std::wstring& sender, const std::wstring& message, int style,
                                               ChatRowLayoutKey key, const MeasureTextWidth& measure)
{
    const float scale = key.scaleX > 0.f ? key.scaleX : 1.f;
    const int availableWidth = std::max(1, key.availableWidth);
    const int wrapWidth = std::max(1, static_cast<int>(availableWidth * scale));
    const std::wstring prefix = sender.empty() ? L"" : sender + L" : ";
    const int inset = prefix.empty() ? 0 : measure(prefix.data(), prefix.size());
    auto lines = WrapTextToWidth(message, wrapWidth, measure, inset);
    if (lines.empty())
        lines.emplace_back();
    const auto availableRows = static_cast<int>(std::min<std::size_t>(lines.size(), MaxRows));
    const auto first = lines.size() - availableRows;

    std::vector<ChatRow> rows;
    rows.reserve(availableRows);
    for (std::size_t i = first; i < lines.size(); ++i)
    {
        auto display = i == 0 ? prefix + lines[i] : std::move(lines[i]);
        const int ink = display.empty() ? 0 : measure(display.data(), display.size());
        const int width = std::clamp(static_cast<int>(std::ceil(ink / scale)), 1, availableWidth);
        rows.push_back({i == 0 ? sender : L"", std::move(display), style, width, ink});
    }
    return rows;
}

int ChatRowLayoutCache::Append(const ChatSource& source, std::span<const ChatRow> prepared)
{
    m_sources.push_back(source);
    if (m_sources.size() > MaxRows)
        m_sources.pop_front();
    return StoreRows(m_rows, prepared);
}

bool ChatRowLayoutCache::RefreshLayout(ChatRowLayoutKey key, const LayoutSource& layout)
{
    if (m_key == key)
        return false;

    RowList updated;
    for (const auto& source : m_sources)
    {
        const auto rows = layout(source, key);
        StoreRows(updated, rows);
    }
    m_rows.swap(updated);
    m_key = key;
    return true;
}

void ChatRowLayoutCache::Clear()
{
    m_sources.clear();
    m_rows.clear();
}

int ChatRowLayoutCache::StoreRows(RowList& destination, std::span<const ChatRow> rows)
{
    int removed = 0;
    for (const auto& row : rows)
    {
        destination.push_back(row);
        if (destination.size() <= MaxRows)
            continue;
        destination.pop_front();
        ++removed;
    }
    return removed;
}

int ChatViewport::FirstRow() const
{
    return std::max(0, lastRow - showing + 1);
}

ChatRect ChatViewport::RowRect(int index, int inkWidth) const
{
    const int padding = lastRow < showing ? leading + pitch * (showing - lastRow - 1) : 0;
    const int top = bottom - height + topPadding + padding + leading;
    return {left + edge, top + (index - FirstRow()) * pitch, inkWidth, pitch - leading};
}

int ChatScrollRail::ThumbTop(int lastRow) const
{
    if (rowCount <= showing)
        return bottom;
    const float rate = std::clamp(static_cast<float>(lastRow + 1 - showing) / (rowCount - showing), 0.f, 1.f);
    return top + static_cast<int>((bottom - top) * rate);
}

int ChatScrollRail::RowAtThumb(int thumbTop) const
{
    if (rowCount <= showing || thumbTop >= bottom)
        return rowCount - 1;
    if (thumbTop <= top)
        return showing - 1;
    const float rate = static_cast<float>(thumbTop - top) / (bottom - top);
    return showing + static_cast<int>((rowCount - showing) * rate);
}
}

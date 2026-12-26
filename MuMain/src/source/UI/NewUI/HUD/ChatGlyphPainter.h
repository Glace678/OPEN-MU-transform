// Purpose: Draw a chat line without asking the legacy label renderer to remeasure.
// Entry points: BuildChatGlyphRun, ChatGlyphLruCache, and DrawCachedChatRow.
// Collaborators: Shared label font and the existing font texture transport.
// Invariant: Visible row bitmaps are bounded by the LRU and cleared when layout metrics change.
#pragma once

#include "Core/Text/OutlineText.h"
#include "UI/NewUI/HUD/ChatRowLayoutCache.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace UI::Chat
{
inline constexpr int ChatGlyphSliceWidth = 256;

inline ChatGlyphSlice MakeChatGlyphSlice(const std::vector<std::uint8_t>& coverage, int stride, int left,
                                         int width, int height)
{
    ChatGlyphSlice slice{width, std::vector<std::uint8_t>(std::size_t(width) * height * 4u, 255)};
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const auto src = std::size_t(y) * stride + (left + x) * 3u;
            const auto dst = (std::size_t(y) * width + x) * 4u + 3u;
            slice.rgba[dst] = coverage[src];
        }
    }
    return slice;
}

inline std::shared_ptr<const ChatGlyphRun> PackChatGlyphRun(const std::vector<std::uint8_t>& coverage,
                                                            int width, int height)
{
    if (width <= 0 || height <= 0)
        return {};
    const int stride = width * 3;
    if (coverage.size() < std::size_t(stride) * height)
        return {};

    auto run = std::make_shared<ChatGlyphRun>();
    run->height = height;
    for (int left = 0; left < width; left += ChatGlyphSliceWidth)
    {
        const int section = std::min(ChatGlyphSliceWidth, width - left);
        run->slices.push_back(MakeChatGlyphSlice(coverage, stride, left, section, height));
    }
    return run;
}

struct ChatGlyphCacheKey
{
    std::wstring text;
    int fontHeight{};
    bool bold{};
    int pixelBoxWidth{};
    int pixelBoxHeight{};
    bool operator==(const ChatGlyphCacheKey&) const = default;
};

class ChatGlyphLruCache
{
public:
    static constexpr std::size_t DefaultCapacity = 32;

    explicit ChatGlyphLruCache(std::size_t capacity = DefaultCapacity) : m_capacity(capacity) {}

    void Clear()
    {
        m_entries.clear();
        m_hasLayoutKey = false;
    }

    void InvalidateIfLayoutChanged(ChatRowLayoutKey layoutKey)
    {
        if (m_hasLayoutKey && m_layoutKey == layoutKey)
            return;
        m_entries.clear();
        m_layoutKey = layoutKey;
        m_hasLayoutKey = true;
    }

    template <class Builder>
    std::shared_ptr<const ChatGlyphRun> Acquire(ChatRowLayoutKey layoutKey, std::wstring_view text,
                                                Core::Text::LabelFont font, int inkWidth, int pixelBoxWidth,
                                                int pixelBoxHeight, Builder&& builder)
    {
        InvalidateIfLayoutChanged(layoutKey);
        if (text.empty() || text.front() == L'\n' || pixelBoxWidth <= 0 || pixelBoxHeight <= 0)
            return {};

        for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
        {
            if (Matches(it->key, text, font, pixelBoxWidth, pixelBoxHeight))
            {
                std::rotate(m_entries.begin(), it, std::next(it));
                return m_entries.front().run;
            }
        }

        auto run = builder(text, font, inkWidth, pixelBoxWidth, pixelBoxHeight);
        if (!run || m_capacity == 0)
            return run;

        if (m_entries.size() >= m_capacity)
            m_entries.pop_back();
        m_entries.insert(m_entries.begin(),
                         Entry{{std::wstring(text), font.height, font.bold, pixelBoxWidth, pixelBoxHeight}, run});
        return run;
    }

    std::shared_ptr<const ChatGlyphRun> Acquire(ChatRowLayoutKey layoutKey, std::wstring_view text,
                                                Core::Text::LabelFont font, int inkWidth, int pixelBoxWidth,
                                                int pixelBoxHeight);

    std::size_t Size() const { return m_entries.size(); }
    std::size_t Capacity() const { return m_capacity; }
    const ChatRowLayoutKey& LayoutKey() const { return m_layoutKey; }

private:
    struct Entry
    {
        ChatGlyphCacheKey key;
        std::shared_ptr<const ChatGlyphRun> run;
    };

    static bool Matches(const ChatGlyphCacheKey& key, std::wstring_view text, Core::Text::LabelFont font,
                        int pixelBoxWidth, int pixelBoxHeight)
    {
        return key.fontHeight == font.height && key.bold == font.bold &&
               key.pixelBoxWidth == pixelBoxWidth && key.pixelBoxHeight == pixelBoxHeight &&
               key.text == text;
    }

    std::size_t m_capacity{DefaultCapacity};
    bool m_hasLayoutKey{};
    ChatRowLayoutKey m_layoutKey{};
    std::vector<Entry> m_entries;
};

std::shared_ptr<const ChatGlyphRun> BuildChatGlyphRun(std::wstring_view text, Core::Text::LabelFont font,
                                                     int inkWidth, int pixelBoxWidth, int pixelBoxHeight);
void DrawCachedChatRow(ChatRect bounds, const std::shared_ptr<const ChatGlyphRun>& glyphs);
void DrawCachedChatRow(const ChatRow& row, ChatRect bounds);
}

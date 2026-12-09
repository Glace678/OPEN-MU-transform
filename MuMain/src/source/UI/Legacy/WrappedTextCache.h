// Purpose: bound the cost of reflowing unchanged legacy label text.
// Entry points: Wrap returns the original row count and writes the original buffer format.
// Collaborators: CutStr and the canonical TextLineWrap measurer.
// Invariant: entries own their keys; font packs and scale changes invalidate old layouts.
#pragma once

#include "Core/Text/TextLineWrap.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace UI::Text
{
struct WrapMetrics
{
    std::uintptr_t fontIdentity{};
    std::uint32_t packRevision{};
    std::uint32_t scaleBits{};
    int height{};
    bool bold{};

    bool operator==(const WrapMetrics&) const = default;
};

struct WrapShape
{
    int rows{};
    int columns{};
    int width{};
    int inset{};

    bool operator==(const WrapShape&) const = default;
};

class WrappedTextCache
{
    struct EpochKey
    {
        std::uint32_t packRevision{};
        std::uint32_t scaleBits{};
        bool operator==(const EpochKey&) const = default;
    };

    struct FontKey
    {
        std::uintptr_t fontIdentity{};
        int height{};
        bool bold{};
        bool operator==(const FontKey&) const = default;
    };

    struct Entry
    {
        std::wstring text;
        WrapShape shape;
        FontKey font;
        std::vector<wchar_t> buffer;
        int count;
    };

    struct LookupKey
    {
        std::wstring_view text;
        WrapShape shape;
        FontKey font;
        bool operator==(const LookupKey&) const = default;
    };

    struct LookupHash
    {
        std::size_t operator()(const LookupKey& k) const noexcept
        {
            std::uint64_t h = std::hash<std::wstring_view>{}(k.text);
            const auto mix = [&h](std::uint64_t v) {
                h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
            };
            mix(static_cast<std::uint64_t>(k.font.fontIdentity));
            mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(k.font.height)));
            mix(static_cast<std::uint64_t>(k.font.bold ? 1u : 0u));
            mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(k.shape.rows)));
            mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(k.shape.columns)));
            mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(k.shape.width)));
            mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(k.shape.inset)));
            return static_cast<std::size_t>(h ^ (h >> 32));
        }
    };

    using EntryList = std::list<Entry>;

public:
    static constexpr std::size_t MaxEntries = 384;
    static constexpr std::size_t MaxCodeUnits = 512 * 1024;

    int Wrap(const wchar_t* text, wchar_t* out, WrapShape shape, WrapMetrics metrics,
             const MeasureTextWidth& measure)
    {
        if (!text || !out || shape.rows <= 0 || shape.columns < 2 || shape.width <= 0 || shape.inset < 0 || !measure)
            return 0;

        Refresh(EpochKey{metrics.packRevision, metrics.scaleBits});
        const auto columns = static_cast<std::size_t>(shape.columns);
        const auto rows = static_cast<std::size_t>(shape.rows);
        if (columns > MaxCodeUnits / rows)
            return Uncached(text, out, shape, measure);

        const std::wstring_view key{text};
        const auto cells = rows * columns;
        if (key.size() >= MaxCodeUnits - cells)
            return Uncached(text, out, shape, measure);

        const FontKey font{metrics.fontIdentity, metrics.height, metrics.bold};
        const auto found = index_.find(LookupKey{key, shape, font});
        if (found != index_.end())
        {
            const auto hit = found->second;
            entries_.splice(entries_.begin(), entries_, hit);
            std::copy(hit->buffer.begin(), hit->buffer.end(), out);
            return hit->count;
        }

        const int count = Uncached(text, out, shape, measure);
        MakeRoom(key.size() + cells);
        entries_.emplace_front(Entry{std::wstring(key), shape, font, {out, out + cells}, count});
        const auto inserted = entries_.begin();
        index_.emplace(LookupKey{inserted->text, inserted->shape, inserted->font}, inserted);
        occupied_ += key.size() + cells;
        return count;
    }

    std::size_t Entries() const { return entries_.size(); }
    std::size_t Units() const { return occupied_; }

private:
    EntryList entries_;
    std::unordered_map<LookupKey, EntryList::iterator, LookupHash> index_;
    std::size_t occupied_{};
    EpochKey epoch_{};

    void Refresh(EpochKey epoch)
    {
        if (epoch == epoch_)
            return;
        index_.clear();
        entries_.clear();
        occupied_ = 0;
        epoch_ = epoch;
    }

    void MakeRoom(std::size_t units)
    {
        while (!entries_.empty() && (entries_.size() >= MaxEntries || occupied_ > MaxCodeUnits - units))
        {
            const auto& oldest = entries_.back();
            index_.erase(LookupKey{oldest.text, oldest.shape, oldest.font});
            occupied_ -= oldest.text.size() + oldest.buffer.size();
            entries_.pop_back();
        }
    }

    static int Uncached(const wchar_t* text, wchar_t* out, WrapShape shape, const MeasureTextWidth& measure)
    {
        return WrapTextToBuffer(text, out, shape.rows, shape.columns, shape.width, measure, false, L'\n', shape.inset);
    }
};
} // namespace UI::Text

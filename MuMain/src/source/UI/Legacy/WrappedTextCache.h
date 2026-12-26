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
#include <limits>
#include <list>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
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
        std::wstring packedLines;
        std::vector<std::uint16_t> lineLengths;
        int count{};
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
        if (rows > std::numeric_limits<std::size_t>::max() / columns)
            return Uncached(text, out, shape, measure);

        const std::wstring_view key{text};
        if (key.size() > MaxCodeUnits)
            return Uncached(text, out, shape, measure);

        const FontKey font{metrics.fontIdentity, metrics.height, metrics.bold};
        const auto found = index_.find(LookupKey{key, shape, font});
        if (found != index_.end())
        {
            const auto hit = found->second;
            entries_.splice(entries_.begin(), entries_, hit);
            UnpackLines(*hit, out, rows, columns);
            return hit->count;
        }

        const int count = Uncached(text, out, shape, measure);
        std::wstring packedLines;
        std::vector<std::uint16_t> lineLengths;
        if (!PackLines(out, rows, columns, count, packedLines, lineLengths))
            return count;

        if (packedLines.size() > MaxCodeUnits - key.size())
            return count;

        const std::size_t units = key.size() + packedLines.size();
        MakeRoom(units);
        entries_.emplace_front(Entry{std::wstring(key), shape, font, std::move(packedLines),
                                     std::move(lineLengths), count});
        const auto inserted = entries_.begin();
        index_.emplace(LookupKey{inserted->text, inserted->shape, inserted->font}, inserted);
        occupied_ += units;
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
            occupied_ -= oldest.text.size() + oldest.packedLines.size();
            entries_.pop_back();
        }
    }

    static bool PackLines(const wchar_t* out, std::size_t rows, std::size_t columns, int count,
                          std::wstring& packedLines, std::vector<std::uint16_t>& lineLengths)
    {
        const std::size_t rowCount = count > 0 ? std::min(static_cast<std::size_t>(count), rows) : 0;
        if (rowCount == 0)
            return true;

        const std::size_t maxRowLength = columns - 1;
        constexpr std::size_t maxStoredLength = std::numeric_limits<std::uint16_t>::max();
        lineLengths.reserve(rowCount);
        std::size_t totalLength = 0;
        for (std::size_t row = 0; row < rowCount; ++row)
        {
            const wchar_t* rowStart = out + row * columns;
            const wchar_t* rowEnd = std::find(rowStart, rowStart + maxRowLength, L'\0');
            const auto length = static_cast<std::size_t>(rowEnd - rowStart);
            if (length > maxStoredLength)
                return false;
            lineLengths.push_back(static_cast<std::uint16_t>(length));
            totalLength += length;
        }

        packedLines.reserve(totalLength);
        for (std::size_t row = 0; row < rowCount; ++row)
        {
            const std::size_t length = lineLengths[row];
            if (length > 0)
                packedLines.append(out + row * columns, length);
        }
        return true;
    }

    static void UnpackLines(const Entry& entry, wchar_t* out, std::size_t rows, std::size_t columns)
    {
        std::fill_n(out, rows * columns, L'\0');
        const std::size_t maxRowLength = columns - 1;
        std::size_t packedOffset = 0;
        const std::size_t lineCount = std::min(entry.lineLengths.size(), rows);
        for (std::size_t row = 0; row < lineCount; ++row)
        {
            const std::size_t length = std::min(static_cast<std::size_t>(entry.lineLengths[row]), maxRowLength);
            if (packedOffset + length > entry.packedLines.size())
                break;
            if (length > 0)
                std::copy_n(entry.packedLines.data() + packedOffset, length, out + row * columns);
            packedOffset += length;
        }
    }

    static int Uncached(const wchar_t* text, wchar_t* out, WrapShape shape, const MeasureTextWidth& measure)
    {
        return WrapTextToBuffer(text, out, shape.rows, shape.columns, shape.width, measure, false, L'\n', shape.inset);
    }
};
} // namespace UI::Text

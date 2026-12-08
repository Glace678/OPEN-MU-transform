// Purpose: bound the cost of reflowing unchanged legacy label text.
// Entry points: Wrap returns the original row count and writes the original buffer format.
// Collaborators: CutStr and the canonical TextLineWrap measurer.
// Invariant: entries own their keys; font packs and scale changes invalidate old layouts.
#pragma once

#include "Core/Text/TextLineWrap.h"
#include <algorithm>
#include <cstdint>
#include <list>
#include <string_view>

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
public:
    static constexpr std::size_t MaxEntries = 256;
    static constexpr std::size_t MaxCodeUnits = 128 * 1024;

    int Wrap(const wchar_t* text, wchar_t* out, WrapShape shape, WrapMetrics metrics,
             const MeasureTextWidth& measure)
    {
        if (!text || !out || shape.rows <= 0 || shape.columns < 2 || shape.width <= 0 || shape.inset < 0 || !measure)
            return 0;

        Refresh(metrics);
        const auto columns = static_cast<std::size_t>(shape.columns);
        const auto rows = static_cast<std::size_t>(shape.rows);
        if (columns > MaxCodeUnits / rows)
            return Uncached(text, out, shape, measure);

        const std::wstring_view key{text};
        const auto cells = rows * columns;
        if (key.size() >= MaxCodeUnits - cells)
            return Uncached(text, out, shape, measure);

        auto hit = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& entry) {
            return entry.shape == shape && entry.text == key;
        });
        if (hit != entries_.end())
        {
            entries_.splice(entries_.begin(), entries_, hit);
            std::copy(hit->buffer.begin(), hit->buffer.end(), out);
            return hit->count;
        }

        const int count = Uncached(text, out, shape, measure);
        MakeRoom(key.size() + cells);
        entries_.push_front({std::wstring(key), shape, {out, out + cells}, count});
        occupied_ += key.size() + cells;
        return count;
    }

    std::size_t Entries() const { return entries_.size(); }
    std::size_t Units() const { return occupied_; }

private:
    struct Entry
    {
        std::wstring text;
        WrapShape shape;
        std::vector<wchar_t> buffer;
        int count;
    };
    std::list<Entry> entries_;
    std::size_t occupied_{};
    WrapMetrics metrics_{};

    void Refresh(WrapMetrics metrics)
    {
        if (metrics == metrics_)
            return;
        entries_.clear();
        occupied_ = 0;
        metrics_ = metrics;
    }

    void MakeRoom(std::size_t units)
    {
        while (!entries_.empty() && (entries_.size() >= MaxEntries || occupied_ > MaxCodeUnits - units))
        {
            const auto& oldest = entries_.back();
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

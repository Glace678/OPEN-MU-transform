// Purpose: Index inventory records and the cells occupied by their footprints.
// Entry points: Reset, Find, CanPlace, Place, Erase, and RecoverSlot.
// Collaborators: Inventory controls own item lifetimes and authoritative refreshes.
// Invariant: A placed key has one record and every cell in its original rectangle.
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace UI::Inventory
{
struct GridRect
{
    int column{};
    int row{};
    int width{};
    int height{};
};

template <typename Item>
class InventoryGridModel
{
public:
    using Key = std::uint32_t;
    static constexpr Key Empty = 0;
    static constexpr Key Reserved = 1;

    struct Record
    {
        Item* item;
        GridRect rect;
    };

    bool Reset(int columns, int rows)
    {
        if (columns <= 0 || rows <= 0 || columns > (std::numeric_limits<int>::max)() / rows)
            return false;

        std::vector<Key> cells(static_cast<std::size_t>(columns) * rows, Empty);
        m_records.clear();
        m_cells.swap(cells);
        m_columns = columns;
        m_rows = rows;
        return true;
    }

    bool Ready() const { return !m_cells.empty(); }
    bool ContainsSlot(int slot) const
    {
        return slot >= 0 && static_cast<std::size_t>(slot) < m_cells.size();
    }

    Key KeyAt(int slot) const { return ContainsSlot(slot) ? m_cells[slot] : Empty; }

    const Record* Find(Key key) const
    {
        const auto found = m_records.find(key);
        return found == m_records.end() ? nullptr : &found->second;
    }

    const Record* FindAt(int slot) const
    {
        const auto* record = Find(KeyAt(slot));
        if (!record)
            return nullptr;
        const int column = slot % m_columns;
        const int row = slot / m_columns;
        const auto& rect = record->rect;
        if (column < rect.column || column >= rect.column + rect.width
            || row < rect.row || row >= rect.row + rect.height)
            return nullptr;
        return record;
    }

    bool CanPlace(GridRect rect, bool* repaired = nullptr)
    {
        if (!Fits(rect))
            return false;
        bool clear = true;
        ForEachCell(rect, [&](int slot) {
            if (repaired && RecoverSlot(slot))
                *repaired = true;
            if (KeyAt(slot) != Empty)
                clear = false;
        });
        return clear;
    }

    bool Place(Key key, Item* item, GridRect rect)
    {
        if (key <= Reserved || !item || Find(key) || !CanPlace(rect))
            return false;
        m_records.emplace(key, Record{item, rect});
        ForEachCell(rect, [&](int slot) { m_cells[slot] = key; });
        return true;
    }

    bool Erase(Key key, const Item* expected)
    {
        const auto found = m_records.find(key);
        if (found == m_records.end() || found->second.item != expected)
            return false;
        ForEachCell(found->second.rect, [&](int slot) {
            if (m_cells[slot] == key)
                m_cells[slot] = Empty;
        });
        m_records.erase(found);
        return true;
    }

    bool RecoverSlot(int slot)
    {
        const auto key = KeyAt(slot);
        if (key <= Reserved || FindAt(slot))
            return false;
        if (Find(key))
            m_cells[slot] = Empty;
        else
            std::replace(m_cells.begin(), m_cells.end(), key, Empty);
        return true;
    }

    void Clear()
    {
        m_records.clear();
        std::fill(m_cells.begin(), m_cells.end(), Empty);
    }

    int FreeCells() const { return static_cast<int>(std::count(m_cells.begin(), m_cells.end(), Empty)); }

private:
    bool Fits(GridRect rect) const
    {
        return rect.column >= 0 && rect.row >= 0 && rect.width > 0 && rect.height > 0
            && rect.column < m_columns && rect.row < m_rows
            && rect.width <= m_columns - rect.column && rect.height <= m_rows - rect.row;
    }

    template <typename Visit>
    void ForEachCell(GridRect rect, Visit visit) const
    {
        for (int y = 0; y < rect.height; ++y)
            for (int x = 0; x < rect.width; ++x)
                visit((rect.row + y) * m_columns + rect.column + x);
    }

    std::vector<Key> m_cells;
    std::unordered_map<Key, Record> m_records;
    int m_columns{};
    int m_rows{};
    friend struct InventoryGridTestAccess;
};

class RefreshDebounce
{
public:
    bool TryAcquire(std::uint32_t now)
    {
        constexpr std::uint32_t MinimumIntervalMs = 1000;
        if (m_requested && now - m_previous < MinimumIntervalMs)
            return false;
        m_previous = now;
        m_requested = true;
        return true;
    }

private:
    std::uint32_t m_previous{};
    bool m_requested{};
};
}

// Purpose: Check indexed inventory placement against an independent cell oracle.
// Entry points: Doctest sequences for placement, corruption, and debounce isolation.
// Collaborators: Uses the production InventoryGridModel without runtime textures.
// Invariant: Failed transitions cannot alter authoritative item records or cells.
#include <doctest.h>

#include "UI/NewUI/Inventory/InventoryGridModel.h"

#include <array>
#include <random>

namespace UI::Inventory
{
struct InventoryGridTestAccess
{
    static void Damage(InventoryGridModel<unsigned>& grid, int cell, std::uint32_t key)
    {
        grid.m_cells[cell] = key;
    }
};
}

namespace
{
constexpr int Cols = 8;
constexpr int Rows = 12;
constexpr int Cells = Cols * Rows;
constexpr int Keys = 128;
using Grid = UI::Inventory::InventoryGridModel<unsigned>;
using Rect = UI::Inventory::GridRect;
using Oracle = std::array<std::uint32_t, Cells>;

bool Free(const Oracle& oracle, Rect rect)
{
    if (rect.row < 0 || rect.column < 0 || rect.row + rect.height > Rows || rect.column + rect.width > Cols)
        return false;
    for (int y = rect.row; y < rect.row + rect.height; ++y)
        for (int x = rect.column; x < rect.column + rect.width; ++x)
            if (oracle[y * Cols + x] != 0)
                return false;
    return true;
}

void Fill(Oracle& oracle, Rect rect, std::uint32_t key)
{
    for (int y = rect.row; y < rect.row + rect.height; ++y)
        for (int x = rect.column; x < rect.column + rect.width; ++x)
            oracle[y * Cols + x] = key;
}

void CheckModel(const Grid& grid, const Oracle& oracle, const std::array<unsigned, Keys>& items)
{
    for (int slot = 0; slot < Cells; ++slot)
    {
        REQUIRE(grid.KeyAt(slot) == oracle[slot]);
        const auto* found = grid.FindAt(slot);
        if (oracle[slot] == 0)
            CHECK(found == nullptr);
        else
        {
            REQUIRE(found != nullptr);
            CHECK(found->item == &items[oracle[slot] - 2]);
        }
    }
    CHECK(grid.FreeCells() == std::count(oracle.begin(), oracle.end(), 0U));
}
}

TEST_CASE("random item-grid transactions agree with an independent 2D model")
{
    Grid grid;
    REQUIRE(grid.Reset(Cols, Rows));
    Oracle oracle{};
    std::array<unsigned, Keys> items{};
    std::array<bool, Keys> present{};
    std::mt19937 rng(0x591a7cb4);
    for (int iteration = 0; iteration < 15000; ++iteration)
    {
        const std::uint32_t id = rng() % Keys;
        const auto key = id + 2;
        const Rect candidate{static_cast<int>(rng() % (Cols + 3)) - 1, static_cast<int>(rng() % (Rows + 3)) - 1,
                             static_cast<int>(rng() % 2) + 1, static_cast<int>(rng() % 4) + 1};
        CHECK(grid.CanPlace(candidate) == Free(oracle, candidate));
        if (rng() % 3 == 0)
        {
            REQUIRE(grid.Erase(key, &items[id]) == present[id]);
            std::replace(oracle.begin(), oracle.end(), key, 0U);
            present[id] = false;
        }
        else
        {
            const bool valid = !present[id] && Free(oracle, candidate);
            REQUIRE(grid.Place(key, &items[id], candidate) == valid);
            if (valid)
            {
                Fill(oracle, candidate, key);
                present[id] = true;
            }
        }
        REQUIRE((grid.Find(key) != nullptr) == present[id]);
        CheckModel(grid, oracle, items);
    }
}

TEST_CASE("stale cell keys are cleared without touching a valid footprint")
{
    Grid grid;
    REQUIRE(grid.Reset(Cols, Rows));
    unsigned item = 0;
    REQUIRE(grid.Place(2, &item, {0, 0, 2, 2}));
    UI::Inventory::InventoryGridTestAccess::Damage(grid, 4, 17);
    UI::Inventory::InventoryGridTestAccess::Damage(grid, 5, 17);
    UI::Inventory::InventoryGridTestAccess::Damage(grid, 6, 2);
    CHECK_FALSE(grid.FindAt(4));
    CHECK_FALSE(grid.FindAt(6));
    bool repaired = false;
    CHECK(grid.CanPlace({4, 0, 3, 1}, &repaired));
    CHECK(repaired);
    CHECK(grid.KeyAt(5) == 0);
    CHECK(grid.KeyAt(6) == 0);
    REQUIRE(grid.FindAt(1));
    CHECK(grid.FindAt(1)->item == &item);
    CHECK_FALSE(grid.RecoverSlot(-1));
    CHECK_FALSE(grid.RecoverSlot(Cols * Rows));
}

TEST_CASE("refresh throttling is per-control and uses a wrapping monotonic clock")
{
    UI::Inventory::RefreshDebounce first, second;
    REQUIRE(first.TryAcquire(0xfffffff0));
    REQUIRE(second.TryAcquire(0xfffffff0));
    CHECK_FALSE(first.TryAcquire(0x60));
    CHECK(second.TryAcquire(1000));
    CHECK(first.TryAcquire(1000));
    CHECK_FALSE(first.TryAcquire(1000));
}

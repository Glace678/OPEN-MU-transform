// Exercise the client pathfinder on a small rectangular terrain with ordinary walk flags.
// The assertions check returned routes, not a separate implementation of endpoint selection.
#include "stdafx.h"
#include "Engine/Pathing/ZzzPath.h"

#include <array>
#include <doctest.h>
#include <initializer_list>
#include <limits>
#include <vector>

namespace
{
constexpr int kGridWidth = 10;
constexpr int kGridHeight = 8;
constexpr float kAdjacentGoalRange = 1.0f;
constexpr float kDiagonalGoalRange = 2.5f;
constexpr float kExactGoalRange = 0.0f;

struct Tile
{
    int x;
    int y;
};

struct GridPath
{
    explicit GridPath(std::initializer_list<Tile> walkableTiles)
    {
        terrain.fill(TW_NOMOVE);
        for (const auto& tile : walkableTiles)
            terrain[tile.y * kGridWidth + tile.x] = 0;
        path.SetMapDimensions(kGridWidth, kGridHeight, terrain.data());
    }

    bool Find(Tile start, Tile goal, float range, bool clearGoal = false)
    {
        return path.FindPath(start.x, start.y, goal.x, goal.y, true, TW_CHARACTER, clearGoal, range);
    }

    void SetTileFlag(Tile tile, WORD flag)
    {
        terrain[tile.y * kGridWidth + tile.x] = flag;
    }

    WORD TileFlag(Tile tile) const
    {
        return terrain[tile.y * kGridWidth + tile.x];
    }

    void CheckRoute(std::initializer_list<Tile> expected)
    {
        REQUIRE(path.GetPath() == static_cast<int>(expected.size()));
        const BYTE* pathX = path.GetPathX();
        const BYTE* pathY = path.GetPathY();
        int index = 0;
        for (const auto& tile : expected)
        {
            CHECK(pathX[index] == tile.x);
            CHECK(pathY[index] == tile.y);
            ++index;
        }
    }

private:
    std::array<WORD, kGridWidth * kGridHeight> terrain{};
    PATH path;
};

void CheckEdgeRoute(Tile start, Tile middle, Tile end, Tile goal)
{
    GridPath grid{start, middle, end, goal};
    REQUIRE(grid.Find(start, goal, kAdjacentGoalRange));
    grid.CheckRoute({start, middle, end});
}
}

TEST_CASE("path boundary: left edge does not accept a goal in the previous row")
{
    constexpr Tile start{kGridWidth - 2, 2};
    GridPath grid{start, {kGridWidth - 1, 2}};
    CHECK_FALSE(grid.Find(start, {0, 3}, kAdjacentGoalRange));
}

TEST_CASE("path boundary: right edge does not accept a goal in the next row")
{
    constexpr Tile start{1, 4};
    GridPath grid{start, {0, 4}};
    CHECK_FALSE(grid.Find(start, {kGridWidth - 1, 3}, kAdjacentGoalRange));
}

TEST_CASE("path boundary: left diagonal fringe does not wrap to another row")
{
    constexpr Tile start{kGridWidth - 2, 4};
    GridPath grid{start, {kGridWidth - 1, 4}};
    CHECK_FALSE(grid.Find(start, {1, 4}, kDiagonalGoalRange));
}

TEST_CASE("path boundary: right diagonal fringe does not wrap to another row")
{
    constexpr Tile start{1, 3};
    GridPath grid{start, {0, 3}};
    CHECK_FALSE(grid.Find(start, {kGridWidth - 2, 3}, kDiagonalGoalRange));
}

TEST_CASE("path boundary: the valid approaches to all four edges stay reachable")
{
    SUBCASE("left")
    {
        CheckEdgeRoute({3, 3}, {2, 3}, {1, 3}, {0, 3});
    }
    SUBCASE("right")
    {
        CheckEdgeRoute({kGridWidth - 4, 3}, {kGridWidth - 3, 3}, {kGridWidth - 2, 3}, {kGridWidth - 1, 3});
    }
    SUBCASE("top")
    {
        CheckEdgeRoute({4, 3}, {4, 2}, {4, 1}, {4, 0});
    }
    SUBCASE("bottom")
    {
        CheckEdgeRoute({4, kGridHeight - 4}, {4, kGridHeight - 3}, {4, kGridHeight - 2}, {4, kGridHeight - 1});
    }
}

TEST_CASE("path boundary: the interior path keeps its range and exact endpoints")
{
    constexpr Tile start{2, 4}, first{3, 4}, second{4, 4}, lastApproach{5, 4}, goal{6, 4};
    GridPath grid{start, first, second, lastApproach, goal};

    REQUIRE(grid.Find(start, goal, kAdjacentGoalRange));
    grid.CheckRoute({start, first, second, lastApproach});

    REQUIRE(grid.Find(start, goal, kExactGoalRange));
    grid.CheckRoute({start, first, second, lastApproach, goal});
}

TEST_CASE("path boundary: the in-bounds diagonal fringe stays reachable")
{
    constexpr Tile start{2, 2}, end{3, 2}, goal{5, 3};
    GridPath grid{start, end};
    REQUIRE(grid.Find(start, goal, kDiagonalGoalRange));
    grid.CheckRoute({start, end});
}

TEST_CASE("path boundary: off-grid exact goals fail without wrapping or mutating terrain")
{
    constexpr Tile start{kGridWidth - 2, 2};
    constexpr Tile wrappedTile{kGridWidth - 1, 2};
    GridPath grid{start, wrappedTile};

    CHECK_FALSE(grid.Find(start, {-1, 3}, kExactGoalRange));
    CHECK_FALSE(grid.Find({1, 3}, {kGridWidth, 2}, kExactGoalRange));

    grid.SetTileFlag(wrappedTile, TW_NOMOVE);
    CHECK_FALSE(grid.Find(start, {-1, 3}, kExactGoalRange, true));
    CHECK(grid.TileFlag(wrappedTile) == TW_NOMOVE);

    constexpr Tile validGoal{3, 3};
    grid.SetTileFlag(validGoal, TW_NOMOVE);
    CHECK_FALSE(grid.Find({-1, 3}, validGoal, kExactGoalRange, true));
    CHECK(grid.TileFlag(validGoal) == TW_NOMOVE);
}

TEST_CASE("path boundary: negative distance clamps to exact goal")
{
    constexpr Tile start{2, 4}, middle{3, 4}, goal{4, 4};
    GridPath grid{start, middle, goal};

    REQUIRE(grid.Find(start, goal, -2.0f));
    grid.CheckRoute({start, middle, goal});

    grid.SetTileFlag(goal, TW_NOMOVE);
    CHECK_FALSE(grid.Find(start, goal, -2.0f));
}

TEST_CASE("path boundary: non-blocking wall flags are stripped consistently for exact and ranged goals")
{
    constexpr Tile start{2, 4}, approach{3, 4}, goal{4, 4};
    const std::array<WORD, 3> walkableFlags = {TW_HEIGHT, TW_CAMERA_UP, TW_ACTION};

    for (const WORD flag : walkableFlags)
    {
        GridPath grid{start, approach, goal};
        grid.SetTileFlag(goal, flag);

        REQUIRE(grid.Find(start, goal, kExactGoalRange));
        grid.CheckRoute({start, approach, goal});

        grid.SetTileFlag(approach, flag);
        REQUIRE(grid.Find(start, goal, kAdjacentGoalRange));
        grid.CheckRoute({start, approach});
    }

    GridPath blockedGrid{start, approach, goal};
    blockedGrid.SetTileFlag(goal, TW_ACTION | TW_NOMOVE);
    CHECK_FALSE(blockedGrid.Find(start, goal, kExactGoalRange));

    blockedGrid.SetTileFlag(approach, TW_ACTION | TW_NOMOVE);
    CHECK_FALSE(blockedGrid.Find(start, goal, kAdjacentGoalRange));
}

TEST_CASE("path boundary: invalid SetMapDimensions arguments leave pathfinder safe")
{
    std::array<WORD, kGridWidth * kGridHeight> terrain{};
    PATH path;

    path.SetMapDimensions(kGridWidth, kGridHeight, terrain.data());
    REQUIRE(path.FindPath(2, 2, 4, 2, true, TW_CHARACTER, false, kExactGoalRange));

    path.SetMapDimensions(kGridWidth, kGridHeight, nullptr);
    CHECK_FALSE(path.FindPath(2, 2, 4, 2, true, TW_CHARACTER, false, kExactGoalRange));

    path.SetMapDimensions(0, kGridHeight, terrain.data());
    CHECK_FALSE(path.FindPath(2, 2, 4, 2, true, TW_CHARACTER, false, kExactGoalRange));

    path.SetMapDimensions(kGridWidth, -4, terrain.data());
    CHECK_FALSE(path.FindPath(2, 2, 4, 2, true, TW_CHARACTER, false, kExactGoalRange));

    constexpr int overflowDim = std::numeric_limits<int>::max() / 2 + 1;
    path.SetMapDimensions(overflowDim, 3, terrain.data());
    CHECK_FALSE(path.FindPath(2, 2, 4, 2, true, TW_CHARACTER, false, kExactGoalRange));
}

TEST_CASE("path boundary: MovePoint leaves position unchanged for UNDEFINED direction")
{
    constexpr POINT origin{12, 34};
    const POINT moved = MovePoint(EPathDirection::UNDEFINED, origin);
    CHECK(moved.x == origin.x);
    CHECK(moved.y == origin.y);
}

TEST_CASE("path boundary: equal-cost routes stay deterministic across repeated searches")
{
    // Open 5x5 interior with symmetric equal-cost routes from (2, 2) to (6, 6).
    std::array<WORD, kGridWidth * kGridHeight> terrain{};
    terrain.fill(TW_NOMOVE);
    for (int y = 2; y <= 6; ++y)
    {
        for (int x = 2; x <= 6; ++x)
            terrain[y * kGridWidth + x] = 0;
    }
    terrain[4 * kGridWidth + 4] = TW_NOMOVE;

    PATH path;
    path.SetMapDimensions(kGridWidth, kGridHeight, terrain.data());

    REQUIRE(path.FindPath(2, 2, 6, 6, true, TW_CHARACTER, false, kExactGoalRange));
    const int expectedCount = path.GetPath();
    std::vector<Tile> baseline;
    for (int index = 0; index < expectedCount; ++index)
        baseline.push_back(Tile{path.GetPathX()[index], path.GetPathY()[index]});

    // Interleave a failing search to verify Init() clears open-set state cleanly.
    CHECK_FALSE(path.FindPath(2, 2, 4, 4, true, TW_CHARACTER, false, kExactGoalRange));

    for (int repeat = 0; repeat < 5; ++repeat)
    {
        REQUIRE(path.FindPath(2, 2, 6, 6, true, TW_CHARACTER, false, kExactGoalRange));
        REQUIRE(path.GetPath() == expectedCount);
        for (int index = 0; index < expectedCount; ++index)
        {
            CHECK(path.GetPathX()[index] == baseline[index].x);
            CHECK(path.GetPathY()[index] == baseline[index].y);
        }
    }
}

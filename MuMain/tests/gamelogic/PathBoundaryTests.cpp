// Exercise the client pathfinder on a small rectangular terrain with ordinary walk flags.
// The assertions check returned routes, not a separate implementation of endpoint selection.
#include "stdafx.h"
#include "Engine/Pathing/ZzzPath.h"

#include <array>
#include <doctest.h>
#include <initializer_list>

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

    bool Find(Tile start, Tile goal, float range)
    {
        return path.FindPath(start.x, start.y, goal.x, goal.y, true, TW_CHARACTER, false, range);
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

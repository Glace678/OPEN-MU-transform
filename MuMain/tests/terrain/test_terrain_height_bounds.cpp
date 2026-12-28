// Purpose: verify RequestTerrainHeight bounds guards, NaN rejection, TW_HEIGHT handling, and edge clamping.
// Entry points: doctest cases linked into test_map_native_contract.
// Collaborators: TerrainHeightGrid (RequestTerrainHeight), ZzzLodTerrain globals, and SceneFlag.
// Invariant: each test restores global terrain height, wall, special height, and scene state on exit.
#include "stdafx.h"
#include "doctest.h"

#include "Render/Terrain/TerrainPipelineParts.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace
{
constexpr int TerrainCellCount = TERRAIN_SIZE * TERRAIN_SIZE;
constexpr int LastIndex = TERRAIN_SIZE - 1;

struct TerrainHeightFixture
{
    const EGameScene previousScene = SceneFlag;
    const float previousSpecialHeight = g_fSpecialHeight;
    const std::vector<float> previousHeights{BackTerrainHeight, BackTerrainHeight + TerrainCellCount};
    const std::vector<WORD> previousWall{TerrainWall, TerrainWall + TerrainCellCount};

    TerrainHeightFixture()
    {
        SceneFlag = MAIN_SCENE;
        g_fSpecialHeight = 1200.0f;
        std::fill(BackTerrainHeight, BackTerrainHeight + TerrainCellCount, 0.0f);
        std::fill(TerrainWall, TerrainWall + TerrainCellCount, static_cast<WORD>(0));
    }

    ~TerrainHeightFixture()
    {
        SceneFlag = previousScene;
        g_fSpecialHeight = previousSpecialHeight;
        std::copy(previousHeights.begin(), previousHeights.end(), BackTerrainHeight);
        std::copy(previousWall.begin(), previousWall.end(), TerrainWall);
    }
};
}

TEST_CASE("RequestTerrainHeight returns zero for early-out scenes")
{
    TerrainHeightFixture fixture;
    BackTerrainHeight[TERRAIN_INDEX(10, 10)] = 42.0f;
    TerrainWall[TERRAIN_INDEX(10, 10)] = TW_HEIGHT;

    const float worldCoord = 10.0f * TERRAIN_SCALE;

    SceneFlag = SERVER_LIST_SCENE;
    CHECK(RequestTerrainHeight(worldCoord, worldCoord) == 0.0f);

    SceneFlag = WEBZEN_SCENE;
    CHECK(RequestTerrainHeight(worldCoord, worldCoord) == 0.0f);

    SceneFlag = LOADING_SCENE;
    CHECK(RequestTerrainHeight(worldCoord, worldCoord) == 0.0f);
}

TEST_CASE("RequestTerrainHeight rejects NaN, infinity, negative, and out-of-range coordinates per axis")
{
    TerrainHeightFixture fixture;
    std::fill(BackTerrainHeight, BackTerrainHeight + TerrainCellCount, 75.0f);

    // Mark aliased rows with TW_HEIGHT so any row-wrapping read would return g_fSpecialHeight instead of 0.0f.
    TerrainWall[TERRAIN_INDEX(0, 1)] = TW_HEIGHT;
    TerrainWall[TERRAIN_INDEX(10, 3)] = TW_HEIGHT;

    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float posInf = std::numeric_limits<float>::infinity();
    const float negInf = -std::numeric_limits<float>::infinity();
    const float validCoord = 10.0f * TERRAIN_SCALE;
    const float upperBound = static_cast<float>(TERRAIN_SIZE) * TERRAIN_SCALE;

    CHECK(RequestTerrainHeight(nanVal, validCoord) == 0.0f);
    CHECK(RequestTerrainHeight(validCoord, nanVal) == 0.0f);
    CHECK(RequestTerrainHeight(nanVal, nanVal) == 0.0f);

    CHECK(RequestTerrainHeight(posInf, validCoord) == 0.0f);
    CHECK(RequestTerrainHeight(validCoord, posInf) == 0.0f);
    CHECK(RequestTerrainHeight(negInf, validCoord) == 0.0f);
    CHECK(RequestTerrainHeight(validCoord, negInf) == 0.0f);

    CHECK(RequestTerrainHeight(-0.01f, validCoord) == 0.0f);
    CHECK(RequestTerrainHeight(validCoord, -0.01f) == 0.0f);
    CHECK(RequestTerrainHeight(-TERRAIN_SCALE, -TERRAIN_SCALE) == 0.0f);

    // Large xf with small yf must not alias into the next TerrainWall row.
    CHECK(RequestTerrainHeight(upperBound, 0.0f) == 0.0f);
    CHECK(RequestTerrainHeight(upperBound + 10.0f * TERRAIN_SCALE, 2.0f * TERRAIN_SCALE) == 0.0f);
    CHECK(RequestTerrainHeight(0.0f, upperBound) == 0.0f);
    CHECK(RequestTerrainHeight(upperBound, upperBound) == 0.0f);
}

TEST_CASE("RequestTerrainHeight preserves TW_HEIGHT special height on interior and border tiles")
{
    TerrainHeightFixture fixture;
    g_fSpecialHeight = 987.5f;

    TerrainWall[TERRAIN_INDEX(12, 34)] = TW_HEIGHT;
    TerrainWall[TERRAIN_INDEX(LastIndex, 20)] = TW_HEIGHT;
    TerrainWall[TERRAIN_INDEX(20, LastIndex)] = TW_HEIGHT;
    TerrainWall[TERRAIN_INDEX(LastIndex, LastIndex)] = TW_HEIGHT;

    CHECK(RequestTerrainHeight(12.25f * TERRAIN_SCALE, 34.75f * TERRAIN_SCALE) == 987.5f);
    CHECK(RequestTerrainHeight(255.5f * TERRAIN_SCALE, 20.5f * TERRAIN_SCALE) == 987.5f);
    CHECK(RequestTerrainHeight(20.5f * TERRAIN_SCALE, 255.5f * TERRAIN_SCALE) == 987.5f);
    CHECK(RequestTerrainHeight(255.9f * TERRAIN_SCALE, 255.9f * TERRAIN_SCALE) == 987.5f);
}

TEST_CASE("RequestTerrainHeight bilinearly interpolates interior tiles and clamps border samples")
{
    TerrainHeightFixture fixture;

    // Interior cell (10, 20): corners (10,20)=10, (10,21)=30, (11,20)=50, (11,21)=70.
    BackTerrainHeight[TERRAIN_INDEX(10, 20)] = 10.0f;
    BackTerrainHeight[TERRAIN_INDEX(10, 21)] = 30.0f;
    BackTerrainHeight[TERRAIN_INDEX(11, 20)] = 50.0f;
    BackTerrainHeight[TERRAIN_INDEX(11, 21)] = 70.0f;
    // xd = 0.25, yd = 0.5 -> left = 20, right = 60, result = 30.
    CHECK(RequestTerrainHeight(10.25f * TERRAIN_SCALE, 20.5f * TERRAIN_SCALE) == doctest::Approx(30.0f));

    // Distinct sentinel values on row 0 and column 0 to catch any accidental wrap to index 0.
    BackTerrainHeight[TERRAIN_INDEX(0, 10)] = -500.0f;
    BackTerrainHeight[TERRAIN_INDEX(0, 11)] = -500.0f;
    BackTerrainHeight[TERRAIN_INDEX(10, 0)] = -500.0f;
    BackTerrainHeight[TERRAIN_INDEX(11, 0)] = -500.0f;
    BackTerrainHeight[TERRAIN_INDEX(0, 0)] = -500.0f;
    BackTerrainHeight[TERRAIN_INDEX(0, LastIndex)] = -500.0f;
    BackTerrainHeight[TERRAIN_INDEX(LastIndex, 0)] = -500.0f;

    // East border (xi = 255): clamps X to 255 and still interpolates along Y.
    BackTerrainHeight[TERRAIN_INDEX(LastIndex, 10)] = 100.0f;
    BackTerrainHeight[TERRAIN_INDEX(LastIndex, 11)] = 200.0f;
    CHECK(RequestTerrainHeight(255.75f * TERRAIN_SCALE, 10.25f * TERRAIN_SCALE) == doctest::Approx(125.0f));

    // South border (yi = 255): clamps Y to 255 and still interpolates along X.
    BackTerrainHeight[TERRAIN_INDEX(10, LastIndex)] = 40.0f;
    BackTerrainHeight[TERRAIN_INDEX(11, LastIndex)] = 80.0f;
    CHECK(RequestTerrainHeight(10.25f * TERRAIN_SCALE, 255.75f * TERRAIN_SCALE) == doctest::Approx(50.0f));

    // South-east corner (xi = 255, yi = 255): clamps both axes to 255.
    BackTerrainHeight[TERRAIN_INDEX(LastIndex, LastIndex)] = 333.0f;
    CHECK(RequestTerrainHeight(255.5f * TERRAIN_SCALE, 255.5f * TERRAIN_SCALE) == doctest::Approx(333.0f));

    // Highest representable float strictly below TERRAIN_SIZE * TERRAIN_SCALE.
    const float maxValidWorld = std::nextafter(static_cast<float>(TERRAIN_SIZE) * TERRAIN_SCALE, 0.0f);
    CHECK(RequestTerrainHeight(maxValidWorld, maxValidWorld) == doctest::Approx(333.0f));
}

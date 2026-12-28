// Production normal rebuilding and texture preparation on synthetic terrain, without game assets or a GL context.
#include "stdafx.h"
#include "doctest.h"

#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Terrain/TerrainPipelineParts.h"
#include "Render/Terrain/TerrainTileUv.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>

namespace
{
constexpr int GridCells = TERRAIN_SIZE * TERRAIN_SIZE;

std::vector<std::byte> CaptureNormals()
{
    std::vector<std::byte> values(sizeof(TerrainNormal));
    std::memcpy(values.data(), TerrainNormal, values.size());
    return values;
}

bool NormalsMatch(const std::vector<std::byte>& expected)
{
    return expected.size() == sizeof(TerrainNormal) &&
           std::memcmp(expected.data(), TerrainNormal, expected.size()) == 0;
}

struct TerrainGridFixture
{
    const std::vector<float> heights{BackTerrainHeight, BackTerrainHeight + GridCells};
    const std::vector<std::byte> normals = CaptureNormals();

    ~TerrainGridFixture()
    {
        std::copy(heights.begin(), heights.end(), BackTerrainHeight);
        std::memcpy(TerrainNormal, normals.data(), normals.size());
    }
};

void SetHeightPlane(float xSlope, float ySlope)
{
    for (int y = 0; y < TERRAIN_SIZE; ++y)
        for (int x = 0; x < TERRAIN_SIZE; ++x)
            BackTerrainHeight[TERRAIN_INDEX(x, y)] = (x * xSlope + y * ySlope) * TERRAIN_SCALE;
}

void CheckPartialRebuild(int centerX, int centerY, int editedX, int editedY)
{
    TerrainGridFixture restore;
    SetHeightPlane(0.f, 0.f);
    CreateTerrainNormal();
    const auto before = CaptureNormals();
    BackTerrainHeight[TERRAIN_INDEX(editedX, editedY)] = 35.f;

    CreateTerrainNormal_Part(centerX, centerY);
    CHECK_FALSE(NormalsMatch(before));
    const auto partial = CaptureNormals();
    CreateTerrainNormal_Part(centerX, centerY);
    CHECK(NormalsMatch(partial));
    CreateTerrainNormal();
    CHECK(NormalsMatch(partial));
}
}

TEST_CASE("Rebuilding terrain normals replaces prior maps without changing the unit-face sum")
{
    TerrainGridFixture restore;
    const int sample = TERRAIN_INDEX(TERRAIN_SIZE / 2, TERRAIN_SIZE / 2);
    SetHeightPlane(0.f, 0.f);
    CreateTerrainNormal();
    CHECK(TerrainNormal[sample][0] == 0.f);
    CHECK(TerrainNormal[sample][1] == 0.f);
    CHECK(TerrainNormal[sample][2] == 2.f);
    const auto flat = CaptureNormals();
    CreateTerrainNormal();
    CHECK(NormalsMatch(flat));

    SetHeightPlane(1.f, 0.f);
    CreateTerrainNormal();
    CHECK(TerrainNormal[sample][0] == doctest::Approx(-std::sqrt(2.f)));
    CHECK(TerrainNormal[sample][1] == 0.f);
    CHECK(TerrainNormal[sample][2] == doctest::Approx(std::sqrt(2.f)));
    const auto hillside = CaptureNormals();
    CreateTerrainNormal();
    CHECK(NormalsMatch(hillside));

    SetHeightPlane(0.f, 0.f);
    CreateTerrainNormal();
    CHECK(NormalsMatch(flat));
}

TEST_CASE("Local terrain normal rebuild matches the full grid at interior and clamped edges")
{
    SUBCASE("interior") { CheckPartialRebuild(60, 90, 61, 89); }
    SUBCASE("first patch") { CheckPartialRebuild(0, 0, 1, 1); }
    constexpr int Last = TERRAIN_SIZE - 1;
    SUBCASE("last patch") { CheckPartialRebuild(Last, Last, Last, Last); }
}

TEST_CASE("Terrain UV has no sampling scale for an absent or invalid logical bitmap extent")
{
    using namespace Render::Terrain;
    constexpr auto standard = TileUvDensity::Standard;
    const auto normal = MeasureTileUv(1, 128.f, 256.f, standard);
    REQUIRE(normal);
    CHECK(normal->u == 0.5f);
    CHECK(normal->v == 0.25f);
    const auto compact = MeasureTileUv(1, 128.f, 256.f, TileUvDensity::CompactWater);
    REQUIRE(compact);
    CHECK(compact->u == 0.125f);
    CHECK(compact->v == 0.0625f);
    CHECK_FALSE(MeasureTileUv(0, 128.f, 256.f, standard));
    CHECK_FALSE(MeasureTileUv(1, 0.f, 256.f, standard));
    CHECK_FALSE(MeasureTileUv(1, 128.f, 0.f, standard));
    CHECK_FALSE(MeasureTileUv(1, -1.f, 256.f, standard));
    CHECK_FALSE(MeasureTileUv(1, std::numeric_limits<float>::quiet_NaN(), 256.f, standard));
    CHECK_FALSE(MeasureTileUv(1, 128.f, std::numeric_limits<float>::infinity(), standard));
}

TEST_CASE("Missing terrain material layers keep the loaded texture's scale and water behavior")
{
    using namespace Render::Terrain;
    const TileUvLayer rock{1, {0.5f, 0.25f}, false};
    const TileUvLayer water{2, {0.25f, 0.125f}, true};
    const auto valid = ResolveTileUvLayers(rock, water);
    REQUIRE(valid);
    CHECK(valid->base.texture == rock.texture);
    CHECK(valid->overlay.texture == water.texture);
    const auto missingOverlay = ResolveTileUvLayers(rock, std::nullopt);
    REQUIRE(missingOverlay);
    CHECK(missingOverlay->overlay.texture == rock.texture);
    CHECK(missingOverlay->overlay.scale.u == rock.scale.u);
    CHECK_FALSE(missingOverlay->overlay.scrollWater);
    const auto missingBase = ResolveTileUvLayers(std::nullopt, water);
    REQUIRE(missingBase);
    CHECK(missingBase->base.texture == water.texture);
    CHECK(missingBase->base.scale.v == water.scale.v);
    CHECK(missingBase->base.scrollWater);
    CHECK_FALSE(ResolveTileUvLayers(std::nullopt, std::nullopt));
}

TEST_CASE("An absent real bitmap cache entry does not prepare a legacy terrain draw")
{
    REQUIRE(Bitmaps.FindTexture(BITMAP_MAPTILE) == nullptr);
    float previous[4][2];
    std::memcpy(previous, TerrainTextureCoord, sizeof(previous));
    for (auto& corner : TerrainTextureCoord)
    {
        corner[0] = 0.25f;
        corner[1] = 0.75f;
    }
    CHECK_FALSE(FaceTexture(0, 0.f, 0.f, false, false));
    CHECK_FALSE(FaceTexture(0, 60.f, 90.f, true, true));
    for (const auto& corner : TerrainTextureCoord)
    {
        CHECK(corner[0] == 0.25f);
        CHECK(corner[1] == 0.75f);
    }
    std::memcpy(TerrainTextureCoord, previous, sizeof(previous));
}

TEST_CASE("CompactWater UV scale is exactly one quarter of Standard across bitmap sizes")
{
    using namespace Render::Terrain;
    const float extents[] = {64.f, 128.f, 256.f, 512.f};
    for (float widthPx : extents)
    {
        for (float heightPx : extents)
        {
            const auto standard = MeasureTileUv(7, widthPx, heightPx, TileUvDensity::Standard);
            const auto compact  = MeasureTileUv(7, widthPx, heightPx, TileUvDensity::CompactWater);
            REQUIRE(standard);
            REQUIRE(compact);
            CHECK(compact->u == doctest::Approx(standard->u * 0.25f));
            CHECK(compact->v == doctest::Approx(standard->v * 0.25f));
        }
    }
}

TEST_CASE("Atlans and Doppelganger 3 water tiles preserve seabed and select compact additive overlay")
{
    using namespace Render::Terrain;
    constexpr int waterTex = BITMAP_WATER - BITMAP_MAPTILE + 3;

    SUBCASE("opaque corners keep seabed Layer2=5 as base instead of collapsing to animated water")
    {
        const ShaderTileMaterialInput input{0, 5, true, true, true, false, waterTex};
        const auto plan = PlanShaderTileMaterial(input);
        CHECK(plan.baseTexture == 5);
        CHECK(plan.overlayTexture == waterTex);
        CHECK_FALSE(plan.baseIsWater);
        CHECK_FALSE(plan.overlayIsWater);
        CHECK(plan.overlayDensity == TileUvDensity::CompactWater);
        CHECK(plan.additiveOverlay);
    }

    SUBCASE("partial alpha keeps Layer1 seabed and selects compact additive water overlay")
    {
        const ShaderTileMaterialInput input{2, 5, false, true, true, false, waterTex};
        const auto plan = PlanShaderTileMaterial(input);
        CHECK(plan.baseTexture == 2);
        CHECK(plan.overlayTexture == waterTex);
        CHECK_FALSE(plan.baseIsWater);
        CHECK_FALSE(plan.overlayIsWater);
        CHECK(plan.overlayDensity == TileUvDensity::CompactWater);
        CHECK(plan.additiveOverlay);
    }

    SUBCASE("zero alpha skips additive overlay so only lit seabed renders")
    {
        const ShaderTileMaterialInput input{2, 5, false, false, true, false, waterTex};
        const auto plan = PlanShaderTileMaterial(input);
        CHECK(plan.baseTexture == 2);
        CHECK(plan.overlayTexture == 2);
        CHECK_FALSE(plan.baseIsWater);
        CHECK_FALSE(plan.overlayIsWater);
        CHECK(plan.overlayDensity == TileUvDensity::Standard);
        CHECK_FALSE(plan.additiveOverlay);
    }

    SUBCASE("non-Atlans maps keep standard linear blend and opaque collapse")
    {
        const ShaderTileMaterialInput input{2, 5, true, true, false, false, waterTex};
        const auto plan = PlanShaderTileMaterial(input);
        CHECK(plan.baseTexture == 5);
        CHECK(plan.overlayTexture == 5);
        CHECK_FALSE(plan.baseIsWater);
        CHECK_FALSE(plan.overlayIsWater);
        CHECK(plan.overlayDensity == TileUvDensity::Standard);
        CHECK_FALSE(plan.additiveOverlay);
    }
}

TEST_CASE("Terrain draw bucket keys separate additive compact water tiles from standard tiles")
{
    using namespace Render::Terrain;
    const TileBucketKey standard{10, 20, false, false, TileUvDensity::Standard, false};
    const TileBucketKey compactLinear{10, 20, false, false, TileUvDensity::CompactWater, false};
    const TileBucketKey standardAdditive{10, 20, false, false, TileUvDensity::Standard, true};
    const TileBucketKey compactAdditive{10, 20, false, false, TileUvDensity::CompactWater, true};

    CHECK(standard == TileBucketKey{10, 20, false, false, TileUvDensity::Standard, false});
    CHECK_FALSE(standard == compactLinear);
    CHECK_FALSE(standard == standardAdditive);
    CHECK_FALSE(standard == compactAdditive);
    CHECK_FALSE(compactLinear == compactAdditive);
    CHECK_FALSE(standardAdditive == compactAdditive);
}

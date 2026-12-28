// Production normal rebuilding and texture preparation on synthetic terrain, without game assets or a GL context.
#include "stdafx.h"
#include "doctest.h"

#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Terrain/TerrainPipelineParts.h"
#include "Render/Terrain/TerrainTileUv.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/w_MapHeaders.h"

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

extern int EnableEvent;

namespace
{
struct WaterWindFixture
{
    const int previousWorld = gMapManager.WorldActive;
    const double previousTime = WorldTime;
    const int previousEvent = EnableEvent;

    ~WaterWindFixture()
    {
        gMapManager.WorldActive = previousWorld;
        WorldTime = previousTime;
        EnableEvent = previousEvent;
        Render::Terrain::PrepareTerrainWind();
    }
};

void CheckWaterWindColumnParity(
    int worldActive, double worldTimeMs, int enableEvent, Render::Terrain::TileUvDensity density)
{
    using namespace Render::Terrain;
    WaterWindFixture restore;
    gMapManager.WorldActive = worldActive;
    WorldTime = worldTimeMs;
    EnableEvent = enableEvent;
    PrepareTerrainWind();

    const WaterWindParams wind = CurrentWaterWind();
    const float windScale = WaterWindScale(density);
    const float scaledAmplitude = wind.amplitude * windScale;
    constexpr float invTerrainScale = 1.0f / TERRAIN_SCALE;

    for (int col = 0; col < TERRAIN_SIZE; ++col)
    {
        const float posX = static_cast<float>(col) * TERRAIN_SCALE;
        const float shaderCol = std::floor(posX * invTerrainScale + 0.5f);
        CHECK(shaderCol == static_cast<float>(col));
        const float shaderRippleV = std::sin(wind.phase + shaderCol * wind.radiansPerTile) * scaledAmplitude;
        const float legacyRippleV = TerrainWindAtColumn(col, true) * windScale;
        CHECK(shaderRippleV == doctest::Approx(legacyRippleV).epsilon(1e-4));
    }
}
}

TEST_CASE("BattleCastle inverts water scroll direction while other maps preserve positive scroll")
{
    using namespace Render::Terrain;
    constexpr float scroll = 0.375f;
    CHECK(SignedWaterScroll(WD_30BATTLECASTLE, scroll) == -scroll);
    CHECK(SignedWaterScroll(WD_0LORENCIA, scroll) == scroll);
    CHECK(SignedWaterScroll(WD_7ATLANSE, scroll) == scroll);
    CHECK(SignedWaterScroll(WD_8TARKAN, scroll) == scroll);
    CHECK(SignedWaterScroll(WD_34CRYWOLF_1ST, scroll) == scroll);
    CHECK(SignedWaterScroll(WD_57ICECITY, scroll) == scroll);
    CHECK(WaterWindScale(TileUvDensity::Standard) == doctest::Approx(0.002f));
    CHECK(WaterWindScale(TileUvDensity::CompactWater) == doctest::Approx(0.008f));
}

TEST_CASE("Shader water wind ripple matches legacy TerrainWindAtColumn across map configurations")
{
    using Render::Terrain::TileUvDensity;
    SUBCASE("BattleCastle standard water")
    {
        CheckWaterWindColumnParity(WD_30BATTLECASTLE, 123456.75, 0, TileUvDensity::Standard);
    }
    SUBCASE("Lorencia standard water with event wind")
    {
        CheckWaterWindColumnParity(WD_0LORENCIA, 987654.25, 1, TileUvDensity::Standard);
    }
    SUBCASE("Tarkan high-frequency water ripple")
    {
        CheckWaterWindColumnParity(WD_8TARKAN, 54321.5, 0, TileUvDensity::Standard);
    }
    SUBCASE("IceCity high-amplitude water ripple")
    {
        CheckWaterWindColumnParity(WD_57ICECITY, 24680.0, 0, TileUvDensity::Standard);
    }
    SUBCASE("Compact water density scale")
    {
        CheckWaterWindColumnParity(WD_7ATLANSE, 33333.0, 0, TileUvDensity::CompactWater);
    }
#ifdef ASG_ADD_MAP_KARUTAN
    SUBCASE("Karutan uses dedicated water motion instead of grass motion")
    {
        CheckWaterWindColumnParity(WD_80KARUTAN1, 77777.5, 0, TileUvDensity::Standard);
    }
#endif
}

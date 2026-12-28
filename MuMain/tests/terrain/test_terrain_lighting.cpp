// Purpose: verify full vs partial terrain lighting parity, sun-vector sharing, and GPU dirty tracking.
// Entry points: doctest cases linked into test_map_native_contract against production TerrainLighting.
// Collaborators: CreateTerrainLight, CreateTerrainLight_Part, InitTerrainLight, and PendingLight.
// Invariant: partial rebakes match full-map lighting on BattleCastle and non-BattleCastle maps without frame delay.
#include "stdafx.h"
#include "doctest.h"

#include "Render/Terrain/TerrainLighting.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "World/MapInfra/MapManager.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

extern vec3_t TerrainNormal[TERRAIN_SIZE * TERRAIN_SIZE];

namespace
{
constexpr int kGridCells = TERRAIN_SIZE * TERRAIN_SIZE;

std::vector<std::byte> SnapshotLightBuffer(const vec3_t* source)
{
    std::vector<std::byte> copy(kGridCells * sizeof(vec3_t));
    std::memcpy(copy.data(), source, copy.size());
    return copy;
}

bool BuffersEqual(const std::vector<std::byte>& expected, const vec3_t* actual)
{
    return expected.size() == kGridCells * sizeof(vec3_t) &&
           std::memcmp(expected.data(), actual, expected.size()) == 0;
}

struct TerrainLightingFixture
{
    const int previousWorld = gMapManager.WorldActive;
    const std::vector<std::byte> previousNormal = SnapshotLightBuffer(TerrainNormal);
    const std::vector<std::byte> previousBase = SnapshotLightBuffer(TerrainLight);
    const std::vector<std::byte> previousBack = SnapshotLightBuffer(BackTerrainLight);
    const std::vector<std::byte> previousPrimary = SnapshotLightBuffer(PrimaryTerrainLight);

    ~TerrainLightingFixture()
    {
        gMapManager.WorldActive = previousWorld;
        std::memcpy(TerrainNormal, previousNormal.data(), previousNormal.size());
        std::memcpy(TerrainLight, previousBase.data(), previousBase.size());
        std::memcpy(BackTerrainLight, previousBack.data(), previousBack.size());
        std::memcpy(PrimaryTerrainLight, previousPrimary.data(), previousPrimary.size());
        InitTerrainLight();
        Render::Terrain::Lighting::ResetPending();
    }
};

void SeedSyntheticTerrain()
{
    for (int y = 0; y < TERRAIN_SIZE; ++y)
    {
        for (int x = 0; x < TERRAIN_SIZE; ++x)
        {
            const int idx = TERRAIN_INDEX(x, y);
            // Tilted normal where (0.5, -1, 1) and (0.5, -0.5, 0.5) produce distinct dot products.
            TerrainNormal[idx][0] = 0.1f;
            TerrainNormal[idx][1] = -0.45f;
            TerrainNormal[idx][2] = 0.2f;
            TerrainLight[idx][0] = 0.8f;
            TerrainLight[idx][1] = 0.6f;
            TerrainLight[idx][2] = 0.4f;
        }
    }
}

void CarveNormalPatch(int centerX, int centerY)
{
    const int clampedX = std::clamp(centerX, 4, TERRAIN_SIZE - 4);
    const int clampedY = std::clamp(centerY, 4, TERRAIN_SIZE - 4);
    for (int y = clampedY - 4; y < clampedY + 4; ++y)
    {
        for (int x = clampedX - 4; x < clampedX + 4; ++x)
        {
            const int idx = TERRAIN_INDEX(x, y);
            TerrainNormal[idx][0] = -0.2f;
            TerrainNormal[idx][1] = -0.35f;
            TerrainNormal[idx][2] = 0.15f;
        }
    }
}

std::vector<std::pair<int, int>> CollectPendingSpans(int bufferIndex)
{
    std::vector<std::pair<int, int>> spans;
    Render::Terrain::Lighting::PendingLight(bufferIndex)
        .Consume(Render::Terrain::Lighting::AllChunks,
                 [&](int first, int count) { spans.emplace_back(first, count); });
    return spans;
}

std::vector<std::pair<int, int>> ExpectedPatchSpans(int centerX, int centerY)
{
    const int clampedX = std::clamp(centerX, 4, TERRAIN_SIZE - 4);
    const int clampedY = std::clamp(centerY, 4, TERRAIN_SIZE - 4);
    std::vector<std::pair<int, int>> expected;
    expected.reserve(8);
    for (int y = clampedY - 4; y < clampedY + 4; ++y)
    {
        expected.emplace_back(y * TERRAIN_SIZE + (clampedX - 4), 8);
    }
    return expected;
}

void VerifyPartialMatchesFull(int worldId, int centerX, int centerY)
{
    TerrainLightingFixture restore;
    gMapManager.WorldActive = worldId;
    SeedSyntheticTerrain();
    CreateTerrainLight();
    Render::Terrain::Lighting::ResetPending();

    CarveNormalPatch(centerX, centerY);
    CreateTerrainLight_Part(centerX, centerY);

    const auto partialBack = SnapshotLightBuffer(BackTerrainLight);
    const auto partialPrimary = SnapshotLightBuffer(PrimaryTerrainLight);
    CHECK(partialBack == partialPrimary);

    const auto expectedSpans = ExpectedPatchSpans(centerX, centerY);
    CHECK(CollectPendingSpans(0) == expectedSpans);
    CHECK(CollectPendingSpans(1) == expectedSpans);

    CreateTerrainLight();
    CHECK(BuffersEqual(partialBack, BackTerrainLight));
    CHECK(BuffersEqual(partialPrimary, PrimaryTerrainLight));
}
}

TEST_CASE("BattleCastle partial terrain lighting matches full rebuild with no seam or frame delay")
{
    VerifyPartialMatchesFull(WD_30BATTLECASTLE, 60, 80);

    // Confirm BattleCastle actually uses a different sun vector than Lorencia on the carved patch.
    TerrainLightingFixture restore;
    SeedSyntheticTerrain();
    CarveNormalPatch(60, 80);
    gMapManager.WorldActive = WD_30BATTLECASTLE;
    CreateTerrainLight_Part(60, 80);
    const float castleRed = PrimaryTerrainLight[TERRAIN_INDEX(60, 80)][0];

    gMapManager.WorldActive = WD_0LORENCIA;
    CreateTerrainLight_Part(60, 80);
    const float lorenciaRed = PrimaryTerrainLight[TERRAIN_INDEX(60, 80)][0];
    CHECK(castleRed != doctest::Approx(lorenciaRed));
}

TEST_CASE("Non-BattleCastle partial terrain lighting preserves parity and queues both GPU buffers")
{
    VerifyPartialMatchesFull(WD_0LORENCIA, 60, 80);
}

TEST_CASE("Clamped edge partial terrain lighting stays within DirtyGrid bounds")
{
    SUBCASE("origin corner clamps to [0, 8) x [0, 8)")
    {
        VerifyPartialMatchesFull(WD_30BATTLECASTLE, 0, 0);
    }
    SUBCASE("far corner clamps to [248, 256) x [248, 256)")
    {
        VerifyPartialMatchesFull(WD_30BATTLECASTLE, TERRAIN_SIZE - 1, TERRAIN_SIZE - 1);
    }
}

TEST_CASE("Same-frame dynamic light after partial rebake restores cleanly to new crater lighting")
{
    TerrainLightingFixture restore;
    gMapManager.WorldActive = WD_30BATTLECASTLE;
    SeedSyntheticTerrain();
    CreateTerrainLight();
    Render::Terrain::Lighting::ResetPending();

    CarveNormalPatch(60, 80);
    CreateTerrainLight_Part(60, 80);
    const auto bakedCrater = SnapshotLightBuffer(BackTerrainLight);

    vec3_t flash = {0.25f, 0.25f, 0.25f};
    AddTerrainLight(60.f * TERRAIN_SCALE, 80.f * TERRAIN_SCALE, flash, 2, PrimaryTerrainLight);
    CHECK_FALSE(BuffersEqual(bakedCrater, PrimaryTerrainLight));

    Render::Terrain::Lighting::ResetPending();
    InitTerrainLight();
    CHECK(BuffersEqual(bakedCrater, PrimaryTerrainLight));
    CHECK_FALSE(CollectPendingSpans(0).empty());
    CHECK_FALSE(CollectPendingSpans(1).empty());
}

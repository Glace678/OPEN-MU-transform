// Purpose: verify Kalima water normals, mesh-cache keys and stable topology.
// Entry points: synthetic water fixture doctest cases.
// Collaborators: WaterSurfaceMesh and the production water-grid dimensions.
// Invariant: tests examine all grid vertices without commercial map assets.
#include "doctest.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

#include "Render/Terrain/WaterSurfaceMesh.h"

using vec3_t = float[3];
#include "Render/Terrain/CSWaterTerrain.h"

namespace
{
using WaterMesh = Render::Terrain::WaterSurfaceMesh;
using Page = std::array<int, WaterMesh::RippleCellCount>;

struct Fixture
{
    Page ripple{};
    Page ambientPrimary{};
    Page ambientSecondary{};
    WaterMesh mesh;

    WaterMesh::HeightPages Heights() const
    {
        return {ripple, ambientPrimary, ambientSecondary};
    }
};

constexpr std::size_t GridIndex(int x, int y)
{
    return static_cast<std::size_t>(x + y * MAX_WATER_GRID);
}

void SeedWaves(Fixture& fixture)
{
    for (std::size_t i = 0; i < fixture.ripple.size(); ++i)
    {
        fixture.ripple[i] = static_cast<int>(i * 1291u % 83u) - 40;
        fixture.ambientPrimary[i] = static_cast<int>(i * 17u % 61u) - 30;
        fixture.ambientSecondary[i] = static_cast<int>(i * 13u % 37u) - 18;
    }
}

void CheckUnitNormals(const WaterMesh& mesh)
{
    for (const auto& vertex : mesh.Vertices())
    {
        const auto& n = vertex.normal;
        CHECK(std::hypot(n[0], n[1], n[2]) == doctest::Approx(1.0).epsilon(1.0e-4));
        CHECK(n[2] > 0.0f);
        CHECK(vertex.u == doctest::Approx(n[1] * 0.5f + 0.5f));
        CHECK(vertex.v == doctest::Approx(n[2] * 0.5f + 0.1f));
    }
}
}

TEST_CASE("water normals are unit length at the viewport border and on clipped map cells")
{
    const auto fixture = std::make_unique<Fixture>();
    SeedWaves(*fixture);
    constexpr std::array origins{WaterMesh::Origin{128, 128}, WaterMesh::Origin{0, 0},
                                 WaterMesh::Origin{WATER_TERRAIN_SIZE - 1, WATER_TERRAIN_SIZE - 1}};
    const auto& mesh = fixture->mesh;
    for (auto origin : origins)
    {
        REQUIRE(fixture->mesh.Prepare(origin, 1, fixture->Heights()));
        CheckUnitNormals(mesh);
        constexpr int edge = MAX_WATER_GRID - 1;
        const auto& v = mesh.Vertices();
        CHECK(v[GridIndex(0, edge)].normal == v[GridIndex(1, edge - 1)].normal);
        CHECK(v[GridIndex(0, 0)].normal == v[GridIndex(1, 1)].normal);
        CHECK(v[GridIndex(edge, 0)].normal == v[GridIndex(edge - 1, 1)].normal);
        CHECK(v[GridIndex(edge, edge)].normal == v[GridIndex(edge - 1, edge - 1)].normal);
    }
    for (const auto index : WaterMesh::Indices())
        CHECK(index < WaterMesh::VertexCount);
}

TEST_CASE("water mesh is rebuilt once for each distinct height generation or origin")
{
    const auto fixture = std::make_unique<Fixture>();
    auto& mesh = fixture->mesh;
    const auto heights = fixture->Heights();
    CHECK_FALSE(mesh.Ready());
    REQUIRE(mesh.Prepare({128, 128}, 1, heights));
    CHECK(mesh.Ready());
    auto center = GridIndex(MAX_WATER_GRID / 2, MAX_WATER_GRID / 2);
    const auto old = mesh.Vertices()[center].position;

    constexpr int repeatDraws = 250;
    for (int frame = 0; frame < repeatDraws; ++frame)
    {
        CHECK_FALSE(mesh.Prepare({128, 128}, 1, heights));
        CHECK(mesh.Vertices()[center].position == old);
    }
    fixture->ripple.fill(100);
    REQUIRE(mesh.Prepare({128, 128}, 2, heights));
    CHECK(mesh.Vertices()[center].position[2] == old[2] + 50.0f);
    REQUIRE(mesh.Prepare({129, 128}, 2, heights));
    CHECK(mesh.Vertices()[center].position[0] == old[0] + WAVE_SCALE);
    CHECK_FALSE(mesh.Prepare({129, 128}, 2, heights));
}

TEST_CASE("water GPU buffer sync key uploads only on rebuild or context reset")
{
    using SyncKey = CSWaterTerrain::GpuSyncKey;
    std::optional<SyncKey> uploadedKey;
    std::optional<SyncKey> meshKey;

    CHECK_FALSE(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));

    meshKey = SyncKey{{128, 128}, 1};
    CHECK(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));

    uploadedKey = meshKey;
    CHECK_FALSE(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));

    // Unchanged key across repeated static frames produces zero uploads.
    for (int frame = 0; frame < 60; ++frame)
        CHECK_FALSE(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));

    // Height generation bump triggers a single upload.
    meshKey = SyncKey{{128, 128}, 2};
    CHECK(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));
    uploadedKey = meshKey;
    CHECK_FALSE(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));

    // Origin shift triggers a single upload.
    meshKey = SyncKey{{129, 128}, 2};
    CHECK(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));
    uploadedKey = meshKey;
    CHECK_FALSE(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));

    // Context teardown clears uploadedKey and forces re-upload on next draw.
    uploadedKey.reset();
    CHECK(CSWaterTerrain::NeedsGpuUpload(uploadedKey, meshKey));
}

TEST_CASE("water GPU vertex packing matches PassthroughShader layout and legacy colors")
{
    using GpuVertex = CSWaterTerrain::GpuVertex;
    CHECK(sizeof(GpuVertex) == 36);
    CHECK(offsetof(GpuVertex, x) == 0);
    CHECK(offsetof(GpuVertex, u) == 12);
    CHECK(offsetof(GpuVertex, r) == 20);
    CHECK(CSWaterTerrain::kBaseWaterTint[0] == doctest::Approx(0.2f));
    CHECK(CSWaterTerrain::kBaseWaterTint[1] == doctest::Approx(0.5f));
    CHECK(CSWaterTerrain::kBaseWaterTint[2] == doctest::Approx(0.65f));
    CHECK(CSWaterTerrain::kBaseWaterTint[3] == doctest::Approx(1.0f));

    const auto fixture = std::make_unique<Fixture>();
    SeedWaves(*fixture);
    REQUIRE(fixture->mesh.Prepare({128, 128}, 1, fixture->Heights()));

    auto packed = std::make_unique<std::array<GpuVertex, WaterMesh::VertexCount>>();
    CSWaterTerrain::PackGpuVertices(fixture->mesh.Vertices(), *packed);

    const auto& source = fixture->mesh.Vertices();
    for (std::size_t i = 0; i < WaterMesh::VertexCount; ++i)
    {
        const auto& src = source[i];
        const auto& dst = (*packed)[i];
        CHECK(dst.x == src.position[0]);
        CHECK(dst.y == src.position[1]);
        CHECK(dst.z == src.position[2]);
        CHECK(dst.u == src.u);
        CHECK(dst.v == src.v);
        CHECK(dst.r == src.light);
        CHECK(dst.g == src.light * 2.5f);
        CHECK(dst.b == src.light * 3.0f);
        CHECK(dst.a == 1.0f);
    }
}

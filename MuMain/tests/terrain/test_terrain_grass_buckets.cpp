// Purpose: verify per-layer grass bucketing order, geometry fidelity, and zero steady-state heap churn.
// Entry points: doctest test cases for Render::Terrain::GrassBucketTable.
// Collaborators: Render/Terrain/TerrainGrassBuckets.h.
// Invariant: no OpenGL context, global terrain arrays, or game assets are required.
#include "doctest.h"

#include "Render/Terrain/TerrainGrassBuckets.h"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <utility>
#include <vector>

namespace
{
std::atomic<std::size_t> g_ActiveNewCalls{0};
std::atomic<bool> g_TrackNewCalls{false};
}

void* operator new(std::size_t size)
{
    if (g_TrackNewCalls.load(std::memory_order_relaxed))
        g_ActiveNewCalls.fetch_add(1, std::memory_order_relaxed);
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (!ptr)
        throw std::bad_alloc();
    return ptr;
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

namespace
{
using Render::Terrain::GrassBucketTable;
using Render::Terrain::GrassQuad;

GrassQuad MakeQuad(float baseX, float baseY, float baseZ, float uStart, float tint)
{
    GrassQuad quad{};
    for (int corner = 0; corner < 4; ++corner)
    {
        auto& vertex = quad.corners[corner];
        vertex.position[0] = baseX + static_cast<float>(corner);
        vertex.position[1] = baseY + static_cast<float>(corner) * 2.f;
        vertex.position[2] = baseZ + static_cast<float>(corner) * 3.f;
        vertex.color[0] = tint;
        vertex.color[1] = tint * 0.5f;
        vertex.color[2] = tint * 0.25f;
        vertex.texCoord[0] = uStart + (corner == 1 || corner == 2 ? 0.25f : 0.f);
        vertex.texCoord[1] = (corner >= 2) ? 1.f : 0.f;
    }
    return quad;
}
}

TEST_CASE("GrassBucketTable groups interleaved tiles by texture layer in deterministic order")
{
    GrassBucketTable table;
    table.Push(3, MakeQuad(10.f, 20.f, 0.f, 0.00f, 1.0f));
    table.Push(1, MakeQuad(30.f, 40.f, 1.f, 0.25f, 0.8f));
    table.Push(3, MakeQuad(50.f, 60.f, 2.f, 0.50f, 0.6f));
    table.Push(7, MakeQuad(70.f, 80.f, 3.f, 0.75f, 0.4f));
    table.Push(1, MakeQuad(90.f, 100.f, 4.f, 1.00f, 0.2f));

    REQUIRE(table.ActiveBucketCount() == 3);
    CHECK_FALSE(table.Empty());

    std::vector<std::pair<int, std::vector<float>>> flushed;
    table.Flush([&flushed](int layer, const std::vector<GrassQuad>& quads) {
        std::vector<float> baseXs;
        baseXs.reserve(quads.size());
        for (const auto& quad : quads)
            baseXs.push_back(quad.corners[0].position[0]);
        flushed.emplace_back(layer, std::move(baseXs));
    });

    REQUIRE(flushed.size() == 3);
    CHECK(flushed[0].first == 3);
    CHECK(flushed[0].second == std::vector<float>{10.f, 50.f});
    CHECK(flushed[1].first == 1);
    CHECK(flushed[1].second == std::vector<float>{30.f, 90.f});
    CHECK(flushed[2].first == 7);
    CHECK(flushed[2].second == std::vector<float>{70.f});

    CHECK(table.Empty());
    CHECK(table.ActiveBucketCount() == 0);
}

TEST_CASE("GrassBucketTable preserves vertex attributes and skips callbacks when empty")
{
    GrassBucketTable table;
    int callbackCount = 0;
    table.Flush([&callbackCount](int, const std::vector<GrassQuad>&) { ++callbackCount; });
    CHECK(callbackCount == 0);

    const GrassQuad expected = MakeQuad(123.f, 456.f, 78.f, 0.5f, 0.9f);
    table.Push(4, expected);

    table.Flush([&callbackCount, &expected](int layer, const std::vector<GrassQuad>& quads) {
        ++callbackCount;
        CHECK(layer == 4);
        REQUIRE(quads.size() == 1);
        for (int corner = 0; corner < 4; ++corner)
        {
            for (int axis = 0; axis < 3; ++axis)
            {
                CHECK(quads[0].corners[corner].position[axis] == expected.corners[corner].position[axis]);
                CHECK(quads[0].corners[corner].color[axis] == expected.corners[corner].color[axis]);
            }
            CHECK(quads[0].corners[corner].texCoord[0] == expected.corners[corner].texCoord[0]);
            CHECK(quads[0].corners[corner].texCoord[1] == expected.corners[corner].texCoord[1]);
        }
    });
    CHECK(callbackCount == 1);

    // Second flush without new pushes must be a no-op.
    table.Flush([&callbackCount](int, const std::vector<GrassQuad>&) { ++callbackCount; });
    CHECK(callbackCount == 1);
}

TEST_CASE("GrassBucketTable resets cleanly across frames without steady-state heap allocations")
{
    GrassBucketTable table;
    constexpr int layerCount = 4;
    constexpr int quadsPerLayer = 64;

    auto populateFrame = [&table]() {
        for (int tile = 0; tile < layerCount * quadsPerLayer; ++tile)
        {
            const int layer = tile % layerCount;
            table.Push(layer, MakeQuad(static_cast<float>(tile), 0.f, 0.f, 0.f, 1.f));
        }
    };

    // Warmup frame establishes bucket slots and per-bucket vector capacities.
    populateFrame();
    REQUIRE(table.ActiveBucketCount() == layerCount);
    std::vector<std::size_t> warmedCapacities;
    for (int index = 0; index < table.ActiveBucketCount(); ++index)
        warmedCapacities.push_back(table.BucketAt(index).quads.capacity());
    table.Flush([](int, const std::vector<GrassQuad>&) {});

    // Subsequent frames must reuse capacity with zero heap allocations.
    g_ActiveNewCalls.store(0, std::memory_order_relaxed);
    g_TrackNewCalls.store(true, std::memory_order_relaxed);
    for (int frame = 0; frame < 5; ++frame)
    {
        populateFrame();
        int flushedQuads = 0;
        table.Flush([&flushedQuads](int, const std::vector<GrassQuad>& quads) {
            flushedQuads += static_cast<int>(quads.size());
        });
        CHECK(flushedQuads == layerCount * quadsPerLayer);
        CHECK(table.Empty());
    }
    g_TrackNewCalls.store(false, std::memory_order_relaxed);

    CHECK(g_ActiveNewCalls.load(std::memory_order_relaxed) == 0);
    CHECK(table.SlotCapacity() == static_cast<std::size_t>(layerCount));

    // Release clears retained slots and still allows subsequent frames to populate cleanly.
    table.Release();
    CHECK(table.Empty());
    CHECK(table.SlotCapacity() == 0);
    table.Push(2, MakeQuad(1.f, 2.f, 3.f, 0.f, 1.f));
    CHECK(table.ActiveBucketCount() == 1);
    CHECK(table.BucketAt(0).layer == 2);
}

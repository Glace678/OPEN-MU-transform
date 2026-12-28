#include "doctest.h"

#include "Render/Terrain/TerrainLightRows.h"
#include "Render/Terrain/TerrainLightUpload.h"

#include <array>
#include <cstring>
#include <vector>

using namespace Render::Terrain::LightRows;

namespace
{
// The tracker is a file-scope singleton shared by every case, so each case starts by
// draining both buffers rather than assuming it runs first.
void ResetTracker()
{
    for (int buffer = 0; buffer < BufferCount; buffer++)
    {
        ClearRuns(buffer);
    }
}
}

TEST_CASE("terrain light rows: nothing is dirty until something marks it")
{
    ResetTracker();

    Run runs[MaxRuns];
    CHECK(CollectRuns(0, runs, MaxRuns) == 0);
    CHECK(CollectRuns(1, runs, MaxRuns) == 0);
}

TEST_CASE("terrain light rows: a marked range becomes one run")
{
    ResetTracker();
    MarkRange(10, 12);

    Run runs[MaxRuns];
    REQUIRE(CollectRuns(0, runs, MaxRuns) == 1);
    CHECK(runs[0].firstRow == 10);
    CHECK(runs[0].rowCount == 3);
}

TEST_CASE("terrain light rows: marks land in every buffer and clear independently")
{
    // This is the double-buffering invariant: the light VBO alternates between two GL
    // buffers, so a row written while one is current is still stale in the other until
    // that one's turn comes around. Clearing the uploaded buffer must not drop the
    // other's pending work.
    ResetTracker();
    MarkRange(10, 12);

    Run runs[MaxRuns];
    REQUIRE(CollectRuns(0, runs, MaxRuns) == 1);
    REQUIRE(CollectRuns(1, runs, MaxRuns) == 1);

    ClearRuns(0);

    CHECK(CollectRuns(0, runs, MaxRuns) == 0);
    CHECK(CollectRuns(1, runs, MaxRuns) == 1);
}

TEST_CASE("terrain light rows: a range crossing the wrap splits into head and tail runs")
{
    // Terrain indexing wraps with TERRAIN_SIZE_MASK, so callers legitimately pass ranges
    // that run off the end of the grid.
    ResetTracker();
    MarkRange(RowCount - 2, RowCount + 1);

    Run runs[MaxRuns];
    REQUIRE(CollectRuns(0, runs, MaxRuns) == 2);
    CHECK(runs[0].firstRow == 0);
    CHECK(runs[0].rowCount == 2);
    CHECK(runs[1].firstRow == RowCount - 2);
    CHECK(runs[1].rowCount == 2);
}

TEST_CASE("terrain light rows: negative rows wrap like TERRAIN_INDEX_REPEAT")
{
    ResetTracker();
    MarkRange(-2, -1);

    Run runs[MaxRuns];
    REQUIRE(CollectRuns(0, runs, MaxRuns) == 1);
    CHECK(runs[0].firstRow == RowCount - 2);
    CHECK(runs[0].rowCount == 2);
}

TEST_CASE("terrain light rows: an over-wide range collapses to the whole grid")
{
    ResetTracker();
    MarkRange(0, RowCount * 4);

    Run runs[MaxRuns];
    REQUIRE(CollectRuns(0, runs, MaxRuns) == 1);
    CHECK(runs[0].firstRow == 0);
    CHECK(runs[0].rowCount == RowCount);
}

TEST_CASE("terrain light rows: an inverted range marks nothing")
{
    ResetTracker();
    MarkRange(5, 4);

    Run runs[MaxRuns];
    CHECK(CollectRuns(0, runs, MaxRuns) == 0);
}

TEST_CASE("terrain light rows: worst-case fragmentation fits in MaxRuns")
{
    // Every other row dirty is the most runs the grid can produce; MaxRuns exists so
    // callers can size a stack array for it without a heap allocation.
    ResetTracker();
    for (int row = 0; row < RowCount; row += 2)
    {
        MarkRange(row, row);
    }

    Run       runs[MaxRuns];
    const int runCount = CollectRuns(0, runs, MaxRuns);
    CHECK(runCount == RowCount / 2);
    CHECK(runCount <= MaxRuns);
}

TEST_CASE("terrain light rows: MarkAll dirties every row of every buffer")
{
    ResetTracker();
    MarkAll();

    Run runs[MaxRuns];
    REQUIRE(CollectRuns(0, runs, MaxRuns) == 1);
    CHECK(runs[0].rowCount == RowCount);
    REQUIRE(CollectRuns(1, runs, MaxRuns) == 1);
    CHECK(runs[0].rowCount == RowCount);
}

TEST_CASE("terrain light rows: out-of-range buffer indices are rejected")
{
    ResetTracker();
    MarkAll();

    Run runs[MaxRuns];
    CHECK(CollectRuns(-1, runs, MaxRuns) == 0);
    CHECK(CollectRuns(BufferCount, runs, MaxRuns) == 0);

    // Must not disturb the real buffers either.
    ClearRuns(-1);
    ClearRuns(BufferCount);
    CHECK(CollectRuns(0, runs, MaxRuns) == 1);
}

TEST_CASE("terrain light rows: a null or zero-length destination collects nothing")
{
    ResetTracker();
    MarkAll();

    Run runs[MaxRuns];
    CHECK(CollectRuns(0, nullptr, MaxRuns) == 0);
    CHECK(CollectRuns(0, runs, 0) == 0);
}

TEST_CASE("terrain light upload: mapped range copies dirty spans and preserves clean gaps")
{
    using Render::Terrain::Lighting::LightVertexSpan;
    using Render::Terrain::Lighting::StreamLightSpans;
    using RGB = std::array<float, 3>;

    std::vector<RGB> cpu(512, RGB{0.1f, 0.2f, 0.3f});
    std::vector<RGB> gpu(512, RGB{0.9f, 0.8f, 0.7f});
    for (int v = 10; v < 14; ++v)
        cpu[v] = RGB{1.0f, 0.0f, 0.0f};
    for (int v = 266; v < 270; ++v)
        cpu[v] = RGB{0.0f, 1.0f, 0.0f};

    const std::vector<LightVertexSpan> spans{{10, 4}, {266, 4}};
    int mapCalls = 0, unmapCalls = 0, recoverCalls = 0, subDataCalls = 0;
    std::size_t mappedOffset = 0, mappedLength = 0;
    auto* gpuBytes = reinterpret_cast<unsigned char*>(gpu.data());

    const bool uploaded = StreamLightSpans(
        spans, cpu.data(), sizeof(RGB),
        [&](std::size_t offset, std::size_t length) -> void* {
            ++mapCalls;
            mappedOffset = offset;
            mappedLength = length;
            return gpuBytes + offset;
        },
        [&]() {
            ++unmapCalls;
            return true;
        },
        [&]() { ++recoverCalls; },
        [&](std::size_t, std::size_t, const void*) { ++subDataCalls; });

    CHECK(uploaded);
    CHECK(mapCalls == 1);
    CHECK(unmapCalls == 1);
    CHECK(recoverCalls == 0);
    CHECK(subDataCalls == 0);
    CHECK(mappedOffset == 10 * sizeof(RGB));
    CHECK(mappedLength == (270 - 10) * sizeof(RGB));

    for (int v = 10; v < 14; ++v)
        CHECK(gpu[v] == cpu[v]);
    for (int v = 14; v < 266; ++v)
        CHECK(gpu[v] == RGB{0.9f, 0.8f, 0.7f});
    for (int v = 266; v < 270; ++v)
        CHECK(gpu[v] == cpu[v]);
}

TEST_CASE("terrain light upload: null map falls back to per-span subData without unmap")
{
    using Render::Terrain::Lighting::LightVertexSpan;
    using Render::Terrain::Lighting::StreamLightSpans;
    using RGB = std::array<float, 3>;

    std::vector<RGB> cpu(512, RGB{0.2f, 0.4f, 0.6f});
    std::vector<RGB> gpu(512, RGB{0.5f, 0.5f, 0.5f});
    for (int v = 20; v < 23; ++v)
        cpu[v] = RGB{0.1f, 0.9f, 0.2f};
    for (int v = 276; v < 280; ++v)
        cpu[v] = RGB{0.3f, 0.7f, 0.8f};

    const std::vector<LightVertexSpan> spans{{20, 3}, {276, 4}};
    int mapCalls = 0, unmapCalls = 0, recoverCalls = 0, subDataCalls = 0;
    auto* gpuBytes = reinterpret_cast<unsigned char*>(gpu.data());

    const bool uploaded = StreamLightSpans(
        spans, cpu.data(), sizeof(RGB),
        [&](std::size_t, std::size_t) -> void* {
            ++mapCalls;
            return nullptr;
        },
        [&]() {
            ++unmapCalls;
            return true;
        },
        [&]() { ++recoverCalls; },
        [&](std::size_t offset, std::size_t length, const void* src) {
            ++subDataCalls;
            std::memcpy(gpuBytes + offset, src, length);
        });

    CHECK(uploaded);
    CHECK(mapCalls == 1);
    CHECK(unmapCalls == 0);
    CHECK(recoverCalls == 0);
    CHECK(subDataCalls == 2);
    for (int v = 20; v < 23; ++v)
        CHECK(gpu[v] == cpu[v]);
    for (int v = 23; v < 276; ++v)
        CHECK(gpu[v] == RGB{0.5f, 0.5f, 0.5f});
    for (int v = 276; v < 280; ++v)
        CHECK(gpu[v] == cpu[v]);
}

TEST_CASE("terrain light upload: unmap failure triggers store recovery and empty spans no-op")
{
    using Render::Terrain::Lighting::LightVertexSpan;
    using Render::Terrain::Lighting::StreamLightSpans;
    using RGB = std::array<float, 3>;

    std::vector<RGB> cpu(32, RGB{0.4f, 0.5f, 0.6f});
    std::vector<RGB> gpu(32, RGB{0.0f, 0.0f, 0.0f});
    auto* gpuBytes = reinterpret_cast<unsigned char*>(gpu.data());

    int recoverCalls = 0, subDataCalls = 0;
    const bool recovered = StreamLightSpans(
        std::vector<LightVertexSpan>{{2, 3}}, cpu.data(), sizeof(RGB),
        [&](std::size_t offset, std::size_t) -> void* { return gpuBytes + offset; },
        []() { return false; },
        [&]() {
            ++recoverCalls;
            gpu = cpu;
        },
        [&](std::size_t, std::size_t, const void*) { ++subDataCalls; });

    CHECK(recovered);
    CHECK(recoverCalls == 1);
    CHECK(subDataCalls == 0);
    CHECK(gpu == cpu);

    int anyCall = 0;
    const bool emptyResult = StreamLightSpans(
        std::vector<LightVertexSpan>{}, cpu.data(), sizeof(RGB),
        [&](std::size_t, std::size_t) -> void* { ++anyCall; return gpuBytes; },
        [&]() { ++anyCall; return true; },
        [&]() { ++anyCall; },
        [&](std::size_t, std::size_t, const void*) { ++anyCall; });
    CHECK_FALSE(emptyResult);
    CHECK(anyCall == 0);
}

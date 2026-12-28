// Standalone production-helper contract:
// c++ -std=c++20 -O2 -Wall -Wextra -Werror -Isrc/source tests/terrain/test_terrain_visibility.cpp -o terrain_contract
#include "Render/Terrain/TerrainAnimation.h"
#include "Render/Terrain/TerrainVisibility.h"

#include <array>
#include <bitset>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <string_view>

namespace
{
using Camera::ClipFrustum;
using Render::Terrain::TerrainVisibility;
using Matrix = std::array<float, 16>;
using Vec = std::array<double, 3>;
constexpr float TileSize = 100.f;
constexpr int Vertices = TerrainVisibility::VertexSide;
constexpr int Tiles = TerrainVisibility::TileSide;
constexpr Matrix Identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

void Require(bool condition, std::string_view message)
{
    if (condition) return;
    std::cerr << "FAILED: " << message << '\n';
    std::exit(1);
}

Vec Cross(const Vec& a, const Vec& b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double Dot(const Vec& a, const Vec& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Matrix Look(const Vec& position, double yaw, double pitch)
{
    const Vec forward{std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)};
    const Vec right{std::sin(yaw), -std::cos(yaw), 0.};
    const Vec up = Cross(right, forward);
    Matrix view = Identity;
    for (int i = 0; i < 3; ++i)
    {
        view[i * 4] = static_cast<float>(right[i]);
        view[i * 4 + 1] = static_cast<float>(up[i]);
        view[i * 4 + 2] = static_cast<float>(-forward[i]);
    }
    view[12] = static_cast<float>(-Dot(position, right));
    view[13] = static_cast<float>(-Dot(position, up));
    view[14] = static_cast<float>(Dot(position, forward));
    return view;
}

Matrix Perspective(float aspect, float verticalFov, float near, float far, float shift)
{
    const float f = 1.f / std::tan(verticalFov * 0.5f);
    Matrix out{};
    out[0] = f / aspect;
    out[5] = f;
    out[8] = shift;
    out[10] = -(far + near) / (far - near);
    out[11] = -1.f;
    out[14] = -2.f * near * far / (far - near);
    return out;
}

std::array<double, 4> Transform(const Matrix& m, const std::array<double, 4>& v)
{
    std::array<double, 4> out{};
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            out[row] += m[4 * col + row] * v[col];
    return out;
}

// Independent clip-space oracle: examine all AABB corners against each
// homogeneous clip inequality. No matrix multiplication or plane extraction.
bool ClipIntersects(const ClipFrustum::Box& box, const Matrix& proj, const Matrix& view)
{
    unsigned outside = ClipFrustum::AllPlanes;
    for (int corner = 0; corner < 8; ++corner)
    {
        std::array<double, 4> world{0., 0., 0., 1.};
        for (int axis = 0; axis < 3; ++axis)
            world[axis] = (corner & (1 << axis)) ? box.min[axis] : box.max[axis];
        const auto v = Transform(proj, Transform(view, world));
        unsigned cornerOutside = 0;
        for (int axis = 0; axis < 3; ++axis)
        {
            if (v[3] + v[axis] < 0.) cornerOutside |= 1U << (2 * axis);
            if (v[3] - v[axis] < 0.) cornerOutside |= 1U << (2 * axis + 1);
        }
        outside &= cornerOutside;
    }
    return outside == 0;
}

struct Grid
{
    std::array<float, Vertices * Vertices> height{};
    std::bitset<Vertices * Vertices> special;

    TerrainVisibility::Heights Sample(int x, int y) const
    {
        Require(x >= 0 && x < Vertices && y >= 0 && y < Vertices, "height read outside map");
        const int i = y * Vertices + x;
        return {height[i], height[i], special[i]};
    }
};

int CheckMap(TerrainVisibility& visibility, const Grid& grid, const Matrix& proj, const Matrix& view,
             const TerrainVisibility::Padding& pad, float specialHeight)
{
    ClipFrustum frustum;
    frustum.Build(proj.data(), view.data());
    std::bitset<Tiles * Tiles> visited;
    int order = -1;
    const auto sample = [&](int x, int y) { return grid.Sample(x, y); };
    visibility.Visit(frustum, TileSize, specialHeight, pad, sample, [&](int x, int y) {
        Require(x >= 0 && x < Tiles && y >= 0 && y < Tiles, "draw must not wrap at map edge");
        const int i = y * Tiles + x;
        Require(!visited[i], "tile drawn once");
        const int oldOrder = ((y / 4 * 64 + x / 4) * 4 + y % 4) * 4 + x % 4;
        Require(oldOrder > order, "transparent draw order");
        order = oldOrder;
        visited.set(i);
    });
    for (int y = 0; y < Tiles; ++y)
        for (int x = 0; x < Tiles; ++x)
        {
            auto h = sample(x, y);
            h.Include(sample(x + 1, y));
            h.Include(sample(x, y + 1));
            h.Include(sample(x + 1, y + 1));
            if (h.special) h.Add(specialHeight);
            const ClipFrustum::Box b{{x * TileSize - pad.left, y * TileSize - pad.y, h.low},
                                     {(x + 1) * TileSize, (y + 1) * TileSize + pad.y, h.high + pad.above}};
            Require(!ClipIntersects(b, proj, view) || visited[y * Tiles + x], "no false-negative tile");
        }
    return static_cast<int>(visited.count());
}

void TestFrusta()
{
    auto proj = Perspective(16.f / 9.f, 1.f, 50.f, 650.f, 0.f);
    ClipFrustum frustum;
    frustum.Build(proj.data(), Identity.data());
    const float nearOutside[3]{0.f, 0.f, -30.f};
    const float nearInside[3]{0.f, 0.f, -60.f};
    const float farOutside[3]{0.f, 0.f, -680.f};
    Require(!frustum.TestSphere(nearOutside, 5.f), "near plane");
    Require(frustum.TestSphere(nearOutside, 21.f), "sphere crossing near plane");
    Require(frustum.TestSphere(nearInside, 5.f), "visible sphere");
    Require(!frustum.TestSphere(farOutside, 5.f), "far plane");
    const Matrix invalid{};
    frustum.Build(invalid.data(), Identity.data());
    Require(frustum.TestSphere(nearOutside, 5.f), "degenerate projection fails open");

    Grid grid;
    for (int y = 0; y < Vertices; ++y)
        for (int x = 0; x < Vertices; ++x)
            grid.height[y * Vertices + x] = static_cast<float>((x * 31 + y * 17) % 97);
    grid.height[224 * Vertices + 224] = 2550.f;
    grid.special.set(191 * Vertices + 176);
    const auto projection = Perspective(32.f / 9.f, 0.78f, 100.f, 3600.f, -0.17f);
    TerrainVisibility visibility;
    const Vec center{12800., 12750., 1300.};
    const int defaultCount = CheckMap(visibility, grid, projection, Look(center, 1.5, -0.9), {}, 3000.f);
    const int orbitalCount = CheckMap(visibility, grid, projection, Look(center, 0.5, -0.48), {50, 60, 400}, 3000.f);
    const int freeCount = CheckMap(visibility, grid, projection, Look({19950., 20850., 2000.}, 0.55, -0.01), {}, 3000.f);
    const int topCount = CheckMap(visibility, grid, projection, Look(center, 0.3, -std::numbers::pi / 2), {}, 3000.f);
    Require(defaultCount > 0 && defaultCount < Tiles * Tiles * 0.15, "representative narrow camera prunes >85%");
    Require(freeCount > 0, "high peak / near-horizontal free camera is retained");
    std::cout << "255x255 tiles, camera-visible candidates: default=" << defaultCount << ", orbital+grass=" <<
        orbitalCount << ", free/high=" << freeCount << ", top=" << topCount << '\n';

    auto summit = Look({20800., 22400., 3010.}, 0., 0.);
    CheckMap(visibility, grid, projection, summit, {}, 3000.f); // prime the chunk cache
    grid.height[224 * Vertices + 224] = 3010.f; // shared four-way chunk corner
    visibility.InvalidateVertex(224, 224);
    Require(CheckMap(visibility, grid, projection, summit, {}, 3000.f) >= 4, "shared corner invalidates all owners");
    grid.special.set(224 * Vertices + 224);
    grid.height[224 * Vertices + 224] = 0.f;
    visibility.InvalidateVertex(224, 224);
    Require(CheckMap(visibility, grid, projection, summit, {}, 3010.f) >= 4, "special height reaches chunk envelope");
    // Same cache; camera can move TW_HEIGHT dynamically without another rebuild.
    Require(CheckMap(visibility, grid, projection, summit, {}, 400.f) == 0, "special height consumed at test time");

    const auto edge = Look({25390., 25390., 500.}, 0.8, -1.2);
    Require(CheckMap(visibility, grid, projection, edge, {}, 3010.f) > 0, "last valid tile remains visible");
}

void TestAnimation()
{
    constexpr int side = 31;
    std::array<int, side * side> reference{};
    float referenceWind = 0.f;
    float referenceWater = 0.f;
    constexpr Render::Terrain::GrassMotion wind{60.f, 0.002, 50.f};
    for (int fps : {30, 60, 144, 240})
    {
        Render::Terrain::RippleClock clock;
        std::array<std::array<int, side * side>, 2> pages{};
        int page = 0;
        int ticks = 0;
        float windAtEnd = 0.f;
        float waterAtEnd = 0.f;
        pages[0][side * (side / 2) + side / 2] = 750;
        for (int frame = 0; frame <= fps * 2; ++frame)
        {
            const double ms = frame * (1000. / fps);
            clock.Advance(ms, [&](double tickMs) {
                ++ticks;
                if (tickMs == 400.)
                    pages[page][side * 9 + 9] += 540;
                page ^= 1;
                Render::Terrain::StepRipple<side>(pages[page].data(), pages[page ^ 1].data());
            });
            windAtEnd = wind.At(ms, 97);
            waterAtEnd = Render::Terrain::WaterScroll(ms, 40000.);
        }
        Require(ticks == 50, "two seconds always yield fifty 25Hz ticks");
        if (fps == 30)
        {
            reference = pages[page];
            referenceWind = windAtEnd;
            referenceWater = waterAtEnd;
        }
        Require(pages[page] == reference, "ripple solver equal across rates");
        Require(windAtEnd == referenceWind && waterAtEnd == referenceWater, "wind and water phase equal across rates");
    }
    Require(std::abs(Render::Terrain::WaterScroll(3.0e10 + 20000.25, 40000.) - 0.50000625f) < 1.0e-7f,
            "scroll survives uptime beyond signed integer milliseconds");
    Require(std::abs(wind.At(719999.99, 145) - wind.At(720000.01, 145)) < 0.01f,
            "continuous wind across old wrap");
    std::cout << "30/60/144/240 FPS: 50 fixed ripple ticks in 2 s, identical ripple grid / wind / scroll\n";
}

void TestGrassPaddingCache()
{
    // Matches _TextureIndex.h: BITMAP_MAPGRASS_BEGIN=30286, BITMAP_MAPGRASS=30287,
    // BITMAP_MAPGRASS_END=30316 (30 slots), BITMAP_WATER=30318, BITMAP_SKIN=30501.
    constexpr int mapGrassBegin = 30286;
    constexpr int mapGrass = 30287;
    constexpr int mapGrassEnd = mapGrassBegin + 30;
    constexpr int waterSlot = 30318;
    constexpr int skinSlot = 30501;
    constexpr int grassSlotCount = mapGrassEnd - mapGrass;

    std::array<float, 320> slotHeights{};
    const auto slotIndex = [](int slot) { return slot - mapGrass; };
    slotHeights[slotIndex(mapGrass)] = 64.f;
    slotHeights[slotIndex(mapGrass + 1)] = 48.f;
    slotHeights[slotIndex(mapGrassEnd)] = 512.f;
    slotHeights[slotIndex(waterSlot)] = 256.f;
    slotHeights[slotIndex(skinSlot)] = 512.f;

    int lookupCount = 0;
    int maxQueriedSlot = -1;
    const auto lookup = [&](int slot) -> float {
        ++lookupCount;
        if (slot > maxQueriedSlot)
            maxQueriedSlot = slot;
        const int idx = slotIndex(slot);
        if (idx < 0 || idx >= static_cast<int>(slotHeights.size()))
            return 0.f;
        return slotHeights[idx];
    };

    Render::Terrain::GrassPaddingCache cache;
    const float initialHeight = cache.MaxHeight(0, mapGrass, mapGrassEnd, lookup);
    Require(initialHeight == 128.f, "grass padding stays bounded to BITMAP_MAPGRASS slots");
    Require(lookupCount == grassSlotCount, "initial scan checks only valid grass slots");
    Require(maxQueriedSlot == mapGrassEnd - 1, "scan never aliases BITMAP_MAPGRASS_END or water/player slots");

    // Steady-state frame hits the cache with zero bitmap lookups.
    const float cachedHeight = cache.MaxHeight(0, mapGrass, mapGrassEnd, lookup);
    Require(cachedHeight == 128.f, "cached grass height is preserved on same world");
    Require(lookupCount == grassSlotCount, "cached grass padding performs zero per-frame lookups");

    // Switching active world invalidates the cache and picks up replacement/HD grass heights.
    slotHeights[slotIndex(mapGrass + 2)] = 192.f;
    const float switchedHeight = cache.MaxHeight(3, mapGrass, mapGrassEnd, lookup);
    Require(switchedHeight == 384.f, "map switch invalidates cache and reflects tall/HD grass");
    Require(lookupCount == grassSlotCount * 2, "map switch rescans bounded grass slots once");

    // Explicit invalidation refreshes the cache even when staying on the same world.
    slotHeights[slotIndex(mapGrass + 2)] = 96.f;
    cache.Invalidate();
    const float reloadedHeight = cache.MaxHeight(3, mapGrass, mapGrassEnd, lookup);
    Require(reloadedHeight == 192.f, "explicit invalidation refreshes grass height on same world");
    Require(lookupCount == grassSlotCount * 3, "explicit invalidation rescans bounded grass slots once");

    // Maps without grass textures safely cache 0.f with no subsequent lookups.
    slotHeights[slotIndex(mapGrass)] = 0.f;
    slotHeights[slotIndex(mapGrass + 1)] = 0.f;
    slotHeights[slotIndex(mapGrass + 2)] = 0.f;
    const float emptyHeight = cache.MaxHeight(10, mapGrass, mapGrassEnd, lookup);
    Require(emptyHeight == 0.f, "map without grass textures returns zero vertical padding");
    Require(cache.MaxHeight(10, mapGrass, mapGrassEnd, lookup) == 0.f, "zero grass height stays cached");
    Require(lookupCount == grassSlotCount * 4, "zero grass height avoids per-frame rescanning");

    // Low-angle camera visibility check: bounded padAbove (128) visits fewer tiles than aliased bloat (1024).
    Grid flatGrid;
    const auto projection = Perspective(16.f / 9.f, 0.78f, 100.f, 3600.f, 0.f);
    const auto lowAngleView = Look({12800., 12800., 180.}, 0.65, -0.05);
    TerrainVisibility visibility;
    const int boundedTiles = CheckMap(visibility, flatGrid, projection, lowAngleView, {50.f, 10.f, 128.f}, 0.f);
    const int bloatedTiles = CheckMap(visibility, flatGrid, projection, lowAngleView, {50.f, 10.f, 1024.f}, 0.f);
    Require(boundedTiles > 0 && boundedTiles < bloatedTiles,
            "bounded grass padding yields tighter visible tile counts than aliased 1024-unit height");
    std::cout << "Grass padding cache: slots=" << grassSlotCount << ", boundedTiles=" << boundedTiles
              << ", bloatedTiles=" << bloatedTiles << '\n';
}
} // namespace

int main()
{
    TestFrusta();
    TestAnimation();
    TestGrassPaddingCache();
}

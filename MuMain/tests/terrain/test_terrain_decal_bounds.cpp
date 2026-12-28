// Purpose: verify decal dimension guards, tight rotated bounds, UV clipping, and pixel parity.
// Entry points: doctest TEST_CASE suites for Render::Terrain::TerrainDecalBounds.
// Collaborators: Render/Terrain/TerrainDecalBounds.h.
// Invariant: clipped decal tiles reproduce every legacy visible pixel inside [0, 1] UV bounds.
#include "doctest.h"

#include "Render/Terrain/TerrainDecalBounds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <utility>
#include <vector>

namespace
{
using Render::Terrain::ComputeDecalTileUvs;
using Render::Terrain::ComputeDecalTransform;
using Render::Terrain::DecalTileUvs;
using Render::Terrain::HasValidBitmapExtent;
using Render::Terrain::IsTileOutsideUvBounds;

struct TileSubmission
{
    int tileX;
    int tileY;
    DecalTileUvs uvs;
};

DecalTileUvs ComputeLegacyTileUvs(
    float centerTileXf, float centerTileYf, float sizeX, float sizeY, float rotationDeg, int x, int y)
{
    const int mxi = static_cast<int>(centerTileXf);
    const int myi = static_cast<int>(centerTileYf);
    const float sizeMax = std::max(sizeX, sizeY);
    const float texU = (static_cast<float>(mxi) - centerTileXf) + 0.5f * sizeMax;
    const float texV = (static_cast<float>(myi) - centerTileYf) + 0.5f * sizeMax;
    const float texScale = 1.f / sizeMax;
    const float aspect = sizeX / sizeY;

    constexpr double kDegToRad = 3.14159265358979323846 * 2.0 / 360.0;
    const float angle = static_cast<float>(static_cast<double>(rotationDeg) * kDegToRad);
    const float cy = std::cos(angle);
    const float sy = std::sin(angle);

    const float xf = static_cast<float>(x);
    const float yf = static_cast<float>(y);
    const float p1[4][2] = {
        {(texU + xf) * texScale - 0.5f, (texV + yf) * texScale - 0.5f},
        {(texU + xf + 1.f) * texScale - 0.5f, (texV + yf) * texScale - 0.5f},
        {(texU + xf + 1.f) * texScale - 0.5f, (texV + yf + 1.f) * texScale - 0.5f},
        {(texU + xf) * texScale - 0.5f, (texV + yf + 1.f) * texScale - 0.5f},
    };

    DecalTileUvs p2{};
    for (int i = 0; i < 4; ++i)
    {
        p2[i][0] = (p1[i][0] * cy - p1[i][1] * sy) * aspect + 0.5f;
        p2[i][1] = (p1[i][0] * sy + p1[i][1] * cy) + 0.5f;
    }
    return p2;
}

bool QuadIntersectsUnitUvSquare(const DecalTileUvs& uvs)
{
    // Sample a fine interior grid on the bilinear tile quad; any point inside (0, 1)^2
    // means the tile has positive visible area inside the decal texture.
    constexpr int kSamples = 16;
    for (int sy = 0; sy < kSamples; ++sy)
    {
        const float ty = (static_cast<float>(sy) + 0.5f) / static_cast<float>(kSamples);
        for (int sx = 0; sx < kSamples; ++sx)
        {
            const float tx = (static_cast<float>(sx) + 0.5f) / static_cast<float>(kSamples);
            const float topU = uvs[0][0] + tx * (uvs[1][0] - uvs[0][0]);
            const float botU = uvs[3][0] + tx * (uvs[2][0] - uvs[3][0]);
            const float topV = uvs[0][1] + tx * (uvs[1][1] - uvs[0][1]);
            const float botV = uvs[3][1] + tx * (uvs[2][1] - uvs[3][1]);
            const float u = topU + ty * (botU - topU);
            const float v = topV + ty * (botV - topV);
            if (u > 0.f && u < 1.f && v > 0.f && v < 1.f)
                return true;
        }
    }
    return false;
}

std::vector<TileSubmission> CollectLegacyTiles(
    float centerTileXf, float centerTileYf, float sizeX, float sizeY, float rotationDeg)
{
    const int mxi = static_cast<int>(centerTileXf);
    const int myi = static_cast<int>(centerTileYf);
    const int legacyLimit = static_cast<int>(std::max(sizeX, sizeY)) + 1;
    std::vector<TileSubmission> tiles;
    for (int y = -legacyLimit; y <= legacyLimit; ++y)
    {
        for (int x = -legacyLimit; x <= legacyLimit; ++x)
        {
            tiles.push_back(TileSubmission{
                mxi + x,
                myi + y,
                ComputeLegacyTileUvs(centerTileXf, centerTileYf, sizeX, sizeY, rotationDeg, x, y),
            });
        }
    }
    return tiles;
}

std::vector<TileSubmission> CollectClippedTiles(
    float centerTileXf, float centerTileYf, float sizeX, float sizeY, float rotationDeg)
{
    const auto transform = ComputeDecalTransform(centerTileXf, centerTileYf, sizeX, sizeY, rotationDeg);
    REQUIRE(transform);
    std::vector<TileSubmission> tiles;
    const auto& bounds = transform->bounds;
    for (int y = bounds.minY; y <= bounds.maxY; ++y)
    {
        for (int x = bounds.minX; x <= bounds.maxX; ++x)
        {
            const auto uvs = ComputeDecalTileUvs(*transform, x, y);
            if (IsTileOutsideUvBounds(uvs))
                continue;
            tiles.push_back(TileSubmission{transform->centerTileX + x, transform->centerTileY + y, uvs});
        }
    }
    return tiles;
}

float SampleBorderedDecalTexture(float u, float v)
{
    // Alpha-bordered decal texture: zero outside [0, 1]^2, smooth radial pattern inside.
    if (u <= 0.f || u >= 1.f || v <= 0.f || v >= 1.f)
        return 0.f;
    const float du = u - 0.5f;
    const float dv = v - 0.5f;
    const float radiusSq = du * du + dv * dv;
    return std::max(0.f, 1.f - 4.f * radiusSq);
}

std::vector<float> RasterizeTiles(
    const std::vector<TileSubmission>& tiles, int gridOriginX, int gridOriginY, int gridSize, int subSamples)
{
    const int widthPx = gridSize * subSamples;
    std::vector<float> image(static_cast<std::size_t>(widthPx * widthPx), 0.f);
    for (const auto& tile : tiles)
    {
        const int localTileX = tile.tileX - gridOriginX;
        const int localTileY = tile.tileY - gridOriginY;
        if (localTileX < 0 || localTileY < 0 || localTileX >= gridSize || localTileY >= gridSize)
            continue;
        for (int sy = 0; sy < subSamples; ++sy)
        {
            const float ty = (static_cast<float>(sy) + 0.5f) / static_cast<float>(subSamples);
            for (int sx = 0; sx < subSamples; ++sx)
            {
                const float tx = (static_cast<float>(sx) + 0.5f) / static_cast<float>(subSamples);
                const float topU = tile.uvs[0][0] + tx * (tile.uvs[1][0] - tile.uvs[0][0]);
                const float botU = tile.uvs[3][0] + tx * (tile.uvs[2][0] - tile.uvs[3][0]);
                const float topV = tile.uvs[0][1] + tx * (tile.uvs[1][1] - tile.uvs[0][1]);
                const float botV = tile.uvs[3][1] + tx * (tile.uvs[2][1] - tile.uvs[3][1]);
                const float u = topU + ty * (botU - topU);
                const float v = topV + ty * (botV - topV);
                const int px = localTileX * subSamples + sx;
                const int py = localTileY * subSamples + sy;
                image[static_cast<std::size_t>(py * widthPx + px)] += SampleBorderedDecalTexture(u, v);
            }
        }
    }
    return image;
}
}  // namespace

TEST_CASE("Decal guards reject non-positive or non-finite dimensions and bitmap extents")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    CHECK(HasValidBitmapExtent(64.f, 64.f));
    CHECK(HasValidBitmapExtent(1.f, 256.f));
    CHECK_FALSE(HasValidBitmapExtent(0.f, 64.f));
    CHECK_FALSE(HasValidBitmapExtent(64.f, 0.f));
    CHECK_FALSE(HasValidBitmapExtent(-32.f, 64.f));
    CHECK_FALSE(HasValidBitmapExtent(nan, 64.f));
    CHECK_FALSE(HasValidBitmapExtent(64.f, inf));

    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, 0.f, 2.f, 0.f));
    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, 2.f, 0.f, 0.f));
    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, -1.f, 2.f, 0.f));
    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, 2.f, -0.5f, 0.f));
    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, nan, 2.f, 0.f));
    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, 2.f, inf, 0.f));
    CHECK_FALSE(ComputeDecalTransform(nan, 10.f, 2.f, 2.f, 0.f));
    CHECK_FALSE(ComputeDecalTransform(10.f, 10.f, 2.f, 2.f, inf));
}

TEST_CASE("UV clipping keeps full-tile spanning decals and boundary-touching tiles, drops strictly outside tiles")
{
    // A large decal can have all four tile corners outside [0, 1] on opposite sides.
    const DecalTileUvs spanningTile = {{
        {-0.25f, -0.10f},
        {1.30f, -0.10f},
        {1.30f, 1.20f},
        {-0.25f, 1.20f},
    }};
    CHECK_FALSE(IsTileOutsideUvBounds(spanningTile));

    // Boundary-touching tiles (exact 0.f or 1.f edge) are preserved conservatively.
    const DecalTileUvs touchingLeft = {{{-0.5f, 0.1f}, {0.f, 0.1f}, {0.f, 0.9f}, {-0.5f, 0.9f}}};
    const DecalTileUvs touchingRight = {{{1.f, 0.1f}, {1.5f, 0.1f}, {1.5f, 0.9f}, {1.f, 0.9f}}};
    const DecalTileUvs touchingBottom = {{{0.1f, -0.5f}, {0.9f, -0.5f}, {0.9f, 0.f}, {0.1f, 0.f}}};
    const DecalTileUvs touchingTop = {{{0.1f, 1.f}, {0.9f, 1.f}, {0.9f, 1.5f}, {0.1f, 1.5f}}};
    CHECK_FALSE(IsTileOutsideUvBounds(touchingLeft));
    CHECK_FALSE(IsTileOutsideUvBounds(touchingRight));
    CHECK_FALSE(IsTileOutsideUvBounds(touchingBottom));
    CHECK_FALSE(IsTileOutsideUvBounds(touchingTop));

    // Strictly outside on any single half-plane is clipped.
    const DecalTileUvs outsideLeft = {{{-0.6f, 0.1f}, {-0.01f, 0.1f}, {-0.01f, 0.9f}, {-0.6f, 0.9f}}};
    const DecalTileUvs outsideRight = {{{1.01f, 0.1f}, {1.6f, 0.1f}, {1.6f, 0.9f}, {1.01f, 0.9f}}};
    const DecalTileUvs outsideBottom = {{{0.1f, -0.6f}, {0.9f, -0.6f}, {0.9f, -0.01f}, {0.1f, -0.01f}}};
    const DecalTileUvs outsideTop = {{{0.1f, 1.01f}, {0.9f, 1.01f}, {0.9f, 1.6f}, {0.1f, 1.6f}}};
    CHECK(IsTileOutsideUvBounds(outsideLeft));
    CHECK(IsTileOutsideUvBounds(outsideRight));
    CHECK(IsTileOutsideUvBounds(outsideBottom));
    CHECK(IsTileOutsideUvBounds(outsideTop));
}

TEST_CASE("Tight rotated bounds preserve every visible legacy tile across sizes, aspects, and rotations")
{
    struct DecalCase
    {
        float centerX;
        float centerY;
        float sizeX;
        float sizeY;
        float rotationDeg;
    };

    const std::vector<DecalCase> cases = {
        {20.5f, 20.5f, 2.f, 2.f, 0.f},
        {20.5f, 20.5f, 5.f, 5.f, 30.f},
        {20.25f, 20.75f, 10.f, 10.f, 45.f},
        {20.0f, 20.0f, 15.f, 15.f, 0.f},
        {20.33f, 20.67f, 15.f, 15.f, 67.5f},
        {20.5f, 20.5f, 8.f, 3.f, 37.f},
        {20.1f, 20.9f, 3.f, 6.f, 52.f},
        {20.5f, 20.5f, 0.4f, 0.4f, 15.f},
        {20.0f, 20.0f, 0.4f, 0.4f, 45.f},
        {20.99f, 20.01f, 4.5f, 2.25f, 123.4f},
    };

    for (const auto& testCase : cases)
    {
        const auto legacy = CollectLegacyTiles(
            testCase.centerX, testCase.centerY, testCase.sizeX, testCase.sizeY, testCase.rotationDeg);
        const auto clipped = CollectClippedTiles(
            testCase.centerX, testCase.centerY, testCase.sizeX, testCase.sizeY, testCase.rotationDeg);

        CHECK(clipped.size() <= legacy.size());

        std::map<std::pair<int, int>, DecalTileUvs> clippedByTile;
        for (const auto& tile : clipped)
            clippedByTile[{tile.tileX, tile.tileY}] = tile.uvs;

        for (const auto& legacyTile : legacy)
        {
            if (!QuadIntersectsUnitUvSquare(legacyTile.uvs))
                continue;
            const auto it = clippedByTile.find({legacyTile.tileX, legacyTile.tileY});
            REQUIRE(it != clippedByTile.end());
            for (int c = 0; c < 4; ++c)
            {
                CHECK(it->second[c][0] == doctest::Approx(legacyTile.uvs[c][0]).epsilon(1e-5f));
                CHECK(it->second[c][1] == doctest::Approx(legacyTile.uvs[c][1]).epsilon(1e-5f));
            }
        }
    }
}

TEST_CASE("Tight bounds cut square decal tile volume to the expected footprint")
{
    const auto size2Legacy = CollectLegacyTiles(30.5f, 30.5f, 2.f, 2.f, 0.f);
    const auto size2Clipped = CollectClippedTiles(30.5f, 30.5f, 2.f, 2.f, 0.f);
    CHECK(size2Clipped.size() == 9);
    CHECK(size2Legacy.size() == 49);

    const auto size15Legacy = CollectLegacyTiles(30.0f, 30.0f, 15.f, 15.f, 0.f);
    const auto size15Clipped = CollectClippedTiles(30.0f, 30.0f, 15.f, 15.f, 0.f);
    CHECK(size15Clipped.size() == 256);
    CHECK(size15Legacy.size() == 1089);
}

TEST_CASE("Fixed-camera seeded pixel rasterization matches legacy output for terrain and water scales")
{
    std::uint32_t seed = 0x51A7BEEFu;
    auto nextFloat = [&seed]() -> float {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 8) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    };

    constexpr int kGridOrigin = 10;
    constexpr int kGridSize = 32;
    constexpr int kSubSamples = 4;

    for (int sample = 0; sample < 24; ++sample)
    {
        const float scaleFactor = (sample % 2 == 0) ? 1.f : 2.f;  // Terrain (1x) vs Water (2x)
        const float centerX = 24.f + nextFloat() * 4.f * scaleFactor * 0.5f;
        const float centerY = 24.f + nextFloat() * 4.f * scaleFactor * 0.5f;
        const float sizeX = 1.f + nextFloat() * 11.f;
        const float sizeY = 1.f + nextFloat() * 11.f;
        const float rotationDeg = nextFloat() * 360.f;

        const auto legacy = CollectLegacyTiles(centerX, centerY, sizeX, sizeY, rotationDeg);
        const auto clipped = CollectClippedTiles(centerX, centerY, sizeX, sizeY, rotationDeg);

        const auto legacyPixels = RasterizeTiles(legacy, kGridOrigin, kGridOrigin, kGridSize, kSubSamples);
        const auto clippedPixels = RasterizeTiles(clipped, kGridOrigin, kGridOrigin, kGridSize, kSubSamples);

        REQUIRE(legacyPixels.size() == clippedPixels.size());
        int diffPixels = 0;
        for (std::size_t i = 0; i < legacyPixels.size(); ++i)
        {
            if (std::fabs(legacyPixels[i] - clippedPixels[i]) > 1e-5f)
                ++diffPixels;
        }
        CHECK(diffPixels == 0);
    }
}

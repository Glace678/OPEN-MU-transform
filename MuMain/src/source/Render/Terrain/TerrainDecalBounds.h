// Purpose: guard decal extents and compute tight rotated tile bounds and UV clipping.
// Entry points: HasValidBitmapExtent, ComputeDecalTransform, ComputeDecalTileUvs, IsTileOutsideUvBounds.
// Collaborators: TerrainDecals.cpp and CSWaterTerrain.cpp.
// Invariant: corner UV order and rotation match AngleMatrix/VectorRotate with Aspect applied to U.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace Render::Terrain
{
struct DecalTileBounds
{
    int minX;
    int maxX;
    int minY;
    int maxY;
};

struct DecalTransform
{
    int centerTileX;
    int centerTileY;
    float texU;
    float texV;
    float texScale;
    float aspect;
    float cosAngle;
    float sinAngle;
    DecalTileBounds bounds;
};

using DecalTileUvs = std::array<std::array<float, 2>, 4>;

[[nodiscard]] inline bool HasValidBitmapExtent(float widthPx, float heightPx) noexcept
{
    return std::isfinite(widthPx) && std::isfinite(heightPx) && widthPx > 0.f && heightPx > 0.f;
}

[[nodiscard]] inline std::optional<DecalTransform> ComputeDecalTransform(
    float centerTileXf, float centerTileYf, float sizeX, float sizeY, float rotationDeg) noexcept
{
    if (!std::isfinite(centerTileXf) || !std::isfinite(centerTileYf) || !std::isfinite(rotationDeg) ||
        !std::isfinite(sizeX) || !std::isfinite(sizeY) || sizeX <= 0.f || sizeY <= 0.f)
    {
        return std::nullopt;
    }

    const int centerTileX = static_cast<int>(centerTileXf);
    const int centerTileY = static_cast<int>(centerTileYf);
    const float fracX = centerTileXf - static_cast<float>(centerTileX);
    const float fracY = centerTileYf - static_cast<float>(centerTileY);

    const float sizeMax = std::max(sizeX, sizeY);
    const float texScale = 1.f / sizeMax;
    const float aspect = sizeX / sizeY;

    // Match AngleMatrix(0, 0, rotationDeg): Q_PI * 2 / 360.
    constexpr double kDegToRad = 3.14159265358979323846 * 2.0 / 360.0;
    const float angleRad = static_cast<float>(static_cast<double>(rotationDeg) * kDegToRad);
    const float cosAngle = std::cos(angleRad);
    const float sinAngle = std::sin(angleRad);

    // Invert the UV map to find the [0, 1]^2 UV box's half-extents in tile space:
    // |r_x| <= 0.5 / aspect and |r_y| <= 0.5, scaled by sizeMax and rotated back.
    const float halfLocalX = 0.5f * sizeMax / aspect;
    const float halfLocalY = 0.5f * sizeMax;
    const float absCos = std::fabs(cosAngle);
    const float absSin = std::fabs(sinAngle);
    const float extentX = absCos * halfLocalX + absSin * halfLocalY;
    const float extentY = absSin * halfLocalX + absCos * halfLocalY;

    // Clamp to the legacy [-legacyLimit, +legacyLimit] span so degenerate tiny-SizeX ratios
    // cannot explode iteration count beyond what the legacy loop could ever emit.
    const float clampedSizeMax = std::min(sizeMax, static_cast<float>(std::numeric_limits<int>::max() - 2));
    const int legacyLimit = static_cast<int>(clampedSizeMax) + 1;

    const int minX = std::max(-legacyLimit, static_cast<int>(std::floor(fracX - extentX)));
    const int maxX = std::max(minX, std::min(legacyLimit, static_cast<int>(std::ceil(fracX + extentX)) - 1));
    const int minY = std::max(-legacyLimit, static_cast<int>(std::floor(fracY - extentY)));
    const int maxY = std::max(minY, std::min(legacyLimit, static_cast<int>(std::ceil(fracY + extentY)) - 1));

    return DecalTransform{
        centerTileX,
        centerTileY,
        (static_cast<float>(centerTileX) - centerTileXf) + 0.5f * sizeMax,
        (static_cast<float>(centerTileY) - centerTileYf) + 0.5f * sizeMax,
        texScale,
        aspect,
        cosAngle,
        sinAngle,
        DecalTileBounds{minX, maxX, minY, maxY},
    };
}

[[nodiscard]] inline DecalTileUvs ComputeDecalTileUvs(
    const DecalTransform& transform, int tileOffsetX, int tileOffsetY) noexcept
{
    const float x = static_cast<float>(tileOffsetX);
    const float y = static_cast<float>(tileOffsetY);
    const float rawU[4] = {
        (transform.texU + x) * transform.texScale - 0.5f,
        (transform.texU + x + 1.f) * transform.texScale - 0.5f,
        (transform.texU + x + 1.f) * transform.texScale - 0.5f,
        (transform.texU + x) * transform.texScale - 0.5f,
    };
    const float rawV[4] = {
        (transform.texV + y) * transform.texScale - 0.5f,
        (transform.texV + y) * transform.texScale - 0.5f,
        (transform.texV + y + 1.f) * transform.texScale - 0.5f,
        (transform.texV + y + 1.f) * transform.texScale - 0.5f,
    };

    DecalTileUvs uvs{};
    for (int i = 0; i < 4; ++i)
    {
        const float rotatedU = rawU[i] * transform.cosAngle - rawV[i] * transform.sinAngle;
        const float rotatedV = rawU[i] * transform.sinAngle + rawV[i] * transform.cosAngle;
        uvs[i][0] = rotatedU * transform.aspect + 0.5f;
        uvs[i][1] = rotatedV + 0.5f;
    }
    return uvs;
}

[[nodiscard]] inline bool IsTileOutsideUvBounds(const DecalTileUvs& uvs) noexcept
{
    float minU = uvs[0][0];
    float maxU = uvs[0][0];
    float minV = uvs[0][1];
    float maxV = uvs[0][1];
    for (int i = 1; i < 4; ++i)
    {
        minU = std::min(minU, uvs[i][0]);
        maxU = std::max(maxU, uvs[i][0]);
        minV = std::min(minV, uvs[i][1]);
        maxV = std::max(maxV, uvs[i][1]);
    }
    // Reject only when all four corners lie strictly on the same outside half-plane,
    // so a tile completely spanned by a larger decal's UV box is never dropped.
    return maxU < 0.f || minU > 1.f || maxV < 0.f || minV > 1.f;
}
}  // namespace Render::Terrain

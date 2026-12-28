// Purpose: derive finite tile UV steps from the logical bitmap extent, not its HD backing size.
// Entry: legacy face setup and shader bucket material selection. Missing dimensions have no UV scale.
#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

namespace Render::Terrain
{
struct TileUvScale
{
    float u;
    float v;
};

enum class TileUvDensity { Standard, CompactWater };

[[nodiscard]] inline std::optional<TileUvScale> MeasureTileUv(
    std::uint32_t texture, float widthPx, float heightPx, TileUvDensity density)
{
    // A logical bitmap is at least one pixel wide and high. An unbound texture cannot be sampled.
    if (texture == 0 || !std::isfinite(widthPx) || !std::isfinite(heightPx) || widthPx < 1.f || heightPx < 1.f)
        return std::nullopt;
    constexpr float TerrainTileTexels = 64.f;
    constexpr float CompactWaterTileTexels = 16.f;
    const float tileTexels = density == TileUvDensity::CompactWater ? CompactWaterTileTexels : TerrainTileTexels;
    return TileUvScale{tileTexels / widthPx, tileTexels / heightPx};
}

struct TileUvLayer
{
    std::uint32_t texture;
    TileUvScale scale;
    bool scrollWater;
};

struct TileUvLayers
{
    TileUvLayer base;
    TileUvLayer overlay;
};

[[nodiscard]] inline std::optional<TileUvLayers> ResolveTileUvLayers(
    const std::optional<TileUvLayer>& base, const std::optional<TileUvLayer>& overlay)
{
    if (!base && !overlay)
        return std::nullopt;
    // Sampling the surviving layer twice preserves coverage across all vertex alphas.
    return TileUvLayers{base ? *base : *overlay, overlay ? *overlay : *base};
}

struct TileBucketKey
{
    std::uint32_t texBase = 0;
    std::uint32_t texOverlay = 0;
    bool baseIsWater = false;
    bool overlayIsWater = false;
    TileUvDensity overlayDensity = TileUvDensity::Standard;
    bool additiveOverlay = false;

    bool operator==(const TileBucketKey& other) const = default;
};

struct ShaderTileMaterialInput
{
    int layer1 = 0;
    int layer2 = 0;
    bool allCornersOpaque = false;
    bool anyCornerHasAlpha = false;
    bool isAtlansWaterMap = false;
    bool isLavaWaterMap = false;
    int atlansWaterTexture = 0;
};

struct ShaderTileMaterialPlan
{
    int baseTexture = 0;
    int overlayTexture = 0;
    bool baseIsWater = false;
    bool overlayIsWater = false;
    TileUvDensity overlayDensity = TileUvDensity::Standard;
    bool additiveOverlay = false;
};

[[nodiscard]] inline ShaderTileMaterialPlan PlanShaderTileMaterial(const ShaderTileMaterialInput& input)
{
    ShaderTileMaterialPlan plan{};
    plan.baseTexture = input.layer1;
    plan.overlayTexture = input.layer2;
    plan.baseIsWater = !input.allCornersOpaque &&
                       (input.layer1 == 5 || (input.layer1 == 11 && input.isLavaWaterMap));

    const bool atlansWaterOverlay = input.isAtlansWaterMap && input.layer2 == 5 && input.anyCornerHasAlpha;
    if (atlansWaterOverlay)
    {
        // Legacy DrawLegacyTerrainTile draws the seabed first (Layer2 on fully opaque corners, Layer1
        // otherwise) and then overlays animated water with 16-texel compact UVs and additive blending.
        plan.baseTexture = input.allCornersOpaque ? input.layer2 : input.layer1;
        plan.overlayTexture = input.atlansWaterTexture;
        plan.overlayIsWater = false;
        plan.overlayDensity = TileUvDensity::CompactWater;
        plan.additiveOverlay = true;
        return plan;
    }

    plan.overlayIsWater = plan.baseIsWater && (input.layer2 == 5);
    if (input.allCornersOpaque)
    {
        plan.baseTexture = plan.overlayTexture;
    }
    else if (!input.anyCornerHasAlpha)
    {
        plan.overlayTexture = plan.baseTexture;
        plan.overlayIsWater = plan.baseIsWater;
    }
    return plan;
}
}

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

constexpr float StandardWaterWindScale = 0.002f;
constexpr float CompactWaterWindScale  = 0.008f;

[[nodiscard]] constexpr float WaterWindScale(TileUvDensity density)
{
    return density == TileUvDensity::CompactWater ? CompactWaterWindScale : StandardWaterWindScale;
}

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
}

// Purpose: cache Kalima water vertices, normals and draw attributes.
// Entry points: WaterSurfaceMesh::Prepare and read-only buffer accessors.
// Collaborators: CSWaterTerrain, its ripple pages and the immediate renderer.
// Invariant: only the simulation prepares the mesh; draws observe a complete snapshot.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "WaterTerrainConstants.h"

namespace Render::Terrain
{
class WaterSurfaceMesh
{
public:
    static constexpr std::size_t VertexCount = MAX_WATER_GRID * MAX_WATER_GRID;
    static constexpr std::size_t IndexCount = (MAX_WATER_GRID - 1) * (MAX_WATER_GRID - 1) * 6;
    static constexpr std::size_t RippleCellCount = WATER_TERRAIN_SIZE * WATER_TERRAIN_SIZE;

    using Vec3 = std::array<float, 3>;
    using RipplePage = std::span<const int, RippleCellCount>;
    struct HeightPages
    {
        RipplePage ripple;
        RipplePage ambientPrimary;
        RipplePage ambientSecondary;
    };
    struct Vertex
    {
        Vec3 position;
        Vec3 normal;
        float u;
        float v;
        float light;
    };
    struct Origin
    {
        int x;
        int y;

        bool operator==(const Origin&) const = default;
    };

    bool Prepare(Origin origin, std::uint64_t heightGeneration, HeightPages pages) noexcept;
    [[nodiscard]] bool Ready() const noexcept { return _key.has_value(); }
    [[nodiscard]] const std::array<Vertex, VertexCount>& Vertices() const noexcept { return _vertices; }
    [[nodiscard]] static const std::array<std::uint16_t, IndexCount>& Indices() noexcept;

private:
    struct Key
    {
        Origin origin;
        std::uint64_t heightGeneration;

        bool operator==(const Key&) const = default;
    };

    void SetPositions(Origin origin, HeightPages pages) noexcept;
    void AccumulateNormals() noexcept;
    void SetDrawAttributes() noexcept;

    std::optional<Key> _key;
    std::array<Vertex, VertexCount> _vertices{};
};
}

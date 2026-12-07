// Purpose: construct Kalima water buffers from the current simulation pages.
// Entry points: WaterSurfaceMesh::Prepare and WaterSurfaceMesh::Indices.
// Collaborators: CSWaterTerrain and the renderer's triangle submission.
// Invariant: triangle winding is stable and every committed normal is a unit vector.
#include "WaterSurfaceMesh.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Render::Terrain
{
namespace
{
constexpr float BaseWaterHeight = 350.0f;
constexpr int DrawOriginOffsetX = -MAX_WATER_GRID / 2 - 4;
constexpr int DrawOriginOffsetY = -MAX_WATER_GRID / 2 + 6;
static_assert(WaterSurfaceMesh::VertexCount - 1 <= std::numeric_limits<std::uint16_t>::max());

constexpr std::size_t Index(int x, int y) noexcept
{
    return static_cast<std::size_t>(x + y * MAX_WATER_GRID);
}

constexpr std::array<std::uint16_t, 6> CellIndices(int x, int y) noexcept
{
    const auto first = static_cast<std::uint16_t>(Index(x, y));
    const auto right = static_cast<std::uint16_t>(first + 1);
    const auto below = static_cast<std::uint16_t>(first + MAX_WATER_GRID);
    const auto diagonal = static_cast<std::uint16_t>(below + 1);
    if ((x & 1) == (y & 1))
        return {first, right, diagonal, first, diagonal, below};

    return {first, right, below, right, diagonal, below};
}

constexpr auto BuildIndices()
{
    std::array<std::uint16_t, WaterSurfaceMesh::IndexCount> indices{};
    auto next = indices.begin();
    for (int y = 0; y < MAX_WATER_GRID - 1; ++y)
    {
        for (int x = 0; x < MAX_WATER_GRID - 1; ++x)
        {
            const auto cell = CellIndices(x, y);
            next = std::copy(cell.begin(), cell.end(), next);
        }
    }
    return indices;
}

constexpr auto TriangleIndices = BuildIndices();

float SampleHeight(int x, int y, WaterSurfaceMesh::HeightPages pages) noexcept
{
    if (x < 0 || y < 0 || x >= WATER_TERRAIN_SIZE || y >= WATER_TERRAIN_SIZE)
        return BaseWaterHeight;

    const auto cell = static_cast<std::size_t>(x + y * WATER_TERRAIN_SIZE);
    const float ambient = (static_cast<float>(pages.ambientPrimary[cell]) +
                           static_cast<float>(pages.ambientSecondary[cell])) * 0.5f;
    return BaseWaterHeight + (static_cast<float>(pages.ripple[cell]) + ambient) * 0.5f;
}

using Vec3 = WaterSurfaceMesh::Vec3;

Vec3 Normalize(Vec3 v) noexcept
{
    const float length = std::hypot(v[0], v[1], v[2]);
    if (length <= 0.0f || !std::isfinite(length))
        return {0.0f, 0.0f, 1.0f};

    for (auto& axis : v)
        axis /= length;

    return v;
}

Vec3 TriangleNormal(const Vec3& a, const Vec3& b, const Vec3& c) noexcept
{
    const Vec3 ab{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const Vec3 ac{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    return Normalize({ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2],
                      ab[0] * ac[1] - ab[1] * ac[0]});
}

void AddNormal(Vec3& sum, const Vec3& normal) noexcept
{
    for (std::size_t axis = 0; axis < sum.size(); ++axis)
        sum[axis] += normal[axis];
}
}

const std::array<std::uint16_t, WaterSurfaceMesh::IndexCount>& WaterSurfaceMesh::Indices() noexcept
{
    return TriangleIndices;
}

bool WaterSurfaceMesh::Prepare(Origin origin, std::uint64_t heightGeneration, HeightPages pages) noexcept
{
    const Key key{origin, heightGeneration};
    if (_key == key)
        return false;

    SetPositions(origin, pages);
    AccumulateNormals();
    SetDrawAttributes();
    _key = key;
    return true;
}

void WaterSurfaceMesh::SetPositions(Origin origin, HeightPages pages) noexcept
{
    for (int offY = 0; offY < MAX_WATER_GRID; ++offY)
    {
        const int y = origin.y + DrawOriginOffsetY + offY;
        for (int offX = 0; offX < MAX_WATER_GRID; ++offX)
        {
            const int x = origin.x + DrawOriginOffsetX + offX;
            auto& vertex = _vertices[Index(offX, offY)];
            vertex.position = {static_cast<float>(x) * WAVE_SCALE, static_cast<float>(y) * WAVE_SCALE,
                               SampleHeight(x, y, pages)};
            vertex.normal = {};
        }
    }
}

void WaterSurfaceMesh::AccumulateNormals() noexcept
{
    for (std::size_t i = 0; i < TriangleIndices.size(); i += 3)
    {
        auto& a = _vertices[TriangleIndices[i]];
        auto& b = _vertices[TriangleIndices[i + 1]];
        auto& c = _vertices[TriangleIndices[i + 2]];
        const auto normal = TriangleNormal(a.position, b.position, c.position);
        AddNormal(a.normal, normal);
        AddNormal(b.normal, normal);
        AddNormal(c.normal, normal);
    }

    for (auto& vertex : _vertices)
        vertex.normal = Normalize(vertex.normal);
}

void WaterSurfaceMesh::SetDrawAttributes() noexcept
{
    for (int y = 0; y < MAX_WATER_GRID; ++y)
    {
        for (int x = 0; x < MAX_WATER_GRID; ++x)
        {
            auto& vertex = _vertices[Index(x, y)];
            constexpr int lastInterior = MAX_WATER_GRID - 2;
            const auto source = Index(std::clamp(x, 1, lastInterior), std::clamp(y, 1, lastInterior));
            vertex.normal = _vertices[source].normal;
            vertex.u = vertex.normal[1] * 0.5f + 0.5f;
            vertex.v = vertex.normal[2] * 0.5f + 0.1f;
            vertex.light = 1.0f - (vertex.normal[0] - vertex.normal[1] + vertex.normal[2]);
        }
    }
}
}

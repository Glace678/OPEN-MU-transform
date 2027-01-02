// 职责：在线性时间内为网格三角形构建有向边邻接索引。
// 入口：BMD 加载（ReadMesh）与 BMD::FindNearTriangle。
// 不变量：开放边界、退化三角形与非流形边均保留 -1，永不写入越界三角形下标。
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <unordered_map>

namespace Render::Models
{
namespace Detail
{
constexpr int kTriangleEdges = 3;
constexpr int kEdgeSlots = 4;

struct DirectedEdgeEntry
{
    short triangle = -1;
    bool  ambiguous = false;
};

inline std::uint32_t PackDirectedEdge(short fromVertex, short toVertex)
{
    const auto hi = static_cast<std::uint32_t>(static_cast<std::uint16_t>(fromVertex));
    const auto lo = static_cast<std::uint32_t>(static_cast<std::uint16_t>(toVertex));
    return (hi << 16) | lo;
}

template <class Triangle>
bool HasValidNonDegenerateCorners(const Triangle& triangle, int vertexCount)
{
    const short v0 = triangle.VertexIndex[0];
    const short v1 = triangle.VertexIndex[1];
    const short v2 = triangle.VertexIndex[2];
    if (v0 < 0 || v1 < 0 || v2 < 0)
        return false;
    if (v0 >= vertexCount || v1 >= vertexCount || v2 >= vertexCount)
        return false;
    return v0 != v1 && v1 != v2 && v2 != v0;
}

template <class Triangle>
void RegisterTriangleEdges(const Triangle& triangle, short triangleIndex,
                           std::unordered_map<std::uint32_t, DirectedEdgeEntry>& edgeMap)
{
    for (int edge = 0; edge < kTriangleEdges; ++edge)
    {
        const short fromVertex = triangle.VertexIndex[edge];
        const short toVertex = triangle.VertexIndex[(edge + 1) % kTriangleEdges];
        const std::uint32_t key = PackDirectedEdge(fromVertex, toVertex);
        auto [it, inserted] = edgeMap.emplace(key, DirectedEdgeEntry{triangleIndex, false});
        if (!inserted)
            it->second.ambiguous = true;
    }
}

template <class Triangle>
void MatchTriangleNeighbors(Triangle& triangle, short triangleIndex,
                            const std::unordered_map<std::uint32_t, DirectedEdgeEntry>& edgeMap)
{
    for (int edge = 0; edge < kTriangleEdges; ++edge)
    {
        const short fromVertex = triangle.VertexIndex[edge];
        const short toVertex = triangle.VertexIndex[(edge + 1) % kTriangleEdges];
        const auto selfIt = edgeMap.find(PackDirectedEdge(fromVertex, toVertex));
        if (selfIt == edgeMap.end() || selfIt->second.ambiguous)
            continue;
        const auto oppIt = edgeMap.find(PackDirectedEdge(toVertex, fromVertex));
        if (oppIt == edgeMap.end() || oppIt->second.ambiguous || oppIt->second.triangle == triangleIndex)
            continue;
        triangle.EdgeTriangleIndex[edge] = oppIt->second.triangle;
    }
}
} // namespace Detail

template <class Triangle>
void PopulateTriangleAdjacency(Triangle* triangles, int triangleCount, int vertexCount)
{
    if (!triangles || triangleCount <= 0)
        return;
    const int boundedCount = std::min<int>(triangleCount, std::numeric_limits<short>::max());
    for (int index = 0; index < boundedCount; ++index)
        std::fill_n(triangles[index].EdgeTriangleIndex, Detail::kEdgeSlots, short{-1});
    if (vertexCount <= 0)
        return;

    std::unordered_map<std::uint32_t, Detail::DirectedEdgeEntry> edgeMap;
    edgeMap.reserve(static_cast<std::size_t>(boundedCount) * Detail::kTriangleEdges);
    for (int index = 0; index < boundedCount; ++index)
    {
        if (!Detail::HasValidNonDegenerateCorners(triangles[index], vertexCount))
            continue;
        Detail::RegisterTriangleEdges(triangles[index], static_cast<short>(index), edgeMap);
    }
    for (int index = 0; index < boundedCount; ++index)
    {
        if (!Detail::HasValidNonDegenerateCorners(triangles[index], vertexCount))
            continue;
        Detail::MatchTriangleNeighbors(triangles[index], static_cast<short>(index), edgeMap);
    }
}
} // namespace Render::Models

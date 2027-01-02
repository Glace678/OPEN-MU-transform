// 职责：独立 C++20 回归测试，覆盖 BMD 三角形邻接构建与轮廓边缓冲复用契约。
// 入口：ctest 目标 bmd_adjacency_and_side_hair_contract。
// 不变量：闭合网格、开放 800 三角形面片、退化三角形、非流形边与空边表均满足边界安全。
#include "Render/Models/MeshAdjacency.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
struct SyntheticTriangle
{
    char  Polygon = 3;
    short VertexIndex[4]{-1, -1, -1, -1};
    short NormalIndex[4]{0, 0, 0, 0};
    short TexCoordIndex[4]{0, 0, 0, 0};
    short EdgeTriangleIndex[4]{-1, -1, -1, -1};
    bool  Front = false;
};

struct SyntheticEdge
{
    short vertexIndex[2]{0, 0};
    short meshIndex = 0;
    short normalIndex[2]{0, 0};
};

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BMD adjacency contract: %s\n", message);
    return condition;
}

SyntheticTriangle MakeTriangle(short v0, short v1, short v2, bool front = true)
{
    SyntheticTriangle tri{};
    tri.Polygon = 3;
    tri.VertexIndex[0] = v0;
    tri.VertexIndex[1] = v1;
    tri.VertexIndex[2] = v2;
    tri.Front = front;
    return tri;
}

int CollectSilhouetteEdges(const std::vector<SyntheticTriangle>& triangles, std::vector<SyntheticEdge>& buffer)
{
    buffer.clear();
    const int count = static_cast<int>(triangles.size());
    const std::size_t maxEdges = static_cast<std::size_t>(count) * 3;
    if (buffer.capacity() < maxEdges)
        buffer.reserve(maxEdges);
    for (int triIndex = 0; triIndex < count; ++triIndex)
    {
        const auto& tri = triangles[triIndex];
        if (!tri.Front)
            continue;
        for (int edge = 0; edge < 3; ++edge)
        {
            const short neighbor = tri.EdgeTriangleIndex[edge];
            if (neighbor >= 0 && neighbor < count && triangles[neighbor].Front)
                continue;
            buffer.push_back(SyntheticEdge{
                {tri.VertexIndex[edge], tri.VertexIndex[(edge + 1) % 3]},
                1,
                {tri.NormalIndex[edge], tri.NormalIndex[(edge + 1) % 3]},
            });
        }
    }
    return static_cast<int>(buffer.size());
}

bool TestClosedTetrahedron()
{
    // Consistently oriented closed tetrahedron: 4 vertices, 4 triangles, 0 boundary edges.
    std::vector<SyntheticTriangle> mesh = {
        MakeTriangle(0, 2, 1, true),
        MakeTriangle(0, 1, 3, true),
        MakeTriangle(1, 2, 3, true),
        MakeTriangle(2, 0, 3, true),
    };
    Render::Models::PopulateTriangleAdjacency(mesh.data(), static_cast<int>(mesh.size()), 4);
    for (int t = 0; t < 4; ++t)
    {
        for (int e = 0; e < 3; ++e)
        {
            const short n = mesh[t].EdgeTriangleIndex[e];
            if (!Check(n >= 0 && n < 4 && n != t, "closed mesh has missing or self neighbor"))
                return false;
            bool symmetric = false;
            for (int ne = 0; ne < 3; ++ne)
                symmetric = symmetric || (mesh[n].EdgeTriangleIndex[ne] == t);
            if (!Check(symmetric, "closed mesh adjacency is not symmetric"))
                return false;
        }
        if (!Check(mesh[t].EdgeTriangleIndex[3] == -1, "fourth edge slot must remain -1"))
            return false;
    }

    std::vector<SyntheticEdge> edges;
    if (!Check(CollectSilhouetteEdges(mesh, edges) == 0, "all-front closed mesh emitted silhouette edges"))
        return false;
    mesh[1].Front = mesh[2].Front = mesh[3].Front = false;
    return Check(CollectSilhouetteEdges(mesh, edges) == 3, "single front face on tetrahedron must emit 3 edges");
}

bool TestOpen800TrianglePatch()
{
    constexpr int kGridCells = 20;
    constexpr int kRowVertices = kGridCells + 1;
    constexpr int kVertexCount = kRowVertices * kRowVertices;
    std::vector<SyntheticTriangle> patch;
    patch.reserve(kGridCells * kGridCells * 2);
    for (int y = 0; y < kGridCells; ++y)
    {
        for (int x = 0; x < kGridCells; ++x)
        {
            const auto v00 = static_cast<short>(y * kRowVertices + x);
            const auto v10 = static_cast<short>(v00 + 1);
            const auto v01 = static_cast<short>(v00 + kRowVertices);
            const auto v11 = static_cast<short>(v01 + 1);
            patch.push_back(MakeTriangle(v00, v10, v11, true));
            patch.push_back(MakeTriangle(v00, v11, v01, true));
        }
    }
    if (!Check(patch.size() == 800, "patch must have 800 triangles"))
        return false;

    std::vector<SyntheticEdge> edges;
    if (!Check(CollectSilhouetteEdges(patch, edges) == 2400, "unpopulated patch must emit 2400 edges"))
        return false;

    Render::Models::PopulateTriangleAdjacency(patch.data(), static_cast<int>(patch.size()), kVertexCount);
    const std::size_t stableCapacity = edges.capacity();
    const int culledCount = CollectSilhouetteEdges(patch, edges);
    if (!Check(culledCount == 80, "populated 20x20 patch must emit exactly 80 boundary edges"))
        return false;
    return Check(edges.capacity() == stableCapacity, "reused edge buffer must retain capacity");
}

bool TestDegenerateTriangles()
{
    std::vector<SyntheticTriangle> mesh = {
        MakeTriangle(0, 1, 2, true),
        MakeTriangle(2, 1, 3, true),
        MakeTriangle(0, 0, 1, true),  // repeated vertex
        MakeTriangle(1, 2, 2, true),  // repeated vertex
        MakeTriangle(-1, 0, 1, true), // negative vertex index
        MakeTriangle(0, 1, 4, true),  // out-of-range vertex index
    };
    Render::Models::PopulateTriangleAdjacency(mesh.data(), static_cast<int>(mesh.size()), 4);
    if (!Check(mesh[0].EdgeTriangleIndex[1] == 1 && mesh[1].EdgeTriangleIndex[0] == 0,
               "valid pair broken by degenerate triangles"))
        return false;
    for (int t = 2; t < 6; ++t)
    {
        for (int e = 0; e < 4; ++e)
        {
            if (!Check(mesh[t].EdgeTriangleIndex[e] == -1, "degenerate triangle must leave -1 adjacency"))
                return false;
        }
    }
    return true;
}

bool TestNonManifoldEdges()
{
    // Three triangles share undirected edge {0, 1}: T0(0->1), T1(0->1), T2(1->0).
    // T0 and T3 share manifold edge {1, 2}.
    std::vector<SyntheticTriangle> mesh = {
        MakeTriangle(0, 1, 2, true),
        MakeTriangle(0, 1, 3, true),
        MakeTriangle(1, 0, 4, true),
        MakeTriangle(2, 1, 5, true),
    };
    Render::Models::PopulateTriangleAdjacency(mesh.data(), static_cast<int>(mesh.size()), 6);
    if (!Check(mesh[0].EdgeTriangleIndex[0] == -1 && mesh[1].EdgeTriangleIndex[0] == -1 &&
                   mesh[2].EdgeTriangleIndex[0] == -1,
               "non-manifold shared edge must leave -1 on all incident triangles"))
        return false;
    return Check(mesh[0].EdgeTriangleIndex[1] == 3 && mesh[3].EdgeTriangleIndex[0] == 0,
                 "non-shared manifold edge should still link cleanly");
}

bool TestEmptyEdgeLists()
{
    Render::Models::PopulateTriangleAdjacency<SyntheticTriangle>(nullptr, 0, 0);
    std::vector<SyntheticTriangle> emptyMesh;
    std::vector<SyntheticEdge> edges;
    if (!Check(CollectSilhouetteEdges(emptyMesh, edges) == 0, "empty mesh must emit 0 edges"))
        return false;
    std::vector<SyntheticTriangle> backFacing = {MakeTriangle(0, 1, 2, false)};
    Render::Models::PopulateTriangleAdjacency(backFacing.data(), 1, 3);
    return Check(CollectSilhouetteEdges(backFacing, edges) == 0, "back-facing mesh must emit 0 edges");
}
} // namespace

int main()
{
    const bool ok = TestClosedTetrahedron() && TestOpen800TrianglePatch() && TestDegenerateTriangles() &&
                    TestNonManifoldEdges() && TestEmptyEdgeLists();
    if (ok)
        std::printf("BMD_ADJACENCY_CONTRACT_OK\n");
    return ok ? 0 : 1;
}

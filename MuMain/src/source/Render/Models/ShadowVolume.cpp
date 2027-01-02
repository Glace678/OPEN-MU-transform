// 职责：从受检三角形生成发丝轮廓边，并守住变换数组的索引范围。
// 入口：CSideHair::Create / Render；协作者：BMD 运行时网格与已变换顶点。
// 不变量：缺失邻接作为边界处理，不将磁盘光照数据当作邻接索引。

#include "stdafx.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "ShadowVolume.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Core/Utilities/BaseCls.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Core/RenderConfig.h"

CShadowVolume::CShadowVolume()
{
    Clear();
}

CShadowVolume::~CShadowVolume() {}

void CShadowVolume::Clear(void)
{
    m_iNumEdge = 0;
    m_Edges.clear();
}

namespace
{
bool HasSilhouetteCorners(const Triangle_t& triangle, const Mesh_t& mesh)
{
    for (int corner = 0; corner < 3; ++corner)
    {
        if (triangle.VertexIndex[corner] < 0 || triangle.VertexIndex[corner] >= mesh.NumVertices ||
            triangle.NormalIndex[corner] < 0 || triangle.NormalIndex[corner] >= mesh.NumNormals)
            return false;
    }
    return true;
}
}

bool CShadowVolume::IsAddressableEdge(const St_Edges& edge)
{
    return edge.m_nMesh >= 0 && edge.m_nMesh < MAX_MESH &&
           edge.m_nVertexIndex[0] >= 0 && edge.m_nVertexIndex[0] < MAX_VERTICES &&
           edge.m_nVertexIndex[1] >= 0 && edge.m_nVertexIndex[1] < MAX_VERTICES &&
           edge.m_nNormalIndex[0] >= 0 && edge.m_nNormalIndex[0] < MAX_VERTICES &&
           edge.m_nNormalIndex[1] >= 0 && edge.m_nNormalIndex[1] < MAX_VERTICES;
}

void CShadowVolume::AddEdgeFast(short nV1, short nV2, short nMesh, int iTriangle, int edge,
                               Triangle_t* triangles, short triangleCount)
{
    constexpr int EdgesPerTriangle = 3;
    if (!triangles || iTriangle < 0 || iTriangle >= triangleCount ||
        edge < 0 || edge >= EdgesPerTriangle || m_iNumEdge >= triangleCount * EdgesPerTriangle)
        return;
    const auto& triangle = triangles[iTriangle];
    const short neighbour = triangle.EdgeTriangleIndex[edge];
    // Missing or invalid adjacency is a boundary edge, never an array subscript.
    if (neighbour >= 0 && neighbour < triangleCount && triangles[neighbour].Front)
        return;
    m_Edges.push_back(St_Edges{
        {nV1, nV2},
        nMesh,
        {triangle.NormalIndex[edge], triangle.NormalIndex[(edge + 1) % EdgesPerTriangle]},
    });
    m_iNumEdge = static_cast<int>(m_Edges.size());
}

void CShadowVolume::DeterminateSilhouette(short nMesh, vec3_t ppVertexTransformed[MAX_MESH][MAX_VERTICES],
                                         const Mesh_t& mesh)
{
    Clear();
    if (nMesh < 0 || nMesh >= MAX_MESH || !ppVertexTransformed || !mesh.Triangles ||
        mesh.NumTriangles <= 0 || mesh.NumVertices <= 0 || mesh.NumVertices > MAX_VERTICES ||
        mesh.NumNormals <= 0 || mesh.NumNormals > MAX_VERTICES)
        return;
    constexpr std::size_t EdgesPerTriangle = 3;
    const std::size_t maxEdges = static_cast<std::size_t>(mesh.NumTriangles) * EdgesPerTriangle;
    if (m_Edges.capacity() < maxEdges)
        m_Edges.reserve(maxEdges);
    for (int index = 0; index < mesh.NumTriangles; ++index)
    {
        auto& triangle = mesh.Triangles[index];
        triangle.Front = false;
        if (!HasSilhouetteCorners(triangle, mesh))
            continue;
        auto& first = ppVertexTransformed[nMesh][triangle.VertexIndex[0]];
        auto& second = ppVertexTransformed[nMesh][triangle.VertexIndex[1]];
        auto& third = ppVertexTransformed[nMesh][triangle.VertexIndex[2]];
        vec3_t normal;
        FaceNormalize(first, second, third, normal);
        triangle.Front = DotProduct(normal, m_vLight) <= 0.f;
    }
    for (int index = 0; index < mesh.NumTriangles; ++index)
    {
        const auto& triangle = mesh.Triangles[index];
        if (!triangle.Front)
            continue;
        for (int edge = 0; edge < 3; ++edge)
            AddEdgeFast(triangle.VertexIndex[edge], triangle.VertexIndex[(edge + 1) % 3], nMesh,
                        index, edge, mesh.Triangles, mesh.NumTriangles);
    }
}

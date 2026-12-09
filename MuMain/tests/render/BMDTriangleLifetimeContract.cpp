// Production disk-to-runtime conversion and silhouette traversal, with typed in-memory geometry only.
#include "stdafx.h"
#include "Render/Models/MeshTriangleLayout.h"
#include "Render/Models/ShadowVolume.h"

#include <array>
#include <cstdio>
#include <memory>

namespace
{
bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BMD triangle lifetime: %s\n", message);
    return condition;
}

Mesh_t MeshFor(Triangle_t* triangles, short count)
{
    Mesh_t mesh;
    mesh.NumVertices = 4;
    mesh.NumNormals = 1;
    mesh.NumTexCoords = 4;
    mesh.NumTriangles = count;
    mesh.Triangles = triangles;
    return mesh;
}

Triangle_t2 DiskTriangle(char corners)
{
    Triangle_t2 disk{};
    disk.Polygon = corners;
    for (int corner = 0; corner < 4; ++corner)
    {
        disk.VertexIndex[corner] = static_cast<short>(corner);
        disk.NormalIndex[corner] = 0;
        disk.TexCoordIndex[corner] = static_cast<short>(corner);
        disk.LightMapCoord[corner] = {0.25f * corner, 0.5f};
    }
    return disk;
}

bool DiskFieldsDoNotOwnAdjacency()
{
    Triangle_t runtime{};
    const auto mesh = MeshFor(&runtime, 1);
    for (const char corners : {char{3}, char{4}})
    {
        const auto disk = DiskTriangle(corners);
        if (!Check(Render::Models::ReadRuntimeTriangle(mesh, disk, runtime), "valid triangle rejected"))
            return false;
        for (int corner = 0; corner < 4; ++corner)
        {
            if (!Check(runtime.VertexIndex[corner] == disk.VertexIndex[corner] &&
                           runtime.NormalIndex[corner] == disk.NormalIndex[corner] &&
                           runtime.TexCoordIndex[corner] == disk.TexCoordIndex[corner] &&
                           runtime.EdgeTriangleIndex[corner] == -1,
                       "disk light-map bytes became runtime adjacency"))
                return false;
        }
        if (!Check(!runtime.Front && runtime.Polygon == corners, "runtime state not initialized"))
            return false;
    }
    return true;
}

bool CornerRangesAreValidated()
{
    Triangle_t runtime{};
    const auto mesh = MeshFor(&runtime, 1);
    auto disk = DiskTriangle(3);
    disk.VertexIndex[3] = -1; // Unused triangle corner does not change valid legacy behavior.
    if (!Check(Render::Models::ReadRuntimeTriangle(mesh, disk, runtime), "unused corner rejected"))
        return false;
    disk = DiskTriangle(4);
    disk.VertexIndex[3] = mesh.NumVertices;
    if (!Check(!Render::Models::ReadRuntimeTriangle(mesh, disk, runtime), "quad vertex limit accepted"))
        return false;
    disk = DiskTriangle(3);
    disk.NormalIndex[1] = -1;
    if (!Check(!Render::Models::ReadRuntimeTriangle(mesh, disk, runtime), "negative normal accepted"))
        return false;
    disk = DiskTriangle(3);
    disk.TexCoordIndex[2] = mesh.NumTexCoords;
    return Check(!Render::Models::ReadRuntimeTriangle(mesh, disk, runtime), "UV limit accepted");
}

class SilhouetteProbe : public CShadowVolume
{
public:
    static bool Addressable(const St_Edges& edge) { return IsAddressableEdge(edge); }

    int Evaluate(short meshIndex, vec3_t transformed[MAX_MESH][MAX_VERTICES], const Mesh_t& mesh)
    {
        m_iNumEdge = 0;
        m_pEdges = edges.data();
        m_vLight[0] = m_vLight[1] = 0.f;
        m_vLight[2] = -1.f;
        DeterminateSilhouette(meshIndex, transformed, mesh);
        return m_iNumEdge;
    }

private:
    std::array<St_Edges, 6> edges{};
};

bool HairConsumptionChecksBothArrayDimensions()
{
    St_Edges edge{};
    if (!Check(SilhouetteProbe::Addressable(edge), "first valid edge rejected"))
        return false;
    edge.m_nMesh = MAX_MESH;
    if (!Check(!SilhouetteProbe::Addressable(edge), "mesh array extent accepted"))
        return false;
    edge.m_nMesh = 0;
    edge.m_nVertexIndex[1] = MAX_VERTICES;
    if (!Check(!SilhouetteProbe::Addressable(edge), "second vertex array extent accepted"))
        return false;
    edge.m_nVertexIndex[1] = 0;
    edge.m_nNormalIndex[0] = -1;
    return Check(!SilhouetteProbe::Addressable(edge), "negative normal accepted by hair consumer");
}

bool SilhouetteUsesOnlyValidIndices()
{
    using VertexRow = vec3_t[MAX_VERTICES];
    auto transformed = std::make_unique<VertexRow[]>(MAX_MESH);
    transformed[0][1][0] = 1.f;
    transformed[0][2][1] = 1.f;
    Triangle_t triangle{};
    auto mesh = MeshFor(&triangle, 1);
    Render::Models::ReadRuntimeTriangle(mesh, DiskTriangle(3), triangle);
    SilhouetteProbe probe;
    if (!Check(probe.Evaluate(0, transformed.get(), mesh) == 3, "normal boundary lost"))
        return false;
    std::fill_n(triangle.EdgeTriangleIndex, 4, short{1});
    if (!Check(probe.Evaluate(0, transformed.get(), mesh) == 3, "adjacency upper bound used as subscript"))
        return false;
    std::fill_n(triangle.EdgeTriangleIndex, 4, short{-2});
    if (!Check(probe.Evaluate(0, transformed.get(), mesh) == 3, "negative adjacency used as subscript"))
        return false;
    triangle.VertexIndex[0] = mesh.NumVertices;
    if (!Check(probe.Evaluate(0, transformed.get(), mesh) == 0, "vertex count boundary accepted"))
        return false;
    triangle.VertexIndex[0] = 0;
    triangle.NormalIndex[1] = mesh.NumNormals;
    if (!Check(probe.Evaluate(0, transformed.get(), mesh) == 0, "normal count boundary accepted"))
        return false;
    return Check(probe.Evaluate(MAX_MESH, transformed.get(), mesh) == 0, "mesh count boundary accepted");
}
}

int main()
{
    const bool valid = DiskFieldsDoNotOwnAdjacency() && CornerRangesAreValidated() &&
                       SilhouetteUsesOnlyValidIndices() && HairConsumptionChecksBothArrayDimensions();
    return valid ? 0 : 1;
}

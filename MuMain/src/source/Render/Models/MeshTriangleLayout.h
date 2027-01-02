// Runtime triangle indices are copied from disk fields, never from light-map storage.
// Entry: the BMD loader; the disk structure and its serialized layout remain unchanged.
#pragma once

#include "MeshAdjacency.h"
#include "ZzzBMD.h"
#include <algorithm>

namespace Render::Models
{
inline void PopulateMeshAdjacency(Mesh_t& mesh)
{
    PopulateTriangleAdjacency(mesh.Triangles, mesh.NumTriangles, mesh.NumVertices);
}

inline bool ReadRuntimeTriangle(const Mesh_t& mesh, const Triangle_t2& diskTriangle, Triangle_t& triangle)
{
    triangle.Polygon = diskTriangle.Polygon;
    triangle.Front = false;
    std::copy_n(diskTriangle.VertexIndex, 4, triangle.VertexIndex);
    std::copy_n(diskTriangle.NormalIndex, 4, triangle.NormalIndex);
    std::copy_n(diskTriangle.TexCoordIndex, 4, triangle.TexCoordIndex);
    // LightMapCoord in Triangle_t2 overlaps runtime adjacency in Triangle_t.
    std::fill_n(triangle.EdgeTriangleIndex, 4, short{-1});
    if (triangle.Polygon != 3 && triangle.Polygon != 4)
        return false;
    for (int corner = 0; corner < triangle.Polygon; ++corner)
    {
        if (triangle.VertexIndex[corner] < 0 || triangle.VertexIndex[corner] >= mesh.NumVertices ||
            triangle.NormalIndex[corner] < 0 || triangle.NormalIndex[corner] >= mesh.NumNormals ||
            triangle.TexCoordIndex[corner] < 0 || triangle.TexCoordIndex[corner] >= mesh.NumTexCoords)
            return false;
    }
    return true;
}
}

#include "Render/Models/SkeletalMeshGeometry.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
namespace Geometry = Render::Skeletal::SkeletalMesh;

struct Position { int Node; float Position[3]; };
struct Normal { int Node; float Normal[3]; };
struct UV { float TexCoordU, TexCoordV; };
struct Face
{
    int Polygon;
    int VertexIndex[4];
    int NormalIndex[4];
    int TexCoordIndex[4];
};

struct Mesh
{
    int NumVertices, NumNormals, NumTexCoords, NumTriangles;
    const Position* Vertices;
    const Normal* Normals;
    const UV* TexCoords;
    const Face* Triangles;
};

constexpr int TransformLimit = 15000;
constexpr int BoneLimit = 200;

bool IndexedQuadsAndSeams()
{
    const Position positions[] = {{0, {0.f, 0.f, 0.f}}, {1, {1.f, 0.f, 0.f}}, {199, {1.f, 1.f, 0.f}},
                                  {-1, {0.f, 1.f, 0.f}}};
    const Normal normals[] = {{72, {0.f, 0.f, 1.2f}}, {200, {0.f, 1.f, 0.f}}};
    const UV uvs[] = {{0.f, 0.f}, {1.f, 0.f}, {1.f, 1.f}, {0.f, 1.f}, {0.5f, 0.5f}};
    const Face faces[] = {
        {4, {0, 1, 2, 3}, {0, 0, 0, 0}, {0, 1, 2, 3}},
        {3, {0, 2, 1, 0}, {0, 0, 0, 0}, {4, 2, 1, 0}}, // UV seam at vertex 0
        {3, {0, 1, 2, 0}, {1, 0, 0, 0}, {0, 1, 2, 0}}, // normal seam at vertex 0
        {4, {0, 1, 2, 4}, {0, 0, 0, 0}, {0, 1, 2, 3}}, // one bad corner rejects the whole quad
        {3, {0, 1, 2, 0}, {0, 0, 2, 0}, {0, 1, 2, 0}}, // bad normal
        {3, {0, 1, 2, 0}, {0, 0, 0, 0}, {0, 5, 2, 0}}, // bad UV
        {5, {0, 1, 2, 3}, {0, 0, 0, 0}, {0, 1, 2, 3}}, // unknown polygon
    };

    const Mesh mesh{4, 2, 5, static_cast<int>(std::size(faces)), positions, normals, uvs, faces};
    std::vector<Geometry::StaticVertex> vertices;
    std::vector<std::uint32_t> indices;
    const auto range = Geometry::AppendIndexedMesh(mesh, TransformLimit, BoneLimit, vertices, indices);
    const std::vector<std::uint32_t> expected{0, 1, 2, 0, 2, 3, 4, 2, 1, 5, 1, 2};
    if (range.first != 0 || range.count != expected.size() || vertices.size() != 6 || indices != expected)
        return false;

    if (vertices[2].positionBone != 199 || vertices[2].normalBone != 72 || vertices[2].normal[2] != 1.2f ||
        vertices[3].positionBone != 0 || vertices[4].uv[0] != .5f || vertices[5].normalBone != 0 ||
        vertices[5].normal[1] != 1.f)
        return false;

    Mesh missingNormals = mesh;
    missingNormals.Normals = nullptr;
    const auto empty = Geometry::AppendIndexedMesh(missingNormals, TransformLimit, BoneLimit, vertices, indices);
    const auto next = Geometry::AppendIndexedMesh(mesh, TransformLimit, BoneLimit, vertices, indices);
    return empty.first == expected.size() && empty.count == 0 &&
           next.first == expected.size() && next.count == expected.size() &&
           indices[expected.size()] == 6 && vertices.size() == 12;
}

bool IndicesCrossSixteenBitBoundary()
{
    constexpr int faceCount = 24000;
    constexpr int uvCount = faceCount;
    std::array<Position, 3> positions{};
    std::array<Normal, 1> normals{};
    std::vector<UV> uvs(uvCount);
    std::vector<Face> faces;
    faces.reserve(faceCount);
    for (int i = 0; i < faceCount; ++i)
        faces.push_back({3, {0, 1, 2, 0}, {0, 0, 0, 0}, {i, i, i, 0}});

    const Mesh mesh{3, 1, uvCount, faceCount, positions.data(), normals.data(), uvs.data(), faces.data()};
    std::vector<Geometry::StaticVertex> vertices;
    std::vector<std::uint32_t> indices;
    const auto range = Geometry::AppendIndexedMesh(mesh, TransformLimit, BoneLimit, vertices, indices);
    return range.count == faceCount * 3 && vertices.size() == indices.size() &&
           indices[65535] == 65535 && indices[65536] == 65536 && indices.back() == faceCount * 3 - 1;
}
}

int main()
{
    static_assert(sizeof(Geometry::StaticVertex) == 40);
    static_assert(sizeof(Geometry::PreparedVertex) == 48);
    if (!IndexedQuadsAndSeams() || !IndicesCrossSixteenBitBoundary())
    {
        std::fputs("BMD indexed topology contract failed\n", stderr);
        return 1;
    }
    return 0;
}

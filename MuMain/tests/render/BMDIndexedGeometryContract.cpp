#include "Render/Models/SkeletalMeshGeometry.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{
namespace Geometry = Render::Skeletal::SkeletalMesh;

struct TestPosition { int Node; float Position[3]; };
struct TestNormal { int Node; float Normal[3]; };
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
    const TestPosition* Vertices;
    const TestNormal* Normals;
    const UV* TexCoords;
    const Face* Triangles;
};

constexpr int TransformLimit = 15000;
constexpr int BoneLimit = 200;

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BMD indexed topology: %s\n", message);
    return condition;
}

// The vertex builder copies stored binary32 data into the GPU upload verbatim.
// An exact bit comparison also avoids x87 evaluating a literal in 80-bit precision.
template <std::size_t N>
bool SameFloatBits(const float (&actual)[N], const float (&expected)[N])
{
    for (std::size_t i = 0; i < N; ++i)
        if (std::bit_cast<std::uint32_t>(actual[i]) != std::bit_cast<std::uint32_t>(expected[i]))
            return false;
    return true;
}

bool IndexedQuadsAndSeams()
{
    const TestPosition positions[] = {{0, {0.f, 0.f, 0.f}}, {1, {1.f, 0.f, 0.f}}, {199, {1.f, 1.f, 0.f}},
                                  {-1, {0.f, 1.f, 0.f}}};
    const TestNormal normals[] = {{72, {0.f, 0.f, 1.2f}}, {200, {0.f, 1.f, 0.f}}};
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
    if (!Check(range.first == 0 && range.count == expected.size() && vertices.size() == 6 && indices == expected,
               "quad winding, UV/hard-normal seams, or invalid-face rejection"))
        return false;

    const float expectedSeamUV[] = {uvs[4].TexCoordU, uvs[4].TexCoordV};
    if (!Check(vertices[2].positionBone == 199 && vertices[2].normalBone == 72 &&
                   vertices[3].positionBone == 0 && vertices[5].normalBone == 0,
               "independent and invalid bone nodes") ||
        !Check(SameFloatBits(vertices[2].position, positions[2].Position) &&
                   SameFloatBits(vertices[2].normal, normals[0].Normal) &&
                   SameFloatBits(vertices[4].uv, expectedSeamUV) &&
                   SameFloatBits(vertices[5].normal, normals[1].Normal),
               "position, UV, or normal bits changed during immutable-buffer preparation"))
        return false;

    Mesh missingNormals = mesh;
    missingNormals.Normals = nullptr;
    const auto empty = Geometry::AppendIndexedMesh(missingNormals, TransformLimit, BoneLimit, vertices, indices);
    const auto next = Geometry::AppendIndexedMesh(mesh, TransformLimit, BoneLimit, vertices, indices);
    return Check(empty.first == expected.size() && empty.count == 0 &&
                     next.first == expected.size() && next.count == expected.size() &&
                     indices.size() == 2 * expected.size() && indices[expected.size()] == 6 && vertices.size() == 12,
                 "empty mesh and appended model ranges");
}

bool UVSeamHashRetainsUpperWord()
{
    constexpr int uvCount = 24000;
    std::vector<std::uint32_t> hashes;
    hashes.reserve(uvCount);
    for (int uv = 0; uv < uvCount; ++uv)
        hashes.push_back(Geometry::Detail::HashCorner32(Geometry::CornerKey(1, 0, uv)));

    std::sort(hashes.begin(), hashes.end());
    return Check(std::adjacent_find(hashes.begin(), hashes.end()) == hashes.end(),
                 "32-bit corner hashing must distinguish UV-only seam variants");
}

bool IndicesCrossSixteenBitBoundary()
{
    constexpr int faceCount = 24000;
    constexpr int uvCount = faceCount;
    std::array<TestPosition, 3> positions{};
    std::array<TestNormal, 1> normals{};
    std::vector<UV> uvs(uvCount);
    std::vector<Face> faces;
    faces.reserve(faceCount);
    for (int i = 0; i < faceCount; ++i)
        faces.push_back({3, {0, 1, 2, 0}, {0, 0, 0, 0}, {i, i, i, 0}});

    const Mesh mesh{3, 1, uvCount, faceCount, positions.data(), normals.data(), uvs.data(), faces.data()};
    std::vector<Geometry::StaticVertex> vertices;
    std::vector<std::uint32_t> indices;
    const auto range = Geometry::AppendIndexedMesh(mesh, TransformLimit, BoneLimit, vertices, indices);
    return Check(range.first == 0 && range.count == faceCount * 3 && indices.size() == faceCount * 3 &&
                     vertices.size() == indices.size(),
                 "large mesh range or vertex count") &&
           Check(indices[65535] == 65535 && indices[65536] == 65536 && indices.back() == faceCount * 3 - 1,
                 "indices changed across the uint16 boundary");
}
}

int main()
{
    static_assert(sizeof(Geometry::StaticVertex) == 40);
    static_assert(sizeof(Geometry::PreparedVertex) == 48);
    const bool seams = IndexedQuadsAndSeams();
    const bool indexWidth = IndicesCrossSixteenBitBoundary();
    const bool uvHash = UVSeamHashRetainsUpperWord();
    return seams && indexWidth && uvHash ? 0 : 1;
}

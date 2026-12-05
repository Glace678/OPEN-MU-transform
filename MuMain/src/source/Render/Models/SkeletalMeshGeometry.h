#pragma once

#include "Render/Models/SkeletalIndexRange.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Render::Skeletal::SkeletalMesh
{
struct StaticVertex
{
    float position[3];
    float uv[2];
    float normal[3];
    std::int32_t positionBone;
    std::int32_t normalBone;
};

struct PreparedVertex
{
    float position[3];
    float uv[2];
    float normal[3];
    float color[4];
};

namespace Detail
{
inline constexpr std::array QuadCorners{0, 1, 2, 0, 2, 3};

constexpr std::uint32_t HashCorner32(std::uint64_t key) noexcept
{
    // Truncating the packed key loses the entire UV index on 32-bit libstdc++.
    // Multiplication by an odd constant mixes the UV into the lower word,
    // without producing any identical hashes for UV-only seam variants.
    constexpr std::uint32_t uvMix = 0x9e3779b9u;
    return static_cast<std::uint32_t>(key) ^ (static_cast<std::uint32_t>(key >> 32) * uvMix);
}

struct CornerHash
{
    std::size_t operator()(std::uint64_t key) const noexcept
    {
        if constexpr (sizeof(std::size_t) < sizeof(key))
            return HashCorner32(key);
        else
            return std::hash<std::uint64_t>{}(key);
    }
};

template <typename Mesh, typename Face>
bool HasCornerIndices(const Mesh& mesh, const Face& face, int corner, int limit)
{
    return face.VertexIndex[corner] >= 0 && face.VertexIndex[corner] < std::min<int>(mesh.NumVertices, limit) &&
           face.NormalIndex[corner] >= 0 && face.NormalIndex[corner] < std::min<int>(mesh.NumNormals, limit) &&
           face.TexCoordIndex[corner] >= 0 && face.TexCoordIndex[corner] < mesh.NumTexCoords;
}
}

template <typename Mesh, typename Emit>
void VisitTriangles(const Mesh& mesh, int transformLimit, Emit emit)
{
    if (!mesh.Triangles || !mesh.Vertices || !mesh.Normals || !mesh.TexCoords)
        return;

    for (int i = 0; i < mesh.NumTriangles; ++i)
    {
        const auto& face = mesh.Triangles[i];
        const int polygon = face.Polygon;
        if (polygon != 3 && polygon != 4)
            continue;

        bool valid = true;
        for (int corner = 0; corner < polygon; ++corner)
            valid &= Detail::HasCornerIndices(mesh, face, corner, transformLimit);
        if (!valid)
            continue;

        const int count = polygon == 4 ? 6 : 3;
        emit(face, Detail::QuadCorners.data(), count);
    }
}

inline std::uint64_t CornerKey(std::uint16_t vertex, std::uint16_t normal, std::uint16_t uv)
{
    return static_cast<std::uint64_t>(vertex) | (static_cast<std::uint64_t>(normal) << 16) |
           (static_cast<std::uint64_t>(uv) << 32);
}

inline std::int32_t ValidBoneIndex(int index, int maxBones)
{
    return index >= 0 && index < maxBones ? index : 0;
}

template <typename Mesh>
StaticVertex MakeStaticVertex(const Mesh& mesh, int positionIndex, int normalIndex, int uvIndex, int maxBones)
{
    const auto& position = mesh.Vertices[positionIndex];
    const auto& normal = mesh.Normals[normalIndex];
    const auto& uv = mesh.TexCoords[uvIndex];
    return {{position.Position[0], position.Position[1], position.Position[2]},
            {uv.TexCoordU, uv.TexCoordV},
            {normal.Normal[0], normal.Normal[1], normal.Normal[2]},
            ValidBoneIndex(position.Node, maxBones),
            ValidBoneIndex(normal.Node, maxBones)};
}
template <typename Mesh>
IndexRange AppendIndexedMesh(const Mesh& mesh, int transformLimit, int maxBones, std::vector<StaticVertex>& vertices,
                             std::vector<std::uint32_t>& indices)
{
    const auto first = static_cast<std::uint32_t>(indices.size());
    std::unordered_map<std::uint64_t, std::uint32_t, Detail::CornerHash> uniqueCorners;
    VisitTriangles(mesh, transformLimit, [&](const auto& face, const int* corners, int count) {
        for (int i = 0; i < count; ++i)
        {
            const int k = corners[i];
            const int position = face.VertexIndex[k];
            const int normal = face.NormalIndex[k];
            const int uv = face.TexCoordIndex[k];
            const auto key = CornerKey(position, normal, uv);
            const auto [corner, inserted] = uniqueCorners.try_emplace(key, static_cast<std::uint32_t>(vertices.size()));
            if (inserted)
                vertices.push_back(MakeStaticVertex(mesh, position, normal, uv, maxBones));
            indices.push_back(corner->second);
        }
    });
    return {first, static_cast<std::uint32_t>(indices.size()) - first};
}

}

// 职责：验证 BMD::Save2 序列化 Triangle_t2 时仅复制共享索引字段且不污染 LightMapCoord。
// 入口：独立 C++20 测试与 CTest (bmd_save2_triangle_contract)。
// 不变量：EdgeTriangleIndex(-1) 与 Front(true) 不得写入 LightMapCoord，且 BMD::Open2 完整还原三角形与四边形索引。
#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
constexpr std::size_t kHeaderBytes = 4;
constexpr std::size_t kDiskNameBytes = 32;

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BMD Save2 triangle contract: %s\n", message);
    return condition;
}

std::vector<std::uint8_t> ReadFileBytes(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input)
        return {};
    const auto size = input.tellg();
    if (size <= 0)
        return {};
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (!input.seekg(0).read(reinterpret_cast<char*>(data.data()), size))
        return {};
    return data;
}

bool DecryptBmdV12(const std::vector<std::uint8_t>& fileBytes, std::vector<std::uint8_t>& plaintext)
{
    if (fileBytes.size() < kHeaderBytes + sizeof(std::int32_t))
        return false;
    if (fileBytes[0] != 'B' || fileBytes[1] != 'M' || fileBytes[2] != 'D' || fileBytes[3] != 12)
        return false;

    std::int32_t encSize = 0;
    std::memcpy(&encSize, fileBytes.data() + kHeaderBytes, sizeof(encSize));
    const std::size_t payloadOffset = kHeaderBytes + sizeof(encSize);
    if (encSize <= 0 || payloadOffset + static_cast<std::size_t>(encSize) > fileBytes.size())
        return false;

    const int decSize = MapFileDecrypt(nullptr, fileBytes.data() + payloadOffset, encSize);
    if (decSize <= 0)
        return false;
    plaintext.resize(static_cast<std::size_t>(decSize));
    MapFileDecrypt(plaintext.data(), fileBytes.data() + payloadOffset, encSize);
    return true;
}

void PopulateSyntheticModel(BMD& model, const std::array<Triangle_t, 2>& expectedTris)
{
    std::memset(model.Name, 0, sizeof(model.Name));
    std::memcpy(model.Name, "synthetic_save2", 16);
    model.NumMeshs = 2;
    model.NumBones = 0;
    model.NumActions = 0;
    model.Meshs = new Mesh_t[2]();
    model.Textures = new Texture_t[2]();
    model.IndexTexture = new GLuint[2]();

    Mesh_t& mesh0 = model.Meshs[0];
    mesh0.NumVertices = 4;
    mesh0.NumNormals = 4;
    mesh0.NumTexCoords = 4;
    mesh0.NumTriangles = static_cast<short>(expectedTris.size());
    mesh0.Texture = 0;
    mesh0.Vertices = new Vertex_t[4]();
    mesh0.Normals = new Normal_t[4]();
    mesh0.TexCoords = new TexCoord_t[4]();
    mesh0.Triangles = new Triangle_t[expectedTris.size()]();
    for (int i = 0; i < 4; ++i)
    {
        mesh0.Vertices[i].Position[0] = static_cast<float>(i);
        mesh0.Normals[i].Normal[2] = 1.0f;
        mesh0.TexCoords[i].TexCoordU = 0.25f * static_cast<float>(i);
        mesh0.TexCoords[i].TexCoordV = 0.5f;
    }
    std::copy(expectedTris.begin(), expectedTris.end(), mesh0.Triangles);
    std::memcpy(model.Textures[0].FileName, "mesh0.jpg", 10);

    // Second mesh exercises NumTriangles == 0 and Triangles == nullptr.
    Mesh_t& mesh1 = model.Meshs[1];
    mesh1.NumVertices = 0;
    mesh1.NumNormals = 0;
    mesh1.NumTexCoords = 0;
    mesh1.NumTriangles = 0;
    mesh1.Texture = 1;
    mesh1.Triangles = nullptr;
    std::memcpy(model.Textures[1].FileName, "empty.jpg", 10);
}

bool VerifySerializedTriangles(const std::vector<std::uint8_t>& plaintext,
                               const std::array<Triangle_t, 2>& expectedTris)
{
    const std::size_t meshHeaderOffset = kDiskNameBytes + 3 * sizeof(short);
    const std::size_t triOffset = meshHeaderOffset + 5 * sizeof(short) +
                                  4 * sizeof(Vertex_t) + 4 * sizeof(Normal_t) + 4 * sizeof(TexCoord_t);
    const std::size_t triBytes = expectedTris.size() * sizeof(Triangle_t2);
    if (!Check(triOffset + triBytes <= plaintext.size(), "decrypted payload truncated before triangles"))
        return false;

    for (std::size_t t = 0; t < expectedTris.size(); ++t)
    {
        Triangle_t2 disk{};
        std::memcpy(&disk, plaintext.data() + triOffset + t * sizeof(Triangle_t2), sizeof(Triangle_t2));
        if (!Check(disk.Polygon == expectedTris[t].Polygon, "serialized Polygon mismatch"))
            return false;
        if (!Check(disk.LightMapIndexes == 0, "serialized LightMapIndexes must be zero"))
            return false;
        for (int k = 0; k < 4; ++k)
        {
            const float u = disk.LightMapCoord[k].TexCoordU;
            const float v = disk.LightMapCoord[k].TexCoordV;
            const bool validUv = !std::isnan(u) && !std::isnan(v) && u == 0.0f && v == 0.0f &&
                                 std::bit_cast<std::uint32_t>(u) == 0u &&
                                 std::bit_cast<std::uint32_t>(v) == 0u;
            if (!Check(validUv, "serialized LightMapCoord corrupted by Triangle_t runtime fields"))
                return false;
            const bool indicesMatch = disk.VertexIndex[k] == expectedTris[t].VertexIndex[k] &&
                                      disk.NormalIndex[k] == expectedTris[t].NormalIndex[k] &&
                                      disk.TexCoordIndex[k] == expectedTris[t].TexCoordIndex[k];
            if (!Check(indicesMatch, "serialized triangle index mismatch"))
                return false;
        }
    }
    return true;
}

bool VerifyReloadedModel(const BMD& reloaded, const std::array<Triangle_t, 2>& expectedTris)
{
    if (!Check(reloaded.NumMeshs == 2 && reloaded.Meshs != nullptr, "reloaded mesh count mismatch"))
        return false;
    const Mesh_t& mesh0 = reloaded.Meshs[0];
    if (!Check(mesh0.NumTriangles == static_cast<short>(expectedTris.size()) && mesh0.Triangles != nullptr,
               "reloaded triangle count mismatch"))
        return false;
    for (std::size_t t = 0; t < expectedTris.size(); ++t)
    {
        const Triangle_t& actual = mesh0.Triangles[t];
        if (!Check(actual.Polygon == expectedTris[t].Polygon, "reloaded Polygon mismatch"))
            return false;
        for (int k = 0; k < 4; ++k)
        {
            const bool match = actual.VertexIndex[k] == expectedTris[t].VertexIndex[k] &&
                               actual.NormalIndex[k] == expectedTris[t].NormalIndex[k] &&
                               actual.TexCoordIndex[k] == expectedTris[t].TexCoordIndex[k];
            if (!Check(match, "reloaded triangle indices differ from saved source"))
                return false;
        }
    }
    return Check(reloaded.Meshs[1].NumTriangles == 0, "empty mesh triangle count changed on reload");
}

bool RunRoundTripTest()
{
    std::array<Triangle_t, 2> expectedTris{};
    expectedTris[0].Polygon = 3;
    expectedTris[0].VertexIndex[0] = 0;
    expectedTris[0].VertexIndex[1] = 1;
    expectedTris[0].VertexIndex[2] = 2;
    expectedTris[0].VertexIndex[3] = 0;
    expectedTris[0].NormalIndex[0] = 0;
    expectedTris[0].NormalIndex[1] = 1;
    expectedTris[0].NormalIndex[2] = 2;
    expectedTris[0].NormalIndex[3] = 0;
    expectedTris[0].TexCoordIndex[0] = 0;
    expectedTris[0].TexCoordIndex[1] = 1;
    expectedTris[0].TexCoordIndex[2] = 2;
    expectedTris[0].TexCoordIndex[3] = 0;
    std::fill_n(expectedTris[0].EdgeTriangleIndex, 4, short{-1});
    expectedTris[0].Front = true;

    expectedTris[1].Polygon = 4;
    for (int k = 0; k < 4; ++k)
    {
        expectedTris[1].VertexIndex[k] = static_cast<short>(k);
        expectedTris[1].NormalIndex[k] = static_cast<short>(3 - k);
        expectedTris[1].TexCoordIndex[k] = static_cast<short>(k);
        expectedTris[1].EdgeTriangleIndex[k] = -1;
    }
    expectedTris[1].Front = true;

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "omu13_bmd_save2_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    if (!Check(!ec, "failed to create temporary directory"))
        return false;

    std::wstring dirStr = tempDir.wstring();
    if (!dirStr.empty() && dirStr.back() != L'/' && dirStr.back() != L'\\')
        dirStr.push_back(L'/');
    std::wstring fileStr = L"synthetic.bmd";
    const std::filesystem::path fullPath = tempDir / "synthetic.bmd";

    BMD saved;
    PopulateSyntheticModel(saved, expectedTris);
    const bool savedOk = saved.Save2(dirStr.data(), fileStr.data());
    saved.Release();
    if (!Check(savedOk, "BMD::Save2 failed"))
    {
        std::filesystem::remove_all(tempDir, ec);
        return false;
    }

    const auto fileBytes = ReadFileBytes(fullPath);
    std::vector<std::uint8_t> plaintext;
    bool ok = Check(DecryptBmdV12(fileBytes, plaintext), "failed to decrypt saved BMD v12 archive") &&
              VerifySerializedTriangles(plaintext, expectedTris);

    BMD reloaded;
    if (ok)
    {
        ok = Check(reloaded.Open2(dirStr.c_str(), fileStr.c_str(), false), "BMD::Open2 failed on saved file") &&
             VerifyReloadedModel(reloaded, expectedTris);
        reloaded.Release();
    }

    std::filesystem::remove_all(tempDir, ec);
    return ok;
}
} // namespace

int main()
{
    return RunRoundTripTest() ? 0 : 1;
}

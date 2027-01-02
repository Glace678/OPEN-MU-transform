// 职责：读取和写入原生 BMD 模型容器及各记录表。
// 入口：BMD::Open2、OpenPackedModel、Save2。
// 上游：游戏模型管理、编辑器和已安装的 HD 替代资源。
// 下游：构建原材质、网格和骨骼数据，上传交由 BMDMeshBuffers。
// 不变量：原包裹、记录顺序、固定字节宽度与无替代时回退保持一致。
#include "stdafx.h"

#include "ZzzBMD.h"
#include "MeshTriangleLayout.h"
#include "Render/HD/HDClientAsset.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace
{
constexpr std::size_t kDiskNameBytes = 32;
constexpr std::uint8_t kEncryptedVersion = 0x0C;
constexpr std::uint8_t kPlainVersion = 0x0A;

struct FileCursor
{
    std::span<const std::uint8_t> bytes;
    std::size_t offset = 0;

    bool Has(std::size_t count) const { return offset <= bytes.size() && count <= bytes.size() - offset; }

    void Copy(void* item, std::size_t count)
    {
        std::memcpy(item, bytes.data() + offset, count);
        offset += count;
    }

    template<class T>
    void Copy(T& item) { Copy(&item, sizeof(T)); }
};

std::unique_ptr<std::uint8_t[]> DecryptPayload(FileCursor& archive, std::size_t& decodedSize)
{
    if (!archive.Has(sizeof(std::int32_t)))
        return {};
    // The on-disk length is fixed-width even on platforms where long is 64-bit.
    std::int32_t encodedSize = 0;
    archive.Copy(encodedSize);
    if (encodedSize <= 0 || !archive.Has(static_cast<std::size_t>(encodedSize)))
        return {};
    const auto* encoded = archive.bytes.data() + archive.offset;
    const auto decoded = MapFileDecrypt(nullptr, encoded, encodedSize);
    constexpr long decodedLimitBytes = 256L * 1024L * 1024L;
    if (decoded <= 0 || decoded > decodedLimitBytes)
        return {};
    std::unique_ptr<std::uint8_t[]> storage(new (std::nothrow) std::uint8_t[static_cast<std::size_t>(decoded)]);
    if (!storage)
        return {};
    MapFileDecrypt(storage.get(), encoded, encodedSize);
    decodedSize = static_cast<std::size_t>(decoded);
    return storage;
}

struct MeshByteLengths
{
    std::size_t vertices;
    std::size_t normals;
    std::size_t texCoords;
    std::size_t triangles;
};

bool ReadMeshHeader(FileCursor& archive, Mesh_t& mesh, MeshByteLengths& lengths)
{
    if (!archive.Has(5 * sizeof(short)))
        return false;
    archive.Copy(mesh.NumVertices);
    archive.Copy(mesh.NumNormals);
    archive.Copy(mesh.NumTexCoords);
    archive.Copy(mesh.NumTriangles);
    archive.Copy(mesh.Texture);
    mesh.NoneBlendMesh = false;

    // Texture-coordinate and triangle counts already have a signed 16-bit ceiling.
    if (mesh.NumVertices < 0 || mesh.NumVertices > MAX_VERTICES || mesh.NumNormals < 0 ||
        mesh.NumNormals > MAX_VERTICES || mesh.NumTexCoords < 0 || mesh.NumTriangles < 0)
    {
        mesh.NumVertices = mesh.NumNormals = mesh.NumTexCoords = mesh.NumTriangles = 0;
        return false;
    }
    lengths = {
        static_cast<std::size_t>(mesh.NumVertices) * sizeof(Vertex_t),
        static_cast<std::size_t>(mesh.NumNormals) * sizeof(Normal_t),
        static_cast<std::size_t>(mesh.NumTexCoords) * sizeof(TexCoord_t),
        static_cast<std::size_t>(mesh.NumTriangles) * sizeof(Triangle_t2)
    };
    const auto recordSize = lengths.vertices + lengths.normals + lengths.texCoords + lengths.triangles + kDiskNameBytes;
    if (archive.Has(recordSize))
        return true;
    mesh.NumVertices = mesh.NumNormals = mesh.NumTexCoords = mesh.NumTriangles = 0;
    return false;
}

template<class T>
T* AllocateRecords(int count)
{
    return count > 0 ? new (std::nothrow) T[count]() : nullptr;
}

bool ReadTriangle(FileCursor& archive, const Mesh_t& mesh, Triangle_t& triangle)
{
    Triangle_t2 diskTriangle{};
    archive.Copy(diskTriangle);
    return Render::Models::ReadRuntimeTriangle(mesh, diskTriangle, triangle);
}

bool ReadMesh(FileCursor& archive, Mesh_t& mesh, Texture_t& texture)
{
    MeshByteLengths lengths{};
    if (!ReadMeshHeader(archive, mesh, lengths))
        return false;
    mesh.Vertices = AllocateRecords<Vertex_t>(mesh.NumVertices);
    mesh.Normals = AllocateRecords<Normal_t>(mesh.NumNormals);
    mesh.TexCoords = AllocateRecords<TexCoord_t>(mesh.NumTexCoords);
    mesh.Triangles = AllocateRecords<Triangle_t>(mesh.NumTriangles);
    if ((mesh.NumVertices && !mesh.Vertices) || (mesh.NumNormals && !mesh.Normals) ||
        (mesh.NumTexCoords && !mesh.TexCoords) || (mesh.NumTriangles && !mesh.Triangles))
        return false;
    if (lengths.vertices)
        archive.Copy(mesh.Vertices, lengths.vertices);
    if (lengths.normals)
        archive.Copy(mesh.Normals, lengths.normals);
    if (lengths.texCoords)
        archive.Copy(mesh.TexCoords, lengths.texCoords);
    for (int triangle = 0; triangle < mesh.NumTriangles; ++triangle)
    {
        if (!ReadTriangle(archive, mesh, mesh.Triangles[triangle]))
            return false;
    }
    archive.Copy(texture.FileName, kDiskNameBytes);
    texture.FileName[kDiskNameBytes - 1] = '\0';

    TextureScriptParsing script;
    if (!script.parsingTScriptA(texture.FileName))
    {
        mesh.m_csTScript = nullptr;
        return true;
    }
    mesh.m_csTScript = new (std::nothrow) TextureScript;
    if (mesh.m_csTScript)
        mesh.m_csTScript->setScript(script);
    return true;
}

bool ReadAction(FileCursor& archive, Action_t& action)
{
    constexpr int maxPoseKeys = 16'384;
    if (!archive.Has(sizeof(short) + sizeof(bool)))
        return false;
    action.Loop = false;
    archive.Copy(action.NumAnimationKeys);
    std::uint8_t rawLock = 0;
    archive.Copy(rawLock);
    action.LockPositions = rawLock != 0;
    action.Positions = nullptr;
    if (action.NumAnimationKeys < 0 || action.NumAnimationKeys > maxPoseKeys)
    {
        action.NumAnimationKeys = 0;
        return false;
    }
    if (!action.LockPositions || !action.NumAnimationKeys)
        return true;
    const auto positionBytes = static_cast<std::size_t>(action.NumAnimationKeys) * sizeof(vec3_t);
    if (!archive.Has(positionBytes))
        return false;
    action.Positions = new (std::nothrow) vec3_t[action.NumAnimationKeys];
    if (!action.Positions)
        return false;
    archive.Copy(action.Positions, positionBytes);
    return true;
}

bool ReadTrack(FileCursor& archive, BoneMatrix_t& track, int keyCount)
{
    if (keyCount <= 0)
    {
        track.Position = nullptr;
        track.Rotation = nullptr;
        track.Quaternion = nullptr;
        return true;
    }
    const auto trackBytes = static_cast<std::size_t>(keyCount) * sizeof(vec3_t);
    if (!archive.Has(trackBytes * 2))
        return false;
    track.Position = new (std::nothrow) vec3_t[keyCount];
    track.Rotation = new (std::nothrow) vec3_t[keyCount];
    track.Quaternion = new (std::nothrow) vec4_t[keyCount];
    if (!track.Position || !track.Rotation || !track.Quaternion)
        return false;
    archive.Copy(track.Position, trackBytes);
    archive.Copy(track.Rotation, trackBytes);
    for (int key = 0; key < keyCount; ++key)
        AngleQuaternion(track.Rotation[key], track.Quaternion[key]);
    return true;
}

bool ReadBone(FileCursor& archive, Bone_t& bone, int boneIndex, const Action_t* actions, int actionCount)
{
    if (!archive.Has(sizeof(char)))
        return false;
    archive.Copy(bone.Dummy);
    if (bone.Dummy)
        return true;
    if (!archive.Has(kDiskNameBytes + sizeof(short)))
        return false;
    archive.Copy(bone.Name, kDiskNameBytes);
    bone.Name[kDiskNameBytes - 1] = '\0';
    archive.Copy(bone.Parent);
    if (bone.Parent < -1 || bone.Parent >= boneIndex)
        bone.Parent = -1;

    bone.BoneMatrixes = AllocateRecords<BoneMatrix_t>(actionCount);
    if (actionCount > 0 && !bone.BoneMatrixes)
        return false;
    for (int action = 0; action < actionCount; ++action)
    {
        if (!ReadTrack(archive, bone.BoneMatrixes[action], actions[action].NumAnimationKeys))
            return false;
    }
    return true;
}

bool ReadModelRecords(FileCursor& archive, BMD& model)
{
    for (int mesh = 0; mesh < model.NumMeshs; ++mesh)
    {
        if (!ReadMesh(archive, model.Meshs[mesh], model.Textures[mesh]))
            return false;
    }
    for (int action = 0; action < model.NumActions; ++action)
    {
        if (!ReadAction(archive, model.Actions[action]))
            return false;
    }
    for (int bone = 0; bone < model.NumBones; ++bone)
    {
        if (!ReadBone(archive, model.Bones[bone], bone, model.Actions, model.NumActions))
            return false;
    }
    return true;
}
} // namespace

bool BMD::Open2(const wchar_t* DirName, const wchar_t* ModelFileName, bool bReAlloc)
{
    if (m_bCompletedAlloc)
    {
        if (!bReAlloc)
            return true;
        Release();
    }

    if (!DirName || !ModelFileName)
    {
        m_bCompletedAlloc = false;
        return false;
    }

    std::wstring modelPath(DirName);
    modelPath += ModelFileName;

    const auto sourcePath = Render::HD::SourcePath(modelPath);
    const auto original = Render::HD::ReadOriginal(sourcePath);
    if (original.size() < 4)
        return false;

    auto remastered = Render::HD::TryRemaster(mu::hd::AssetKind::Bmd, sourcePath, original);
    if (remastered)
    {
        try
        {
            if (OpenPackedModel(modelPath, *remastered))
                return true;
        }
        catch (const std::bad_alloc&)
        {
            Release();
        }
    }

    return OpenPackedModel(modelPath, original);
}

bool BMD::OpenPackedModel(const std::wstring& modelPath, std::span<const std::uint8_t> fileData)
{
    if (fileData.size() < 4)
        return false;
    if (fileData[0] != 'B' || fileData[1] != 'M' || fileData[2] != 'D')
    {
        wprintf(L"[Open2] ERROR: Invalid file header (expected 'BMD') in file %.64ls\n", modelPath.c_str());
        m_bCompletedAlloc = false;
        return false;
    }

    // These layout constraints are shared with the offline remaster.
    static_assert(sizeof(short) == 2 && sizeof(float) == 4 && sizeof(bool) == 1);
    static_assert(sizeof(Vertex_t) == 16 && sizeof(Normal_t) == 20 && sizeof(TexCoord_t) == 8);
    static_assert(sizeof(Triangle_t2) == 64 && sizeof(Triangle_t) <= sizeof(Triangle_t2));

    Version = static_cast<char>(fileData[3]);
    FileCursor archive{fileData, 4};
    std::unique_ptr<std::uint8_t[]> plaintext;
    if (Version == kEncryptedVersion)
    {
        std::size_t size = 0;
        plaintext = DecryptPayload(archive, size);
        if (!plaintext)
        {
            m_bCompletedAlloc = false;
            return false;
        }
        archive = {{plaintext.get(), size}, 0};
    }
    else if (Version != kPlainVersion)
    {
        if (Version == 0xE)
            wprintf(L"[Open2] Version: %d\n, not yet supported. File: %.64ls\n", Version, modelPath.c_str());
        else
            wprintf(L"[Open2] Unknown BMD version: %d\n in %.64ls\n", Version, modelPath.c_str());
        m_bCompletedAlloc = false;
        return false;
    }

    if (!archive.Has(kDiskNameBytes + 3 * sizeof(short)))
    {
        m_bCompletedAlloc = false;
        return false;
    }
    std::memset(Name, 0, sizeof(Name));
    archive.Copy(Name, kDiskNameBytes);
    Name[kDiskNameBytes] = '\0';
    archive.Copy(NumMeshs);
    archive.Copy(NumBones);
    archive.Copy(NumActions);
    if (!AllocateArchiveRecords())
        return false;
    if (!ReadModelRecords(archive, *this))
    {
        Release();
        m_bCompletedAlloc = false;
        return false;
    }
    Init(false);
    try
    {
        PrepareSkinStorage();
    }
    catch (const std::bad_alloc&)
    {
        Release();
        return false;
    }

    if (NumMeshs > 0)
    {
        UploadStaticVBOs();
    }

    m_bCompletedAlloc = true;
    return true;
}

bool BMD::AllocateArchiveRecords()
{
    constexpr int maxAnimationActions = 4096;
    if (NumMeshs < 0 || NumMeshs > MAX_MESH || NumBones < 0 || NumBones > MAX_BONES ||
        NumActions < 0 || NumActions > maxAnimationActions)
    {
        assert(NumBones <= MAX_BONES && "Bones 200");
        NumMeshs = NumBones = NumActions = 0;
        m_bCompletedAlloc = false;
        return false;
    }
    const int meshCount = std::max<int>(NumMeshs, 1);
    const int boneCount = std::max<int>(NumBones, 1);
    const int actionCount = std::max<int>(NumActions, 1);
    Meshs = AllocateRecords<Mesh_t>(meshCount);
    Bones = AllocateRecords<Bone_t>(boneCount);
    Actions = AllocateRecords<Action_t>(actionCount);
    Textures = AllocateRecords<Texture_t>(meshCount);
    IndexTexture = AllocateRecords<GLuint>(meshCount);
    if (Meshs && Bones && Actions && Textures && IndexTexture)
        return true;
    Release();
    m_bCompletedAlloc = false;
    return false;
}

namespace
{
template<class Append>
void AppendMeshes(const BMD& model, const Append& appendBytes)
{
    static_assert(sizeof(Triangle_t2) == 64, "Triangle_t2 on-disk record size must remain 64 bytes");
    static_assert(sizeof(Triangle_t::VertexIndex) == sizeof(Triangle_t2::VertexIndex) &&
                  std::is_same_v<decltype(Triangle_t::VertexIndex), decltype(Triangle_t2::VertexIndex)>);
    static_assert(sizeof(Triangle_t::NormalIndex) == sizeof(Triangle_t2::NormalIndex) &&
                  std::is_same_v<decltype(Triangle_t::NormalIndex), decltype(Triangle_t2::NormalIndex)>);
    static_assert(sizeof(Triangle_t::TexCoordIndex) == sizeof(Triangle_t2::TexCoordIndex) &&
                  std::is_same_v<decltype(Triangle_t::TexCoordIndex), decltype(Triangle_t2::TexCoordIndex)>);

    for (int i = 0; i < model.NumMeshs && model.Meshs != nullptr; ++i)
    {
        Mesh_t* m = &model.Meshs[i];
        appendBytes(&m->NumVertices, 2);
        appendBytes(&m->NumNormals, 2);
        appendBytes(&m->NumTexCoords, 2);
        appendBytes(&m->NumTriangles, 2);
        appendBytes(&m->Texture, 2);
        if (m->NumVertices > 0)
            appendBytes(m->Vertices, static_cast<size_t>(m->NumVertices) * sizeof(Vertex_t));
        if (m->NumNormals > 0)
            appendBytes(m->Normals, static_cast<size_t>(m->NumNormals) * sizeof(Normal_t));
        if (m->NumTexCoords > 0)
            appendBytes(m->TexCoords, static_cast<size_t>(m->NumTexCoords) * sizeof(TexCoord_t));
        for (int j = 0; j < m->NumTriangles && m->Triangles != nullptr; j++)
        {
            const Triangle_t& tri = m->Triangles[j];
            Triangle_t2 triDisk{};
            triDisk.Polygon = tri.Polygon;
            std::copy_n(tri.VertexIndex, std::size(triDisk.VertexIndex), triDisk.VertexIndex);
            std::copy_n(tri.NormalIndex, std::size(triDisk.NormalIndex), triDisk.NormalIndex);
            std::copy_n(tri.TexCoordIndex, std::size(triDisk.TexCoordIndex), triDisk.TexCoordIndex);
            appendBytes(&triDisk, sizeof(Triangle_t2));
        }
        appendBytes(model.Textures ? model.Textures[i].FileName : nullptr, 32);
    }
}

template<class Append>
void AppendActions(const BMD& model, const Append& appendBytes)
{
    for (int i = 0; i < model.NumActions && model.Actions != nullptr; ++i)
    {
        Action_t* a = &model.Actions[i];
        appendBytes(&a->NumAnimationKeys, 2);
        appendBytes(&a->LockPositions, 1);
        if (a->LockPositions && a->NumAnimationKeys > 0)
        {
            appendBytes(a->Positions, static_cast<size_t>(a->NumAnimationKeys) * sizeof(vec3_t));
        }
    }
}

template<class Append>
void AppendBones(const BMD& model, const Append& appendBytes)
{
    for (int i = 0; i < model.NumBones && model.Bones != nullptr; ++i)
    {
        const auto& bone = model.Bones[i];
        appendBytes(&bone.Dummy, 1);
        if (bone.Dummy)
            continue;
        appendBytes(bone.Name, kDiskNameBytes);
        appendBytes(&bone.Parent, 2);
        for (int action = 0; action < model.NumActions && model.Actions != nullptr; ++action)
        {
            const int keys = model.Actions[action].NumAnimationKeys;
            if (keys <= 0)
                continue;
            const auto* track = bone.BoneMatrixes ? &bone.BoneMatrixes[action] : nullptr;
            const auto bytes = static_cast<std::size_t>(keys) * sizeof(vec3_t);
            appendBytes(track ? track->Position : nullptr, bytes);
            appendBytes(track ? track->Rotation : nullptr, bytes);
        }
    }
}

} // namespace

bool BMD::Save2(wchar_t* DirName, wchar_t* ModelFileName)
{
    if (!DirName || !ModelFileName)
        return false;

    wchar_t ModelName[260] = {};  // #MG-03: was 64; bounded concat, no wcscpy/wcscat overflow
    wcsncat(ModelName, DirName, std::size(ModelName) - 1);
    wcsncat(ModelName, ModelFileName, std::size(ModelName) - 1 - wcslen(ModelName));
    FILE* fp = _wfopen(ModelName, L"wb");
    if (fp == nullptr)
        return false;
    putc('B', fp);
    putc('M', fp);
    putc('D', fp);
    Version = 12;
    fwrite(&Version, 1, 1, fp);

    std::vector<BYTE> buffer;
    buffer.reserve(64 * 1024);
    auto appendBytes = [&](const void* src, size_t len) {
        if (len == 0)
            return;
        const size_t oldSize = buffer.size();
        buffer.resize(oldSize + len, 0);
        if (src != nullptr)
        {
            memcpy(buffer.data() + oldSize, src, len);
        }
    };

    appendBytes(Name, 32);
    appendBytes(&NumMeshs, 2);
    appendBytes(&NumBones, 2);
    appendBytes(&NumActions, 2);

    AppendMeshes(*this, appendBytes);
    AppendActions(*this, appendBytes);
    AppendBones(*this, appendBytes);
    auto lSize = static_cast<long>(buffer.size());
    // The on-disk size field is 32-bit; writing a `long` would emit 8 bytes on
    // LP64 (Linux x64) and corrupt the file.
    auto lEncSize = static_cast<std::int32_t>(MapFileEncrypt(nullptr, buffer.data(), lSize));
    if (lEncSize <= 0)
    {
        fclose(fp);
        return false;
    }
    std::vector<BYTE> encBuffer(static_cast<size_t>(lEncSize));
    MapFileEncrypt(encBuffer.data(), buffer.data(), lSize);
    const bool ok = (fwrite(&lEncSize, sizeof(std::int32_t), 1, fp) == 1) &&
                    (fwrite(encBuffer.data(), static_cast<size_t>(lEncSize), 1, fp) == 1);
    fclose(fp);
    return ok;
}

// 职责：验证 SMD 导入网格上限与 DrawPreparedMesh 越界保护。
// 入口：main() 运行合成 60 网格 SMD 导入与越界绘制早退测试。
// 上游：CMake CTest (smd_mesh_limit_contract) 与独立 ASan/UBSan 回归。
// 下游：SMD2BMDModel、FixupSMD 与 BMD::DrawPreparedMesh。
// 不变量：NumMeshs 不超过 MAX_MESH，DrawPreparedMesh 拒绝越界或空网格索引。
#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Models/SMD.h"

#include <cstdio>
#include <cstring>
#include <memory>

void FixupSMD();
void SMD2BMDModel(int ID, int Actions);

namespace
{
using DrawPreparedMeshFn = void (BMD::*)(int, int, const float*, float, bool) const;

template <DrawPreparedMeshFn Member>
struct DrawPreparedMeshAccessor
{
    friend DrawPreparedMeshFn GetDrawPreparedMesh() { return Member; }
};

DrawPreparedMeshFn GetDrawPreparedMesh();
template struct DrawPreparedMeshAccessor<&BMD::DrawPreparedMesh>;

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "SMD mesh limit contract: %s\n", message);
    return condition;
}

void SeedSingleBone()
{
    std::memset(&NodeGroup, 0, sizeof(NodeGroup));
    NodeGroup.NodeNum        = 1;
    NodeGroup.Node[0].Parent = -1;
    std::snprintf(NodeGroup.Node[0].Name, sizeof(NodeGroup.Node[0].Name), "Root");
}

void SeedSyntheticTriangleGroup(int meshCount)
{
    std::memset(&TriangleGroup, 0, sizeof(TriangleGroup));
    TriangleGroup.TriangleNum = static_cast<short>(meshCount);
    for (int i = 0; i < meshCount; ++i)
    {
        std::snprintf(TriangleGroup.TextureName[i], sizeof(TriangleGroup.TextureName[i]), "tex_%02d.jpg", i);
        for (int corner = 0; corner < 3; ++corner)
        {
            SMDVertex_t& v = TriangleGroup.Vertex[i][corner];
            v.Node         = 0;
            v.Position[0]  = static_cast<float>(corner);
            v.Position[1]  = static_cast<float>(i);
            v.Position[2]  = 0.f;
            v.Normal[0]    = 0.f;
            v.Normal[1]    = 0.f;
            v.Normal[2]    = 1.f;
            v.TexCoordU    = 0.f;
            v.TexCoordV    = 0.f;
        }
    }
}

bool FixupAndImportCapsAtMaxMesh()
{
    constexpr int syntheticMeshCount = 60;
    SeedSingleBone();
    SeedSyntheticTriangleGroup(syntheticMeshCount);

    FixupSMD();
    if (!Check(MeshGroup.MeshNum == MAX_MESH, "FixupSMD did not cap MeshGroup.MeshNum at MAX_MESH"))
        return false;

    auto storage  = std::make_unique<BMD[]>(1);
    BMD* previous = Models;
    Models        = storage.get();

    SMD2BMDModel(0, 1);
    const short importedMeshes = storage[0].NumMeshs;
    const bool  hasMeshes      = storage[0].Meshs != nullptr;
    storage[0].Release();
    Models = previous;

    return Check(hasMeshes && importedMeshes == MAX_MESH, "SMD2BMDModel did not cap NumMeshs at MAX_MESH");
}

bool DirectOverflowMeshNumClampsToMaxMesh()
{
    constexpr int overflowMeshCount = 60;
    SeedSingleBone();
    SeedSyntheticTriangleGroup(MAX_MESH);
    FixupSMD();
    MeshGroup.MeshNum = overflowMeshCount;

    auto storage  = std::make_unique<BMD[]>(1);
    BMD* previous = Models;
    Models        = storage.get();

    SMD2BMDModel(0, 1);
    const short clampedMeshes = storage[0].NumMeshs;
    storage[0].Release();

    MeshGroup.MeshNum = 0;
    SMD2BMDModel(0, 1);
    const short zeroMeshes = storage[0].NumMeshs;
    const bool  zeroNull   = storage[0].Meshs == nullptr;
    Models                 = previous;

    if (!Check(clampedMeshes == MAX_MESH, "SMD2BMDModel did not clamp overflowing MeshGroup.MeshNum to MAX_MESH"))
        return false;
    return Check(zeroMeshes == 0 && zeroNull, "SMD2BMDModel did not reject non-positive MeshGroup.MeshNum");
}

bool DrawPreparedMeshGuardsOutOfRangeIndices()
{
    constexpr int syntheticMeshCount = 60;
    constexpr float tint[3]          = {1.f, 1.f, 1.f};
    const auto drawPreparedMesh      = GetDrawPreparedMesh();

    BMD model{};
    (model.*drawPreparedMesh)(0, RENDER_TEXTURE, tint, 1.f, true);

    TexCoord_t uvs[3] = {{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}};
    Triangle_t tri{};
    tri.Polygon = 3;
    for (int corner = 0; corner < 3; ++corner)
    {
        tri.VertexIndex[corner]   = static_cast<short>(corner);
        tri.NormalIndex[corner]   = static_cast<short>(corner);
        tri.TexCoordIndex[corner] = static_cast<short>(corner);
    }

    auto meshes                       = std::make_unique<Mesh_t[]>(syntheticMeshCount);
    meshes[MAX_MESH].NumVertices      = 3;
    meshes[MAX_MESH].NumNormals       = 3;
    meshes[MAX_MESH].NumTexCoords     = 3;
    meshes[MAX_MESH].NumTriangles     = 1;
    meshes[MAX_MESH].TexCoords        = uvs;
    meshes[MAX_MESH].Triangles        = &tri;
    model.Meshs                       = meshes.get();
    model.NumMeshs                    = syntheticMeshCount;

    (model.*drawPreparedMesh)(MAX_MESH, RENDER_TEXTURE, tint, 1.f, true);
    (model.*drawPreparedMesh)(-1, RENDER_TEXTURE, tint, 1.f, true);
    (model.*drawPreparedMesh)(syntheticMeshCount, RENDER_TEXTURE, tint, 1.f, true);

    model.Meshs    = nullptr;
    model.NumMeshs = 0;
    return true;
}
}  // namespace

int main()
{
    static_assert(MESH_MAX <= MAX_MESH, "MESH_MAX must stay within MAX_MESH");
    const bool ok = FixupAndImportCapsAtMaxMesh() && DirectOverflowMeshNumClampsToMaxMesh() &&
                    DrawPreparedMeshGuardsOutOfRangeIndices();
    return ok ? 0 : 1;
}

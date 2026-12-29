// 职责：验证 SMD 转 BMD 模型初始化、动画缓冲分配与 BMD::Release 资源回收契约。
// 入口：main() 执行合成 SMD 转换、部分动作释放与无条件释放回归用例。
// 协作者：SMD2BMD.cpp (FixupSMD/SMD2BMDModel/SMD2BMDAnimation) 与 ZzzBMD.cpp (BMD)。
// 不变量：Dummy 骨骼轨道与未锁定动作位移缓冲均不泄漏，三角形邻接字段零初始化且皮肤缓冲就绪。
#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Models/SMD.h"

#include <cmath>
#include <cstdio>
#include <cstring>

void FixupSMD();
void SMD2BMDModel(int ID, int Actions);
void SMD2BMDAnimation(int ID, bool LockPosition);

namespace
{
constexpr int kTestModelId = 0;
constexpr int kBoneCount = 2;
constexpr int kKeyCount = 2;
constexpr float kDeltaTolerance = 1e-5f;

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "SMD BMD lifecycle: %s\n", message);
    return condition;
}

bool Near(float lhs, float rhs)
{
    return std::fabs(lhs - rhs) <= kDeltaTolerance;
}

struct ScopedModelsSlot
{
    BMD slot{};
    BMD* previousModels = nullptr;

    ScopedModelsSlot() : previousModels(Models)
    {
        Models = &slot;
    }

    ~ScopedModelsSlot()
    {
        slot.Release();
        Models = previousModels;
    }
};

void PopulateSyntheticSmdMesh()
{
    std::memset(&NodeGroup, 0, sizeof(NodeGroup));
    std::memset(&TriangleGroup, 0, sizeof(TriangleGroup));
    std::memset(&MeshGroup, 0, sizeof(MeshGroup));

    NodeGroup.NodeNum = kBoneCount;
    std::strncpy(NodeGroup.Node[0].Name, "RootBone", sizeof(NodeGroup.Node[0].Name) - 1);
    NodeGroup.Node[0].Parent = -1;
    std::strncpy(NodeGroup.Node[1].Name, "DummyHelper", sizeof(NodeGroup.Node[1].Name) - 1);
    NodeGroup.Node[1].Parent = 0;

    TriangleGroup.TriangleNum = 1;
    std::strncpy(TriangleGroup.TextureName[0], "synthetic.jpg", sizeof(TriangleGroup.TextureName[0]) - 1);

    const float positions[3][3] = {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}};
    for (int corner = 0; corner < 3; ++corner)
    {
        auto& vertex = TriangleGroup.Vertex[0][corner];
        vertex.Node = 0;
        vertex.Position[0] = positions[corner][0];
        vertex.Position[1] = positions[corner][1];
        vertex.Position[2] = positions[corner][2];
        vertex.Normal[0] = 0.f;
        vertex.Normal[1] = 0.f;
        vertex.Normal[2] = 1.f;
        vertex.TexCoordU = static_cast<float>(corner) * 0.5f;
        vertex.TexCoordV = 0.25f;
    }
}

void PopulateSyntheticSkeleton()
{
    std::memset(&SkeletonGroup, 0, sizeof(SkeletonGroup));
    SkeletonGroup.TimeNum = kKeyCount;

    SkeletonGroup.Skeleton[0].Position[0][0] = 1.f;
    SkeletonGroup.Skeleton[0].Position[0][1] = 2.f;
    SkeletonGroup.Skeleton[0].Position[0][2] = 3.f;
    SkeletonGroup.Skeleton[1].Position[0][0] = 4.f;
    SkeletonGroup.Skeleton[1].Position[0][1] = 6.f;
    SkeletonGroup.Skeleton[1].Position[0][2] = 9.f;

    SkeletonGroup.Skeleton[0].Position[1][0] = 0.5f;
    SkeletonGroup.Skeleton[1].Position[1][0] = 1.5f;
}

bool VerifyPaletteIdentity(const BMD& model)
{
    if (!Check(model.m_PaletteCopy != nullptr, "m_PaletteCopy was not initialized"))
        return false;
    for (int bone = 0; bone < kBoneCount; ++bone)
    {
        const auto& matrix = model.m_PaletteCopy[bone];
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 4; ++col)
            {
                const float expected = (row == col) ? 1.f : 0.f;
                if (!Check(Near(matrix[row][col], expected), "m_PaletteCopy entry is not identity"))
                    return false;
            }
        }
    }
    return true;
}

bool VerifyTriangleEdgeInit(const BMD& model)
{
    if (!Check(model.NumMeshs == 1 && model.Meshs != nullptr, "expected one converted mesh"))
        return false;
    const auto& mesh = model.Meshs[0];
    if (!Check(mesh.NumTriangles == 1 && mesh.Triangles != nullptr, "expected one converted triangle"))
        return false;
    const auto& tri = mesh.Triangles[0];
    if (!Check(!tri.Front, "triangle Front flag was not zero-initialized"))
        return false;
    for (int edge = 0; edge < 4; ++edge)
    {
        if (!Check(tri.EdgeTriangleIndex[edge] == 0, "triangle EdgeTriangleIndex was not zero-initialized"))
            return false;
    }
    return true;
}

bool VerifyReleasedState(const BMD& model)
{
    return Check(model.Bones == nullptr && model.Actions == nullptr && model.Meshs == nullptr,
                 "release left model record pointers non-null") &&
           Check(model.m_PaletteCopy == nullptr && model.m_ClothCopy == nullptr,
                 "release left skin storage allocated") &&
           Check(model.NumBones == 0 && model.NumActions == 0 && model.NumMeshs == 0 && !model.m_bCompletedAlloc,
                 "release did not reset model counts or allocation flag");
}

bool VerifyFullSmdLifecycle()
{
    ScopedModelsSlot guard;
    PopulateSyntheticSmdMesh();
    FixupSMD();
    SMD2BMDModel(kTestModelId, 2);

    BMD& model = guard.slot;
    if (!Check(model.m_bCompletedAlloc, "m_bCompletedAlloc was not set after SMD2BMDModel"))
        return false;
    if (!VerifyPaletteIdentity(model) || !Check(model.m_ClothCopy != nullptr, "m_ClothCopy was not initialized"))
        return false;
    if (!VerifyTriangleEdgeInit(model))
        return false;
    if (!Check(model.NumBones == kBoneCount && !model.Bones[0].Dummy && model.Bones[1].Dummy != 0,
               "Dummy bone flag did not match Init(true)"))
        return false;

    PopulateSyntheticSkeleton();
    SMD2BMDAnimation(kTestModelId, false);
    SMD2BMDAnimation(kTestModelId, true);

    if (!Check(model.NumActions == 2, "expected two converted actions"))
        return false;
    if (!Check(!model.Actions[0].LockPositions && model.Actions[0].Positions == nullptr,
               "unlocked action unexpectedly allocated Positions"))
        return false;
    if (!Check(model.Actions[1].LockPositions && model.Actions[1].Positions != nullptr,
               "locked action did not allocate Positions"))
        return false;
    const auto& delta = model.Actions[1].Positions[0];
    if (!Check(Near(delta[0], 3.f) && Near(delta[1], 4.f) && Near(delta[2], 6.f),
               "locked action root-motion delta mismatch"))
        return false;

    model.Release();
    return VerifyReleasedState(model);
}

bool VerifyPartialActionsRelease()
{
    ScopedModelsSlot guard;
    PopulateSyntheticSmdMesh();
    FixupSMD();
    SMD2BMDModel(kTestModelId, 3);
    PopulateSyntheticSkeleton();
    SMD2BMDAnimation(kTestModelId, false);

    BMD& model = guard.slot;
    if (!Check(model.NumActions == 1 && model.m_bCompletedAlloc, "partial action setup failed"))
        return false;
    model.Release();
    return VerifyReleasedState(model);
}

bool VerifyUnconditionalReleaseOnLegacyBuffers()
{
    BMD model;
    model.NumBones = 1;
    model.NumActions = 1;
    model.Bones = new Bone_t[1]();
    model.Bones[0].Dummy = 1;
    model.Bones[0].BoneMatrixes = new BoneMatrix_t[1]();
    model.Bones[0].BoneMatrixes[0].Position = new vec3_t[2]();
    model.Bones[0].BoneMatrixes[0].Rotation = new vec3_t[2]();
    model.Bones[0].BoneMatrixes[0].Quaternion = new vec4_t[2]();

    model.Actions = new Action_t[1]();
    model.Actions[0].LockPositions = false;
    model.Actions[0].NumAnimationKeys = 2;
    model.Actions[0].Positions = new vec3_t[2]();

    model.Release();
    return VerifyReleasedState(model);
}
}  // namespace

int main()
{
    const bool ok = VerifyFullSmdLifecycle() && VerifyPartialActionsRelease() &&
                    VerifyUnconditionalReleaseOnLegacyBuffers();
    return ok ? 0 : 1;
}

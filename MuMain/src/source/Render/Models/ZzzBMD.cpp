// 职责：角色骨骼求值、模型载入与逐网格绘制分派。
// 入口：Animation、Transform、Open2、RenderMeshRange。
// 上游：游戏对象、动作系统与模型数据文件。
// 下游：BMDMeshBuffers.cpp 持有 VBO/IBO 与骨骼 UBO 提交流程。
// 不变量：逻辑顶点仍能即时读回；材质与投影沿用原绘制顺序。
#include "stdafx.h"
#include "Data/GameConfig/GameConfig.h"
#include "Render/HD/HDClientAsset.h"
#include <cstdint>
#include <cmath>
#include <cassert>
#include <cstdlib>
#include <new>
#include <utility>
#include "Render/Textures/ZzzOpenglUtil.h"

#include "Engine/Object/ZzzInfomation.h"
#include "ZzzBMD.h"
#include "BMDShadowProjection.h"
#include "SkeletalMeshGeometry.h"
#include "BMDPoseMath.h"
#include "BMDScalarSkin.h"
#include "BMDPreparedPose.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "SMD.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Shaders/ItemSpecularShader.h"
#include "Render/Shaders/PlanarShadowShader.h"
#include "Render/Shaders/BMDMeshShader.h"
#include "Render/Core/GlobalUBO.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include "Camera/CameraState.h"

#include "UI/Legacy/UIMng.h"
#include "Camera/CameraMove.h"
#include "Engine/Physics/PhysicsManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/BindState.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Core/Utilities/FrameProfiler.h"
#include <SDL3/SDL.h>

BMD* Models;
BMD* ModelsDump;

vec4_t BoneQuaternion[MAX_BONES];
short  BoundingVertices[MAX_BONES];
vec3_t BoundingMin[MAX_BONES];
vec3_t BoundingMax[MAX_BONES];

float BoneTransform[MAX_BONES][3][4];
thread_local const float (*g_pActiveBoneTransform)[3][4] = nullptr;
thread_local unsigned int g_BoneTransformVersion         = 0;

void SetActiveBoneTransform(const float (*ptr)[3][4])
{
    if (g_pActiveBoneTransform == ptr)
        return;
    g_pActiveBoneTransform = ptr;
    ++g_BoneTransformVersion;
}

void ResetActiveBoneTransform(const float (*ptr)[3][4])
{
    g_pActiveBoneTransform = ptr;
    ++g_BoneTransformVersion;
}

vec3_t VertexTransform[MAX_MESH][MAX_VERTICES];
vec3_t NormalTransform[MAX_MESH][MAX_VERTICES];
float  IntensityTransform[MAX_MESH][MAX_VERTICES];
vec3_t LightTransform[MAX_MESH][MAX_VERTICES];

// Only the render thread writes the shared readback arrays. Transform issues a new
// ticket, but cannot evict an unrelated mesh until a consumer really overwrites it.
static uint64_t g_SkinStampCounter{};
static uint64_t g_VertexTicket[MAX_MESH]{};
static uint64_t g_NormalTicket[MAX_MESH]{};
static constexpr bool g_LazyCpuSkin = true;

vec3_t RenderArrayVertices[MAX_VERTICES * 3];
vec4_t RenderArrayColors[MAX_VERTICES * 3];
vec2_t RenderArrayTexCoords[MAX_VERTICES * 3];

bool               StopMotion = false;
thread_local float ParentMatrix[3][4]{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}};

static vec3_t LightVector  = {0.f, -0.1f, -0.8f};
static vec3_t LightVector2 = {0.f, -0.5f, -0.8f};

namespace
{
namespace Pose = Render::Skeletal::Pose;

struct PoseKeys
{
    unsigned int action;
    Pose::KeySample key;
    bool lockRoot;
};

PoseKeys MakePoseKeys(const BMD& model, unsigned int action, float frame)
{
    if (action >= static_cast<unsigned int>(model.NumActions))
        action = 0;
    const auto& track = model.Actions[action];
    const auto sample = Pose::SampleKey(frame, track.NumAnimationKeys);
    return {action, sample, track.LockPositions};
}

const float* BoneQuaternion(const BoneMatrix_t& track, const int key, const float* headAngle, vec4_t computedHead)
{
    if (headAngle && track.Rotation)
    {
        vec3_t angles;
        VectorCopy(track.Rotation[key], angles);
        constexpr float kRadiansPerDegree = Q_PI / 180.f;
        angles[0] -= headAngle[0] * kRadiansPerDegree;
        angles[2] -= headAngle[1] * kRadiansPerDegree;
        AngleQuaternion(angles, computedHead);
        return computedHead;
    }
    return track.Quaternion ? track.Quaternion[key] : Pose::IdentityQuaternion;
}

void BuildLocalBone(const Bone_t& bone, const PoseKeys& from, const PoseKeys& to, const float* headAngle,
                    bool rootBone, float bodyHeight, Pose::Matrix& local)
{
    const auto& prior = bone.BoneMatrixes[from.action];
    const auto& current = bone.BoneMatrixes[to.action];
    if (!prior.Position || !current.Position)
    {
        Pose::SetIdentity(local);
        return;
    }

    vec4_t priorHead, currentHead, rotation;
    const float* first = BoneQuaternion(prior, from.key.index, headAngle, priorHead);
    const float* last = (from.action == to.action && from.key.index == to.key.index)
                            ? first
                            : BoneQuaternion(current, to.key.index, headAngle, currentHead);
    const float weight = to.key.weight;
    Pose::Interpolate(first, last, weight, rotation);
    QuaternionMatrix(rotation, local);

    // A locked action fixes only its own endpoint, not the endpoint in the other
    // action. Snapping both endpoints to the incoming clip's origin jumps at t=0.
    for (int axis = 0; axis < 3; ++axis)
    {
        const bool lockableAxis = rootBone && axis < 2;
        const int a = lockableAxis && from.lockRoot ? 0 : from.key.index;
        const int b = lockableAxis && to.lockRoot ? 0 : to.key.index;
        local[axis][3] = prior.Position[a][axis] * (1.f - weight) + current.Position[b][axis] * weight;
    }
    if (rootBone && (from.lockRoot || to.lockRoot))
        local[2][3] = Pose::RootCoordinate(prior.Position[from.key.index][2], current.Position[to.key.index][2],
                                            weight, bodyHeight, from.lockRoot, to.lockRoot);
}

void EvaluateBones(const BMD& model, Pose::Matrix* output, int capacity, const Pose::Matrix& placement,
                   unsigned int action, float frame, unsigned int priorAction, float priorFrame,
                   const float* headAngle, float bodyHeight)
{
    if (!output || capacity <= 0)
        return;
    const int limit = model.Bones ? std::clamp<int>(model.NumBones, 0, std::min(capacity, MAX_BONES)) : 0;
    if (!model.Actions || model.NumActions <= 0)
    {
        for (int i = 0; i < capacity; ++i)
            Pose::SetIdentity(output[i]);
        return;
    }

    auto from = MakePoseKeys(model, priorAction, priorFrame);
    auto to = MakePoseKeys(model, action, frame);
    if (model.Actions[from.action].NumAnimationKeys <= 0)
        from = to;
    if (model.Actions[to.action].NumAnimationKeys <= 0)
        to = from;
    const bool hasKeys = model.Actions[to.action].NumAnimationKeys > 0;

    for (int i = 0; i < limit; ++i)
    {
        const auto& bone = model.Bones[i];
        if (!hasKeys || bone.Dummy || !bone.BoneMatrixes)
        {
            Pose::SetIdentity(output[i]);
            continue;
        }

        Pose::Matrix local;
        BuildLocalBone(bone, from, to, i == model.BoneHead ? headAngle : nullptr, i == 0, bodyHeight, local);
        const auto& parent = bone.Parent >= 0 && bone.Parent < i ? output[bone.Parent] : placement;
        Pose::Compose(parent, local, output[i]);
    }
    for (int i = limit; i < capacity; ++i)
        Pose::SetIdentity(output[i]);
}

void BuildPlacement(const float* angles, float scale, const float* origin, Pose::Matrix& placement)
{
    if (angles)
        AngleMatrix(angles, placement);
    else
        Pose::SetIdentity(placement);
    if (!origin)
        return;
    for (int axis = 0; axis < 3; ++axis)
    {
        for (int column = 0; column < 3; ++column)
            placement[axis][column] *= scale;
        placement[axis][3] = origin[axis];
    }
}
}

void BMD::Animation(float (*BoneMatrix)[3][4], float AnimationFrame, float PriorFrame, unsigned short PriorAction,
                    vec3_t Angle, vec3_t HeadAngle, bool Parent, bool Translate, const float (*ExtParentMatrix)[4],
                    short CurrentActionArg, int BoneMatrixCapacity)
{
    const unsigned action = CurrentActionArg < 0 ? CurrentAction : static_cast<unsigned short>(CurrentActionArg);
    if (auto* prepared = Pose::activePreparedPose; prepared && prepared->output == BoneMatrix)
    {
        if (!Parent && !Translate && BoneMatrixCapacity == MAX_BONES && Angle && HeadAngle &&
            prepared->Matches({this, BoneMatrix, Bones, Actions, action, PriorAction, AnimationFrame, PriorFrame,
                               BodyHeight, BoneHead, NumBones, NumActions, {Angle[0], Angle[1], Angle[2]},
                               {HeadAngle[0], HeadAngle[1], HeadAngle[2]}, {}}))
        {
            std::memcpy(ParentMatrix, prepared->placement, sizeof(ParentMatrix));
            return;
        }

        // A different pose is about to overwrite this object's palette.
        prepared->model = nullptr;
    }

    Pose::Matrix placement;
    if (Parent)
        std::memcpy(placement, ExtParentMatrix ? ExtParentMatrix : ParentMatrix, sizeof(placement));
    else
    {
        BuildPlacement(Angle, BodyScale, Translate ? BodyOrigin : nullptr, placement);
        std::memcpy(ParentMatrix, placement, sizeof(placement));  // legacy implicit attachment call
    }

    EvaluateBones(*this, BoneMatrix, BoneMatrixCapacity, placement, action, AnimationFrame, PriorAction, PriorFrame,
                  HeadAngle, BodyHeight);
    const bool updatesActivePalette =
        BoneMatrix == g_pActiveBoneTransform || (g_pActiveBoneTransform == nullptr && BoneMatrix == BoneTransform);
    if (BoneMatrix && BoneMatrixCapacity > 0 && updatesActivePalette)
        ++g_BoneTransformVersion;
}

extern EGameScene SceneFlag;
extern int        EditFlag;

bool  HighLight = true;
float BoneScale = 1.f;

void BMD::PrepareSkinStorage()
{
    // Defer m_ClothCopy until first cloth write; reset any prior cloth cache on reload.
    m_ClothCopy.reset();
    m_ExternalMask = 0;
    if (!Meshs || NumMeshs <= 0)
        return;
    // Geometry may borrow the parent character's rig (including nodes beyond
    // this mesh-only asset's NumBones), so retain the complete palette ABI.
    if (!m_PaletteCopy)
        m_PaletteCopy = std::make_unique<BoneRows[]>(MAX_BONES);
    for (int i = 0; i < MAX_BONES; ++i)
        Render::Skeletal::Pose::SetIdentity(m_PaletteCopy[i]);
    m_SkinBoneCount = 1;
    const auto observe = [this](int n) {
        if (n >= 0 && n < MAX_BONES)
            m_SkinBoneCount = std::max(m_SkinBoneCount, n + 1);
    };
    for (int i = 0; i < std::min<int>(MAX_MESH, NumMeshs); ++i)
    {
        const auto& mesh = Meshs[i];
        for (int j = 0; mesh.Vertices && j < mesh.NumVertices; ++j) observe(mesh.Vertices[j].Node);
        for (int j = 0; mesh.Normals && j < mesh.NumNormals; ++j) observe(mesh.Normals[j].Node);
    }
}

bool BMD::EnsureClothCache() const
{
    if (m_ClothCopy)
        return true;
    if (!Meshs || NumMeshs <= 0)
        return false;
    try
    {
        auto cache = std::make_unique<ClothCache>();
        size_t count = 0;
        const int meshCount = std::min<int>(MAX_MESH, NumMeshs);
        for (int i = 0; i < meshCount; ++i)
        {
            cache->offset[i] = count;
            count += 3 * static_cast<size_t>(std::clamp<int>(Meshs[i].NumVertices, 0, MAX_VERTICES));
        }
        cache->positions.resize(count);
        m_ClothCopy = std::move(cache);
        return true;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
}

bool BMD::HasExternalVertices(int mesh) const
{
    static_assert(MAX_MESH <= 64);
    return mesh >= 0 && mesh < MAX_MESH && (m_ExternalMask & (uint64_t{1} << mesh));
}

void BMD::TransformCheap(float (*BoneMatrix)[3][4], vec3_t BoundingBoxMin, vec3_t BoundingBoxMax, OBB_t* OBB,
                         bool Translate, float _Scale)
{
    // The global palette is routinely rewritten in-place for the next model. A
    // delayed shadow/pick must not dereference that same address as the old pose.
    m_pCurrentBoneTransform = BoneMatrix;
    if (BoneMatrix && m_PaletteCopy && BoneMatrix != m_PaletteCopy.get())
    {
        std::memcpy(m_PaletteCopy.get(), BoneMatrix, m_SkinBoneCount * sizeof(BoneRows));
        m_pCurrentBoneTransform = m_PaletteCopy.get();
    }
    SetActiveBoneTransform(BoneMatrix);
    m_SourcePose = {BoneMatrix, g_BoneTransformVersion};
    m_LastTranslate = Translate;
    m_LastSkinScale = _Scale;
    m_LastBoneScale = BoneScale;
    m_LastBodyScale = BodyScale;
    VectorCopy(BodyOrigin, m_LastBodyOrigin);
    m_LastLightEnable = LightEnable;
    m_SkinStamp = ++g_SkinStampCounter;
    m_ExternalMask = 0;

    if (LightEnable)
    {
        vec3_t Position, lightAngle;
        VectorCopy(ShadowAngle, lightAngle);
        float Matrix[3][4];
        if (HighLight)
        {
            Vector(1.3f, 0.f, 2.f, Position);
        }
        else if (gMapManager.InBattleCastle())
        {
            Vector(0.5f, -1.f, 1.f, Position);
            Vector(0.f, 0.f, -45.f, lightAngle);
        }
        else
        {
            Vector(0.f, -1.5f, 0.f, Position);
        }

        AngleMatrix(lightAngle, Matrix);
        VectorIRotate(Position, Matrix,
                      m_LastLightPosition);  // DXP-20: for RenderMesh's GPU-skinned in-shader lighting
    }

    // Release/gameplay OBB: from the caller-supplied bounding box args, not a vertex-loop-derived
    // one -- this is Transform()'s own "else" branch (EditFlag != 2), which is why TransformCheap()
    // is only a valid substitute for Transform() in that same case (see header comment).
    if (!OBB || !BoundingBoxMin || !BoundingBoxMax)
        return;
    // Some attachment callers deliberately pass the same unused Temp vector twice.
    // Do not read an indeterminate point, or carry another instance's pick-box height.
    vec3_t empty{};
    if (BoundingBoxMin == BoundingBoxMax)
    {
        BoundingBoxMin = empty;
        BoundingBoxMax = BoundingBoxMin;
    }
    VectorAdd(BoundingBoxMin, m_LastBodyOrigin, OBB->StartPos);
    Vector(BoundingBoxMax[0] - BoundingBoxMin[0], 0.f, 0.f, OBB->XAxis);
    Vector(0.f, BoundingBoxMax[1] - BoundingBoxMin[1], 0.f, OBB->YAxis);
    Vector(0.f, 0.f, BoundingBoxMax[2] - BoundingBoxMin[2], OBB->ZAxis);
    fTransformedSize = std::max({0.f, OBB->XAxis[0], OBB->YAxis[1], OBB->ZAxis[2]});
}

void BMD::SkinVertex(int mesh, int vertexIndex, float (*BoneMatrix)[3][4], bool Translate, float _Scale,
                     vec3_t out) const
{
    if (!Meshs || !BoneMatrix || mesh < 0 || mesh >= NumMeshs || vertexIndex < 0 ||
        vertexIndex >= Meshs[mesh].NumVertices || !Meshs[mesh].Vertices)
    {
        Vector(0.f, 0.f, 0.f, out);
        return;
    }
    const Vertex_t* v    = &Meshs[mesh].Vertices[vertexIndex];
    const int       node = (v->Node >= 0 && v->Node < MAX_BONES) ? v->Node : 0;

    const float restScale = m_LastBoneScale == 1.f && _Scale != 0.f ? _Scale : 1.f;
    Render::Skeletal::ScalarSkin::Position(v->Position, BoneMatrix[node], restScale, m_LastBoneScale,
        Translate ? m_LastBodyScale : 1.f, Translate ? m_LastBodyOrigin : nullptr, out);
}

void BMD::SkinVertices(int mesh, float (*BoneMatrix)[3][4], bool Translate, float _Scale) const
{
    if (!Meshs || mesh < 0 || mesh >= NumMeshs || mesh >= MAX_MESH)
        return;
    g_VertexTicket[mesh] = 0; // direct public readback writes this same shared slice
    const Mesh_t* m        = &Meshs[mesh];
    const int     numVerts = std::min<int>(m->NumVertices, MAX_VERTICES);
    for (int j = 0; j < numVerts; j++)
        SkinVertex(mesh, j, BoneMatrix, Translate, _Scale, VertexTransform[mesh][j]);
}

void BMD::EnsureCpuVertices(int mesh) const
{
    if (mesh < 0)
    {
        for (int i = 0; i < NumMeshs; i++)
            EnsureCpuVertices(i);
        return;
    }

    if (mesh >= MAX_MESH || mesh >= NumMeshs)
        return;
    if (!Meshs || !m_SkinStamp || g_VertexTicket[mesh] == m_SkinStamp)
        return;
    if (HasExternalVertices(mesh) && m_ClothCopy)
    {
        const size_t count = std::clamp<int>(Meshs[mesh].NumVertices, 0, MAX_VERTICES);
        if (count)
        {
            const auto* savedVertices = m_ClothCopy->positions.data() + m_ClothCopy->offset[mesh];
            std::memcpy(VertexTransform[mesh], savedVertices, count * sizeof(vec3_t));
        }
    }
    else
        SkinVertices(mesh, m_pCurrentBoneTransform, m_LastTranslate, m_LastSkinScale);
    g_VertexTicket[mesh] = m_SkinStamp;
}

void BMD::EnsureCpuNormals(int mesh) const
{
    if (mesh < 0)
    {
        for (int i = 0; i < NumMeshs; i++)
            EnsureCpuNormals(i);
        return;
    }

    if (!Meshs || !m_pCurrentBoneTransform || mesh >= MAX_MESH || mesh >= NumMeshs)
        return;
    if (!m_SkinStamp || g_NormalTicket[mesh] == m_SkinStamp || !Meshs[mesh].Normals)
        return;

    const Mesh_t* m        = &Meshs[mesh];
    const int     numNorms = std::min<int>(m->NumNormals, MAX_VERTICES);
    for (int j = 0; j < numNorms; j++)
    {
        const Normal_t* sn   = &m->Normals[j];
        const int       node = (sn->Node >= 0 && sn->Node < MAX_BONES) ? sn->Node : 0;
        float*          tn   = NormalTransform[mesh][j];
        Render::Skeletal::ScalarSkin::RotateNormal(sn->Normal, m_pCurrentBoneTransform[node], tn);
        IntensityTransform[mesh][j] = m_LastLightEnable
                ? Render::Skeletal::ScalarSkin::Intensity(tn, m_LastLightPosition)
                : 1.f;
    }
    g_NormalTicket[mesh] = m_SkinStamp;
}

void BMD::MarkCpuVerticesExternallyWritten(int mesh) const
{
    if (!Meshs || !m_SkinStamp || mesh < 0 || mesh >= MAX_MESH || mesh >= NumMeshs)
        return;
    g_VertexTicket[mesh] = m_SkinStamp;
    // Cloth deformations are not reproducible by skinning. Allocate the model's
    // cloth backing on first write and retain just the written mesh slice.
    if (!EnsureClothCache())
        return;
    const size_t count = std::clamp<int>(Meshs[mesh].NumVertices, 0, MAX_VERTICES);
    if (count)
    {
        auto* savedVertices = m_ClothCopy->positions.data() + m_ClothCopy->offset[mesh];
        std::memcpy(savedVertices, VertexTransform[mesh], count * sizeof(vec3_t));
    }
    m_ExternalMask |= uint64_t{1} << mesh;
}

// Editor-only eager mode: bounds are accumulated before adding the world origin.
struct BMD::EagerSkinBounds
{
    vec3_t low{999999.f, 999999.f, 999999.f};
    vec3_t high{-999999.f, -999999.f, -999999.f};
    bool hasVertex = false;

    void Include(const float* position)
    {
        hasVertex = true;
        for (int axis = 0; axis < 3; ++axis)
        {
            if (position[axis] < low[axis])
                low[axis] = position[axis];
            if (position[axis] > high[axis])
                high[axis] = position[axis];
        }
    }
};

void BMD::SkinEditorGeometry(float (*BoneMatrix)[3][4], bool Translate, float scale,
    bool computeBounds, EagerSkinBounds& bounds)
{
    const float restScale = m_LastBoneScale == 1.f && scale != 0.f ? scale : 1.f;
    const float bodyScale = Translate ? m_LastBodyScale : 1.f;
    const int meshLimit    = std::min<int>(NumMeshs, MAX_MESH);
    for (int i = 0; i < meshLimit; i++)
    {
        const auto& mesh = Meshs[i];
        const int numVerts = std::min<int>(mesh.NumVertices, MAX_VERTICES);
        for (int j = 0; j < numVerts; j++)
        {
            Vertex_t* v    = &mesh.Vertices[j];
            const int node = (v->Node >= 0 && v->Node < MAX_BONES) ? v->Node : 0;
            float*    vp   = VertexTransform[i][j];

            Render::Skeletal::ScalarSkin::Position(v->Position, BoneMatrix[node], restScale, m_LastBoneScale,
                bodyScale, nullptr, vp);
            if (computeBounds)
                bounds.Include(vp);
            if (Translate)
                VectorAdd(vp, BodyOrigin, vp);
        }

        const int numNorms = std::min<int>(mesh.NumNormals, MAX_VERTICES);
        for (int j = 0; j < numNorms; j++)
        {
            Normal_t* sn   = &mesh.Normals[j];
            const int node = (sn->Node >= 0 && sn->Node < MAX_BONES) ? sn->Node : 0;
            float*    tn   = NormalTransform[i][j];
            Render::Skeletal::ScalarSkin::RotateNormal(sn->Normal, BoneMatrix[node], tn);
            IntensityTransform[i][j] = m_LastLightEnable
                ? Render::Skeletal::ScalarSkin::Intensity(tn, m_LastLightPosition)
                : 1.f;
        }
        g_VertexTicket[i] = m_SkinStamp;
        g_NormalTicket[i] = m_SkinStamp;
    }
}

void BMD::Transform(float (*BoneMatrix)[3][4], vec3_t BoundingBoxMin, vec3_t BoundingBoxMax, OBB_t* OBB, bool Translate,
                    float _Scale)
{
    FRAME_PROFILE(Skinning);  // DXP-20 increment 1 baseline measurement
    TransformCheap(BoneMatrix, BoundingBoxMin, BoundingBoxMax, OBB, Translate, _Scale);

    // Only the editor needs a mesh-derived picking box rather than a deferred CPU skin.
    if ((g_LazyCpuSkin && EditFlag != 2) || !Meshs || !BoneMatrix)
        return;
#ifdef _DEBUG
    const bool computeBounds = true;
#else
    const bool computeBounds = (EditFlag == 2);
#endif
    EagerSkinBounds bounds;
    SkinEditorGeometry(BoneMatrix, Translate, _Scale, computeBounds, bounds);
    if (!bounds.hasVertex)
    {
        Vector(0.f, 0.f, 0.f, bounds.low);
        Vector(0.f, 0.f, 0.f, bounds.high);
    }
    if (EditFlag == 2 && OBB != nullptr)
    {
        // Overrides TransformCheap()'s args-based OBB with the vertex-loop-derived bounds --
        // the map-editor-only accurate path.
        VectorCopy(bounds.low, OBB->StartPos);
        OBB->XAxis[0] = (bounds.high[0] - bounds.low[0]);
        OBB->YAxis[1] = (bounds.high[1] - bounds.low[1]);
        OBB->ZAxis[2] = (bounds.high[2] - bounds.low[2]);
        VectorAdd(OBB->StartPos, BodyOrigin, OBB->StartPos);
        OBB->XAxis[1] = 0.f;
        OBB->XAxis[2] = 0.f;
        OBB->YAxis[0] = 0.f;
        OBB->YAxis[2] = 0.f;
        OBB->ZAxis[0] = 0.f;
        OBB->ZAxis[1] = 0.f;
    }
    if (computeBounds)
    {
        fTransformedSize =
            std::max<float>(std::max<float>(bounds.high[0] - bounds.low[0], bounds.high[1] - bounds.low[1]),
                            bounds.high[2] - bounds.low[2]);
    }
}

void BMD::TransformByObjectBone(vec3_t vResultPosition, OBJECT* pObject, int iBoneNumber, vec3_t vRelativePosition)
{
    if (vResultPosition == nullptr)
        return;

    if (pObject == nullptr)
    {
        Vector(0.f, 0.f, 0.f, vResultPosition);
        assert(!"Empty Bone");
        return;
    }
    if (iBoneNumber < 0 || iBoneNumber >= NumBones || iBoneNumber >= MAX_BONES)
    {
        VectorCopy(pObject->Position, vResultPosition);
        assert(!"Bone number error");
        return;
    }

    float (*TransformMatrix)[4];
    if (pObject->BoneTransform != nullptr)
    {
        TransformMatrix = pObject->BoneTransform[iBoneNumber];
    }
    else
    {
        TransformMatrix = BoneTransform[iBoneNumber];
    }

    vec3_t vTemp;
    if (vRelativePosition == nullptr)
    {
        vTemp[0] = TransformMatrix[0][3];
        vTemp[1] = TransformMatrix[1][3];
        vTemp[2] = TransformMatrix[2][3];
    }
    else
    {
        VectorTransform(vRelativePosition, TransformMatrix, vTemp);
    }
    // The matrix belongs to the supplied instance, not the BMD template's last draw.
    VectorScale(vTemp, pObject->Scale, vTemp);
    VectorAdd(vTemp, pObject->Position, vResultPosition);
}

void BMD::TransformByBoneMatrix(vec3_t vResultPosition, float (*BoneMatrix)[4], vec3_t vWorldPosition,
                                vec3_t vRelativePosition)
{
    if (vResultPosition == nullptr)
        return;

    if (BoneMatrix == nullptr)
    {
        if (vWorldPosition != nullptr)
        {
            VectorCopy(vWorldPosition, vResultPosition);
        }
        else
        {
            Vector(0.f, 0.f, 0.f, vResultPosition);
        }
        assert(!"Empty Matrix");
        return;
    }

    vec3_t vTemp;
    if (vRelativePosition == nullptr)
    {
        vTemp[0] = BoneMatrix[0][3];
        vTemp[1] = BoneMatrix[1][3];
        vTemp[2] = BoneMatrix[2][3];
    }
    else
    {
        VectorTransform(vRelativePosition, BoneMatrix, vTemp);
    }
    if (vWorldPosition != nullptr)
    {
        VectorScale(vTemp, BodyScale, vTemp);
        VectorAdd(vTemp, vWorldPosition, vResultPosition);
    }
    else
    {
        VectorScale(vTemp, BodyScale, vResultPosition);
    }
}

void BMD::TransformPosition(float (*Matrix)[4], vec3_t Position, vec3_t WorldPosition, bool Translate)
{
    if (Translate)
    {
        vec3_t p;
        VectorTransform(Position, Matrix, p);
        VectorScale(p, BodyScale, p);
        VectorAdd(p, BodyOrigin, WorldPosition);
    }
    else
        VectorTransform(Position, Matrix, WorldPosition);
}

void BMD::RotationPosition(float (*Matrix)[4], vec3_t Position, vec3_t WorldPosition)
{
    vec3_t p;
    VectorRotate(Position, Matrix, p);
    VectorScale(p, BodyScale, WorldPosition);
    for (int i = 0; i < 3; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            ParentMatrix[i][j] = Matrix[i][j];
        }
    }
}

namespace
{
bool ApplyAnimationTerminalFrame(const Action_t& action, int currentAction, int period, float& frame)
{
    if (action.Loop)
    {
        if (frame >= static_cast<float>(action.NumAnimationKeys))
        {
            constexpr float kTerminalFraction = 0.01f;
            frame = static_cast<float>(action.NumAnimationKeys) - kTerminalFraction;
            return false;
        }
    }
    else
    {
        float fTemp;

        if (SceneFlag == CHARACTER_SCENE)
        {
            fTemp = frame + 2;
        }
        else if (gMapManager.WorldActive == WD_39KANTURU_3RD && currentAction == MONSTER01_APEAR)
        {
            fTemp = frame + 1;
        }
        else
        {
            fTemp = frame;
        }

        if (fTemp >= static_cast<float>(period))
        {
            frame = std::fmod(frame, static_cast<float>(period));
            return false;
        }
    }
    return true;
}
}

bool BMD::PlayAnimation(float* AnimationFrame, float* PriorAnimationFrame, unsigned short* PriorAction, float Speed,
                        vec3_t Origin, vec3_t Angle)
{
    bool Loop = true;

    if (!AnimationFrame || !PriorAnimationFrame || !PriorAction || !Actions ||
        NumActions <= 0 || CurrentAction >= NumActions)
    {
        return Loop;
    }

    const auto& action = Actions[CurrentAction];
    if (action.NumAnimationKeys <= 1)
    {
        *AnimationFrame = 0.f;
        CurrentAnimation = 0.f;
        CurrentAnimationFrame = 0;
        return Loop;
    }

    if (!std::isfinite(*AnimationFrame) || *AnimationFrame < 0.f)
        *AnimationFrame = 0.f;
    const auto previous = Pose::SampleKey(*AnimationFrame, action.NumAnimationKeys);
    const float step = Speed * FPS_ANIMATION_FACTOR;
    if (!std::isfinite(step))
        return Loop;
    *AnimationFrame += step;
    if (!std::isfinite(*AnimationFrame))
        *AnimationFrame = 0.f;

    const int period = action.NumAnimationKeys - (action.LockPositions && !action.Loop ? 1 : 0);
    if (*AnimationFrame < 0.f)
    {
        *AnimationFrame = std::fmod(*AnimationFrame, static_cast<float>(period));
        if (*AnimationFrame < 0.f)
            *AnimationFrame += static_cast<float>(period);
    }
    const auto next = Pose::SampleKey(*AnimationFrame, action.NumAnimationKeys);
    if (previous.index != next.index || *AnimationFrame >= static_cast<float>(period))
    {
        *PriorAction = CurrentAction;
        *PriorAnimationFrame = static_cast<float>(previous.index);
    }

    Loop = ApplyAnimationTerminalFrame(action, CurrentAction, period, *AnimationFrame);
    CurrentAnimation      = *AnimationFrame;
    CurrentAnimationFrame = (int)maxf(0, CurrentAnimation);

    return Loop;
}
namespace
{
// Each helper borrows this thread's single fixed palette only for evaluation
// and immediately copies out positions (no callback, rendering, or escaping
// pointer while the scratch is borrowed).
alignas(16) thread_local Pose::Matrix attachmentScratch[MAX_BONES];
constexpr vec3_t kNoHeadMotion{};

bool HasPoseDestination(const BMD& model, const void* output)
{
    return output && model.NumBones > 0 && model.NumBones <= MAX_BONES;
}

bool ResolveAttachment(const BMD* ownerModel, const OBJECT* owner, int link, Pose::Matrix& matrix, vec3_t linkPosition)
{
    if (!owner || !owner->BoneTransform || link < 0 || link >= MAX_BONES ||
        (ownerModel && ownerModel->NumBones > 0 && link >= ownerModel->NumBones))
        return false;
    std::memcpy(matrix, owner->BoneTransform[link], sizeof(matrix));
    for (int axis = 0; axis < 3; ++axis)
    {
        matrix[axis][3] *= owner->Scale;
        if (linkPosition)
            linkPosition[axis] = matrix[axis][3];
        matrix[axis][3] += owner->Position[axis];
    }
    return true;
}

void EvaluateAttachment(const BMD& model, const Pose::Matrix& placement, vec3_t* output, Pose::Matrix* global)
{
    EvaluateBones(model, attachmentScratch, model.NumBones, Pose::Identity, model.CurrentAction, 0.f, 0, 0.f,
                  kNoHeadMotion, model.BodyHeight);
    // Dummy slots in the older local evaluation were explicitly composed with
    // the owner transform too. Preserve those positions for attached effects.
    for (int i = 0; i < model.NumBones; ++i)
    {
        Pose::Matrix composed;
        Pose::Compose(placement, attachmentScratch[i], composed);
        Vector(composed[0][3], composed[1][3], composed[2][3], output[i]);
        if (global)
            std::memcpy(global[i], composed, sizeof(composed));
    }
    if (global)
        for (int i = model.NumBones; i < MAX_BONES; ++i)
            Pose::SetIdentity(global[i]);
}
}

void BMD::AnimationTransformWithAttachHighModel_usingGlobalTM(OBJECT* owner, BMD* ownerModel, int link,
                                                              vec3_t& linkPosition, vec3_t* output,
                                                              bool applyToVertices)
{
    Pose::Matrix placement;
    if (!HasPoseDestination(*this, output) || !ResolveAttachment(ownerModel, owner, link, placement, linkPosition))
        return;

    EvaluateAttachment(*this, placement, output, BoneTransform);
    if (applyToVertices)
    {
        vec3_t zero{};
        OBB_t bounds{};
        Transform(BoneTransform, zero, zero, &bounds, false);
    }
}

void BMD::AnimationTransformWithAttachHighModel(OBJECT* owner, BMD* ownerModel, int link, vec3_t& linkPosition,
                                                vec3_t* output)
{
    Pose::Matrix placement;
    if (HasPoseDestination(*this, output) && ResolveAttachment(ownerModel, owner, link, placement, linkPosition))
        EvaluateAttachment(*this, placement, output, nullptr);
}

void BMD::AnimationTransformOnlySelf(vec3_t* output, const OBJECT* object)
{
    if (!object || !HasPoseDestination(*this, output))
        return;
    Pose::Matrix placement;
    BuildPlacement(object->Angle, object->Scale, object->Position, placement);
    EvaluateBones(*this, attachmentScratch, NumBones, placement, object->CurrentAction, object->AnimationFrame,
                  object->PriorAction, object->PriorAnimationFrame, kNoHeadMotion, BodyHeight);
    for (int i = 0; i < NumBones; ++i)
        Vector(attachmentScratch[i][0][3], attachmentScratch[i][1][3], attachmentScratch[i][2][3], output[i]);
}

void BMD::AnimationTransformOnlySelf(vec3_t* output, const vec3_t& angles, const vec3_t& origin, const float& scale,
                                     OBJECT* reference, const float frameArea, const float weight)
{
    if (!HasPoseDestination(*this, output))
        return;

    Pose::Matrix placement;
    BuildPlacement(angles, scale, origin, placement);
    float frame = reference ? reference->AnimationFrame : 0.f;
    if (reference && weight >= 0.f && frameArea > 0.f)
        frame -= frameArea * (1.f - std::min(weight, 1.f));

    EvaluateBones(*this, attachmentScratch, NumBones, placement, reference ? reference->CurrentAction : CurrentAction,
                  frame, reference ? reference->PriorAction : 0, reference ? reference->PriorAnimationFrame : 0.f,
                  kNoHeadMotion, BodyHeight);
    for (int i = 0; i < NumBones; ++i)
        Vector(attachmentScratch[i][0][3], attachmentScratch[i][1][3], attachmentScratch[i][2][3], output[i]);
}

vec3_t g_vright;                   // needs to be set to viewer's right in order for chrome to work
int    g_smodels_total = 1;        // cookie
float  g_chrome[MAX_VERTICES][2];  // texture coords for surface normals
int    g_chromeage[MAX_BONES];     // last time chrome vectors were updated
vec3_t g_chromeup[MAX_BONES];      // chrome vector "up" in bone reference frames
vec3_t g_chromeright[MAX_BONES];   // chrome vector "right" in bone reference frames

void BMD::Chrome(float* pchrome, int bone, vec3_t normal)
{
    if (pchrome == nullptr)
        return;
    if (bone < 0 || bone >= MAX_BONES)
        bone = 0;

    Vector(0.f, 0.f, 1.f, g_vright);

    float n;

    {
        vec3_t chromeupvec;
        vec3_t chromerightvec;
        vec3_t tmp;
        VectorScale(BodyOrigin, -1, tmp);
        VectorNormalize(tmp);
        CrossProduct(tmp, g_vright, chromeupvec);
        VectorNormalize(chromeupvec);
        CrossProduct(tmp, chromeupvec, chromerightvec);
        VectorNormalize(chromerightvec);

        VectorCopy(chromeupvec, g_chromeup[bone]);
        VectorCopy(chromerightvec, g_chromeright[bone]);
        g_chromeage[bone] = g_smodels_total;
    }

    n          = DotProduct(normal, g_chromeright[bone]);
    pchrome[0] = (n + 1.f);  // FIX: make this a float

    n          = DotProduct(normal, g_chromeup[bone]);
    pchrome[1] = (n + 1.f);  // FIX: make this a float
}

void BMD::Lighting(float* pLight, Light_t* lp, vec3_t Position, vec3_t Normal)
{
    vec3_t Light;
    VectorSubtract(lp->Position, Position, Light);
    float Length = sqrtf(Light[0] * Light[0] + Light[1] * Light[1] + Light[2] * Light[2]);
    if (Length <= 1e-6f)
        return;

    float LightCos = (DotProduct(Normal, Light) / Length) * 0.8f + 0.3f;
    if (Length > lp->Range)
        LightCos -= (Length - lp->Range) * 0.01f;
    if (LightCos < 0.f)
        LightCos = 0.f;
    pLight[0] += LightCos * lp->Color[0];
    pLight[1] += LightCos * lp->Color[1];
    pLight[2] += LightCos * lp->Color[2];
}

///////////////////////////////////////////////////////////////////////////////
// light map
///////////////////////////////////////////////////////////////////////////////

#define AXIS_X 0
#define AXIS_Y 1
#define AXIS_Z 2

float SubPixel = 16.f;

void SmoothBitmap(int Width, int Height, unsigned char* Buffer)
{
    int RowStride = Width * 3;
    for (int i = 1; i < Height - 1; i++)
    {
        for (int j = 1; j < Width - 1; j++)
        {
            int Index = (i * Width + j) * 3;
            for (int k = 0; k < 3; k++)
            {
                Buffer[Index] =
                    (Buffer[Index - RowStride - 3] + Buffer[Index - RowStride] + Buffer[Index - RowStride + 3] +
                     Buffer[Index - 3] + Buffer[Index + 3] + Buffer[Index + RowStride - 3] + Buffer[Index + RowStride] +
                     Buffer[Index + RowStride + 3]) /
                    8;
                Index++;
            }
        }
    }
}

bool BMD::CollisionDetectLineToMesh(vec3_t Position, vec3_t Target, bool Collision, int Mesh, int Triangle)
{
    if (!Meshs || NumMeshs <= 0)
        return false;

    EnsureCpuVertices(-1);  // DXP-20 inc4: mouse-picking/lightmap-bake reader, not in the original spec's consumer list
    const int meshLimit = std::min<int>(NumMeshs, MAX_MESH);
    for (int i = 0; i < meshLimit; i++)
    {
        Mesh_t* m = &Meshs[i];
        if (!m->Triangles || m->NumVertices <= 0)
            continue;
        const int vertLimit = std::min<int>(m->NumVertices, MAX_VERTICES);

        for (int j = 0; j < m->NumTriangles; j++)
        {
            if (i == Mesh && j == Triangle)
                continue;
            Triangle_t* tp = &m->Triangles[j];
            if (tp->Polygon != 3 && tp->Polygon != 4)
                continue;
            const int v0 = tp->VertexIndex[0];
            const int v1 = tp->VertexIndex[1];
            const int v2 = tp->VertexIndex[2];
            const int v3 = (tp->Polygon == 4) ? tp->VertexIndex[3] : v2;
            if (v0 < 0 || v0 >= vertLimit || v1 < 0 || v1 >= vertLimit || v2 < 0 || v2 >= vertLimit || v3 < 0 ||
                v3 >= vertLimit)
                continue;

            float* vp1 = VertexTransform[i][v0];
            float* vp2 = VertexTransform[i][v1];
            float* vp3 = VertexTransform[i][v2];
            float* vp4 = VertexTransform[i][v3];

            vec3_t Normal;
            FaceNormalize(vp1, vp2, vp3, Normal);
            bool success =
                CollisionDetectLineToFace(Position, Target, tp->Polygon, vp1, vp2, vp3, vp4, Normal, Collision);
            if (success == true)
                return true;
        }
    }
    return false;
}

namespace
{
void LightmapSamplePosition(vec3_t p, const float* np, float d, const float* BoundingMin,
    const float* BoundingMax, int Axis, float columnOffset, float rowOffset)
{
    Vector(0.f, 0.f, 0.f, p);
    switch (Axis)
    {
        case AXIS_Z:
            p[0] = BoundingMin[0] + columnOffset;
            p[1] = BoundingMin[1] + rowOffset;
            if (p[0] >= BoundingMax[0])
                p[0] = BoundingMax[0];
            if (p[1] >= BoundingMax[1])
                p[1] = BoundingMax[1];
            if (fabsf(np[2]) > 1e-6f)
                p[2] = (np[0] * p[0] + np[1] * p[1] + d) / -np[2];
            break;
        case AXIS_Y:
            p[0] = BoundingMin[0] + (float)columnOffset;
            p[2] = BoundingMin[2] + (float)rowOffset;
            if (p[0] >= BoundingMax[0])
                p[0] = BoundingMax[0];
            if (p[2] >= BoundingMax[2])
                p[2] = BoundingMax[2];
            if (fabsf(np[1]) > 1e-6f)
                p[1] = (np[0] * p[0] + np[2] * p[2] + d) / -np[1];
            break;
        case AXIS_X:
            p[2] = BoundingMin[2] + columnOffset;
            p[1] = BoundingMin[1] + rowOffset;
            if (p[2] >= BoundingMax[2])
                p[2] = BoundingMax[2];
            if (p[1] >= BoundingMax[1])
                p[1] = BoundingMax[1];
            if (fabsf(np[0]) > 1e-6f)
                p[0] = (np[2] * p[2] + np[1] * p[1] + d) / -np[0];
            break;
    }
}
}

void BMD::CreateLightMapSurface(Light_t* lp, Mesh_t* m, int i, int j, int MapWidth, int MapHeight, int MapWidthMax,
                                int MapHeightMax, vec3_t BoundingMin, vec3_t BoundingMax, int Axis)
{
    if (!lp || !m || !m->Triangles || !LightMaps || NumLightMaps < 0 || i < 0 || i >= NumMeshs || i >= MAX_MESH ||
        j < 0 || j >= m->NumTriangles || MapWidthMax <= 0 || MapHeightMax <= 0)
        return;

    EnsureCpuVertices(i);  // DXP-20 inc4: lightmap bake reader, not in the original spec's consumer list
    EnsureCpuNormals(i);
    int         k, l;
    Triangle_t* tp  = &m->Triangles[j];
    const int   ni0 = tp->NormalIndex[0];
    const int   vi0 = tp->VertexIndex[0];
    if (ni0 < 0 || ni0 >= m->NumNormals || ni0 >= MAX_VERTICES || vi0 < 0 || vi0 >= m->NumVertices ||
        vi0 >= MAX_VERTICES)
        return;

    float* np = NormalTransform[i][ni0];
    float* vp = VertexTransform[i][vi0];
    float  d  = -DotProduct(vp, np);

    const int clampedWidthMax  = std::min<int>(MapWidthMax, 255);
    const int clampedHeightMax = std::min<int>(MapHeightMax, 255);

    Bitmap_t* lmp = &LightMaps[NumLightMaps];
    if (lmp->Buffer != nullptr && (lmp->Width < clampedWidthMax || lmp->Height < clampedHeightMax))
    {
        delete[] lmp->Buffer;
        lmp->Buffer = nullptr;
    }
    if (lmp->Buffer == nullptr)
    {
        lmp->Width      = static_cast<unsigned char>(clampedWidthMax);
        lmp->Height     = static_cast<unsigned char>(clampedHeightMax);
        int BufferBytes = static_cast<int>(lmp->Width) * static_cast<int>(lmp->Height) * 3;
        lmp->Buffer     = new unsigned char[BufferBytes];
        memset(lmp->Buffer, 0, BufferBytes);
    }

    const int boundWidth  = std::min<int>(MapWidth, lmp->Width);
    const int boundHeight = std::min<int>(MapHeight, lmp->Height);
    const int rowStride   = static_cast<int>(lmp->Width);

    for (k = 0; k < boundHeight; k++)
    {
        for (l = 0; l < boundWidth; l++)
        {
            vec3_t p;
            LightmapSamplePosition(p, np, d, BoundingMin, BoundingMax, Axis, l * SubPixel, k * SubPixel);
            vec3_t Direction;
            VectorSubtract(p, lp->Position, Direction);
            VectorNormalize(Direction);
            VectorSubtract(p, Direction, p);
            if (CollisionDetectLineToMesh(lp->Position, p, true, i, j))
                continue;
            unsigned char* Bitmap = &lmp->Buffer[(k * rowStride + l) * 3];
            vec3_t         Light;
            Vector(0.f, 0.f, 0.f, Light);
            Lighting(Light, lp, p, np);
            for (int c = 0; c < 3; c++)
            {
                int color = Bitmap[c];
                color += (unsigned char)(Light[c] * 255.f);
                if (color > 255)
                    color = 255;
                Bitmap[c] = color;
            }
        }
    }
}

void BMD::CreateLightMaps() {}

void BMD::BindLightMaps()
{
    if (LightMapEnable == true)
        return;

    for (int i = 0; i < NumLightMaps; i++)
    {
        Bitmap_t* lmp = &LightMaps[i];
        if (lmp->Buffer != nullptr)
        {
            SmoothBitmap(lmp->Width, lmp->Height, lmp->Buffer);
            SmoothBitmap(lmp->Width, lmp->Height, lmp->Buffer);

            BindTexture2D(0, i + IndexLightMap);
            // DXP-08a: same GL_TEXTURE_ENV no-op as GlobalBitmap.cpp's OpenTga — FFP-only
            // texture-combiner state the shader path never reads, guarded rather than deleted.
            if (!g_CoreProfile)
                glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, lmp->Width, lmp->Height, 0, GL_RGB, GL_UNSIGNED_BYTE, lmp->Buffer);
        }
    }
    LightMapEnable = true;
}

void BMD::ReleaseLightMaps()
{
    if (LightMapEnable == false)
        return;
    for (int i = 0; i < NumLightMaps; i++)
    {
        Bitmap_t* lmp = &LightMaps[i];
        if (lmp->Buffer != nullptr)
        {
            // Allocated with new unsigned char[BufferBytes] in CreateLightMapSurface;
            // a scalar delete here was a type mismatch and undefined behavior.
            delete[] lmp->Buffer;
            lmp->Buffer = nullptr;
        }
    }
    LightMapEnable = false;
}

// TASK-27: per-body MVP cache. Both VBO paths in RenderMesh() need Proj*ModelView, but
// querying it via glGetFloatv per mesh is redundant driver work — the GL matrices provably
// cannot change between meshes of one BeginRender()/EndRender() bracket (RenderMesh contains
// no matrix ops, and no bracket in the codebase mutates matrices between RenderMesh calls;
// verified 2026-07-31 across ZzzObject.cpp + all GameMap callers). The cache is scoped
// strictly to the bracket: direct RenderMesh() calls outside a bracket always recompute,
// and nested brackets (BeginRender → RenderBody → EndRender) fall back to recomputing
// after the inner EndRender — conservative, never stale. Render-thread only.
static GLfloat s_BodyMVP[16];
static bool    s_InBodyRender = false;
static bool    s_BodyMVPValid = false;

// GlobalUBO is the CPU source of truth for MVP (fed by BeginOpengl()/BeginBitmap() per DXP-07a/b);
// GetCurrentMVP() just applies the per-body cache on top of it.
static void GetCurrentMVP(GLfloat outMVP[16])
{
    if (s_InBodyRender && s_BodyMVPValid)
    {
        memcpy(outMVP, s_BodyMVP, sizeof(s_BodyMVP));
        return;
    }

    memcpy(outMVP, GlobalUBO::Instance().GetMVP(), sizeof(GLfloat) * 16);

    if (s_InBodyRender)
    {
        memcpy(s_BodyMVP, outMVP, sizeof(s_BodyMVP));
        s_BodyMVPValid = true;
    }
}

void BMD::BeginRender(float Alpha)
{
    s_InBodyRender = true;
    s_BodyMVPValid = false;
}

void BMD::EndRender()
{
    s_InBodyRender = false;
    s_BodyMVPValid = false;
}

extern double WorldTime;
extern int    WaterTextureNumber;

static int s_CoinHeapVertexCount = 0;

void BMD::BeginRenderCoinHeap()
{
    s_CoinHeapVertexCount = 0;
    if (!Meshs || !IndexTexture || NumMeshs <= 0)
        return;

    constexpr int meshIndex = 0;
    Mesh_t*       m         = &Meshs[meshIndex];
    if (m->Texture < 0 || m->Texture >= NumMeshs)
        return;
    const auto textureIndex = IndexTexture[m->Texture];

    BindTexture(textureIndex);
    DisableAlphaBlend();
}

int BMD::AddToCoinHeap(int coinIndex, int target_vertex_index)
{
    if (!Meshs || NumMeshs <= 0)
        return target_vertex_index;

    const auto vertices  = RenderArrayVertices;
    const auto colors    = RenderArrayColors;
    const auto texCoords = RenderArrayTexCoords;

    constexpr auto alpha        = 1.0f;
    constexpr int  meshIndex    = 0;
    constexpr int  maxArrayVert = MAX_VERTICES * 3;

    Mesh_t* m = &Meshs[meshIndex];
    if (!m->Triangles || !m->TexCoords || m->NumTriangles <= 0 || m->NumVertices <= 0)
        return target_vertex_index;

    EnsureCpuVertices(meshIndex);
    const int vertLimit = std::min<int>(m->NumVertices, MAX_VERTICES);

    auto emitCoinCorner = [&](const Triangle_t* triangle, int k) {
        const int source_vertex_index = triangle->VertexIndex[k];
        target_vertex_index++;
        VectorCopy(VertexTransform[meshIndex][source_vertex_index], vertices[target_vertex_index]);
        Vector4(BodyLight[0], BodyLight[1], BodyLight[2], alpha, colors[target_vertex_index]);
        auto texco                        = m->TexCoords[triangle->TexCoordIndex[k]];
        texCoords[target_vertex_index][0] = texco.TexCoordU;
        texCoords[target_vertex_index][1] = texco.TexCoordV;
    };

    for (int j = 0; j < m->NumTriangles; j++)
    {
        const auto triangle = &m->Triangles[j];
        const int  poly     = (triangle->Polygon == 3 || triangle->Polygon == 4) ? triangle->Polygon : 0;
        if (poly == 0)
            continue;

        const int neededCorners = (poly == 4) ? 6 : 3;
        if (target_vertex_index + neededCorners >= maxArrayVert)
            break;

        bool validFace = true;
        for (int k = 0; k < poly; k++)
        {
            const int sv = triangle->VertexIndex[k];
            if (sv < 0 || sv >= vertLimit || triangle->TexCoordIndex[k] < 0 ||
                triangle->TexCoordIndex[k] >= m->NumTexCoords || triangle->NormalIndex[k] < 0 ||
                triangle->NormalIndex[k] >= m->NumNormals)
            {
                validFace = false;
                break;
            }
        }
        if (!validFace)
            continue;

        emitCoinCorner(triangle, 0);
        emitCoinCorner(triangle, 1);
        emitCoinCorner(triangle, 2);
        if (poly == 4)
        {
            emitCoinCorner(triangle, 0);
            emitCoinCorner(triangle, 2);
            emitCoinCorner(triangle, 3);
        }
    }

    s_CoinHeapVertexCount = (target_vertex_index >= 0) ? (target_vertex_index + 1) : 0;
    return target_vertex_index;
}

void BMD::EndRenderCoinHeap(int coinCount)
{
    const int vertexCount = std::min<int>(s_CoinHeapVertexCount, MAX_VERTICES * 3);
    s_CoinHeapVertexCount = 0;
    if (!Meshs || NumMeshs <= 0 || vertexCount <= 0)
        return;

    const auto vertices  = RenderArrayVertices;
    const auto colors    = RenderArrayColors;
    const auto texCoords = RenderArrayTexCoords;

    PassthroughShader::Instance().SetUseTexture(true);
    IR::Begin(GL_TRIANGLES);
    for (int i = 0; i < vertexCount; i++)
    {
        IR::Color4f(colors[i][0], colors[i][1], colors[i][2], colors[i][3]);
        IR::TexCoord2f(texCoords[i][0], texCoords[i][1]);
        IR::Vertex3fv(vertices[i]);
    }
    IR::End();
}

namespace
{
constexpr int ChromeFlags = RENDER_CHROME | RENDER_CHROME2 | RENDER_CHROME3 | RENDER_CHROME4 | RENDER_CHROME5 |
                            RENDER_CHROME6 | RENDER_CHROME7 | RENDER_OIL | RENDER_METAL;

enum class ChromeVariant
{
    Plain, Wave2, Directional, Sweep, PairedWave, TimedWave, Metal, SweepScroll, Oil
};

ChromeVariant GetChromeVariant(int flags)
{
    constexpr std::pair<int, ChromeVariant> priority[] = {{RENDER_CHROME2, ChromeVariant::Wave2},
        {RENDER_CHROME3, ChromeVariant::Directional}, {RENDER_CHROME4, ChromeVariant::SweepScroll},
        {RENDER_CHROME5, ChromeVariant::Sweep}, {RENDER_CHROME6, ChromeVariant::PairedWave},
        {RENDER_CHROME7, ChromeVariant::TimedWave}, {RENDER_OIL, ChromeVariant::Oil},
        {RENDER_CHROME, ChromeVariant::Plain}};
    for (const auto& [flag, variant] : priority)
        if (flags & flag)
            return variant;
    return ChromeVariant::Metal;
}

int SelectChromeTexture(int flags, int baseTexture)
{
    if (flags & (RENDER_CHROME2 | RENDER_CHROME3 | RENDER_CHROME4))
        return BITMAP_CHROME2;
    if (flags & RENDER_CHROME6)
        return BITMAP_CHROME6;
    if (flags & RENDER_CHROME)
        return BITMAP_CHROME;
    if (flags & RENDER_METAL)
        return BITMAP_SHINY;
    return baseTexture;
}

int ResolveDrawTextureIndex(int source, int overrideTexture)
{
    if (source == BITMAP_HIDE)
        return BITMAP_HIDE;
    if (overrideTexture != -1)
        return overrideTexture;
    return source == BITMAP_WATER ? BITMAP_WATER + WaterTextureNumber : source;
}

GLuint ResolveTextureID(int textureIndex)
{
    const auto* image = Bitmaps.GetTexture(textureIndex);
    return image ? image->TextureNumber : 0;
}

float RestPoseScale(float explicitScale, float edgeScale)
{
    return edgeScale == 1.f && explicitScale != 0.f ? explicitScale : 1.f;
}

int ItemSpecularMode(EShaderVariant variant)
{
    switch (variant)
    {
    case SHADER_VARIANT_CHROME_1:         return 4;
    case SHADER_VARIANT_CHROME_METAL:     return 5;
    case SHADER_VARIANT_FULL_SPECULAR_V1: return 6;
    case SHADER_VARIANT_FULL_SPECULAR_V2: return 7;
    default:                            return 0;
    }
}

struct AnimatedMaterialParameters
{
    float wave2 = 0.f;
    float lightX = 0.f;
    float lightY = 0.f;
    float timeTerm = 0.f;
};

AnimatedMaterialParameters GetAnimatedMaterial(ChromeVariant chrome, int mode)
{
    AnimatedMaterialParameters result;
    if (chrome == ChromeVariant::Wave2 || chrome == ChromeVariant::PairedWave || mode == 6)
        result.wave2 = static_cast<int>(WorldTime) % 5000 * 0.00024f - 0.4f;
    if (chrome == ChromeVariant::SweepScroll || chrome == ChromeVariant::Sweep || mode == 7)
    {
        result.lightX = static_cast<float>(cos(WorldTime * 0.001f));
        result.lightY = static_cast<float>(sin(WorldTime * 0.002f));
    }
    if (chrome == ChromeVariant::TimedWave)
        result.timeTerm = static_cast<float>(WorldTime) * 0.00006f;
    return result;
}
}

void BMD::RenderMesh(int meshIndex, int renderFlags, float alpha, int blendMeshIndex, float blendMeshAlpha,
                     float blendMeshTextureCoordU, float blendMeshTextureCoordV, int explicitTextureIndex)
{
    RenderMeshRange(meshIndex, meshIndex + 1, renderFlags, alpha, blendMeshIndex, blendMeshAlpha,
                    blendMeshTextureCoordU, blendMeshTextureCoordV, explicitTextureIndex);
}

void BMD::RenderMeshRange(int meshIndex, int meshEnd, int renderFlags, float alpha, int blendMeshIndex,
                          float blendMeshAlpha, float blendMeshTextureCoordU, float blendMeshTextureCoordV,
                          int explicitTextureIndex)
{
    if (!Meshs || !IndexTexture || meshIndex >= NumMeshs || meshIndex < 0 || meshIndex >= MAX_MESH)
        return;

    Mesh_t* m = &Meshs[meshIndex];
    if (m->NumTriangles <= 0 || m->Texture < 0 || m->Texture >= NumMeshs)
        return;

    constexpr long wavePeriodMs = 10000;
    constexpr float phasePerMs = 0.0001f;
    const float wave = static_cast<long>(WorldTime) % wavePeriodMs * phasePerMs;

    const int textureIndex = ResolveDrawTextureIndex(IndexTexture[m->Texture], explicitTextureIndex);
    if (textureIndex == BITMAP_HIDE)
        return;

    const auto texture = Bitmaps.GetTexture(textureIndex);
    if (!texture)
    {
        return;
    }
    if (texture->IsSkin && HideSkin)
    {
        return;
    }

    if (texture->IsHair && HideSkin)
    {
        return;
    }

    int streamMesh = static_cast<u_char>(this->StreamMesh);
    if (m->m_csTScript && m->m_csTScript->getStreamMesh())
        streamMesh = meshIndex;

    const bool scrollingMesh = meshIndex == blendMeshIndex || meshIndex == streamMesh;
    const bool hasScroll = blendMeshTextureCoordU != 0.f || blendMeshTextureCoordV != 0.f;
    const bool scroll = scrollingMesh && hasScroll;

    bool enableLight = LightEnable && m_LastLightEnable;
    if (meshIndex == StreamMesh)
    {
        glColor3fv(BodyLight);
        enableLight = false;
    }
    MeshDraw draw{
        meshIndex, meshEnd, renderFlags, alpha, blendMeshIndex, blendMeshAlpha,
        blendMeshTextureCoordU, blendMeshTextureCoordV, explicitTextureIndex,
        textureIndex, textureIndex, renderFlags, wave, 1.f, scroll, enableLight,
    };
    if (!PrepareMeshMaterial(draw, *m, *texture))
        return;

    const auto activeSpecularVariant = CItemSpecularShader::Instance().GetActiveVariant();
    const int specularMode = ItemSpecularMode(activeSpecularVariant);
    if (!TryDrawShaderMesh(draw, specularMode))
        DrawLegacyMesh(draw, *m);
}

namespace
{
constexpr float kOpaqueMeshAlpha = 0.99f;

bool HasChromeRenderFlag(int renderFlags)
{
    return ((renderFlags & RENDER_CHROME) == RENDER_CHROME || (renderFlags & RENDER_CHROME2) == RENDER_CHROME2 ||
             (renderFlags & RENDER_CHROME3) == RENDER_CHROME3 || (renderFlags & RENDER_CHROME4) == RENDER_CHROME4 ||
             (renderFlags & RENDER_CHROME5) == RENDER_CHROME5 || (renderFlags & RENDER_CHROME6) == RENDER_CHROME6 ||
             (renderFlags & RENDER_CHROME7) == RENDER_CHROME7 || (renderFlags & RENDER_METAL) == RENDER_METAL ||
             (renderFlags & RENDER_OIL) == RENDER_OIL);
}
}

void BMD::PrepareColorMesh(MeshDraw& draw)
{
    draw.finalRenderFlags = RENDER_COLOR;
    if ((draw.renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
    {
        EnableAlphaBlend();
    }
    else if ((draw.renderFlags & RENDER_DARK) == RENDER_DARK)
    {
        EnableAlphaBlendMinus();
    }
    else
    {
        DisableAlphaBlend();
    }

    if ((draw.renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
    {
        DisableDepthTest();
    }

    DisableTexture();
    if (draw.alpha >= kOpaqueMeshAlpha)
    {
        glColor3fv(BodyLight);
    }
    else
    {
        EnableAlphaTest();
        glColor4f(BodyLight[0], BodyLight[1], BodyLight[2], draw.alpha);
    }
}

bool BMD::PrepareChromeMesh(MeshDraw& draw, const Mesh_t& m)
{
    const bool scriptSkipsChrome = m.m_csTScript && m.m_csTScript->getNoneBlendMesh();
    if (scriptSkipsChrome || m.NoneBlendMesh)
        return false;

    draw.finalRenderFlags = RENDER_CHROME;
    if ((draw.renderFlags & RENDER_CHROME4) == RENDER_CHROME4)
    {
        draw.finalRenderFlags = RENDER_CHROME4;
    }
    if ((draw.renderFlags & RENDER_OIL) == RENDER_OIL)
    {
        draw.finalRenderFlags = RENDER_OIL;
    }

    constexpr int additiveChromeFlags =
        RENDER_CHROME3 | RENDER_CHROME4 | RENDER_CHROME5 | RENDER_CHROME7 | RENDER_BRIGHT;
    if (draw.renderFlags & additiveChromeFlags)
    {
        if (draw.alpha < kOpaqueMeshAlpha)
        {
            draw.blendTintAlpha *= draw.alpha;
        }

        EnableAlphaBlend();
    }
    else if ((draw.renderFlags & RENDER_DARK) == RENDER_DARK)
        EnableAlphaBlendMinus();
    else if ((draw.renderFlags & RENDER_LIGHTMAP) == RENDER_LIGHTMAP)
        EnableLightMap();
    else if (draw.alpha >= kOpaqueMeshAlpha)
    {
        DisableAlphaBlend();
    }
    else
    {
        EnableAlphaTest();
    }

    if ((draw.renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
    {
        DisableDepthTest();
    }

    if (draw.explicitTextureIndex == -1)
    {
        const int chromeTexture = SelectChromeTexture(draw.renderFlags, draw.textureIndex);
        if (ResolveTextureID(chromeTexture))
            draw.drawTextureIndex = chromeTexture;
    }
    BindTexture(draw.drawTextureIndex);
    return true;
}

void BMD::PrepareTexturedMesh(MeshDraw& draw, const BITMAP_t& texture)
{
    draw.finalRenderFlags = RENDER_TEXTURE;
    BindTexture(draw.textureIndex);
    if ((draw.renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
    {
        EnableAlphaBlend();
    }
    else if ((draw.renderFlags & RENDER_DARK) == RENDER_DARK)
    {
        EnableAlphaBlendMinus();
    }
    else if (draw.alpha < kOpaqueMeshAlpha || texture.Components == 4)
    {
        EnableAlphaTest();
    }
    else
    {
        DisableAlphaBlend();
    }

    if ((draw.renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
    {
        DisableDepthTest();
    }
}

bool BMD::PrepareMeshMaterial(MeshDraw& draw, const Mesh_t& m, const BITMAP_t& texture)
{
    if (draw.renderFlags & RENDER_COLOR)
    {
        PrepareColorMesh(draw);
    }
    else if (HasChromeRenderFlag(draw.renderFlags))
    {
        if (!PrepareChromeMesh(draw, m))
            return false;
    }
    else if (draw.blendMeshIndex <= -2 || m.Texture == draw.blendMeshIndex)
    {
        draw.finalRenderFlags = RENDER_TEXTURE;
        BindTexture(draw.textureIndex);
        if ((draw.renderFlags & RENDER_DARK) == RENDER_DARK)
            EnableAlphaBlendMinus();
        else
            EnableAlphaBlend();

        if ((draw.renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }

        const float red = BodyLight[0] * draw.blendMeshAlpha;
        const float green = BodyLight[1] * draw.blendMeshAlpha;
        const float blue = BodyLight[2] * draw.blendMeshAlpha;
        glColor3f(red, green, blue);
        draw.enableLight    = false;
        draw.blendTintAlpha = draw.blendMeshAlpha;
    }
    else if ((draw.renderFlags & RENDER_TEXTURE) == RENDER_TEXTURE)
    {
        PrepareTexturedMesh(draw, texture);
    }
    else if ((draw.renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
    {
        if (texture.Components == 4 || m.Texture == draw.blendMeshIndex)
        {
            return false;
        }

        draw.finalRenderFlags = RENDER_BRIGHT;
        EnableAlphaBlend();
        DisableTexture();
        DisableDepthMask();

        if ((draw.renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }
    }
    else
    {
        draw.finalRenderFlags = RENDER_TEXTURE;
        BindTexture(draw.textureIndex);
    }
    if ((draw.renderFlags & RENDER_DOPPELGANGER) && texture.Components != 4)
    {
        EnableCullFace();
        EnableDepthMask();
    }

    return true;
}

void BMD::MaterializeLegacyNormals(const MeshDraw& draw, const Mesh_t& m)
{
    EnsureCpuNormals(draw.meshIndex);
    const int numNormals = std::min<int>(m.NumNormals, MAX_VERTICES);

    if (draw.enableLight)
    {
        for (int j = 0; j < numNormals; j++)
        {
            const float intensity = IntensityTransform[draw.meshIndex][j] * draw.blendTintAlpha;
            VectorScale(BodyLight, intensity, LightTransform[draw.meshIndex][j]);
        }
    }

    if (!(draw.renderFlags & ChromeFlags))
        return;

    {
        float  Wave2 = (int)WorldTime % 5000 * 0.00024f - 0.4f;
        vec3_t L     = {(float)(cos(WorldTime * 0.001f)), (float)(sin(WorldTime * 0.002f)), 1.f};
        for (int j = 0; j < numNormals; j++)
        {
            const auto normal = NormalTransform[draw.meshIndex][j];

            if ((draw.renderFlags & RENDER_CHROME2) == RENDER_CHROME2)
            {
                g_chrome[j][0] = (normal[2] + normal[0]) * 0.8f + Wave2 * 2.f;
                g_chrome[j][1] = (normal[1] + normal[0]) * 1.0f + Wave2 * 3.f;
            }
            else if ((draw.renderFlags & RENDER_CHROME3) == RENDER_CHROME3)
            {
                g_chrome[j][0] = DotProduct(normal, LightVector);
                g_chrome[j][1] = 1.f - DotProduct(normal, LightVector);
            }
            else if ((draw.renderFlags & RENDER_CHROME4) == RENDER_CHROME4)
            {
                g_chrome[j][0] = DotProduct(normal, L);
                g_chrome[j][1] = 1.f - DotProduct(normal, L);
                g_chrome[j][1] -= normal[2] * 0.5f + draw.wave * 3.f;
                g_chrome[j][0] += normal[1] * 0.5f + L[1] * 3.f;
            }
            else if ((draw.renderFlags & RENDER_CHROME5) == RENDER_CHROME5)
            {
                g_chrome[j][0] = DotProduct(normal, L);
                g_chrome[j][1] = 1.f - DotProduct(normal, L);
                g_chrome[j][1] -= normal[2] * 2.5f + draw.wave * 1.f;
                g_chrome[j][0] += normal[1] * 3.f + L[1] * 5.f;
            }
            else if ((draw.renderFlags & RENDER_CHROME6) == RENDER_CHROME6)
            {
                g_chrome[j][0] = (normal[2] + normal[0]) * 0.8f + Wave2 * 2.f;
                g_chrome[j][1] = (normal[2] + normal[0]) * 0.8f + Wave2 * 2.f;
            }
            else if ((draw.renderFlags & RENDER_CHROME7) == RENDER_CHROME7)
            {
                g_chrome[j][0] = (normal[2] + normal[0]) * 0.8f + static_cast<float>(WorldTime) * 0.00006f;
                g_chrome[j][1] = (normal[2] + normal[0]) * 0.8f + static_cast<float>(WorldTime) * 0.00006f;
            }
            else if ((draw.renderFlags & RENDER_OIL) == RENDER_OIL)
            {
                g_chrome[j][0] = normal[0];
                g_chrome[j][1] = normal[1];
            }
            else if ((draw.renderFlags & RENDER_CHROME) == RENDER_CHROME)
            {
                g_chrome[j][0] = normal[2] * 0.5f + draw.wave;
                g_chrome[j][1] = normal[1] * 0.5f + draw.wave * 2.f;
            }
            else
            {
                g_chrome[j][0] = normal[2] * 0.5f + 0.2f;
                g_chrome[j][1] = normal[1] * 0.5f + 0.5f;
            }
        }
    }
}

bool BMD::TryDrawShaderMesh(const MeshDraw& draw, int specularMode)
{
    if (!m_StaticUploadAttempted)
        UploadStaticVBOs();

    auto& shader = BMDMeshShader::Instance();
    if (!shader.IsCreated())
        shader.Create();
    if (!shader.IsCreated())
        return false;

    const bool gpuSkin = CanDrawIndexed(draw.meshIndex)
        && !(draw.renderFlags & (RENDER_SHADOWMAP | RENDER_WAVE));
    if (!gpuSkin && !InitPreparedMeshBuffer())
        return false;

    const bool useChrome = (draw.renderFlags & ChromeFlags) != 0;
    const auto chrome = useChrome ? GetChromeVariant(draw.renderFlags) : ChromeVariant::Plain;
    int shaderMode = specularMode;
    if (draw.finalRenderFlags == RENDER_BRIGHT || draw.finalRenderFlags == RENDER_COLOR)
        shaderMode = 2;
    else if (useChrome)
        shaderMode = 3;

    const bool drawLighting = draw.enableLight && draw.finalRenderFlags == RENDER_TEXTURE;
    const bool explicitChromeScroll = draw.finalRenderFlags == RENDER_CHROME4 || draw.finalRenderFlags == RENDER_OIL;
    const bool scrollUV = draw.scroll || explicitChromeScroll;
    const auto animation = GetAnimatedMaterial(chrome, shaderMode);
    const float tintedLight[3] = {BodyLight[0] * draw.blendTintAlpha, BodyLight[1] * draw.blendTintAlpha,
                                  BodyLight[2] * draw.blendTintAlpha};

    // Scripts, cloth and compatibility effects use the CPU-prepared vertex input
    // of the same shader, preserving the selected material rather than silently
    // dropping specular layers in the fallback.
    GLfloat mvp[16];
    GetCurrentMVP(mvp);
    if (gpuSkin)
    {
        UploadSkinPalette();
    }
    constexpr int indexedSkinMode = 1;
    constexpr int preparedVertexMode = 2;
    const float scrollU = scrollUV ? draw.blendMeshTextureCoordU : 0.f;
    const float scrollV = scrollUV ? draw.blendMeshTextureCoordV : 0.f;
    const auto baseTexture = ResolveTextureID(draw.drawTextureIndex);
    const int poseMode = gpuSkin ? indexedSkinMode : preparedVertexMode;
    const auto* origin = m_LastTranslate ? m_LastBodyOrigin : nullptr;
    const float scale = m_LastTranslate ? m_LastBodyScale : 1.f;
    const auto chromeTexture = shaderMode >= 4 ? ResolveTextureID(BITMAP_CHROME) : 0;
    const auto specularTint = CItemSpecularShader::Instance().GetSpecularTint();
    const auto metalTexture = shaderMode >= 5 ? ResolveTextureID(BITMAP_SHINY) : 0;
    const auto secondChrome = shaderMode >= 6 ? ResolveTextureID(BITMAP_CHROME2) : 0;
    const auto restScale = RestPoseScale(m_LastSkinScale, m_LastBoneScale);
    shader.Bind(shaderMode, scrollU, scrollV, baseTexture, mvp,
                poseMode, origin, scale, draw.wave, chromeTexture, specularTint, metalTexture, secondChrome,
                animation.wave2, animation.lightX, animation.lightY, m_LastLightPosition, tintedLight,
                drawLighting ? 1 : 0, draw.alpha, static_cast<int>(chrome), animation.timeTerm, restScale,
                m_LastBoneScale);
    if (gpuSkin)
    {
        const auto first = m_SkeletalIndexRanges[draw.meshIndex];
        const auto last = m_SkeletalIndexRanges[draw.meshEnd - 1];
        BindVAO(m_VAO_StaticGPU);
        RHI::DrawIndexed(RHI::Topology::TriangleList, last.first + last.count - first.first, first.first);
        return true;
    }

    DrawPreparedMesh(draw.meshIndex, draw.renderFlags, tintedLight, draw.alpha, drawLighting);
    return true;
}

void BMD::WriteLegacyCorner(const MeshDraw& draw, const Mesh_t& m, const Triangle_t& triangle,
    int k, int targetCorner, const float* tintedBodyLight)
{
    const auto vertices = RenderArrayVertices;
    const auto colors = RenderArrayColors;
    const auto texCoords = RenderArrayTexCoords;
    const int sourceCorner = triangle.VertexIndex[k];

    VectorCopy(VertexTransform[draw.meshIndex][sourceCorner], vertices[targetCorner]);

    Vector4(tintedBodyLight[0], tintedBodyLight[1], tintedBodyLight[2], draw.alpha, colors[targetCorner]);

    const auto texco = m.TexCoords[triangle.TexCoordIndex[k]];
    texCoords[targetCorner][0] = texco.TexCoordU;
    texCoords[targetCorner][1] = texco.TexCoordV;

    const int normalIndex = triangle.NormalIndex[k];

    switch (draw.finalRenderFlags)
    {
        case RENDER_TEXTURE: {
            if (draw.scroll)
            {
                texCoords[targetCorner][0] += draw.blendMeshTextureCoordU;
                texCoords[targetCorner][1] += draw.blendMeshTextureCoordV;
            }

            if (draw.enableLight)
            {
                auto light = LightTransform[draw.meshIndex][normalIndex];
                Vector4(light[0], light[1], light[2], draw.alpha, colors[targetCorner]);
            }

            break;
        }
        case RENDER_CHROME: {
            texCoords[targetCorner][0] = g_chrome[normalIndex][0];
            texCoords[targetCorner][1] = g_chrome[normalIndex][1];
            break;
        }
        case RENDER_CHROME4: {
            texCoords[targetCorner][0] = g_chrome[normalIndex][0] + draw.blendMeshTextureCoordU;
            texCoords[targetCorner][1] = g_chrome[normalIndex][1] + draw.blendMeshTextureCoordV;
            break;
        }
        case RENDER_OIL: {
            texCoords[targetCorner][0] =
                g_chrome[normalIndex][0] * texCoords[targetCorner][0] + draw.blendMeshTextureCoordU;
            texCoords[targetCorner][1] =
                g_chrome[normalIndex][1] * texCoords[targetCorner][1] + draw.blendMeshTextureCoordV;
            break;
        }
    }

    if ((draw.renderFlags & RENDER_SHADOWMAP) == RENDER_SHADOWMAP)
    {
        vec3_t pos;
        VectorSubtract(vertices[targetCorner], BodyOrigin, pos);

        pos[0] = Render::Skeletal::ProjectShadowX(pos[0], pos[2], 2000.f, 4000.f);
        pos[2] = 5.f;

        VectorAdd(pos, BodyOrigin, pos);
        VectorCopy(pos, vertices[targetCorner]);
    }
    else if ((draw.renderFlags & RENDER_WAVE) == RENDER_WAVE)
    {
        float  time_sin = sinf((float)((int)WorldTime + sourceCorner * 931) * 0.007f) * 28.0f;
        float* normal   = NormalTransform[draw.meshIndex][normalIndex];
        for (int iCoord = 0; iCoord < 3; ++iCoord)
        {
            vertices[targetCorner][iCoord] += normal[iCoord] * time_sin;
        }
    }
}

void BMD::DrawLegacyMesh(const MeshDraw& draw, const Mesh_t& m)
{
    // This last-resort path is for systems unable to initialize the BMD shader and mesh VAO.
    EnsureCpuVertices(draw.meshIndex);
    MaterializeLegacyNormals(draw, m);

    const auto vertices = RenderArrayVertices;
    const auto colors = RenderArrayColors;
    const auto texCoords = RenderArrayTexCoords;

    int           target_vertex_index = -1;
    const int     vertLimit           = std::min<int>(m.NumVertices, MAX_VERTICES);
    const int     normLimit           = std::min<int>(m.NumNormals, MAX_VERTICES);
    constexpr int maxArrayVert        = MAX_VERTICES * 3;
    const vec3_t  tintedBodyLight     = {BodyLight[0] * draw.blendTintAlpha, BodyLight[1] * draw.blendTintAlpha,
                                         BodyLight[2] * draw.blendTintAlpha};

    // Keep the fixed per-draw scratch budget without dropping later faces
    // when a legal loaded mesh has more than MAX_VERTICES triangles.
    auto flushLegacyCorners = [&] {
        const int vertexCount = target_vertex_index + 1;
        if (vertexCount == 0)
            return;

        IR::Begin(GL_TRIANGLES);
        const bool textured = draw.finalRenderFlags != RENDER_COLOR && draw.finalRenderFlags != RENDER_BRIGHT;
        PassthroughShader::Instance().SetUseTexture(textured);
        for (int i = 0; i < vertexCount; i++)
        {
            IR::Color4f(colors[i][0], colors[i][1], colors[i][2], colors[i][3]);
            IR::TexCoord2f(texCoords[i][0], texCoords[i][1]);
            IR::Vertex3fv(vertices[i]);
        }
        IR::End();
        target_vertex_index = -1;
    };

    for (int j = 0; j < m.NumTriangles; j++)
    {
        const auto triangle = &m.Triangles[j];
        const int  poly     = (triangle->Polygon == 3 || triangle->Polygon == 4) ? triangle->Polygon : 0;
        if (poly == 0 || !m.TexCoords)
            continue;

        const int neededCorners = (poly == 4) ? 6 : 3;
        bool validFace = true;
        for (int k = 0; k < poly; k++)
        {
            const int sv = triangle->VertexIndex[k];
            // #MG-04: corrupted triangle indices must not index past the mesh
            if (sv < 0 || sv >= vertLimit || triangle->TexCoordIndex[k] < 0 ||
                triangle->TexCoordIndex[k] >= m.NumTexCoords || triangle->NormalIndex[k] < 0 ||
                triangle->NormalIndex[k] >= normLimit)
            {
                validFace = false;
                break;
            }
        }
        if (!validFace)
            continue;

        if (target_vertex_index + neededCorners >= maxArrayVert)
            flushLegacyCorners();

        WriteLegacyCorner(draw, m, *triangle, 0, ++target_vertex_index, tintedBodyLight);
        WriteLegacyCorner(draw, m, *triangle, 1, ++target_vertex_index, tintedBodyLight);
        WriteLegacyCorner(draw, m, *triangle, 2, ++target_vertex_index, tintedBodyLight);
        if (poly == 4)
        {
            WriteLegacyCorner(draw, m, *triangle, 0, ++target_vertex_index, tintedBodyLight);
            WriteLegacyCorner(draw, m, *triangle, 2, ++target_vertex_index, tintedBodyLight);
            WriteLegacyCorner(draw, m, *triangle, 3, ++target_vertex_index, tintedBodyLight);
        }
    }

    flushLegacyCorners();
}

namespace
{
struct MeshEffectEmitter
{
    vec3_t angle{0.f, 0.f, 0.f};
    vec3_t light{1.f, 1.f, 1.f};
    int emittedDebris = 0;

    void EmitCoffin(int iSubType, float* position)
    {
        if (iSubType == 0)
        {
            if (rand_fps_check(2))
            {
                CreateEffect(MODEL_STONE_COFFIN + 1, position, angle, light);
            }
            if (rand_fps_check(10))
            {
                CreateEffect(MODEL_STONE_COFFIN, position, angle, light);
            }
        }
        else if (iSubType == 1)
        {
            CreateEffect(MODEL_STONE_COFFIN + 1, position, angle, light, 2);
        }
        else if (iSubType == 2)
        {
            CreateEffect(MODEL_STONE_COFFIN + 1, position, angle, light, 3);
        }
        else if (iSubType == 3)
        {
            CreateEffect(MODEL_STONE_COFFIN + rand() % 2, position, angle, light, 4);
        }
    }

    void EmitGate(int iSubType, float* position)
    {
        if (iSubType == 1)
        {
            Vector(0.2f, 0.2f, 0.2f, light);
            if (rand_fps_check(5))
            {
                CreateEffect(MODEL_GATE + 1, position, angle, light, 2);
            }
            if (rand_fps_check(10))
            {
                CreateEffect(MODEL_GATE, position, angle, light, 2);
            }
        }
        else if (iSubType == 0)
        {
            Vector(0.2f, 0.2f, 0.2f, light);
            if (rand_fps_check(12))
            {
                CreateEffect(MODEL_GATE + 1, position, angle, light);
            }
            if (rand_fps_check(50))
            {
                CreateEffect(MODEL_GATE, position, angle, light);
            }
        }
    }

    void EmitStoneAndGateDebris(int iType, float* position)
    {
        switch (iType)
        {
            case MODEL_BIG_STONE_PART1:
                if (rand_fps_check(3))
                {
                    CreateEffect(MODEL_BIG_STONE_PART1 + rand() % 2, position, angle, light, 1);
                }
                break;
            case MODEL_BIG_STONE_PART2:
                if (rand_fps_check(3))
                {
                    CreateEffect(MODEL_BIG_STONE_PART1 + rand() % 2, position, angle, light);
                }
                break;
            case MODEL_WALL_PART1:
                if (rand_fps_check(3))
                {
                    CreateEffect(MODEL_WALL_PART1 + rand() % 2, position, angle, light);
                }
                break;
            case MODEL_GATE_PART1:
                Vector(0.2f, 0.2f, 0.2f, light);
                if (rand_fps_check(12))
                {
                    CreateEffect(MODEL_GATE_PART1 + 1, position, angle, light);
                }
                if (rand_fps_check(40))
                {
                    CreateEffect(MODEL_GATE_PART1, position, angle, light);
                }
                if (rand_fps_check(40))
                {
                    CreateEffect(MODEL_GATE_PART1 + 2, position, angle, light);
                }
                break;
        }
    }

    void EmitGolem(int iSubType, float* position)
    {
        constexpr int maxModelDebrisPerDraw = 20;
        if (rand_fps_check(45) && emittedDebris < maxModelDebrisPerDraw)
        {
            if (iSubType == 0)
            {  //. 불골렘
                CreateEffect(MODEL_GOLEM_STONE, position, angle, light);
            }
            else if (iSubType == 1)
            {  //. 독골렘
                CreateEffect(MODEL_BIG_STONE_PART1, position, angle, light, 2);
                CreateEffect(MODEL_BIG_STONE_PART2, position, angle, light, 2);
            }
            emittedDebris++;
        }
    }

    void EmitShell(int iSubType, float* position)
    {
        if (rand_fps_check(8))
        {
            CreateEffect(MODEL_SKIN_SHELL, position, angle, light, iSubType);
        }
    }

    void EmitLight(int iSubType, float* position, int faceIndex, const float* baseAngle, void* object, float bodyScale)
    {
        constexpr int spiritFaceSpacing = 22;
        Vector(0.08f, 0.08f, 0.08f, light);
        if (iSubType == 0)
        {
            CreateSprite(BITMAP_LIGHT, position, bodyScale, light, nullptr);
        }
        else if (iSubType == 1)
        {
            Vector(1.f, 0.8f, 0.2f, light);
            if (faceIndex % spiritFaceSpacing == 0)
            {
                auto* owner = static_cast<OBJECT*>(object);

                angle[0] = -(float)(rand() % 90);
                angle[1] = 0.f;
                angle[2] = baseAngle[2] + (float)(rand() % 120 - 60);
                CreateJoint(BITMAP_JOINT_SPIRIT, position, owner->Position, angle, 13, owner, 20.f, 0,
                            0);
            }
        }
    }

    void EmitBubble(float* position)
    {
        Vector(1.f, 1.f, 1.f, light);
        if (rand_fps_check(30))
        {
            CreateParticle(BITMAP_BUBBLE, position, angle, light, 2);
        }
    }

    void Emit(int type, int style, float* position, int faceIndex, const float* baseAngle,
        void* object, float bodyScale)
    {
        switch (type)
        {
            case MODEL_STONE_COFFIN:
                EmitCoffin(style, position);
                return;
            case MODEL_GATE:
                EmitGate(style, position);
                return;
            case MODEL_GOLEM_STONE:
                EmitGolem(style, position);
                return;
            case MODEL_SKIN_SHELL:
                EmitShell(style, position);
                return;
            case BITMAP_LIGHT:
                EmitLight(style, position, faceIndex, baseAngle, object, bodyScale);
                return;
            case BITMAP_BUBBLE:
                EmitBubble(position);
                return;
            default:
                EmitStoneAndGateDebris(type, position);
                return;
        }
    }
};
}

void BMD::RenderMeshEffect(int i, int iType, int iSubType, vec3_t Angle, VOID* obj)
{
    if (!Meshs || i >= NumMeshs || i < 0 || i >= MAX_MESH)
        return;

    Mesh_t* m = &Meshs[i];
    if (!m->Triangles || m->NumTriangles <= 0 || m->NumVertices <= 0)
        return;

    EnsureCpuVertices(i);  // DXP-20 inc4: spawn-position reads below (~20 sites) need mesh i materialized
    const int vertLimit = std::min<int>(m->NumVertices, MAX_VERTICES);

    MeshEffectEmitter emitter;
    for (int j = 0; j < m->NumTriangles; j++)
    {
        Triangle_t* tp   = &m->Triangles[j];
        const int   poly = (tp->Polygon >= 3 && tp->Polygon <= 4) ? tp->Polygon : 0;
        for (int k = 0; k < poly; k++)
        {
            int vi = tp->VertexIndex[k];
            if (vi < 0 || vi >= vertLimit)
                continue;

            emitter.Emit(iType, iSubType, VertexTransform[i][vi], j, Angle, obj, BodyScale);
        }
    }
}

int BMD::FindMeshBatchEnd(int meshIndex, int renderFlags, int blendMeshIndex, int hiddenMesh,
                          int explicitTextureIndex) const
{
    int end = meshIndex + 1;
    // Only contiguous unscripted textured draws can merge. Preserve the primitive
    // order for alpha testing, partial opacity and additive/subtractive passes.
    constexpr int texturedFlags = RENDER_TEXTURE | RENDER_NODEPTH | RENDER_EXTRA | RENDER_BRIGHT | RENDER_DARK;
    if (!(renderFlags & RENDER_TEXTURE) || (renderFlags & ~texturedFlags) || !IndexTexture ||
        !BMDMeshShader::Instance().IsCreated() || !CanDrawIndexed(meshIndex) ||
        meshIndex == StreamMesh || blendMeshIndex <= -2)
        return end;

    const auto base = Meshs[meshIndex].Texture;
    if (base < 0 || base >= NumMeshs || base == blendMeshIndex)
        return end;
    const int texture = ResolveDrawTextureIndex(IndexTexture[base], explicitTextureIndex);
    if (texture == BITMAP_HIDE)
        return end;

    for (; end < NumMeshs; ++end)
    {
        const auto& candidate = Meshs[end];
        if (end == hiddenMesh || end == StreamMesh || candidate.m_csTScript || candidate.Texture < 0 ||
            candidate.Texture >= NumMeshs || candidate.Texture == blendMeshIndex ||
            ResolveDrawTextureIndex(IndexTexture[candidate.Texture], explicitTextureIndex) != texture ||
            !CanDrawIndexed(end))
            break;
    }
    return end;
}

void BMD::RenderBody(int Flag, float Alpha, int BlendMesh, float BlendMeshLight, float BlendMeshTexCoordU,
                     float BlendMeshTexCoordV, int HiddenMesh, int Texture)
{
    if (!Meshs || NumMeshs <= 0)
        return;

    int iBlendMesh = BlendMesh;
    BeginRender(Alpha);
    if (!LightEnable)
    {
        if (Alpha >= 0.99f)
            glColor3fv(BodyLight);
        else
            glColor4f(BodyLight[0], BodyLight[1], BodyLight[2], Alpha);
    }
    for (int i = 0; i < NumMeshs; i++)
    {
        auto* const script = Meshs[i].m_csTScript;
        if (script && script->getHiddenMesh())
            continue;
        if (i == HiddenMesh)
            continue;
        iBlendMesh = BlendMesh;
        if (!script)
        {
            const int end = FindMeshBatchEnd(i, Flag, iBlendMesh, HiddenMesh, Texture);
            RenderMeshRange(i, end, Flag, Alpha, iBlendMesh, BlendMeshLight,
                BlendMeshTexCoordU, BlendMeshTexCoordV, Texture);
            i = end - 1;
            continue;
        }
        if (script->getBright())
            iBlendMesh = i;
        RenderMesh(i, Flag, Alpha, iBlendMesh, BlendMeshLight, BlendMeshTexCoordU, BlendMeshTexCoordV, Texture);

        const auto shadowType = script->getShadowMesh();
        if (shadowType != SHADOW_RENDER_COLOR && shadowType != SHADOW_RENDER_TEXTURE)
            continue;
        DisableAlphaBlend();
        vec3_t savedLight;
        VectorCopy(BodyLight, savedLight);
        Vector(0.f, 0.f, 0.f, BodyLight);
        const int mode = shadowType == SHADOW_RENDER_COLOR ? RENDER_COLOR : RENDER_TEXTURE;
        RenderMesh(i, mode | RENDER_SHADOWMAP, Alpha, iBlendMesh, BlendMeshLight,
            BlendMeshTexCoordU, BlendMeshTexCoordV);
        VectorCopy(savedLight, BodyLight);
    }
    EndRender();
}

namespace
{
void CalcShadowPosition(vec3_t& position, const vec3_t origin, float sx, float sy)
{
    const float x = position[0] - origin[0];
    const float z = position[2] - origin[2];
    if (!std::isfinite(x) || !std::isfinite(position[1]) || !std::isfinite(z))
    {
        VectorCopy(origin, position);
        position[2] += 5.f;
        return;
    }
    position[0] = origin[0] + Render::Skeletal::ProjectShadowX(x, z, sx, sy);
    // The terrain lookup casts world coordinates to integer tile indices.
    // Skip it for non-map coordinates rather than passing overflow to the cast.
    constexpr float limit = static_cast<float>(TERRAIN_SIZE) * TERRAIN_SCALE;
    if (position[0] >= 0.f && position[0] < limit && position[1] >= 0.f && position[1] < limit)
        position[2] = RequestTerrainHeight(position[0], position[1]) + 5.f;
    else
        position[2] = origin[2] + 5.f;
}

void DrawPreparedShadow(vec3_t* corners, int count, bool shaderActive)
{
    if (count <= 0)
        return;
    if (shaderActive)
    {
        CPlanarShadowShader::Instance().Draw(corners[0], count);
        return;
    }

    IR::Begin(GL_TRIANGLES);
    PassthroughShader::Instance().SetUseTexture(false);
    IR::Color4f(0.f, 0.f, 0.f, 0.5f);
    for (int i = 0; i < count; ++i)
        IR::Vertex3fv(corners[i]);
    IR::End();
    IR::Flush(IR::FlushCause::Draw);
}

void GetClothShadowPosition(vec3_t& target, CPhysicsCloth& cloth, int index, const vec3_t origin,
                           float sx, float sy, bool shaderActive)
{
    cloth.GetPosition(index, &target);
    if (!shaderActive)
        CalcShadowPosition(target, origin, sx, sy);
}
}

namespace
{
void AppendClothShadow(CPhysicsCloth& cloth, const float* shadowOrigin, float sx, float sy,
    bool shaderActive, int& used)
{
    constexpr int capacity = MAX_VERTICES * 3;
    constexpr int quadCornerOrder[] = {0, 1, 2, 3, 1, 2};
    const int columns = cloth.GetVerticalCount();
    const int rows = cloth.GetHorizontalCount();
    for (int col = 0; col < columns - 1; ++col)
    {
        for (int row = 0; row < rows - 1; ++row)
        {
            if (used + static_cast<int>(std::size(quadCornerOrder)) > capacity)
            {
                DrawPreparedShadow(RenderArrayVertices, used, shaderActive);
                used = 0;
            }
            const int a = rows * col + row;
            const int b = rows * (col + 1) + row;
            const int clothPoints[] = {a, b, a + 1, b + 1};
            vec3_t positions[4];
            for (int k = 0; k < 4; ++k)
                GetClothShadowPosition(positions[k], cloth, clothPoints[k], shadowOrigin, sx, sy, shaderActive);
            for (int corner : quadCornerOrder)
            {
                VectorCopy(positions[corner], RenderArrayVertices[used]);
                ++used;
            }
        }
    }
}
}

void BMD::AddClothesShadowTriangles(void* pClothes, int clothesCount, float sx, float sy) const
{
    if (!pClothes || clothesCount <= 0)
        return;

    const bool shaderActive = CPlanarShadowShader::Instance().IsActive();
    int used = 0;
    const auto* shadowOrigin = m_LastTranslate ? m_LastBodyOrigin : BodyOrigin;
    auto* cloth = static_cast<CPhysicsCloth*>(pClothes);
    for (int i = 0; i < clothesCount; ++i)
        AppendClothShadow(cloth[i], shadowOrigin, sx, sy, shaderActive, used);
    DrawPreparedShadow(RenderArrayVertices, used, shaderActive);
}

void BMD::AddMeshShadowTriangles(int blendMesh, int hiddenMesh, int startMesh, int endMesh, float sx, float sy) const
{
    if (!Meshs || NumMeshs <= 0)
        return;

    const int clampedStart = std::max(0, startMesh);
    const int clampedEnd = std::min({static_cast<int>(NumMeshs), MAX_MESH, endMesh});
    if (clampedStart >= clampedEnd)
        return;

    auto& shader = CPlanarShadowShader::Instance();
    const bool shaderActive = shader.IsActive();
    const auto* shadowOrigin = m_LastTranslate ? m_LastBodyOrigin : BodyOrigin;
    const float staticScale = m_LastTranslate ? m_LastBodyScale : 1.f;
    const float restScale = RestPoseScale(m_LastSkinScale, m_LastBoneScale);
    Render::Skeletal::SkeletalMesh::IndexRange pending{};
    bool uploadedPalette = false;
    int used = 0;

    auto drawCpu = [&] {
        DrawPreparedShadow(RenderArrayVertices, used, shaderActive);
        used = 0;
    };
    auto drawIndexed = [&] {
        if (pending.count == 0)
            return;
        if (!uploadedPalette)
        {
            UploadSkinPalette();
            uploadedPalette = true;
        }
        shader.DrawGPUSkinned(m_VAO_StaticGPU, pending.first, pending.count,
                              m_LastTranslate ? shadowOrigin : nullptr, staticScale, restScale, m_LastBoneScale);
        pending = {};
    };

    for (int i = clampedStart; i < clampedEnd; ++i)
    {
        if (i == hiddenMesh || Meshs[i].Texture == blendMesh)
            continue;

        if (shaderActive && CanDrawIndexed(i))
        {
            drawCpu();
            const auto range = m_SkeletalIndexRanges[i];
            if (pending.count && pending.first + pending.count != range.first)
                drawIndexed();
            if (pending.count == 0)
                pending.first = range.first;
            pending.count += range.count;
            continue;
        }

        drawIndexed();
        EnsureCpuVertices(i);
        Render::Skeletal::SkeletalMesh::VisitTriangles(Meshs[i], MAX_VERTICES,
            [&](const Triangle_t& face, const int* corners, int count) {
                if (used + count > MAX_VERTICES * 3)
                    drawCpu();
                for (int k = 0; k < count; ++k)
                {
                    VectorCopy(VertexTransform[i][face.VertexIndex[corners[k]]], RenderArrayVertices[used]);
                    if (!shaderActive)
                        CalcShadowPosition(RenderArrayVertices[used], shadowOrigin, sx, sy);
                    ++used;
                }
            });
    }
    drawIndexed();
    drawCpu();
}

void BMD::RenderBodyShadow(const int blendMesh, const int hiddenMesh, const int startMeshNumber,
                           const int endMeshNumber, void* pClothes, const int clothesCount)
{
    // Selection/preview scenes can draw models before the options window exists.
    if (!(g_pOption ? g_pOption->GetRenderAllEffects() : GameConfig::GetInstance().GetRenderAllEffects()))
    {
        return;
    }

    if (NumMeshs == 0 && clothesCount == 0)
    {
        return;
    }

    EnableAlphaTest(false);

    glColor4f(0.0f, 0.0f, 0.0f, 0.5f);  // 50% opacity for shadows

    DisableTexture();
    DisableDepthMask();
    BeginRender(1.f);

    int startMesh = 0;
    int endMesh   = NumMeshs;

    if (startMeshNumber != -1)
    {
        startMesh = startMeshNumber;
    }

    if (endMeshNumber != -1)
    {
        endMesh = endMeshNumber;
    }

    const float sx = gMapManager.InBattleCastle() ? 2500.f : 2000.f;
    const float sy = 4000.f;

    // GPU Planar Shadow Integration: Offloads 100% of character & monster ground skew projection to GLSL vertex shader
    // DXP-06: MVP is the plain camera view*projection matrix (shadow vertices are pre-transformed
    // to world space on the CPU, same as BMD::RenderMesh()'s non-GPU-skinned dynamic-VBO path) —
    // reuse the existing per-body cache instead of a fresh glGetFloatv (TASK-27).
    GLfloat shadowMVP[16];
    GetCurrentMVP(shadowMVP);
    const auto* shadowOrigin = m_LastTranslate ? m_LastBodyOrigin : BodyOrigin;
    const bool bShaderActive = CPlanarShadowShader::Instance().Begin(shadowOrigin, shadowMVP, sx, sy, 0.45f);
    if (clothesCount == 0 && !m_StaticUploadAttempted)
        UploadStaticVBOs();

    if (clothesCount == 0)
    {
        AddMeshShadowTriangles(blendMesh, hiddenMesh, startMesh, endMesh, sx, sy);
    }
    else
    {
        AddClothesShadowTriangles(pClothes, clothesCount, sx, sy);
    }

    if (bShaderActive)
    {
        CPlanarShadowShader::Instance().End();
    }

    EndRender();
    EnableDepthMask();
}

void BMD::ReleaseBoneTracks()
{
    if (!Bones)
        return;
    for (int i = 0; i < NumBones; ++i)
    {
        auto& bone = Bones[i];
        if (bone.Dummy || !bone.BoneMatrixes)
            continue;
        for (int j = 0; j < NumActions; ++j)
        {
            auto& track = bone.BoneMatrixes[j];
            delete[] track.Position;
            track.Position = nullptr;
            delete[] track.Rotation;
            track.Rotation = nullptr;
            delete[] track.Quaternion;
            track.Quaternion = nullptr;
        }
        delete[] bone.BoneMatrixes;
        bone.BoneMatrixes = nullptr;
    }
}

void BMD::ReleaseActionPositions()
{
    if (!Actions)
        return;
    for (int i = 0; i < NumActions; ++i)
    {
        auto& action = Actions[i];
        if (!action.LockPositions)
            continue;
        delete[] action.Positions;
        action.Positions = nullptr;
    }
}

void BMD::ReleaseMeshRecords()
{
    if (!Meshs)
        return;
    for (int i = 0; i < NumMeshs; ++i)
    {
        auto& mesh = Meshs[i];
        delete[] mesh.Vertices;
        mesh.Vertices = nullptr;
        delete[] mesh.Normals;
        mesh.Normals = nullptr;
        delete[] mesh.TexCoords;
        mesh.TexCoords = nullptr;
        delete[] mesh.Triangles;
        mesh.Triangles = nullptr;
        delete mesh.m_csTScript;
        mesh.m_csTScript = nullptr;
        if (!IndexTexture || mesh.Texture < 0 || mesh.Texture >= NumMeshs)
            continue;
        const auto texture = IndexTexture[mesh.Texture];
        if (texture >= BITMAP_SKIN_BEGIN && texture <= BITMAP_SKIN_END)
            continue;
        DeleteBitmap(texture);
    }
}

void BMD::Release()
{
    if (g_pActiveBoneTransform && g_pActiveBoneTransform == m_PaletteCopy.get())
        SetActiveBoneTransform(nullptr);
    m_pCurrentBoneTransform = nullptr;
    m_SourcePose = {};
    m_SkinStamp = 0;
    m_ExternalMask = 0;
    m_PaletteCopy.reset();
    m_ClothCopy.reset();

    ReleaseDynamicVBOs();
    ReleaseStaticVBOs();

    ReleaseBoneTracks();
    ReleaseActionPositions();
    ReleaseMeshRecords();

    ReleaseLightMaps();
    if (LightMaps)
    {
        for (int i = 0; i < NumLightMaps; ++i)
        {
            delete[] LightMaps[i].Buffer;
            LightMaps[i].Buffer = nullptr;
        }
        delete[] LightMaps;
        LightMaps = nullptr;
    }
    NumLightMaps  = 0;
    IndexLightMap = 0;

    if (Meshs)
    {
        delete[] Meshs;
        Meshs = nullptr;
    }
    if (Bones)
    {
        delete[] Bones;
        Bones = nullptr;
    }
    if (Actions)
    {
        delete[] Actions;
        Actions = nullptr;
    }
    if (Textures)
    {
        delete[] Textures;
        Textures = nullptr;
    }
    if (IndexTexture)
    {
        delete[] IndexTexture;
        IndexTexture = nullptr;
    }

    NumBones          = 0;
    NumActions        = 0;
    NumMeshs          = 0;
    m_bCompletedAlloc = false;
}

void BMD::FindNearTriangle()
{
    for (int iMesh = 0; iMesh < NumMeshs; iMesh++)
    {
        Mesh_t* m = &Meshs[iMesh];

        Triangle_t* pTriangle     = m->Triangles;
        int         iNumTriangles = m->NumTriangles;
        for (int iTri = 0; iTri < iNumTriangles; ++iTri)
        {
            for (int i = 0; i < 3; ++i)
            {
                pTriangle[iTri].EdgeTriangleIndex[i] = -1;
            }
        }
        for (int iTri = 0; iTri < iNumTriangles; ++iTri)
        {
            FindTriangleForEdge(iMesh, iTri, 0);
            FindTriangleForEdge(iMesh, iTri, 1);
            FindTriangleForEdge(iMesh, iTri, 2);
        }
    }
}

void BMD::FindTriangleForEdge(int iMesh, int iTri1, int iIndex11)
{
    if (iMesh >= NumMeshs || iMesh < 0)
        return;

    Mesh_t*     m         = &Meshs[iMesh];
    Triangle_t* pTriangle = m->Triangles;

    Triangle_t* pTri1 = &pTriangle[iTri1];
    if (pTri1->EdgeTriangleIndex[iIndex11] != -1)
    {
        return;
    }

    int iNumTriangles = m->NumTriangles;
    for (int iTri2 = 0; iTri2 < iNumTriangles; ++iTri2)
    {
        if (iTri1 == iTri2)
        {
            continue;
        }

        Triangle_t* pTri2    = &pTriangle[iTri2];
        int         iIndex12 = (iIndex11 + 1) % 3;
        for (int iIndex21 = 0; iIndex21 < 3; ++iIndex21)
        {
            int iIndex22 = (iIndex21 + 1) % 3;
            if (pTri2->EdgeTriangleIndex[iIndex21] == -1 &&
                pTri1->VertexIndex[iIndex11] == pTri2->VertexIndex[iIndex22] &&
                pTri1->VertexIndex[iIndex12] == pTri2->VertexIndex[iIndex21])
            {
                pTri1->EdgeTriangleIndex[iIndex11] = iTri2;
                pTri2->EdgeTriangleIndex[iIndex21] = iTri1;
                return;
            }
        }
    }
}
//#endif //USE_SHADOWVOLUME

void BMD::Init(bool Dummy)
{
    if (Dummy && Bones != nullptr)
    {
        const int boneLimit = std::min<int>(NumBones, MAX_BONES);
        for (int i = 0; i < boneLimit; i++)
        {
            Bone_t* b = &Bones[i];
            if (b->Name[0] == 'D' && b->Name[1] == 'u')
                b->Dummy = true;
            else
                b->Dummy = false;
        }
    }
    renderCount = 0;
    BoneHead    = -1;
    StreamMesh  = -1;
    CreateBoundingBox();
}

void BMD::CreateBoundingBox()
{
    if (!Bones || NumBones <= 0)
        return;

    const int boneLimit = std::min<int>(NumBones, MAX_BONES);
    for (int i = 0; i < boneLimit; i++)
    {
        for (int j = 0; j < 3; j++)
        {
            BoundingMin[i][j] = 9999.0;
            BoundingMax[i][j] = -9999.0;
        }
        BoundingVertices[i] = 0;
    }

    const int meshLimit = Meshs ? std::min<int>(NumMeshs, MAX_MESH) : 0;
    for (int i = 0; i < meshLimit; i++)
    {
        Mesh_t* m = &Meshs[i];
        if (!m->Vertices)
            continue;
        for (int j = 0; j < m->NumVertices; j++)
        {
            Vertex_t* v    = &m->Vertices[j];
            const int node = v->Node;
            if (node < 0 || node >= boneLimit)
                continue;
            for (int k = 0; k < 3; k++)
            {
                if (v->Position[k] < BoundingMin[node][k])
                    BoundingMin[node][k] = v->Position[k];
                if (v->Position[k] > BoundingMax[node][k])
                    BoundingMax[node][k] = v->Position[k];
            }
            BoundingVertices[node]++;
        }
    }
    for (int i = 0; i < boneLimit; i++)
    {
        Bone_t* b = &Bones[i];
        if (BoundingVertices[i])
            b->BoundingBox = true;
        else
            b->BoundingBox = false;
        Vector(BoundingMax[i][0], BoundingMax[i][1], BoundingMax[i][2], b->BoundingVertices[0]);
        Vector(BoundingMax[i][0], BoundingMax[i][1], BoundingMin[i][2], b->BoundingVertices[1]);
        Vector(BoundingMax[i][0], BoundingMin[i][1], BoundingMax[i][2], b->BoundingVertices[2]);
        Vector(BoundingMax[i][0], BoundingMin[i][1], BoundingMin[i][2], b->BoundingVertices[3]);
        Vector(BoundingMin[i][0], BoundingMax[i][1], BoundingMax[i][2], b->BoundingVertices[4]);
        Vector(BoundingMin[i][0], BoundingMax[i][1], BoundingMin[i][2], b->BoundingVertices[5]);
        Vector(BoundingMin[i][0], BoundingMin[i][1], BoundingMax[i][2], b->BoundingVertices[6]);
        Vector(BoundingMin[i][0], BoundingMin[i][1], BoundingMin[i][2], b->BoundingVertices[7]);
    }
}

BMD::~BMD()
{
    Release();
}

void BMD::InterpolationTrans(float (*Mat1)[4], float (*TransMat2)[4], float _Scale)
{
    TransMat2[0][3] = TransMat2[0][3] - (TransMat2[0][3] - Mat1[0][3]) * (1 - _Scale);
    TransMat2[1][3] = TransMat2[1][3] - (TransMat2[1][3] - Mat1[1][3]) * (1 - _Scale);
    TransMat2[2][3] = TransMat2[2][3] - (TransMat2[2][3] - Mat1[2][3]) * (1 - _Scale);
}

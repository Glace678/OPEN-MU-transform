///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Render/Core/GLProcAddress.h"
#include "Data/GameConfig/GameConfig.h"
#include "Render/HD/HDClientAsset.h"
#include <cstdint>
#include <cmath>
#include <cassert>
#include <cstdlib>
#include <utility>
#include "Render/Textures/ZzzOpenglUtil.h"

#include "Engine/Object/ZzzInfomation.h"
#include "ZzzBMD.h"
#include "SkeletalMeshGeometry.h"
#include "BMDPoseMath.h"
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
#include "Render/Core/BoneUBO.h"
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

#ifndef APIENTRY
#define APIENTRY
#endif

typedef void(APIENTRY* PFNGLGENVERTEXARRAYSPROC)(GLsizei n, GLuint* arrays);
typedef void(APIENTRY* PFNGLDELETEVERTEXARRAYSPROC)(GLsizei n, const GLuint* arrays);
typedef void(APIENTRY* PFNGLVERTEXATTRIBPOINTERPROC)(GLuint index, GLint size, GLenum type, GLboolean normalized,
                                                     GLsizei stride, const void* pointer);
typedef void(APIENTRY* PFNGLENABLEVERTEXATTRIBARRAYPROC)(GLuint index);
typedef void(APIENTRY* PFNGLGENBUFFERSPROC)(GLsizei n, GLuint* buffers);
typedef void(APIENTRY* PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void(APIENTRY* PFNGLBUFFERDATAPROC)(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
typedef void(APIENTRY* PFNGLDELETEBUFFERSPROC)(GLsizei n, const GLuint* buffers);
typedef void(APIENTRY* PFNGLVERTEXATTRIBIPOINTERPROC)(GLuint index, GLint size, GLenum type, GLsizei stride,
                                                      const void* pointer);

static PFNGLGENVERTEXARRAYSPROC         fn_glGenVertexArrays         = nullptr;
static PFNGLDELETEVERTEXARRAYSPROC      fn_glDeleteVertexArrays      = nullptr;
static PFNGLVERTEXATTRIBPOINTERPROC     fn_glVertexAttribPointer     = nullptr;
static PFNGLENABLEVERTEXATTRIBARRAYPROC fn_glEnableVertexAttribArray = nullptr;
static PFNGLGENBUFFERSPROC              fn_glGenBuffers              = nullptr;
static PFNGLBINDBUFFERPROC              fn_glBindBuffer              = nullptr;
static PFNGLBUFFERDATAPROC              fn_glBufferData              = nullptr;
static PFNGLDELETEBUFFERSPROC           fn_glDeleteBuffers           = nullptr;
static PFNGLVERTEXATTRIBIPOINTERPROC    fn_glVertexAttribIPointer    = nullptr;

static bool LoadBMDGLFunctions()
{
    static bool loaded = false;
    if (loaded)
        return true;

    fn_glGenVertexArrays         = (PFNGLGENVERTEXARRAYSPROC)MuGL::GetProcAddress("glGenVertexArrays");
    fn_glDeleteVertexArrays      = (PFNGLDELETEVERTEXARRAYSPROC)MuGL::GetProcAddress("glDeleteVertexArrays");
    fn_glVertexAttribPointer     = (PFNGLVERTEXATTRIBPOINTERPROC)MuGL::GetProcAddress("glVertexAttribPointer");
    fn_glEnableVertexAttribArray = (PFNGLENABLEVERTEXATTRIBARRAYPROC)MuGL::GetProcAddress("glEnableVertexAttribArray");
    fn_glGenBuffers              = (PFNGLGENBUFFERSPROC)MuGL::GetProcAddress("glGenBuffers");
    fn_glBindBuffer              = (PFNGLBINDBUFFERPROC)MuGL::GetProcAddress("glBindBuffer");
    fn_glBufferData              = (PFNGLBUFFERDATAPROC)MuGL::GetProcAddress("glBufferData");
    fn_glDeleteBuffers           = (PFNGLDELETEBUFFERSPROC)MuGL::GetProcAddress("glDeleteBuffers");
    fn_glVertexAttribIPointer    = (PFNGLVERTEXATTRIBIPOINTERPROC)MuGL::GetProcAddress("glVertexAttribIPointer");

    loaded =
        (fn_glGenVertexArrays != nullptr && fn_glDeleteVertexArrays != nullptr && fn_glVertexAttribPointer != nullptr &&
         fn_glEnableVertexAttribArray != nullptr && fn_glGenBuffers != nullptr && fn_glBindBuffer != nullptr &&
         fn_glBufferData != nullptr && fn_glDeleteBuffers != nullptr);
    return loaded;
}

BMD* Models;
BMD* ModelsDump;

vec4_t BoneQuaternion[MAX_BONES];
short  BoundingVertices[MAX_BONES];
vec3_t BoundingMin[MAX_BONES];
vec3_t BoundingMax[MAX_BONES];

float BoneTransform[MAX_BONES][3][4];
const float (*g_pActiveBoneTransform)[3][4] = nullptr;
unsigned int g_BoneTransformVersion         = 0;

void SetActiveBoneTransform(const float (*ptr)[3][4])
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
    return {action, Pose::SampleKey(frame, model.Actions[action].NumAnimationKeys), model.Actions[action].LockPositions};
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
}

extern EGameScene SceneFlag;
extern int        EditFlag;

bool  HighLight = true;
float BoneScale = 1.f;

void BMD::PrepareSkinStorage()
{
    if (!Meshs || NumMeshs <= 0)
        return;
    // Geometry may borrow the parent character's rig (including nodes beyond
    // this mesh-only asset's NumBones), so retain the complete palette ABI.
    if (!m_PaletteCopy)
        m_PaletteCopy = std::make_unique<BoneRows[]>(MAX_BONES);
    if (!m_ClothCopy)
        m_ClothCopy = std::make_unique<ClothCache>();
    for (int i = 0; i < MAX_BONES; ++i)
        Render::Skeletal::Pose::SetIdentity(m_PaletteCopy[i]);
    m_SkinBoneCount = 1;
    const auto observe = [this](int n) {
        if (n >= 0 && n < MAX_BONES)
            m_SkinBoneCount = std::max(m_SkinBoneCount, n + 1);
    };
    size_t count = 0;
    for (int i = 0; i < std::min<int>(MAX_MESH, NumMeshs); ++i)
    {
        const auto& mesh = Meshs[i];
        for (int j = 0; mesh.Vertices && j < mesh.NumVertices; ++j) observe(mesh.Vertices[j].Node);
        for (int j = 0; mesh.Normals && j < mesh.NumNormals; ++j) observe(mesh.Normals[j].Node);
        m_ClothCopy->offset[i] = count;
        count += 3 * std::clamp<int>(Meshs[i].NumVertices, 0, MAX_VERTICES);
    }
    m_ClothCopy->positions.resize(count);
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
    m_PoseVersion = g_BoneTransformVersion;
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

    // DXP-20 inc4: reads the BoneScale snapshotted at TransformCheap() time, not the live global --
    // this makes SkinVertex()/SkinVertices() safe to call from a deferred EnsureCpuVertices(), where
    // the global may already have been reset/reused by a later object. Behavior-identical for the
    // pre-inc4 callers (coin heap, skin-shell effect), which always run immediately after
    // TransformCheap() -- the stash and the global agree at that point.
    if (m_LastBoneScale == 1.f)
    {
        if (_Scale)
        {
            vec3_t Position;
            VectorCopy(v->Position, Position);
            VectorScale(Position, _Scale, Position);
            VectorTransform(Position, BoneMatrix[node], out);
        }
        else
            VectorTransform(v->Position, BoneMatrix[node], out);
        if (Translate)
            VectorScale(out, m_LastBodyScale, out);
    }
    else
    {
        VectorRotate(v->Position, BoneMatrix[node], out);
        out[0] = out[0] * m_LastBoneScale + BoneMatrix[node][0][3];
        out[1] = out[1] * m_LastBoneScale + BoneMatrix[node][1][3];
        out[2] = out[2] * m_LastBoneScale + BoneMatrix[node][2][3];
        if (Translate)
            VectorScale(out, m_LastBodyScale, out);
    }
    if (Translate)
        VectorAdd(out, m_LastBodyOrigin, out);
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
            std::memcpy(VertexTransform[mesh], m_ClothCopy->positions.data() + m_ClothCopy->offset[mesh], count * sizeof(vec3_t));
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
        VectorRotate(sn->Normal, m_pCurrentBoneTransform[node], tn);
        if (m_LastLightEnable)
        {
            float Luminosity = DotProduct(tn, m_LastLightPosition) * 0.8f + 0.4f;
            if (Luminosity < 0.2f)
                Luminosity = 0.2f;
            IntensityTransform[mesh][j] = Luminosity;
        }
        else
            IntensityTransform[mesh][j] = 1.f;
    }
    g_NormalTicket[mesh] = m_SkinStamp;
}

void BMD::MarkCpuVerticesExternallyWritten(int mesh) const
{
    if (!Meshs || !m_SkinStamp || mesh < 0 || mesh >= MAX_MESH || mesh >= NumMeshs)
        return;
    g_VertexTicket[mesh] = m_SkinStamp;
    // Cloth deformations are not reproducible by skinning. Retain just the
    // written mesh in its model's pre-sized backing, not the entire scene.
    if (m_ClothCopy)
    {
        const size_t count = std::clamp<int>(Meshs[mesh].NumVertices, 0, MAX_VERTICES);
        if (count)
            std::memcpy(m_ClothCopy->positions.data() + m_ClothCopy->offset[mesh], VertexTransform[mesh], count * sizeof(vec3_t));
    }
    m_ExternalMask |= uint64_t{1} << mesh;
}

void BMD::Transform(float (*BoneMatrix)[3][4], vec3_t BoundingBoxMin, vec3_t BoundingBoxMax, OBB_t* OBB, bool Translate,
                    float _Scale)
{
    FRAME_PROFILE(Skinning);  // DXP-20 increment 1 baseline measurement
    TransformCheap(BoneMatrix, BoundingBoxMin, BoundingBoxMax, OBB, Translate, _Scale);

    // DXP-20 increment 4: with the lazy-skin gate on, ordinary (EditFlag != 2) bodies defer the
    // vertex/normal loops below to EnsureCpuVertices()/EnsureCpuNormals() at each consumer site
    // instead of running them here unconditionally -- TransformCheap() already stashed everything
    // those need. EditFlag == 2 (map editor) always takes the eager path below: it needs the
    // vertex-loop-derived OBB override further down, which EnsureCpu*() never computes (see
    // TransformCheap()'s header comment -- same restriction that already applied to it in
    // increment 2). TransformCheap already refreshed the gameplay pick extent from the supplied bounds.
    if (g_LazyCpuSkin && EditFlag != 2)
        return;
    if (!Meshs || !BoneMatrix)
        return;

    vec3_t BoundingMin = {999999.f, 999999.f, 999999.f};
    vec3_t BoundingMax = {-999999.f, -999999.f, -999999.f};
#ifdef _DEBUG
    const bool computeBounds = true;
#else
    const bool computeBounds = (EditFlag == 2);
#endif
    bool      hasAnyVertex = false;
    const int meshLimit    = std::min<int>(NumMeshs, MAX_MESH);
    for (int i = 0; i < meshLimit; i++)
    {
        Mesh_t*   m        = &Meshs[i];
        const int numVerts = std::min<int>(m->NumVertices, MAX_VERTICES);
        for (int j = 0; j < numVerts; j++)
        {
            Vertex_t* v    = &m->Vertices[j];
            const int node = (v->Node >= 0 && v->Node < MAX_BONES) ? v->Node : 0;
            float*    vp   = VertexTransform[i][j];

            if (BoneScale == 1.f)
            {
                if (_Scale)
                {
                    vec3_t Position;
                    VectorCopy(v->Position, Position);
                    VectorScale(Position, _Scale, Position);
                    VectorTransform(Position, BoneMatrix[node], vp);
                }
                else
                    VectorTransform(v->Position, BoneMatrix[node], vp);
                if (Translate)
                    VectorScale(vp, BodyScale, vp);
            }
            else
            {
                VectorRotate(v->Position, BoneMatrix[node], vp);
                vp[0] = vp[0] * BoneScale + BoneMatrix[node][0][3];
                vp[1] = vp[1] * BoneScale + BoneMatrix[node][1][3];
                vp[2] = vp[2] * BoneScale + BoneMatrix[node][2][3];
                if (Translate)
                    VectorScale(vp, BodyScale, vp);
            }
            if (computeBounds)
            {
                hasAnyVertex = true;
                for (int k = 0; k < 3; k++)
                {
                    if (vp[k] < BoundingMin[k])
                        BoundingMin[k] = vp[k];
                    if (vp[k] > BoundingMax[k])
                        BoundingMax[k] = vp[k];
                }
            }
            if (Translate)
                VectorAdd(vp, BodyOrigin, vp);
        }

        const int numNorms = std::min<int>(m->NumNormals, MAX_VERTICES);
        for (int j = 0; j < numNorms; j++)
        {
            Normal_t* sn   = &m->Normals[j];
            const int node = (sn->Node >= 0 && sn->Node < MAX_BONES) ? sn->Node : 0;
            float*    tn   = NormalTransform[i][j];
            VectorRotate(sn->Normal, BoneMatrix[node], tn);
            if (LightEnable)
            {
                float Luminosity;
                Luminosity = DotProduct(tn, m_LastLightPosition) * 0.8f + 0.4f;

                if (Luminosity < 0.2f)
                    Luminosity = 0.2f;
                IntensityTransform[i][j] = Luminosity;
            }
            else
                IntensityTransform[i][j] = 1.f;
        }
        g_VertexTicket[i] = m_SkinStamp;
        g_NormalTicket[i] = m_SkinStamp;
    }
    if (!hasAnyVertex)
    {
        Vector(0.f, 0.f, 0.f, BoundingMin);
        Vector(0.f, 0.f, 0.f, BoundingMax);
    }
    if (EditFlag == 2 && OBB != nullptr)
    {
        // Overrides TransformCheap()'s args-based OBB with the vertex-loop-derived bounds --
        // the map-editor-only accurate path.
        VectorCopy(BoundingMin, OBB->StartPos);
        OBB->XAxis[0] = (BoundingMax[0] - BoundingMin[0]);
        OBB->YAxis[1] = (BoundingMax[1] - BoundingMin[1]);
        OBB->ZAxis[2] = (BoundingMax[2] - BoundingMin[2]);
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
            std::max<float>(std::max<float>(BoundingMax[0] - BoundingMin[0], BoundingMax[1] - BoundingMin[1]),
                            BoundingMax[2] - BoundingMin[2]);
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

    if (action.Loop)
    {
        if (*AnimationFrame >= static_cast<float>(action.NumAnimationKeys))
        {
            constexpr float kTerminalFraction = 0.01f;
            *AnimationFrame = static_cast<float>(action.NumAnimationKeys) - kTerminalFraction;
            Loop            = false;
        }
    }
    else
    {
        float fTemp;

        if (SceneFlag == CHARACTER_SCENE)
        {
            fTemp = *AnimationFrame + 2;
        }
        else if (gMapManager.WorldActive == WD_39KANTURU_3RD && CurrentAction == MONSTER01_APEAR)
        {
            fTemp = *AnimationFrame + 1;
        }
        else
        {
            fTemp = *AnimationFrame;
        }

        if (fTemp >= static_cast<float>(period))
        {
            *AnimationFrame = std::fmod(*AnimationFrame, static_cast<float>(period));
            Loop            = false;
        }
    }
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
            Vector(0.f, 0.f, 0.f, p);
            switch (Axis)
            {
                case AXIS_Z:
                    p[0] = BoundingMin[0] + l * SubPixel;
                    p[1] = BoundingMin[1] + k * SubPixel;
                    if (p[0] >= BoundingMax[0])
                        p[0] = BoundingMax[0];
                    if (p[1] >= BoundingMax[1])
                        p[1] = BoundingMax[1];
                    if (fabsf(np[2]) > 1e-6f)
                        p[2] = (np[0] * p[0] + np[1] * p[1] + d) / -np[2];
                    break;
                case AXIS_Y:
                    p[0] = BoundingMin[0] + (float)l * SubPixel;
                    p[2] = BoundingMin[2] + (float)k * SubPixel;
                    if (p[0] >= BoundingMax[0])
                        p[0] = BoundingMax[0];
                    if (p[2] >= BoundingMax[2])
                        p[2] = BoundingMax[2];
                    if (fabsf(np[1]) > 1e-6f)
                        p[1] = (np[0] * p[0] + np[2] * p[2] + d) / -np[1];
                    break;
                case AXIS_X:
                    p[2] = BoundingMin[2] + l * SubPixel;
                    p[1] = BoundingMin[1] + k * SubPixel;
                    if (p[2] >= BoundingMax[2])
                        p[2] = BoundingMax[2];
                    if (p[1] >= BoundingMax[1])
                        p[1] = BoundingMax[1];
                    if (fabsf(np[0]) > 1e-6f)
                        p[0] = (np[2] * p[2] + np[1] * p[1] + d) / -np[0];
                    break;
            }
            vec3_t Direction;
            VectorSubtract(p, lp->Position, Direction);
            VectorNormalize(Direction);
            VectorSubtract(p, Direction, p);
            bool success = CollisionDetectLineToMesh(lp->Position, p, true, i, j);

            if (success == false)
            {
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

bool UseReferenceCpuSkinning()
{
    // Read once; allows A/B playback through the native material shaders.
    static const bool forceCpu = [] {
        const char* value = std::getenv("OPENMU_BMD_CPU_SKINNING");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return forceCpu;
}

float RestPoseScale(float explicitScale, float edgeScale)
{
    return edgeScale == 1.f && explicitScale != 0.f ? explicitScale : 1.f;
}

float ProjectShadowX(float x, float z, float sx, float sy)
{
    constexpr float minimumDenominator = 0.001f;
    constexpr float maximumProjectionRatio = 8.f;
    const float denom = z - sy;
    const float ratio = std::abs(denom) > minimumDenominator ? z / denom : 0.f;
    return std::abs(ratio) <= maximumProjectionRatio ? x + ratio * (x + sx) : x;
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

    float wave = static_cast<long>(WorldTime) % 10000 * 0.0001f;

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

    int drawTextureIndex = textureIndex;
    bool EnableWave = false;
    int  streamMesh = static_cast<u_char>(this->StreamMesh);
    if (m->m_csTScript != nullptr)
    {
        if (m->m_csTScript->getStreamMesh())
        {
            streamMesh = meshIndex;
        }
    }

    if ((meshIndex == blendMeshIndex || meshIndex == streamMesh) &&
        (blendMeshTextureCoordU != 0.f || blendMeshTextureCoordV != 0.f))
    {
        EnableWave = true;
    }

    bool enableLight = LightEnable && m_LastLightEnable;
    // FIX-549: modulates the bodyLight value fed to BMDMeshShader::Bind() below for the
    // blendMeshIndex<=-2 branch (Force Wave / MODEL_WAVES-style fade effects). Under Core
    // Profile, glColor3f() (used further down for this same branch) is intercepted into a
    // no-op -- the shader never sees the fade, so it must be carried through explicitly here.
    float blendTintAlpha = 1.0f;
    if (meshIndex == StreamMesh)
    {
        glColor3fv(BodyLight);
        enableLight = false;
    }
    // DXP-20 inc4 Step C: the LightTransform-materializing loop that used to run right here
    // unconditionally (even for meshes that end up on the GPU-skinned draw path, which computes
    // lighting in-shader and never reads LightTransform) has moved into the
    // materializeCpuLightingAndChrome() lambda below, called only from the CPU-fallback sub-paths
    // that actually read it.

    int finalRenderFlags = renderFlags;
    if ((renderFlags & RENDER_COLOR) == RENDER_COLOR)
    {
        finalRenderFlags = RENDER_COLOR;
        if ((renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
        {
            EnableAlphaBlend();
        }
        else if ((renderFlags & RENDER_DARK) == RENDER_DARK)
        {
            EnableAlphaBlendMinus();
        }
        else
        {
            DisableAlphaBlend();
        }

        if ((renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }

        DisableTexture();
        if (alpha >= 0.99f)
        {
            glColor3fv(BodyLight);
        }
        else
        {
            EnableAlphaTest();
            glColor4f(BodyLight[0], BodyLight[1], BodyLight[2], alpha);
        }
    }
    else if ((renderFlags & RENDER_CHROME) == RENDER_CHROME || (renderFlags & RENDER_CHROME2) == RENDER_CHROME2 ||
             (renderFlags & RENDER_CHROME3) == RENDER_CHROME3 || (renderFlags & RENDER_CHROME4) == RENDER_CHROME4 ||
             (renderFlags & RENDER_CHROME5) == RENDER_CHROME5 || (renderFlags & RENDER_CHROME6) == RENDER_CHROME6 ||
             (renderFlags & RENDER_CHROME7) == RENDER_CHROME7 || (renderFlags & RENDER_METAL) == RENDER_METAL ||
             (renderFlags & RENDER_OIL) == RENDER_OIL)
    {
        if (m->m_csTScript != nullptr)
        {
            if (m->m_csTScript->getNoneBlendMesh())
                return;
        }

        if (m->NoneBlendMesh)
            return;

        finalRenderFlags = RENDER_CHROME;
        if ((renderFlags & RENDER_CHROME4) == RENDER_CHROME4)
        {
            finalRenderFlags = RENDER_CHROME4;
        }
        if ((renderFlags & RENDER_OIL) == RENDER_OIL)
        {
            finalRenderFlags = RENDER_OIL;
        }

        if ((renderFlags & RENDER_CHROME3) == RENDER_CHROME3 || (renderFlags & RENDER_CHROME4) == RENDER_CHROME4 ||
            (renderFlags & RENDER_CHROME5) == RENDER_CHROME5 || (renderFlags & RENDER_CHROME7) == RENDER_CHROME7 ||
            (renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
        {
            if (alpha < 0.99f)
            {
                blendTintAlpha *= alpha;
            }

            EnableAlphaBlend();
        }
        else if ((renderFlags & RENDER_DARK) == RENDER_DARK)
            EnableAlphaBlendMinus();
        else if ((renderFlags & RENDER_LIGHTMAP) == RENDER_LIGHTMAP)
            EnableLightMap();
        else if (alpha >= 0.99f)
        {
            DisableAlphaBlend();
        }
        else
        {
            EnableAlphaTest();
        }

        if ((renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }

        if (explicitTextureIndex == -1)
        {
            const int chromeTexture = SelectChromeTexture(renderFlags, textureIndex);
            if (ResolveTextureID(chromeTexture))
                drawTextureIndex = chromeTexture;
        }
        BindTexture(drawTextureIndex);
    }
    else if (blendMeshIndex <= -2 || m->Texture == blendMeshIndex)
    {
        finalRenderFlags = RENDER_TEXTURE;
        BindTexture(textureIndex);
        if ((renderFlags & RENDER_DARK) == RENDER_DARK)
            EnableAlphaBlendMinus();
        else
            EnableAlphaBlend();

        if ((renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }

        glColor3f(BodyLight[0] * blendMeshAlpha, BodyLight[1] * blendMeshAlpha, BodyLight[2] * blendMeshAlpha);
        //glColor3f(BlendMeshLight,BlendMeshLight,BlendMeshLight);
        enableLight    = false;
        blendTintAlpha = blendMeshAlpha;
    }
    else if ((renderFlags & RENDER_TEXTURE) == RENDER_TEXTURE)
    {
        finalRenderFlags = RENDER_TEXTURE;
        BindTexture(textureIndex);
        if ((renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
        {
            EnableAlphaBlend();
        }
        else if ((renderFlags & RENDER_DARK) == RENDER_DARK)
        {
            EnableAlphaBlendMinus();
        }
        else if (alpha < 0.99f || texture->Components == 4)
        {
            EnableAlphaTest();
        }
        else
        {
            DisableAlphaBlend();
        }

        if ((renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }
    }
    else if ((renderFlags & RENDER_BRIGHT) == RENDER_BRIGHT)
    {
        if (texture->Components == 4 || m->Texture == blendMeshIndex)
        {
            return;
        }

        finalRenderFlags = RENDER_BRIGHT;
        EnableAlphaBlend();
        DisableTexture();
        DisableDepthMask();

        if ((renderFlags & RENDER_NODEPTH) == RENDER_NODEPTH)
        {
            DisableDepthTest();
        }
    }
    else
    {
        finalRenderFlags = RENDER_TEXTURE;
        BindTexture(textureIndex);
    }
    if (renderFlags & RENDER_DOPPELGANGER)
    {
        if (texture->Components != 4)
        {
            EnableCullFace();
            EnableDepthMask();
        }
    }

    const bool useChrome = (renderFlags & ChromeFlags) != 0;
    const auto activeSpecularVariant = CItemSpecularShader::Instance().GetActiveVariant();

    // Only the last-resort legacy shader needs pre-generated lighting colors and chrome UVs.
    auto materializeCpuLightingAndChrome = [&]() {
        EnsureCpuNormals(meshIndex);
        const int numNormals = std::min<int>(m->NumNormals, MAX_VERTICES);

        if (enableLight)
        {
            for (int j = 0; j < numNormals; j++)
            {
                VectorScale(BodyLight, IntensityTransform[meshIndex][j] * blendTintAlpha, LightTransform[meshIndex][j]);
            }
        }

        if (useChrome)
        {
            float  Wave2 = (int)WorldTime % 5000 * 0.00024f - 0.4f;
            vec3_t L     = {(float)(cos(WorldTime * 0.001f)), (float)(sin(WorldTime * 0.002f)), 1.f};
            for (int j = 0; j < numNormals; j++)
            {
                const auto normal = NormalTransform[meshIndex][j];

                if ((renderFlags & RENDER_CHROME2) == RENDER_CHROME2)
                {
                    g_chrome[j][0] = (normal[2] + normal[0]) * 0.8f + Wave2 * 2.f;
                    g_chrome[j][1] = (normal[1] + normal[0]) * 1.0f + Wave2 * 3.f;
                }
                else if ((renderFlags & RENDER_CHROME3) == RENDER_CHROME3)
                {
                    g_chrome[j][0] = DotProduct(normal, LightVector);
                    g_chrome[j][1] = 1.f - DotProduct(normal, LightVector);
                }
                else if ((renderFlags & RENDER_CHROME4) == RENDER_CHROME4)
                {
                    g_chrome[j][0] = DotProduct(normal, L);
                    g_chrome[j][1] = 1.f - DotProduct(normal, L);
                    g_chrome[j][1] -= normal[2] * 0.5f + wave * 3.f;
                    g_chrome[j][0] += normal[1] * 0.5f + L[1] * 3.f;
                }
                else if ((renderFlags & RENDER_CHROME5) == RENDER_CHROME5)
                {
                    g_chrome[j][0] = DotProduct(normal, L);
                    g_chrome[j][1] = 1.f - DotProduct(normal, L);
                    g_chrome[j][1] -= normal[2] * 2.5f + wave * 1.f;
                    g_chrome[j][0] += normal[1] * 3.f + L[1] * 5.f;
                }
                else if ((renderFlags & RENDER_CHROME6) == RENDER_CHROME6)
                {
                    g_chrome[j][0] = (normal[2] + normal[0]) * 0.8f + Wave2 * 2.f;
                    g_chrome[j][1] = (normal[2] + normal[0]) * 0.8f + Wave2 * 2.f;
                }
                else if ((renderFlags & RENDER_CHROME7) == RENDER_CHROME7)
                {
                    g_chrome[j][0] = (normal[2] + normal[0]) * 0.8f + static_cast<float>(WorldTime) * 0.00006f;
                    g_chrome[j][1] = (normal[2] + normal[0]) * 0.8f + static_cast<float>(WorldTime) * 0.00006f;
                }
                else if ((renderFlags & RENDER_OIL) == RENDER_OIL)
                {
                    g_chrome[j][0] = normal[0];
                    g_chrome[j][1] = normal[1];
                }
                else if ((renderFlags & RENDER_CHROME) == RENDER_CHROME)
                {
                    g_chrome[j][0] = normal[2] * 0.5f + wave;
                    g_chrome[j][1] = normal[1] * 0.5f + wave * 2.f;
                }
                else
                {
                    g_chrome[j][0] = normal[2] * 0.5f + 0.2f;
                    g_chrome[j][1] = normal[1] * 0.5f + 0.5f;
                }
            }
        }
    };

    if (!m_StaticUploadAttempted)
        UploadStaticVBOs();

    auto& shader = BMDMeshShader::Instance();
    if (!shader.IsCreated())
        shader.Create();
    if (shader.IsCreated())
    {
        const bool gpuSkin = CanDrawIndexed(meshIndex) && !(renderFlags & (RENDER_SHADOWMAP | RENDER_WAVE));
        if (gpuSkin || InitPreparedMeshBuffer())
        {
            const auto chrome = useChrome ? GetChromeVariant(renderFlags) : ChromeVariant::Plain;
            int shaderMode = ItemSpecularMode(activeSpecularVariant);
            if (finalRenderFlags == RENDER_BRIGHT || finalRenderFlags == RENDER_COLOR)
                shaderMode = 2;
            else if (useChrome)
                shaderMode = 3;

            const bool drawLighting = enableLight && finalRenderFlags == RENDER_TEXTURE;
            const bool explicitChromeScroll = finalRenderFlags == RENDER_CHROME4 || finalRenderFlags == RENDER_OIL;
            const bool scrollUV = EnableWave || explicitChromeScroll;
            const auto animation = GetAnimatedMaterial(chrome, shaderMode);
            const float tintedLight[3] = {BodyLight[0] * blendTintAlpha, BodyLight[1] * blendTintAlpha,
                                          BodyLight[2] * blendTintAlpha};

            // Scripts, cloth and compatibility effects use the CPU-prepared vertex input
            // of the same shader, preserving the selected material rather than silently
            // dropping specular layers in the fallback.
            GLfloat mvp[16];
            GetCurrentMVP(mvp);
            if (gpuSkin)
            {
                const auto* palette = m_pCurrentBoneTransform ? m_pCurrentBoneTransform : g_pActiveBoneTransform;
                BoneUBO::Instance().UploadBones(palette ? palette : BoneTransform, MAX_BONES,
                    m_pCurrentBoneTransform ? m_PoseVersion : g_BoneTransformVersion);
            }
            shader.Bind(shaderMode, scrollUV ? blendMeshTextureCoordU : 0.f,
                        scrollUV ? blendMeshTextureCoordV : 0.f, ResolveTextureID(drawTextureIndex), mvp,
                        gpuSkin ? 1 : 2, m_LastTranslate ? m_LastBodyOrigin : nullptr,
                        m_LastTranslate ? m_LastBodyScale : 1.f, wave, shaderMode >= 4 ? ResolveTextureID(BITMAP_CHROME) : 0,
                        CItemSpecularShader::Instance().GetSpecularTint(),
                        shaderMode >= 5 ? ResolveTextureID(BITMAP_SHINY) : 0,
                        shaderMode >= 6 ? ResolveTextureID(BITMAP_CHROME2) : 0,
                        animation.wave2, animation.lightX, animation.lightY, m_LastLightPosition, tintedLight,
                        drawLighting ? 1 : 0, alpha,
                        static_cast<int>(chrome), animation.timeTerm, RestPoseScale(m_LastSkinScale, m_LastBoneScale),
                        m_LastBoneScale);
            if (gpuSkin)
            {
                const auto first = m_SkeletalIndexRanges[meshIndex];
                const auto last = m_SkeletalIndexRanges[meshEnd - 1];
                BindVAO(m_VAO_StaticGPU);
                RHI::DrawIndexed(RHI::Topology::TriangleList, last.first + last.count - first.first, first.first);
                return;
            }

            DrawPreparedMesh(meshIndex, renderFlags, tintedLight, alpha, drawLighting);
            return;
        }
    }

    // This last-resort path is for systems unable to initialize the BMD shader and mesh VAO.
    EnsureCpuVertices(meshIndex);
    materializeCpuLightingAndChrome();

    auto vertices  = RenderArrayVertices;
    auto colors    = RenderArrayColors;
    auto texCoords = RenderArrayTexCoords;

    int           target_vertex_index = -1;
    const int     vertLimit           = std::min<int>(m->NumVertices, MAX_VERTICES);
    const int     normLimit           = std::min<int>(m->NumNormals, MAX_VERTICES);
    constexpr int maxArrayVert        = MAX_VERTICES * 3;
    const vec3_t  tintedBodyLight     = {BodyLight[0] * blendTintAlpha, BodyLight[1] * blendTintAlpha,
                                         BodyLight[2] * blendTintAlpha};

    // Keep the fixed per-draw scratch budget without dropping later faces
    // when a legal loaded mesh has more than MAX_VERTICES triangles.
    auto flushLegacyCorners = [&] {
        const int vertexCount = target_vertex_index + 1;
        if (vertexCount == 0)
            return;

        IR::Begin(GL_TRIANGLES);
        PassthroughShader::Instance().SetUseTexture(finalRenderFlags != RENDER_COLOR && finalRenderFlags != RENDER_BRIGHT);
        for (int i = 0; i < vertexCount; i++)
        {
            IR::Color4f(colors[i][0], colors[i][1], colors[i][2], colors[i][3]);
            IR::TexCoord2f(texCoords[i][0], texCoords[i][1]);
            IR::Vertex3fv(vertices[i]);
        }
        IR::End();
        target_vertex_index = -1;
    };

    auto emitLegacyCorner = [&](const Triangle_t* triangle, int k) {
        const int source_vertex_index = triangle->VertexIndex[k];
        target_vertex_index++;

        VectorCopy(VertexTransform[meshIndex][source_vertex_index], vertices[target_vertex_index]);

        Vector4(tintedBodyLight[0], tintedBodyLight[1], tintedBodyLight[2], alpha, colors[target_vertex_index]);

        auto texco                        = m->TexCoords[triangle->TexCoordIndex[k]];
        texCoords[target_vertex_index][0] = texco.TexCoordU;
        texCoords[target_vertex_index][1] = texco.TexCoordV;

        int normalIndex = triangle->NormalIndex[k];

        switch (finalRenderFlags)
        {
            case RENDER_TEXTURE: {
                if (EnableWave)
                {
                    texCoords[target_vertex_index][0] += blendMeshTextureCoordU;
                    texCoords[target_vertex_index][1] += blendMeshTextureCoordV;
                }

                if (enableLight)
                {
                    auto light = LightTransform[meshIndex][normalIndex];
                    Vector4(light[0], light[1], light[2], alpha, colors[target_vertex_index]);
                }

                break;
            }
            case RENDER_CHROME: {
                texCoords[target_vertex_index][0] = g_chrome[normalIndex][0];
                texCoords[target_vertex_index][1] = g_chrome[normalIndex][1];
                break;
            }
            case RENDER_CHROME4: {
                texCoords[target_vertex_index][0] = g_chrome[normalIndex][0] + blendMeshTextureCoordU;
                texCoords[target_vertex_index][1] = g_chrome[normalIndex][1] + blendMeshTextureCoordV;
                break;
            }
            case RENDER_OIL: {
                texCoords[target_vertex_index][0] =
                    g_chrome[normalIndex][0] * texCoords[target_vertex_index][0] + blendMeshTextureCoordU;
                texCoords[target_vertex_index][1] =
                    g_chrome[normalIndex][1] * texCoords[target_vertex_index][1] + blendMeshTextureCoordV;
                break;
            }
        }

        if ((renderFlags & RENDER_SHADOWMAP) == RENDER_SHADOWMAP)
        {
            vec3_t pos;
            VectorSubtract(vertices[target_vertex_index], BodyOrigin, pos);

            pos[0] = ProjectShadowX(pos[0], pos[2], 2000.f, 4000.f);
            pos[2] = 5.f;

            VectorAdd(pos, BodyOrigin, pos);
            VectorCopy(pos, vertices[target_vertex_index]);
        }
        else if ((renderFlags & RENDER_WAVE) == RENDER_WAVE)
        {
            float  time_sin = sinf((float)((int)WorldTime + source_vertex_index * 931) * 0.007f) * 28.0f;
            float* normal   = NormalTransform[meshIndex][normalIndex];
            for (int iCoord = 0; iCoord < 3; ++iCoord)
            {
                vertices[target_vertex_index][iCoord] += normal[iCoord] * time_sin;
            }
        }
    };

    for (int j = 0; j < m->NumTriangles; j++)
    {
        const auto triangle = &m->Triangles[j];
        const int  poly     = (triangle->Polygon == 3 || triangle->Polygon == 4) ? triangle->Polygon : 0;
        if (poly == 0 || !m->TexCoords)
            continue;

        const int neededCorners = (poly == 4) ? 6 : 3;
        bool validFace = true;
        for (int k = 0; k < poly; k++)
        {
            const int sv = triangle->VertexIndex[k];
            // #MG-04: corrupted triangle indices must not index past the mesh
            if (sv < 0 || sv >= vertLimit || triangle->TexCoordIndex[k] < 0 ||
                triangle->TexCoordIndex[k] >= m->NumTexCoords || triangle->NormalIndex[k] < 0 ||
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

        emitLegacyCorner(triangle, 0);
        emitLegacyCorner(triangle, 1);
        emitLegacyCorner(triangle, 2);
        if (poly == 4)
        {
            emitLegacyCorner(triangle, 0);
            emitLegacyCorner(triangle, 2);
            emitLegacyCorner(triangle, 3);
        }
    }

    flushLegacyCorners();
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

    vec3_t angle, Light;
    int    iEffectCount = 0;

    Vector(0.f, 0.f, 0.f, angle);
    Vector(1.f, 1.f, 1.f, Light);
    for (int j = 0; j < m->NumTriangles; j++)
    {
        Triangle_t* tp   = &m->Triangles[j];
        const int   poly = (tp->Polygon >= 3 && tp->Polygon <= 4) ? tp->Polygon : 0;
        for (int k = 0; k < poly; k++)
        {
            int vi = tp->VertexIndex[k];
            if (vi < 0 || vi >= vertLimit)
                continue;

            switch (iType)
            {
                case MODEL_STONE_COFFIN:
                    if (iSubType == 0)
                    {
                        if (rand_fps_check(2))
                        {
                            CreateEffect(MODEL_STONE_COFFIN + 1, VertexTransform[i][vi], angle, Light);
                        }
                        if (rand_fps_check(10))
                        {
                            CreateEffect(MODEL_STONE_COFFIN, VertexTransform[i][vi], angle, Light);
                        }
                    }
                    else if (iSubType == 1)
                    {
                        CreateEffect(MODEL_STONE_COFFIN + 1, VertexTransform[i][vi], angle, Light, 2);
                    }
                    else if (iSubType == 2)
                    {
                        CreateEffect(MODEL_STONE_COFFIN + 1, VertexTransform[i][vi], angle, Light, 3);
                    }
                    else if (iSubType == 3)
                    {
                        CreateEffect(MODEL_STONE_COFFIN + rand() % 2, VertexTransform[i][vi], angle, Light, 4);
                    }
                    break;
                case MODEL_GATE:
                    if (iSubType == 1)
                    {
                        Vector(0.2f, 0.2f, 0.2f, Light);
                        if (rand_fps_check(5))
                        {
                            CreateEffect(MODEL_GATE + 1, VertexTransform[i][vi], angle, Light, 2);
                        }
                        if (rand_fps_check(10))
                        {
                            CreateEffect(MODEL_GATE, VertexTransform[i][vi], angle, Light, 2);
                        }
                    }
                    else if (iSubType == 0)
                    {
                        Vector(0.2f, 0.2f, 0.2f, Light);
                        if (rand_fps_check(12))
                        {
                            CreateEffect(MODEL_GATE + 1, VertexTransform[i][vi], angle, Light);
                        }
                        if (rand_fps_check(50))
                        {
                            CreateEffect(MODEL_GATE, VertexTransform[i][vi], angle, Light);
                        }
                    }
                    break;
                case MODEL_BIG_STONE_PART1:
                    if (rand_fps_check(3))
                    {
                        CreateEffect(MODEL_BIG_STONE_PART1 + rand() % 2, VertexTransform[i][vi], angle, Light, 1);
                    }
                    break;

                case MODEL_BIG_STONE_PART2:
                    if (rand_fps_check(3))
                    {
                        CreateEffect(MODEL_BIG_STONE_PART1 + rand() % 2, VertexTransform[i][vi], angle, Light);
                    }
                    break;

                case MODEL_WALL_PART1:
                    if (rand_fps_check(3))
                    {
                        CreateEffect(MODEL_WALL_PART1 + rand() % 2, VertexTransform[i][vi], angle, Light);
                    }
                    break;

                case MODEL_GATE_PART1:
                    Vector(0.2f, 0.2f, 0.2f, Light);
                    if (rand_fps_check(12))
                    {
                        CreateEffect(MODEL_GATE_PART1 + 1, VertexTransform[i][vi], angle, Light);
                    }
                    if (rand_fps_check(40))
                    {
                        CreateEffect(MODEL_GATE_PART1, VertexTransform[i][vi], angle, Light);
                    }
                    if (rand_fps_check(40))
                    {
                        CreateEffect(MODEL_GATE_PART1 + 2, VertexTransform[i][vi], angle, Light);
                    }
                    break;
                case MODEL_GOLEM_STONE:
                    if (rand_fps_check(45) && iEffectCount < 20)
                    {
                        if (iSubType == 0)
                        {  //. 불골렘
                            CreateEffect(MODEL_GOLEM_STONE, VertexTransform[i][vi], angle, Light);
                        }
                        else if (iSubType == 1)
                        {  //. 독골렘
                            CreateEffect(MODEL_BIG_STONE_PART1, VertexTransform[i][vi], angle, Light, 2);
                            CreateEffect(MODEL_BIG_STONE_PART2, VertexTransform[i][vi], angle, Light, 2);
                        }
                        iEffectCount++;
                    }
                    break;
                case MODEL_SKIN_SHELL:
                    if (rand_fps_check(8))
                    {
                        CreateEffect(MODEL_SKIN_SHELL, VertexTransform[i][vi], angle, Light, iSubType);
                    }
                    break;
                case BITMAP_LIGHT:
                    Vector(0.08f, 0.08f, 0.08f, Light);
                    if (iSubType == 0)
                    {
                        CreateSprite(BITMAP_LIGHT, VertexTransform[i][vi], BodyScale, Light, nullptr);
                    }
                    else if (iSubType == 1)
                    {
                        Vector(1.f, 0.8f, 0.2f, Light);
                        if ((j % 22) == 0)
                        {
                            auto* o = (OBJECT*)obj;

                            angle[0] = -(float)(rand() % 90);
                            angle[1] = 0.f;
                            angle[2] = Angle[2] + (float)(rand() % 120 - 60);
                            CreateJoint(BITMAP_JOINT_SPIRIT, VertexTransform[i][vi], o->Position, angle, 13, o, 20.f, 0,
                                        0);
                        }
                    }
                    break;
                case BITMAP_BUBBLE:
                    Vector(1.f, 1.f, 1.f, Light);
                    if (rand_fps_check(30))
                    {
                        CreateParticle(BITMAP_BUBBLE, VertexTransform[i][vi], angle, Light, 2);
                    }
                    break;
            }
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
        iBlendMesh = BlendMesh;

        Mesh_t* m = &Meshs[i];
        if (m->m_csTScript != nullptr)
        {
            if (m->m_csTScript->getHiddenMesh() == false && i != HiddenMesh)
            {
                if (m->m_csTScript->getBright())
                {
                    iBlendMesh = i;
                }
                RenderMesh(i, Flag, Alpha, iBlendMesh, BlendMeshLight, BlendMeshTexCoordU, BlendMeshTexCoordV, Texture);

                const auto shadowType = m->m_csTScript->getShadowMesh();
                if (shadowType == SHADOW_RENDER_COLOR || shadowType == SHADOW_RENDER_TEXTURE)
                {
                    DisableAlphaBlend();
                    vec3_t savedLight;
                    VectorCopy(BodyLight, savedLight);
                    Vector(0.f, 0.f, 0.f, BodyLight);
                    const int mode = shadowType == SHADOW_RENDER_COLOR ? RENDER_COLOR : RENDER_TEXTURE;
                    RenderMesh(i, mode | RENDER_SHADOWMAP, Alpha, iBlendMesh, BlendMeshLight,
                               BlendMeshTexCoordU, BlendMeshTexCoordV);
                    VectorCopy(savedLight, BodyLight);
                }
            }
        }
        else
        {
            if (i != HiddenMesh)
            {
                const int end = FindMeshBatchEnd(i, Flag, iBlendMesh, HiddenMesh, Texture);
                RenderMeshRange(i, end, Flag, Alpha, iBlendMesh, BlendMeshLight, BlendMeshTexCoordU,
                                BlendMeshTexCoordV, Texture);
                i = end - 1;
            }
        }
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
    position[0] = origin[0] + ProjectShadowX(x, z, sx, sy);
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

void BMD::AddClothesShadowTriangles(void* pClothes, int clothesCount, float sx, float sy) const
{
    if (!pClothes || clothesCount <= 0)
        return;

    const bool shaderActive = CPlanarShadowShader::Instance().IsActive();
    constexpr int capacity = MAX_VERTICES * 3;
    constexpr int quadCornerOrder[] = {0, 1, 2, 3, 1, 2};
    int used = 0;
    const auto* shadowOrigin = m_LastTranslate ? m_LastBodyOrigin : BodyOrigin;

    for (int i = 0; i < clothesCount; ++i)
    {
        auto& cloth = static_cast<CPhysicsCloth*>(pClothes)[i];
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
            const auto* palette = m_pCurrentBoneTransform ? m_pCurrentBoneTransform : g_pActiveBoneTransform;
            BoneUBO::Instance().UploadBones(palette ? palette : BoneTransform, MAX_BONES,
                m_pCurrentBoneTransform ? m_PoseVersion : g_BoneTransformVersion);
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

namespace
{
using Render::Skeletal::SkeletalMesh::PreparedVertex;
using Render::Skeletal::SkeletalMesh::StaticVertex;

template <typename Vertex>
void SetMeshVertexAttributes()
{
    constexpr GLsizei stride = sizeof(Vertex);
    fn_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, position)));
    fn_glEnableVertexAttribArray(0);
    fn_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, uv)));
    fn_glEnableVertexAttribArray(1);
    fn_glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                             reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    fn_glEnableVertexAttribArray(3);
}

PreparedVertex PrepareMeshCorner(const BMD& model, int meshIndex, const Triangle_t& face, int corner, int flags,
                                 const float* tint, float alpha, bool lightEnabled)
{
    const auto& mesh = model.Meshs[meshIndex];
    const int positionIndex = face.VertexIndex[corner];
    const auto* point = VertexTransform[meshIndex][positionIndex];
    const int normalIndex = face.NormalIndex[corner];
    const auto* normal = NormalTransform[meshIndex][normalIndex];
    const auto& uv = mesh.TexCoords[face.TexCoordIndex[corner]];
    const float intensity = lightEnabled ? IntensityTransform[meshIndex][normalIndex] : 1.f;
    PreparedVertex vertex{{point[0], point[1], point[2]}, {uv.TexCoordU, uv.TexCoordV},
                          {normal[0], normal[1], normal[2]},
                          {tint[0] * intensity, tint[1] * intensity, tint[2] * intensity, alpha}};

    if (flags & RENDER_SHADOWMAP)
    {
        const float* origin = model.m_LastTranslate ? model.m_LastBodyOrigin : model.BodyOrigin;
        const float projected = origin[0] + ProjectShadowX(point[0] - origin[0], point[2] - origin[2], 2000.f, 4000.f);
        vertex.position[0] = std::isfinite(projected) ? projected : origin[0];
        vertex.position[1] = std::isfinite(vertex.position[1]) ? vertex.position[1] : origin[1];
        vertex.position[2] = origin[2] + 5.f;
    }
    else if (flags & RENDER_WAVE)
    {
        const float displacement = sinf(static_cast<float>(static_cast<int>(WorldTime) + positionIndex * 931) *
                                       0.007f) * 28.f;
        for (int axis = 0; axis < 3; ++axis)
            vertex.position[axis] += vertex.normal[axis] * displacement;
    }
    return vertex;
}
}

void BMD::UploadStaticVBOs()
{
    if (!Meshs || NumMeshs <= 0 || m_StaticUploadAttempted || !SDL_GL_GetCurrentContext())
        return;
    if (!LoadBMDGLFunctions())
        return;

    m_StaticUploadAttempted = true;
    if (!fn_glVertexAttribIPointer || UseReferenceCpuSkinning())
        return;

    std::vector<StaticVertex> vertices;
    std::vector<std::uint32_t> indices;
    const int meshCount = std::min<int>(NumMeshs, MAX_MESH);
    m_SkeletalIndexRanges.reserve(meshCount);
    for (int i = 0; i < meshCount; ++i)
        m_SkeletalIndexRanges.push_back(
            Render::Skeletal::SkeletalMesh::AppendIndexedMesh(Meshs[i], MAX_VERTICES, MAX_BONES, vertices, indices));

    if (indices.empty())
        return;
    fn_glGenVertexArrays(1, &m_VAO_StaticGPU);
    fn_glGenBuffers(1, &m_VBO_StaticGeom);
    fn_glGenBuffers(1, &m_EBO);
    if (!m_VAO_StaticGPU || !m_VBO_StaticGeom || !m_EBO)
        return;

    BindVAO(m_VAO_StaticGPU);
    fn_glBindBuffer(GL_ARRAY_BUFFER, m_VBO_StaticGeom);
    fn_glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(StaticVertex), vertices.data(), GL_STATIC_DRAW);
    fn_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_EBO);
    fn_glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(indices[0]), indices.data(), GL_STATIC_DRAW);

    SetMeshVertexAttributes<StaticVertex>();
    constexpr GLsizei stride = sizeof(StaticVertex);
    fn_glVertexAttribIPointer(4, 1, GL_INT, stride,
                              reinterpret_cast<const void*>(offsetof(StaticVertex, positionBone)));
    fn_glEnableVertexAttribArray(4);
    fn_glVertexAttribIPointer(5, 1, GL_INT, stride,
                              reinterpret_cast<const void*>(offsetof(StaticVertex, normalBone)));
    fn_glEnableVertexAttribArray(5);
    BindVAO(0);
    fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool BMD::CanDrawIndexed(int meshIndex) const
{
    return m_VAO_StaticGPU && m_VBO_StaticGeom && m_EBO && BoneUBO::Instance().IsCreated() && meshIndex >= 0 &&
           static_cast<std::size_t>(meshIndex) < m_SkeletalIndexRanges.size() &&
           m_SkeletalIndexRanges[meshIndex].count != 0 && !HasExternalVertices(meshIndex);
}

bool BMD::InitPreparedMeshBuffer()
{
    if (m_VAO_Static && m_VBO_Dynamic)
        return true;
    if (!LoadBMDGLFunctions())
        return false;

    if (!m_VAO_Static)
        fn_glGenVertexArrays(1, &m_VAO_Static);
    if (!m_VBO_Dynamic)
        fn_glGenBuffers(1, &m_VBO_Dynamic);
    if (!m_VAO_Static || !m_VBO_Dynamic)
        return false;

    BindVAO(m_VAO_Static);
    fn_glBindBuffer(GL_ARRAY_BUFFER, m_VBO_Dynamic);
    SetMeshVertexAttributes<PreparedVertex>();
    fn_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(PreparedVertex),
                             reinterpret_cast<const void*>(offsetof(PreparedVertex, color)));
    fn_glEnableVertexAttribArray(2);
    fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void BMD::DrawPreparedMesh(int meshIndex, int renderFlags, const float* tint, float alpha, bool lightEnabled) const
{
    {
        FRAME_PROFILE(Skinning);
        EnsureCpuVertices(meshIndex);
        EnsureCpuNormals(meshIndex);
    }

    // CPU fallback runs on the render thread. Stream mesh-by-mesh in fixed batches
    // instead of permanently allocating a fully expanded staging copy per model.
    static std::array<PreparedVertex, MAX_VERTICES * 3> staging;
    std::size_t used = 0;
    auto draw = [&] {
        if (used == 0)
            return;
        BindVAO(m_VAO_Static);
        fn_glBindBuffer(GL_ARRAY_BUFFER, m_VBO_Dynamic);
        fn_glBufferData(GL_ARRAY_BUFFER, used * sizeof(PreparedVertex), staging.data(), GL_STREAM_DRAW);
        fn_glBindBuffer(GL_ARRAY_BUFFER, 0);
        FrameProfiler::CountGLCall(FrameProfiler::Counter::BufferUpdates);
        RHI::Draw(RHI::Topology::TriangleList, static_cast<std::uint32_t>(used), 0);
        used = 0;
    };
    Render::Skeletal::SkeletalMesh::VisitTriangles(Meshs[meshIndex], MAX_VERTICES,
        [&](const Triangle_t& face, const int* corners, int count) {
            if (used + count > staging.size())
                draw();
            for (int i = 0; i < count; ++i)
                staging[used++] = PrepareMeshCorner(*this, meshIndex, face, corners[i], renderFlags, tint, alpha, lightEnabled);
        });
    draw();
}

void BMD::ReleaseDynamicVBOs()
{
    if (m_VBO_Dynamic && fn_glDeleteBuffers)
        fn_glDeleteBuffers(1, &m_VBO_Dynamic);
    if (m_VAO_Static && fn_glDeleteVertexArrays)
    {
        fn_glDeleteVertexArrays(1, &m_VAO_Static);
        InvalidateVAOCache();
    }
    m_VBO_Dynamic = 0;
    m_VAO_Static = 0;
}

void BMD::ReleaseStaticVBOs()
{
    ReleaseDynamicVBOs();
    if (m_EBO && fn_glDeleteBuffers)
        fn_glDeleteBuffers(1, &m_EBO);
    if (m_VBO_StaticGeom && fn_glDeleteBuffers)
        fn_glDeleteBuffers(1, &m_VBO_StaticGeom);
    if (m_VAO_StaticGPU && fn_glDeleteVertexArrays)
    {
        fn_glDeleteVertexArrays(1, &m_VAO_StaticGPU);
        InvalidateVAOCache();
    }
    m_EBO = 0;
    m_VBO_StaticGeom = 0;
    m_VAO_StaticGPU = 0;
    m_StaticUploadAttempted = false;
    m_SkeletalIndexRanges.clear();
}

void BMD::Release()
{
    if (g_pActiveBoneTransform && g_pActiveBoneTransform == m_PaletteCopy.get())
        SetActiveBoneTransform(nullptr);
    m_pCurrentBoneTransform = nullptr;
    m_SkinStamp = 0;
    m_ExternalMask = 0;
    m_PaletteCopy.reset();
    m_ClothCopy.reset();

    ReleaseDynamicVBOs();
    ReleaseStaticVBOs();

    if (Bones)
    {
        for (int i = 0; i < NumBones; ++i)
        {
            Bone_t* b = &Bones[i];

            if (!b->Dummy && b->BoneMatrixes)
            {
                for (int j = 0; j < NumActions; ++j)
                {
                    BoneMatrix_t* bm = &b->BoneMatrixes[j];
                    if (bm)
                    {
                        if (bm->Position)
                        {
                            delete[] bm->Position;
                            bm->Position = nullptr;
                        }
                        if (bm->Rotation)
                        {
                            delete[] bm->Rotation;
                            bm->Rotation = nullptr;
                        }
                        if (bm->Quaternion)
                        {
                            delete[] bm->Quaternion;
                            bm->Quaternion = nullptr;
                        }
                    }
                }
                if (b->BoneMatrixes)
                {
                    delete[] b->BoneMatrixes;
                    b->BoneMatrixes = nullptr;
                }
            }
        }
    }

    if (Actions)
    {
        for (int i = 0; i < NumActions; ++i)
        {
            Action_t* a = &Actions[i];
            if (a && a->LockPositions && a->Positions)
            {
                delete[] a->Positions;
                a->Positions = nullptr;
            }
        }
    }

    if (Meshs)
    {
        for (int i = 0; i < NumMeshs; ++i)
        {
            Mesh_t* m = &Meshs[i];

            if (m->Vertices)
            {
                delete[] m->Vertices;
                m->Vertices = nullptr;
            }
            if (m->Normals)
            {
                delete[] m->Normals;
                m->Normals = nullptr;
            }
            if (m->TexCoords)
            {
                delete[] m->TexCoords;
                m->TexCoords = nullptr;
            }
            if (m->Triangles)
            {
                delete[] m->Triangles;
                m->Triangles = nullptr;
            }

            if (m->m_csTScript)
            {
                delete m->m_csTScript;
                m->m_csTScript = nullptr;
            }

            if (IndexTexture && m->Texture >= 0 && m->Texture < NumMeshs)
            {
                auto textureIndex = IndexTexture[m->Texture];
                if (textureIndex >= BITMAP_SKIN_BEGIN && textureIndex <= BITMAP_SKIN_END)
                    continue;

                DeleteBitmap(textureIndex);
            }
        }
    }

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

class BMDReader
{
public:
    BMDReader(unsigned char* data, size_t size) : data(data), size(size), ptr(0) {}

    void Skip(size_t bytes) { ptr += bytes; }

    template <typename T> T Read()
    {
        T value{};
        // #MG-02: bounds-safe read; a truncated BMD must not memcpy past the buffer.
        if (ptr + sizeof(T) <= size)
            memcpy(&value, data + ptr, sizeof(T));
        ptr += sizeof(T);
        return value;
    }

    void ReadBytes(void* dst, size_t count)
    {
        // #MG-02: bounds-safe read; clamp to available bytes, zero-fill the rest.
        size_t avail = (ptr < size) ? (size - ptr) : 0;
        size_t copy  = (count < avail) ? count : avail;
        if (copy > 0)
            memcpy(dst, data + ptr, copy);
        if (copy < count)
            memset((unsigned char*)dst + copy, 0, count - copy);
        ptr += count;
    }

    size_t         Tell() const { return ptr; }
    unsigned char* GetPointer() const { return data + ptr; }

private:
    unsigned char* data;
    size_t         size;
    size_t         ptr;
};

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
    const auto fileSize = fileData.size();
    if (fileSize < 4)
        return false;

    // *** Check the "BMD" header ***
    if (!(fileData[0] == 'B' && fileData[1] == 'M' && fileData[2] == 'D'))
    {
        wprintf(L"[Open2] ERROR: Invalid file header (expected 'BMD') in file %.64ls\n", modelPath.c_str());
        m_bCompletedAlloc = false;
        return false;
    }

    // The serialized structs are shared with the offline remaster. Refuse to
    // compile an ABI whose padding or scalar widths would change the format.
    static_assert(sizeof(short) == 2 && sizeof(float) == 4 && sizeof(bool) == 1);
    static_assert(sizeof(Vertex_t) == 16 && sizeof(Normal_t) == 20 && sizeof(TexCoord_t) == 8);
    static_assert(sizeof(Triangle_t2) == 64);

    size_t ptr = 3;
    Version    = static_cast<char>(fileData[ptr++]);

    std::unique_ptr<unsigned char[]> decryptedData;
    size_t                           dataLen = 0;
    if (Version == 0xC)
    {
        if (fileSize < ptr + sizeof(std::int32_t))
        {
            m_bCompletedAlloc = false;
            return false;
        }
        // The on-disk size field is 32-bit; `long` is 8 bytes on LP64 (Linux
        // x64), which would read past the field and produce a garbage size.
        std::int32_t encSize = 0;
        memcpy(&encSize, fileData.data() + ptr, sizeof(std::int32_t));
        ptr += sizeof(std::int32_t);
        if (encSize <= 0 || static_cast<size_t>(encSize) > (fileSize - ptr))
        {
            m_bCompletedAlloc = false;
            return false;
        }
        const unsigned char* encData = fileData.data() + ptr;

        long decSize = MapFileDecrypt(nullptr, encData, encSize);
        if (decSize <= 0 || decSize > 256L * 1024L * 1024L)
        {
            m_bCompletedAlloc = false;
            return false;
        }

        decryptedData.reset(new (std::nothrow) unsigned char[static_cast<size_t>(decSize)]);
        if (!decryptedData)
        {
            m_bCompletedAlloc = false;
            return false;
        }

        MapFileDecrypt(decryptedData.get(), encData, encSize);
        ptr     = 0;
        dataLen = static_cast<size_t>(decSize);
    }
    else if (Version == 0xE)
    {
        wprintf(L"[Open2] Version: %d\n, not yet supported. File: %.64ls\n", Version, modelPath.c_str());
        // FIXME FOR NEW MAPS
        // DECRYPT KEY: webzen#@!01webzen#@!01webzen#@!0
        m_bCompletedAlloc = false;
        return false;
    }
    else if (Version == 0xA)
    {
        ptr     = 4;
        dataLen = fileSize;
    }
    else
    {
        wprintf(L"[Open2] Unknown BMD version: %d\n in %.64ls\n", Version, modelPath.c_str());
        m_bCompletedAlloc = false;
        return false;
    }

    const unsigned char* data     = decryptedData ? decryptedData.get() : fileData.data();
    auto           hasBytes = [&](size_t need) -> bool { return ptr <= dataLen && need <= (dataLen - ptr); };

    if (!hasBytes(32 + 3 * sizeof(short)))
    {
        m_bCompletedAlloc = false;
        return false;
    }

    memset(Name, 0, sizeof(Name));
    memcpy(Name, data + ptr, 32);
    Name[32] = '\0';
    ptr += 32;

    const char* ext = strrchr(Name, '.');
    if (!ext || (_stricmp(ext, ".smd") != 0))
    {
        // wprintf(L"[Open2] WARNING: Invalid file extension: %.64hs in %.64s\n", Name, modelPath.c_str());
    }

    memcpy(&NumMeshs, data + ptr, sizeof(short));
    ptr += sizeof(short);
    memcpy(&NumBones, data + ptr, sizeof(short));
    ptr += sizeof(short);
    memcpy(&NumActions, data + ptr, sizeof(short));
    ptr += sizeof(short);

    if (NumMeshs < 0 || NumMeshs > MAX_MESH || NumBones < 0 || NumBones > MAX_BONES || NumActions < 0 ||
        NumActions > 4096)
    {
        assert(NumBones <= MAX_BONES && "Bones 200");
        NumMeshs = NumBones = NumActions = 0;
        m_bCompletedAlloc                = false;
        return false;
    }

    const int meshCount   = NumMeshs > 0 ? NumMeshs : 1;
    const int boneCount   = NumBones > 0 ? NumBones : 1;
    const int actionCount = NumActions > 0 ? NumActions : 1;

    Meshs        = new (std::nothrow) Mesh_t[meshCount]();
    Bones        = new (std::nothrow) Bone_t[boneCount]();
    Actions      = new (std::nothrow) Action_t[actionCount]();
    Textures     = new (std::nothrow) Texture_t[meshCount]();
    IndexTexture = new (std::nothrow) GLuint[meshCount]();

    if (!Meshs || !Bones || !Actions || !Textures || !IndexTexture)
    {
        Release();
        m_bCompletedAlloc = false;
        return false;
    }

    for (int i = 0; i < NumMeshs; ++i)
    {
        if (!hasBytes(5 * sizeof(short)))
        {
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        Mesh_t& m = Meshs[i];
        memcpy(&m.NumVertices, data + ptr, sizeof(short));
        ptr += sizeof(short);
        memcpy(&m.NumNormals, data + ptr, sizeof(short));
        ptr += sizeof(short);
        memcpy(&m.NumTexCoords, data + ptr, sizeof(short));
        ptr += sizeof(short);
        memcpy(&m.NumTriangles, data + ptr, sizeof(short));
        ptr += sizeof(short);
        memcpy(&m.Texture, data + ptr, sizeof(short));
        ptr += sizeof(short);
        m.NoneBlendMesh = false;

        // The signed 16-bit texture-coordinate and triangle counts already cap
        // both at 32,767. The render fallback streams bounded batches of faces.
        if (m.NumVertices < 0 || m.NumVertices > MAX_VERTICES || m.NumNormals < 0 || m.NumNormals > MAX_VERTICES ||
            m.NumTexCoords < 0 || m.NumTriangles < 0)
        {
            m.NumVertices = m.NumNormals = m.NumTexCoords = m.NumTriangles = 0;
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        const size_t vertBytes = static_cast<size_t>(m.NumVertices) * sizeof(Vertex_t);
        const size_t normBytes = static_cast<size_t>(m.NumNormals) * sizeof(Normal_t);
        const size_t texcBytes = static_cast<size_t>(m.NumTexCoords) * sizeof(TexCoord_t);
        const size_t triBytes  = static_cast<size_t>(m.NumTriangles) * sizeof(Triangle_t2);
        if (!hasBytes(vertBytes + normBytes + texcBytes + triBytes + 32))
        {
            m.NumVertices = m.NumNormals = m.NumTexCoords = m.NumTriangles = 0;
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        m.Vertices  = (m.NumVertices > 0) ? new (std::nothrow) Vertex_t[m.NumVertices]() : nullptr;
        m.Normals   = (m.NumNormals > 0) ? new (std::nothrow) Normal_t[m.NumNormals]() : nullptr;
        m.TexCoords = (m.NumTexCoords > 0) ? new (std::nothrow) TexCoord_t[m.NumTexCoords]() : nullptr;
        m.Triangles = (m.NumTriangles > 0) ? new (std::nothrow) Triangle_t[m.NumTriangles]() : nullptr;
        if ((m.NumVertices > 0 && !m.Vertices) || (m.NumNormals > 0 && !m.Normals) ||
            (m.NumTexCoords > 0 && !m.TexCoords) || (m.NumTriangles > 0 && !m.Triangles))
        {
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        if (vertBytes > 0)
        {
            memcpy(m.Vertices, data + ptr, vertBytes);
            ptr += vertBytes;
        }
        if (normBytes > 0)
        {
            memcpy(m.Normals, data + ptr, normBytes);
            ptr += normBytes;
        }
        if (texcBytes > 0)
        {
            memcpy(m.TexCoords, data + ptr, texcBytes);
            ptr += texcBytes;
        }

        for (int j = 0; j < m.NumTriangles; ++j)
        {
            memcpy(&m.Triangles[j], data + ptr, sizeof(Triangle_t));
            ptr += sizeof(Triangle_t2);
        }

        memcpy(Textures[i].FileName, data + ptr, 32);
        Textures[i].FileName[31] = '\0';
        ptr += 32;

        TextureScriptParsing script;
        if (script.parsingTScriptA(Textures[i].FileName))
        {
            m.m_csTScript = new (std::nothrow) TextureScript;
            if (m.m_csTScript)
                m.m_csTScript->setScript(script);
        }
        else
        {
            m.m_csTScript = nullptr;
        }
    }

    for (int i = 0; i < NumActions; ++i)
    {
        if (!hasBytes(sizeof(short) + sizeof(bool)))
        {
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        Action_t& a = Actions[i];
        a.Loop      = false;
        memcpy(&a.NumAnimationKeys, data + ptr, sizeof(short));
        ptr += sizeof(short);
        unsigned char rawLock = data[ptr];
        a.LockPositions       = (rawLock != 0);
        ptr += sizeof(bool);

        if (a.NumAnimationKeys < 0 || a.NumAnimationKeys > 16384)
        {
            a.NumAnimationKeys = 0;
            a.Positions        = nullptr;
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        if (a.LockPositions && a.NumAnimationKeys > 0)
        {
            const size_t posBytes = sizeof(vec3_t) * static_cast<size_t>(a.NumAnimationKeys);
            if (!hasBytes(posBytes))
            {
                a.Positions = nullptr;
                Release();
                m_bCompletedAlloc = false;
                return false;
            }
            a.Positions = new (std::nothrow) vec3_t[a.NumAnimationKeys];
            if (!a.Positions)
            {
                Release();
                m_bCompletedAlloc = false;
                return false;
            }
            memcpy(a.Positions, data + ptr, posBytes);
            ptr += posBytes;
        }
        else
        {
            a.Positions = nullptr;
        }
    }

    for (int i = 0; i < NumBones; ++i)
    {
        if (!hasBytes(sizeof(char)))
        {
            Release();
            m_bCompletedAlloc = false;
            return false;
        }

        Bone_t& b = Bones[i];
        b.Dummy   = static_cast<char>(data[ptr]);
        ptr += sizeof(char);

        if (!b.Dummy)
        {
            if (!hasBytes(32 + sizeof(short)))
            {
                Release();
                m_bCompletedAlloc = false;
                return false;
            }

            memcpy(b.Name, data + ptr, 32);
            b.Name[31] = '\0';
            ptr += 32;
            memcpy(&b.Parent, data + ptr, sizeof(short));
            ptr += sizeof(short);
            if (b.Parent < -1 || b.Parent >= i)
            {
                b.Parent = -1;
            }

            b.BoneMatrixes = (NumActions > 0) ? new (std::nothrow) BoneMatrix_t[NumActions]() : nullptr;
            if (NumActions > 0 && !b.BoneMatrixes)
            {
                Release();
                m_bCompletedAlloc = false;
                return false;
            }

            for (int j = 0; j < NumActions; ++j)
            {
                BoneMatrix_t& bm      = b.BoneMatrixes[j];
                int           numKeys = Actions[j].NumAnimationKeys;

                if (numKeys > 0)
                {
                    const size_t keyVecBytes = sizeof(vec3_t) * static_cast<size_t>(numKeys);
                    if (!hasBytes(keyVecBytes * 2))
                    {
                        Release();
                        m_bCompletedAlloc = false;
                        return false;
                    }

                    bm.Position   = new (std::nothrow) vec3_t[numKeys];
                    bm.Rotation   = new (std::nothrow) vec3_t[numKeys];
                    bm.Quaternion = new (std::nothrow) vec4_t[numKeys];
                    if (!bm.Position || !bm.Rotation || !bm.Quaternion)
                    {
                        Release();
                        m_bCompletedAlloc = false;
                        return false;
                    }

                    memcpy(bm.Position, data + ptr, keyVecBytes);
                    ptr += keyVecBytes;
                    memcpy(bm.Rotation, data + ptr, keyVecBytes);
                    ptr += keyVecBytes;

                    for (int k = 0; k < numKeys; ++k)
                        AngleQuaternion(bm.Rotation[k], bm.Quaternion[k]);
                }
                else
                {
                    bm.Position   = nullptr;
                    bm.Rotation   = nullptr;
                    bm.Quaternion = nullptr;
                }
            }
        }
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

    int i;
    for (i = 0; i < NumMeshs && Meshs != nullptr; i++)
    {
        Mesh_t* m = &Meshs[i];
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
            Triangle_t2 triDisk{};
            memcpy(&triDisk, &m->Triangles[j], std::min(sizeof(Triangle_t), sizeof(Triangle_t2)));
            appendBytes(&triDisk, sizeof(Triangle_t2));
        }
        appendBytes(Textures ? Textures[i].FileName : nullptr, 32);
    }
    for (i = 0; i < NumActions && Actions != nullptr; i++)
    {
        Action_t* a = &Actions[i];
        appendBytes(&a->NumAnimationKeys, 2);
        appendBytes(&a->LockPositions, 1);
        if (a->LockPositions && a->NumAnimationKeys > 0)
        {
            appendBytes(a->Positions, static_cast<size_t>(a->NumAnimationKeys) * sizeof(vec3_t));
        }
    }
    for (i = 0; i < NumBones && Bones != nullptr; i++)
    {
        Bone_t* b = &Bones[i];
        appendBytes(&b->Dummy, 1);
        if (!b->Dummy)
        {
            appendBytes(b->Name, 32);
            appendBytes(&b->Parent, 2);
            for (int j = 0; j < NumActions && Actions != nullptr; j++)
            {
                BoneMatrix_t* bm      = b->BoneMatrixes ? &b->BoneMatrixes[j] : nullptr;
                const int     numKeys = Actions[j].NumAnimationKeys;
                if (numKeys > 0)
                {
                    appendBytes(bm ? bm->Position : nullptr, static_cast<size_t>(numKeys) * sizeof(vec3_t));
                    appendBytes(bm ? bm->Rotation : nullptr, static_cast<size_t>(numKeys) * sizeof(vec3_t));
                }
            }
        }
    }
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

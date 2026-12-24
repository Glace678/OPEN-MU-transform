// 职责：验证共享骨骼源姿态标识与生产者侧版本递增下的 BoneUBO 缓存命中、原地变更失效与延迟回退契约。
// 入口：main()，由 CTest 目标 bmd_shared_pose_upload_contract 在离屏 Mesa GL 环境中运行。
// 协作者：ZzzBMD、BMDMeshBuffers、ScopedLinkedPose、BoneUBO、RHI_GL 与 FrameProfiler。
// 不变量：同姿态多部件仅上传一次 9.6 KB UBO；失效或离作用域后回退到 m_PaletteCopy 且不读悬空内存。
#include "stdafx.h"
#include "Core/Utilities/FrameProfiler.h"
#include "Render/Core/BoneUBO.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/BMDPoseMath.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/RHI/RHI.h"

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>

extern bool g_CoreProfile;
extern bool g_HDRemaster;

namespace
{
namespace Pose = Render::Skeletal::Pose;

struct UploadSnapshot
{
    uint32_t bufferUpdates{};
    uint32_t uboSkips{};
};

bool Near(float a, float b) { return std::abs(a - b) < 1e-4f; }

UploadSnapshot ReadUploadCounters()
{
    return {FrameProfiler::CounterValue(FrameProfiler::Counter::BufferUpdates),
            FrameProfiler::CounterValue(FrameProfiler::Counter::UboSkips)};
}

UploadSnapshot DeltaSince(const UploadSnapshot& before)
{
    const auto now = ReadUploadCounters();
    return {now.bufferUpdates - before.bufferUpdates, now.uboSkips - before.uboSkips};
}

float ReadGpuBoneTranslationX(int boneIndex)
{
    auto* getIntegeri = reinterpret_cast<PFNGLGETINTEGERI_VPROC>(SDL_GL_GetProcAddress("glGetIntegeri_v"));
    auto* getInteger64i = reinterpret_cast<PFNGLGETINTEGER64I_VPROC>(SDL_GL_GetProcAddress("glGetInteger64i_v"));
    auto* bindBuffer = reinterpret_cast<PFNGLBINDBUFFERPROC>(SDL_GL_GetProcAddress("glBindBuffer"));
    auto* getBufferSubData =
        reinterpret_cast<PFNGLGETBUFFERSUBDATAPROC>(SDL_GL_GetProcAddress("glGetBufferSubData"));
    if (!getIntegeri || !getInteger64i || !bindBuffer || !getBufferSubData)
        return -99999.f;
    GLint boundBuffer = 0;
    GLint64 boundOffset = 0;
    getIntegeri(GL_UNIFORM_BUFFER_BINDING, 2, &boundBuffer);
    getInteger64i(GL_UNIFORM_BUFFER_START, 2, &boundOffset);
    if (boundBuffer <= 0 || boneIndex < 0 || boneIndex >= GPU_MAX_BONES)
        return -99999.f;
    float boneRows[12]{};
    const GLintptr offset = static_cast<GLintptr>(boundOffset) +
                            static_cast<GLintptr>(boneIndex) * static_cast<GLintptr>(sizeof(boneRows));
    bindBuffer(GL_UNIFORM_BUFFER, static_cast<GLuint>(boundBuffer));
    getBufferSubData(GL_UNIFORM_BUFFER, offset, sizeof(boneRows), boneRows);
    bindBuffer(GL_UNIFORM_BUFFER, 0);
    return boneRows[3];
}

class OffscreenGlContext final
{
public:
    OffscreenGlContext()
    {
        InitRenderConfig();
        g_HDRemaster = false;
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 0);
        m_window = SDL_CreateWindow("BMD shared pose contract", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        m_context = m_window ? SDL_GL_CreateContext(m_window) : nullptr;
        if (!m_context || !SDL_GL_MakeCurrent(m_window, m_context))
            throw std::runtime_error(SDL_GetError());
        g_CoreProfile = true;
        if (!RHI::Init(nullptr, 64, 64))
            throw std::runtime_error("RHI::Init failed");
        BoneUBO::Instance().Create();
        FrameProfiler::g_CountersEnabled = true;
    }

    ~OffscreenGlContext()
    {
        BoneUBO::Instance().Destroy();
        RHI::Shutdown();
        if (m_context)
            SDL_GL_DestroyContext(m_context);
        if (m_window)
            SDL_DestroyWindow(m_window);
        SDL_Quit();
    }

    OffscreenGlContext(const OffscreenGlContext&) = delete;
    OffscreenGlContext& operator=(const OffscreenGlContext&) = delete;

private:
    SDL_Window* m_window{};
    SDL_GLContext m_context{};
};

void SetupPieceModel(BMD& model, int boneCount, int meshBoneNode)
{
    model.NumActions = 1;
    model.Actions = new Action_t[1]{};
    model.Actions[0].NumAnimationKeys = 2;
    model.NumBones = static_cast<short>(boneCount);
    model.Bones = new Bone_t[boneCount]{};
    for (int i = 0; i < boneCount; ++i)
    {
        auto& bone = model.Bones[i];
        bone.Parent = static_cast<short>(i - 1);
        bone.BoneMatrixes = new BoneMatrix_t[1]{};
        auto& clip = bone.BoneMatrixes[0];
        clip.Position = new vec3_t[2]{};
        clip.Quaternion = new vec4_t[2]{};
        clip.Position[0][0] = static_cast<float>(2 * i + 1);
        clip.Position[1][0] = static_cast<float>(2 * i + 10);
        clip.Quaternion[0][3] = 1.f;
        clip.Quaternion[1][3] = 1.f;
    }
    model.NumMeshs = 1;
    model.Meshs = new Mesh_t[1]{};
    model.Meshs[0].NumVertices = 1;
    model.Meshs[0].Vertices = new Vertex_t[1]{{static_cast<short>(meshBoneNode), {1.f, 0.f, 0.f}}};
    model.Meshs[0].NumNormals = 1;
    model.Meshs[0].Normals = new Normal_t[1]{{static_cast<short>(meshBoneNode), {0.f, 1.f, 0.f}, 0}};
    model.PrepareSkinStorage();
}

bool VerifyMultiPartCacheHits(std::array<BMD, 6>& pieces, Pose::Matrix (&sharedPalette)[MAX_BONES])
{
    vec3_t zero{};
    OBB_t bounds{};
    pieces[0].Animation(sharedPalette, 0.f, 0.f, 0, zero, zero, false, false);
    ResetActiveBoneTransform(sharedPalette);
    const unsigned expectedVersion = g_BoneTransformVersion;

    const auto beforeFirst = ReadUploadCounters();
    pieces[0].TransformCheap(sharedPalette, zero, zero, &bounds, false);
    pieces[0].UploadSkinPalette();
    const auto firstDelta = DeltaSince(beforeFirst);
    if (firstDelta.bufferUpdates == 0 || g_BoneTransformVersion != expectedVersion)
        return false;
    if (!Near(ReadGpuBoneTranslationX(1), sharedPalette[1][0][3]))
        return false;

    const auto beforeRest = ReadUploadCounters();
    for (std::size_t i = 1; i < pieces.size(); ++i)
    {
        pieces[i].TransformCheap(sharedPalette, zero, zero, &bounds, false);
        pieces[i].UploadSkinPalette();
    }
    const auto restDelta = DeltaSince(beforeRest);
    return restDelta.bufferUpdates == 0 && restDelta.uboSkips == 0 &&
           g_BoneTransformVersion == expectedVersion;
}

bool VerifyInPlaceAnimationInvalidation(std::array<BMD, 6>& pieces, Pose::Matrix (&sharedPalette)[MAX_BONES])
{
    vec3_t zero{};
    OBB_t bounds{};
    const unsigned versionBefore = g_BoneTransformVersion;
    pieces[0].Animation(sharedPalette, 1.f, 1.f, 0, zero, zero, false, false);
    if (g_BoneTransformVersion == versionBefore)
        return false;

    const auto beforeUpload = ReadUploadCounters();
    pieces[0].TransformCheap(sharedPalette, zero, zero, &bounds, false);
    pieces[0].UploadSkinPalette();
    const auto firstDelta = DeltaSince(beforeUpload);
    if (firstDelta.bufferUpdates == 0 || !Near(ReadGpuBoneTranslationX(1), sharedPalette[1][0][3]))
        return false;

    const auto beforeSecond = ReadUploadCounters();
    pieces[1].TransformCheap(sharedPalette, zero, zero, &bounds, false);
    pieces[1].UploadSkinPalette();
    const auto secondDelta = DeltaSince(beforeSecond);
    return secondDelta.bufferUpdates == 0 && secondDelta.uboSkips == 0;
}

bool VerifyDelayedFallbackUploads(std::array<BMD, 6>& pieces, Pose::Matrix (&sharedPalette)[MAX_BONES])
{
    vec3_t zero{};
    OBB_t bounds{};
    const float snapshottedX = sharedPalette[1][0][3];

    // Simulate DrawPalette exit and overwrite the old source palette with poison values.
    ResetActiveBoneTransform(nullptr);
    sharedPalette[1][0][3] = 9999.f;

    Pose::Matrix otherPalette[MAX_BONES];
    pieces[2].Animation(otherPalette, 0.f, 0.f, 0, zero, zero, false, false);
    pieces[2].TransformCheap(otherPalette, zero, zero, &bounds, false);
    pieces[2].UploadSkinPalette();
    if (!Near(ReadGpuBoneTranslationX(1), otherPalette[1][0][3]))
        return false;

    const auto beforeFallback = ReadUploadCounters();
    pieces[0].UploadSkinPalette();
    const auto fallbackDelta = DeltaSince(beforeFallback);
    return fallbackDelta.bufferUpdates > 0 && Near(ReadGpuBoneTranslationX(1), snapshottedX);
}

bool VerifyScopedLinkedPoseRestore(BMD& model)
{
    vec3_t zero{};
    OBB_t bounds{};
    model.Animation(BoneTransform, 0.f, 0.f, 0, zero, zero, false, false);
    ResetActiveBoneTransform(BoneTransform);
    model.TransformCheap(BoneTransform, zero, zero, &bounds, false);
    model.UploadSkinPalette();
    const float outerX = BoneTransform[1][0][3];
    const auto outerSource = model.m_SourcePose;

    unsigned innerVersion = 0;
    {
        Render::Skeletal::ScopedLinkedPose guard(model);
        if (!guard)
            return false;
        model.Animation(BoneTransform, 1.f, 1.f, 0, zero, zero, false, false);
        model.TransformCheap(BoneTransform, zero, zero, &bounds, false);
        model.UploadSkinPalette();
        innerVersion = g_BoneTransformVersion;
        if (Near(ReadGpuBoneTranslationX(1), outerX))
            return false;
    }

    if (g_pActiveBoneTransform != BoneTransform || g_BoneTransformVersion == innerVersion)
        return false;
    if (model.m_SourcePose.sourcePalette != outerSource.sourcePalette ||
        model.m_SourcePose.version != outerSource.version)
        return false;

    const auto beforeRestoreUpload = ReadUploadCounters();
    model.UploadSkinPalette();
    const auto restoreDelta = DeltaSince(beforeRestoreUpload);
    return restoreDelta.bufferUpdates > 0 && Near(ReadGpuBoneTranslationX(1), outerX);
}

bool VerifyWorkerThreadIsolation(BMD& model)
{
    const auto* renderActive = g_pActiveBoneTransform;
    const unsigned renderVersion = g_BoneTransformVersion;
    bool workerIsolated = false;

    std::thread worker([&] {
        vec3_t zero{};
        Pose::Matrix workerPalette[MAX_BONES];
        const bool startedClean = (g_pActiveBoneTransform == nullptr && g_BoneTransformVersion == 0);
        model.Animation(workerPalette, 0.5f, 0.5f, 0, zero, zero, false, false);
        workerIsolated = startedClean && g_pActiveBoneTransform == nullptr && g_BoneTransformVersion == 0;
    });
    worker.join();
    return workerIsolated && g_pActiveBoneTransform == renderActive &&
           g_BoneTransformVersion == renderVersion;
}
}  // namespace

int main()
{
    try
    {
        OffscreenGlContext glContext;
        std::array<BMD, 6> pieces{};
        for (std::size_t i = 0; i < pieces.size(); ++i)
            SetupPieceModel(pieces[i], 14, static_cast<int>(2 * i + 1));

        Pose::Matrix sharedPalette[MAX_BONES];
        if (!VerifyMultiPartCacheHits(pieces, sharedPalette))
        {
            std::fputs("Shared pose multi-part cache hit contract failed\n", stderr);
            return 1;
        }
        if (!VerifyInPlaceAnimationInvalidation(pieces, sharedPalette))
        {
            std::fputs("In-place Animation invalidation contract failed\n", stderr);
            return 2;
        }
        if (!VerifyDelayedFallbackUploads(pieces, sharedPalette))
        {
            std::fputs("Delayed fallback m_PaletteCopy upload contract failed\n", stderr);
            return 3;
        }
        if (!VerifyScopedLinkedPoseRestore(pieces[0]))
        {
            std::fputs("ScopedLinkedPose source-pose restore contract failed\n", stderr);
            return 4;
        }
        if (!VerifyWorkerThreadIsolation(pieces[0]))
        {
            std::fputs("Worker thread-local active palette isolation contract failed\n", stderr);
            return 5;
        }
        std::puts("BMD shared pose upload contract passed");
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::fprintf(stderr, "BMDSharedPoseUploadContract exception: %s\n", ex.what());
        return 10;
    }
}

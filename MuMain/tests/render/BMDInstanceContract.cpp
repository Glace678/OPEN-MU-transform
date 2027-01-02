#include "stdafx.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Models/BMDPoseDispatch.h"
#include "Render/Models/BMDPoseMath.h"
#include "Render/Models/BMDPreparedPose.h"
#include "Render/Models/ScopedLinkedPose.h"
#include "Render/Models/ZzzBMD.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace
{
std::atomic<std::size_t> allocations{0};
std::atomic<bool> countAllocations{false};
}

void* operator new(std::size_t size)
{
    if (void* memory = std::malloc(size == 0 ? 1 : size))
    {
        if (countAllocations.load(std::memory_order_relaxed))
            allocations.fetch_add(1, std::memory_order_relaxed);
        return memory;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

namespace
{
namespace Pose = Render::Skeletal::Pose;

bool Near(float a, float b) { return std::abs(a - b) < 1e-4f; }

void Setup(BMD& model, int boneCount = 4)
{
    model.NumActions = 2;
    model.Actions = new Action_t[2]{};
    model.Actions[0].NumAnimationKeys = 2;
    model.Actions[1].NumAnimationKeys = 2;
    model.Actions[1].LockPositions = true;
    model.NumBones = static_cast<short>(boneCount);
    model.Bones = new Bone_t[boneCount]{};
    model.Bones[0].Parent = -1;
    model.Bones[1].Parent = 0;
    model.Bones[2].Dummy = true;
    model.Bones[3].Parent = 700;  // corrupt/unsupported parent must become a root, not an OOB read.
    for (int i = 0; i < boneCount; ++i)
    {
        auto& bone = model.Bones[i];
        if (bone.Dummy)
            continue;
        if (i >= 4)
            bone.Parent = static_cast<short>(i - 1);
        bone.BoneMatrixes = new BoneMatrix_t[2]{};
        for (int action = 0; action < 2; ++action)
        {
            auto& clip = bone.BoneMatrixes[action];
            clip.Position = new vec3_t[2]{};
            clip.Quaternion = new vec4_t[2]{};
            for (int frame = 0; frame < 2; ++frame)
            {
                clip.Position[frame][0] = static_cast<float>(10 * action + 6 * frame + 2 * i);
                clip.Position[frame][2] = static_cast<float>(i);
                const float halfAngleSin = (boneCount > 4 && i >= 4 && action == 1)
                                               ? (i % 7 == 0 ? 0.58f : 0.02f * static_cast<float>(i % 10))
                                               : 0.f;
                clip.Quaternion[frame][2] = halfAngleSin;
                clip.Quaternion[frame][3] = std::sqrt(1.f - halfAngleSin * halfAngleSin);
            }
        }
    }

    model.NumMeshs = 1;
    model.Meshs = new Mesh_t[1]{};
    model.Meshs[0].NumVertices = 1;
    model.Meshs[0].Vertices = new Vertex_t[1]{{1, {1.f, 0.f, 0.f}}};
    model.Meshs[0].NumNormals = 1;
    model.Meshs[0].Normals = new Normal_t[1]{{1, {0.f, -1.f, 0.f}, 0}};
    model.PrepareSkinStorage();
}

bool AnimationCases(BMD& model, OBJECT& owner)
{
    vec3_t zero{}, out[MAX_BONES]{};
    Pose::Matrix palette[MAX_BONES];
    model.BodyHeight = 8.f;
    model.Animation(palette, 0.25f, 1.f, 0, zero, zero, false, false, nullptr, 1);
    if (!Near(palette[0][0][3], 7.f) || !Near(palette[0][2][3], 2.f) ||
        !Near(palette[1][0][3], 16.f) || !Near(palette[3][0][3], 13.f) ||
        std::memcmp(palette[2], palette[0], sizeof(Pose::Matrix)) != 0 ||
        std::memcmp(palette[MAX_BONES - 1], Pose::Identity, sizeof(Pose::Matrix)) != 0)
        return false;

    model.NumActions = 0;
    model.Animation(palette, std::numeric_limits<float>::infinity(), -10.f, 400, zero, zero);
    model.NumActions = 2;
    if (std::memcmp(palette[0], Pose::Identity, sizeof(Pose::Matrix)) != 0)
        return false;
    model.Actions[1].NumAnimationKeys = 0;
    model.Animation(palette, 0.5f, 1.f, 0, zero, zero, false, false, nullptr, 1);
    model.Actions[1].NumAnimationKeys = 2;
    if (!Near(palette[0][0][3], 6.f))
        return false;

    float playing = 0.f;
    float previous = 0.f;
    unsigned short action = 0;
    model.PlayAnimation(&playing, &previous, &action, 0.f, zero, zero);
    if (playing != 0.f)
        return false;

    owner.BoneTransform = palette;
    owner.BoneTransform[1][0][3] = 3.f;
    owner.Scale = 2.f;
    owner.Position[0] = 31.f;
    owner.AnimationFrame = 0.f;
    owner.PriorAnimationFrame = 0.f;
    owner.CurrentAction = 0;
    owner.PriorAction = 0;
    const float previousTemplateScale = model.BodyScale;
    model.BodyScale = 19.f;  // Simulate a different entity's draw on the shared BMD template.
    vec3_t boneWorld{};
    model.TransformByObjectBone(boneWorld, &owner, 1);
    model.BodyScale = previousTemplateScale;
    if (!Near(boneWorld[0], 37.f))
        return false;
    vec3_t link{};
    model.AnimationTransformOnlySelf(out, &owner);
    if (!Near(out[1][0], 35.f))
        return false;
    model.AnimationTransformWithAttachHighModel(&owner, &model, 1, link, out);
    if (!Near(link[0], 6.f) || !Near(out[1][0], 39.f) || !Near(out[2][0], 37.f))
        return false;

    const float priorScale = model.BodyScale;
    model.AnimationTransformWithAttachHighModel_usingGlobalTM(&owner, &model, 1, link, out, false);
    return Near(BoneTransform[1][0][3], 39.f) && model.BodyScale == priorScale &&
           std::memcmp(BoneTransform[MAX_BONES - 1], Pose::Identity, sizeof(Pose::Matrix)) == 0;
}

bool DummyRootPlacementCase()
{
    BMD model;
    model.NumActions = 1;
    model.Actions = new Action_t[1]{};
    model.Actions[0].NumAnimationKeys = 1;
    model.NumBones = 2;
    model.Bones = new Bone_t[2]{};
    model.Bones[0].Parent = -1;
    model.Bones[0].Dummy = 1;
    model.Bones[1].Parent = 0;
    model.Bones[1].BoneMatrixes = new BoneMatrix_t[1]{};
    model.Bones[1].BoneMatrixes[0].Position = new vec3_t[1]{};
    model.Bones[1].BoneMatrixes[0].Position[0][0] = 10.f;
    model.Bones[1].BoneMatrixes[0].Quaternion = new vec4_t[1]{};
    model.Bones[1].BoneMatrixes[0].Quaternion[0][3] = 1.f;
    model.BodyScale = 1.f;
    model.BodyOrigin[0] = 100.f;
    model.BodyOrigin[1] = 200.f;
    model.BodyOrigin[2] = 300.f;

    vec3_t angles{0.f, 0.f, 90.f};
    vec3_t zero{};
    Pose::Matrix palette[MAX_BONES];
    model.Animation(palette, 0.f, 0.f, 0, angles, zero, false, true);
    return Near(palette[0][0][3], 100.f) && Near(palette[0][1][3], 200.f) && Near(palette[0][2][3], 300.f) &&
           Near(palette[1][0][3], 100.f) && Near(palette[1][1][3], 210.f) && Near(palette[1][2][3], 300.f) &&
           std::memcmp(palette[2], Pose::Identity, sizeof(Pose::Matrix)) == 0;
}

bool PreparedPoseCases(BMD& model)
{
    vec3_t zero{};
    Pose::Matrix output[MAX_BONES];
    const unsigned oldAction = model.CurrentAction;
    model.CurrentAction = 0;
    model.Animation(output, 0.f, 0.f, 0, zero, zero, false, false);
    Pose::PreparedPose entry{&model, output, model.Bones, model.Actions, 0, 0, 0.f, 0.f, model.BodyHeight,
                             model.BoneHead, model.NumBones, model.NumActions, {}, {}, {}};
    Pose::SetIdentity(entry.placement);
    const Pose::UsePreparedPose prepare(entry);
    constexpr float hitSentinel = 82.f;
    output[0][0][3] = hitSentinel;
    model.Animation(output, 0.f, 0.f, 0, zero, zero, false, false);
    if (output[0][0][3] != hitSentinel)
        return false;

    model.Animation(output, 1.f, 1.f, 0, zero, zero, false, false);
    if (entry.model || output[0][0][3] != 6.f)
        return false;
    model.CurrentAction = static_cast<unsigned short>(oldAction);
    return true;
}

bool ReadbackCases(BMD& a, BMD& b)
{
    vec3_t zero{};
    OBB_t bounds{};
    a.BodyScale = 2.f;
    a.BodyOrigin[0] = 10.f;
    a.LightEnable = true;
    a.CurrentAction = 0;
    a.Skin = 3;
    a.HideSkin = false;
    a.Animation(BoneTransform, 0.f, 0.f, 0, zero, zero, false, false);
    a.TransformCheap(BoneTransform, zero, zero, &bounds, true);
    a.EnsureCpuVertices(0);
    a.EnsureCpuNormals(0);
    const float firstVertex = VertexTransform[0][0][0];
    const float firstIntensity = IntensityTransform[0][0];
    if (!Near(firstVertex, 16.f))
        return false;

    // The shared backing pallet is overwritten by another template before A reads again.
    b.BodyOrigin[0] = 75.f;
    b.LightEnable = true;
    b.Meshs[0].Normals[0].Normal[0] = 1.f;
    b.Meshs[0].Normals[0].Normal[1] = 0.f;
    b.Animation(BoneTransform, 1.f, 1.f, 0, zero, zero, false, false);
    b.TransformCheap(BoneTransform, zero, zero, &bounds, true);
    b.EnsureCpuVertices(0);
    b.EnsureCpuNormals(0);
    if (Near(VertexTransform[0][0][0], firstVertex) || Near(IntensityTransform[0][0], firstIntensity))
        return false;

    a.BodyScale = 9.f;
    a.BodyOrigin[0] = 1000.f;
    a.LightEnable = false;
    a.EnsureCpuVertices(0);
    a.EnsureCpuNormals(0);
    if (!Near(VertexTransform[0][0][0], firstVertex) || !Near(IntensityTransform[0][0], firstIntensity))
        return false;

    constexpr float clothSentinel = 137.f;
    VertexTransform[0][0][0] = clothSentinel;
    a.MarkCpuVerticesExternallyWritten(0);
    b.EnsureCpuVertices(0);
    a.EnsureCpuVertices(0);
    if (!Near(VertexTransform[0][0][0], clothSentinel))
        return false;

    {
        Render::Skeletal::ScopedLinkedPose outer(a);
        if (!outer)
            return false;
        a.BodyScale = 3.f;
        a.BodyOrigin[0] = 22.f;
        a.LightEnable = true;
        a.Skin = 5;
        a.HideSkin = true;
        a.Animation(BoneTransform, 0.f, 0.f, 0, zero, zero, false, false);
        a.TransformCheap(BoneTransform, zero, zero, &bounds, true);
        const float outerTranslation = BoneTransform[1][0][3];
        {
            Render::Skeletal::ScopedLinkedPose nested(a);
            if (!nested)
                return false;
            a.BodyScale = 6.f;
            a.Skin = 7;
            a.HideSkin = false;
            a.Animation(BoneTransform, 1.f, 1.f, 0, zero, zero, false, false);
            a.TransformCheap(BoneTransform, zero, zero, &bounds, true);
            a.EnsureCpuVertices(0);
            if (!Near(VertexTransform[0][0][0], 112.f))
                return false;
            // A nested draw writes the same model's cloth backing, not just shared scratch.
            VertexTransform[0][0][0] = clothSentinel + 1.f;
            a.MarkCpuVerticesExternallyWritten(0);
        }

        if (!Near(BoneTransform[1][0][3], outerTranslation) || a.BodyScale != 3.f || a.Skin != 5 || !a.HideSkin ||
            g_pActiveBoneTransform != BoneTransform)
            return false;
        a.EnsureCpuVertices(0);
        if (!Near(VertexTransform[0][0][0], 31.f))
            return false;
    }
    a.EnsureCpuVertices(0);
    return a.Skin == 3 && !a.HideSkin && a.BodyScale == 9.f && !a.LightEnable &&
           Near(VertexTransform[0][0][0], clothSentinel);
}

struct WorkerState
{
    BMD* model;
    Pose::Matrix palette[160][MAX_BONES];
};

void Work(void* context, std::size_t index)
{
    auto& state = *static_cast<WorkerState*>(context);
    vec3_t zero{};
    state.model->Animation(state.palette[index], 0.25f, 1.f, 0, zero, zero, false, false, nullptr, 1);
}

using Clock = std::chrono::steady_clock;
constexpr int kMeasuredFrames = 64;

void PrintTiming(const char* label, std::array<double, kMeasuredFrames>& samples)
{
    std::sort(samples.begin(), samples.end());
    std::printf("%s: %.3f ms median, %.3f ms p95\n", label, samples[samples.size() / 2],
                samples[(samples.size() * 95 + 99) / 100 - 1]);
}
}

int main()
{
    BMD a;
    BMD b;
    Setup(a);
    Setup(b);
    OBJECT owner;
    // Unlink the stack-owned palette before the real OBJECT destructor runs.
    const bool animationOk = AnimationCases(a, owner);
    owner.BoneTransform = nullptr;
    if (!animationOk)
    {
        std::fputs("Production Animation/attachment contract failed\n", stderr);
        return 1;
    }
    if (!DummyRootPlacementCase())
    {
        std::fputs("Production dummy-root placement contract failed\n", stderr);
        return 1;
    }
    if (!PreparedPoseCases(a))
    {
        std::fputs("Production prepared-pose consumer contract failed\n", stderr);
        return 1;
    }
    if (!ReadbackCases(a, b))
    {
        std::fputs("Production nested skin/cache contract failed\n", stderr);
        return 2;
    }

    BMD stressModel;
    Setup(stressModel, MAX_BONES);
    auto* state = new WorkerState{&stressModel, {}};
    countAllocations.store(true, std::memory_order_relaxed);
    Work(state, 0);
    countAllocations.store(false, std::memory_order_relaxed);
    const auto coldPoseAllocations = allocations.exchange(0, std::memory_order_relaxed);

    countAllocations.store(true, std::memory_order_relaxed);
    Pose::Dispatch workers;
    const std::size_t batchSize = std::size(state->palette);
    const bool parallel = workers.Run(state, batchSize, Work);
    countAllocations.store(false, std::memory_order_relaxed);
    const auto startupAllocations = allocations.exchange(0, std::memory_order_relaxed);

    std::array<double, kMeasuredFrames> serialTimes{}, parallelTimes{};
    countAllocations.store(true, std::memory_order_relaxed);
    for (int run = 0; run < kMeasuredFrames; ++run)
    {
        const auto serialStart = Clock::now();
        for (std::size_t index = 0; index < batchSize; ++index)
            Work(state, index);
        serialTimes[run] = std::chrono::duration<double, std::milli>(Clock::now() - serialStart).count();

        const auto parallelStart = Clock::now();
        if (!workers.Run(state, batchSize, Work))
            for (std::size_t index = 0; index < batchSize; ++index)
                Work(state, index);
        parallelTimes[run] = std::chrono::duration<double, std::milli>(Clock::now() - parallelStart).count();
        if (!AnimationCases(a, owner))
        {
            owner.BoneTransform = nullptr;
            return 3;
        }
        owner.BoneTransform = nullptr;
    }
    countAllocations.store(false, std::memory_order_relaxed);

    const auto measured = allocations.load(std::memory_order_relaxed);
    const bool posesOk = Near(state->palette[0][0][0][3], 7.f) && Near(state->palette[batchSize - 1][0][0][3], 7.f);
    delete state;
    std::printf("%d production BMD pose frames x %zu entities x %d bones, plus attachment: "
                "%zu C++ heap allocations (%s)\n", kMeasuredFrames, batchSize, MAX_BONES, measured,
                parallel ? "parallel" : "serial fallback");
    std::printf("First %d-bone pose: %zu C++ heap allocations; one-time worker startup: %zu allocations\n",
                MAX_BONES, coldPoseAllocations, startupAllocations);
    PrintTiming("Serial production BMD::Animation", serialTimes);
    PrintTiming(parallel ? "Parallel production BMD::Animation" : "Serial fallback", parallelTimes);
    return posesOk && coldPoseAllocations == 0 && measured == 0 ? 0 : 4;
}

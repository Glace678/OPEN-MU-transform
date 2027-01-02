// 职责：验证 BMD 延迟/直接 CPU 蒙皮契约、实时缩放读取、编辑模式一致性和 A/B 性能基准。
// 入口：main()（默认执行回归断言；传入 --bench 运行 200x2000 网格 A/B 基准）。
// 协作者：Render/Models/BMDScalarSkin.h、ZzzBMD.cpp 蒙皮与票据缓存语义。
// 不变量：EnsureCpuVertices 读取缓存缩放并加盖票据；SkinVertex 读取实时缩放；SkinVertices 清零票据。
#include "Render/Models/BMDScalarSkin.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

namespace
{
constexpr int kMaxBones = 200;
constexpr int kMaxMeshes = 50;
constexpr int kMaxVertices = 15000;
constexpr float kTolerance = 1e-6f;

using Vec3 = float[3];
using BoneRows = float[3][4];

struct Vertex
{
    short node{};
    Vec3 position{};
};

struct Mesh
{
    int numVertices{};
    Vertex* vertices{};
};

struct SyntheticGlobals
{
    float boneScale = 1.f;
    uint64_t skinStampCounter = 0;
    std::array<uint64_t, kMaxMeshes> vertexTicket{};
    std::vector<std::array<float, 3>> vertexTransform;
    int maxVerticesPerMesh = 0;

    explicit SyntheticGlobals(int maxVerts)
        : vertexTransform(static_cast<size_t>(kMaxMeshes) * static_cast<size_t>(maxVerts)),
          maxVerticesPerMesh(maxVerts)
    {
    }

    float* VertexSlot(int mesh, int index)
    {
        return vertexTransform[static_cast<size_t>(mesh) * static_cast<size_t>(maxVerticesPerMesh) +
                               static_cast<size_t>(index)]
            .data();
    }
};

struct SyntheticBMD
{
    SyntheticGlobals* globals{};
    int numMeshes = 0;
    Mesh* meshes = nullptr;

    float bodyScale = 1.f;
    Vec3 bodyOrigin{};

    BoneRows* currentBoneTransform = nullptr;
    bool lastTranslate = false;
    float lastSkinScale = 0.f;
    float lastBoneScale = 1.f;
    float lastBodyScale = 1.f;
    Vec3 lastBodyOrigin{};
    uint64_t skinStamp = 0;
    mutable uint64_t externalMask = 0;
    mutable std::vector<std::array<float, 3>> clothCopy{};
    mutable std::array<size_t, kMaxMeshes> clothOffset{};

    mutable uint64_t skinPasses = 0;
    mutable uint64_t skinnedVertices = 0;

    void PrepareClothStorage()
    {
        size_t total = 0;
        const int limit = std::min(numMeshes, kMaxMeshes);
        for (int i = 0; i < limit; ++i)
        {
            clothOffset[static_cast<size_t>(i)] = total;
            total += static_cast<size_t>(std::clamp(meshes[i].numVertices, 0, kMaxVertices));
        }
        clothCopy.assign(total, {0.f, 0.f, 0.f});
    }

    bool HasExternalVertices(int mesh) const
    {
        return mesh >= 0 && mesh < kMaxMeshes && (externalMask & (uint64_t{1} << mesh)) != 0;
    }

    void TransformCheap(BoneRows* boneMatrix, bool translate, float scale)
    {
        currentBoneTransform = boneMatrix;
        lastTranslate = translate;
        lastSkinScale = scale;
        lastBoneScale = globals->boneScale;
        lastBodyScale = bodyScale;
        std::memcpy(lastBodyOrigin, bodyOrigin, sizeof(Vec3));
        skinStamp = ++globals->skinStampCounter;
        externalMask = 0;
    }

    void TransformEditMode(BoneRows* boneMatrix, bool translate, float scale)
    {
        TransformCheap(boneMatrix, translate, scale);
        if (!meshes || !boneMatrix)
            return;
        const float restScale = (lastBoneScale == 1.f && scale != 0.f) ? scale : 1.f;
        const float scaledBody = translate ? lastBodyScale : 1.f;
        const int meshLimit = std::min(numMeshes, kMaxMeshes);
        for (int i = 0; i < meshLimit; ++i)
        {
            const Mesh& mesh = meshes[i];
            const int numVerts = std::min(mesh.numVertices, kMaxVertices);
            ++skinPasses;
            for (int j = 0; j < numVerts; ++j)
            {
                const Vertex& v = mesh.vertices[j];
                const int node = (v.node >= 0 && v.node < kMaxBones) ? v.node : 0;
                float* vp = globals->VertexSlot(i, j);
                Render::Skeletal::ScalarSkin::Position(
                    v.position, boneMatrix[node], restScale, lastBoneScale, scaledBody, nullptr, vp);
                if (translate)
                {
                    vp[0] += bodyOrigin[0];
                    vp[1] += bodyOrigin[1];
                    vp[2] += bodyOrigin[2];
                }
                ++skinnedVertices;
            }
            globals->vertexTicket[static_cast<size_t>(i)] = skinStamp;
        }
    }

    void SkinVertex(int mesh, int vertexIndex, BoneRows* boneMatrix, bool translate, float scale, Vec3 out) const
    {
        if (!meshes || !boneMatrix || mesh < 0 || mesh >= numMeshes || vertexIndex < 0 ||
            vertexIndex >= meshes[mesh].numVertices || !meshes[mesh].vertices)
        {
            out[0] = 0.f;
            out[1] = 0.f;
            out[2] = 0.f;
            return;
        }
        const Vertex& v = meshes[mesh].vertices[vertexIndex];
        const int node = (v.node >= 0 && v.node < kMaxBones) ? v.node : 0;
        const float restScale = (globals->boneScale == 1.f && scale != 0.f) ? scale : 1.f;
        const float scaledBody = translate ? bodyScale : 1.f;
        const float* origin = translate ? bodyOrigin : nullptr;
        Render::Skeletal::ScalarSkin::Position(
            v.position, boneMatrix[node], restScale, globals->boneScale, scaledBody, origin, out);
    }

    void SkinVertices(int mesh, BoneRows* boneMatrix, bool translate, float scale) const
    {
        if (!meshes || mesh < 0 || mesh >= numMeshes || mesh >= kMaxMeshes)
            return;
        globals->vertexTicket[static_cast<size_t>(mesh)] = 0;
        const Mesh& m = meshes[mesh];
        const int numVerts = std::min(m.numVertices, kMaxVertices);
        ++skinPasses;
        for (int j = 0; j < numVerts; ++j)
        {
            SkinVertex(mesh, j, boneMatrix, translate, scale, globals->VertexSlot(mesh, j));
            ++skinnedVertices;
        }
    }

    void SkinCachedMeshVertices(int mesh) const
    {
        if (!meshes || mesh < 0 || mesh >= numMeshes || mesh >= kMaxMeshes)
            return;
        const Mesh& m = meshes[mesh];
        const int numVerts = std::min(m.numVertices, kMaxVertices);
        ++skinPasses;
        if (!currentBoneTransform || !m.vertices)
        {
            for (int j = 0; j < numVerts; ++j)
            {
                float* dst = globals->VertexSlot(mesh, j);
                dst[0] = 0.f;
                dst[1] = 0.f;
                dst[2] = 0.f;
            }
            return;
        }
        const float restScale = (lastBoneScale == 1.f && lastSkinScale != 0.f) ? lastSkinScale : 1.f;
        const float scaledBody = lastTranslate ? lastBodyScale : 1.f;
        const float* origin = lastTranslate ? lastBodyOrigin : nullptr;
        for (int j = 0; j < numVerts; ++j)
        {
            const Vertex& v = m.vertices[j];
            const int node = (v.node >= 0 && v.node < kMaxBones) ? v.node : 0;
            Render::Skeletal::ScalarSkin::Position(
                v.position, currentBoneTransform[node], restScale, lastBoneScale, scaledBody, origin,
                globals->VertexSlot(mesh, j));
            ++skinnedVertices;
        }
    }

    void EnsureCpuVertices(int mesh) const
    {
        if (mesh < 0)
        {
            for (int i = 0; i < numMeshes; ++i)
                EnsureCpuVertices(i);
            return;
        }
        if (mesh >= kMaxMeshes || mesh >= numMeshes)
            return;
        if (!meshes || !skinStamp || globals->vertexTicket[static_cast<size_t>(mesh)] == skinStamp)
            return;
        if (HasExternalVertices(mesh) && !clothCopy.empty())
        {
            const int count = std::clamp(meshes[mesh].numVertices, 0, kMaxVertices);
            const size_t base = clothOffset[static_cast<size_t>(mesh)];
            for (int j = 0; j < count; ++j)
                std::memcpy(globals->VertexSlot(mesh, j), clothCopy[base + static_cast<size_t>(j)].data(),
                            sizeof(Vec3));
        }
        else
        {
            SkinCachedMeshVertices(mesh);
        }
        globals->vertexTicket[static_cast<size_t>(mesh)] = skinStamp;
    }

    void MarkCpuVerticesExternallyWritten(int mesh) const
    {
        if (!meshes || !skinStamp || mesh < 0 || mesh >= kMaxMeshes || mesh >= numMeshes)
            return;
        globals->vertexTicket[static_cast<size_t>(mesh)] = skinStamp;
        if (!clothCopy.empty())
        {
            const int count = std::clamp(meshes[mesh].numVertices, 0, kMaxVertices);
            const size_t base = clothOffset[static_cast<size_t>(mesh)];
            for (int j = 0; j < count; ++j)
                std::memcpy(clothCopy[base + static_cast<size_t>(j)].data(), globals->VertexSlot(mesh, j),
                            sizeof(Vec3));
        }
        externalMask |= uint64_t{1} << mesh;
    }
};

bool NearVec3(const float* a, const float* b)
{
    return std::abs(a[0] - b[0]) <= kTolerance && std::abs(a[1] - b[1]) <= kTolerance &&
           std::abs(a[2] - b[2]) <= kTolerance;
}

void FillBonePalette(std::array<BoneRows, kMaxBones>& palette)
{
    for (int i = 0; i < kMaxBones; ++i)
    {
        const float angle = 0.03f * static_cast<float>(i + 1);
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        palette[static_cast<size_t>(i)][0][0] = c;
        palette[static_cast<size_t>(i)][0][1] = -s;
        palette[static_cast<size_t>(i)][0][2] = 0.f;
        palette[static_cast<size_t>(i)][0][3] = 2.f + 0.5f * static_cast<float>(i);
        palette[static_cast<size_t>(i)][1][0] = s;
        palette[static_cast<size_t>(i)][1][1] = c;
        palette[static_cast<size_t>(i)][1][2] = 0.f;
        palette[static_cast<size_t>(i)][1][3] = -1.f + 0.25f * static_cast<float>(i);
        palette[static_cast<size_t>(i)][2][0] = 0.f;
        palette[static_cast<size_t>(i)][2][1] = 0.f;
        palette[static_cast<size_t>(i)][2][2] = 1.f;
        palette[static_cast<size_t>(i)][2][3] = 0.75f * static_cast<float>(i);
    }
}

bool TransformCheapAndEnsureContract()
{
    SyntheticGlobals globals(16);
    std::array<BoneRows, kMaxBones> palette{};
    FillBonePalette(palette);

    std::vector<Vertex> vertsA{{1, {1.5f, -2.f, 3.f}}, {2, {-0.5f, 4.f, 1.25f}}};
    std::vector<Vertex> vertsB{{3, {2.f, 1.f, -1.f}}, {0, {0.f, 0.f, 2.f}}};
    Mesh meshA{static_cast<int>(vertsA.size()), vertsA.data()};
    Mesh meshB{static_cast<int>(vertsB.size()), vertsB.data()};

    SyntheticBMD modelA{&globals, 1, &meshA};
    SyntheticBMD modelB{&globals, 1, &meshB};
    globals.boneScale = 1.f;
    modelA.bodyScale = 2.5f;
    modelA.bodyOrigin[0] = 10.f;
    modelA.bodyOrigin[1] = -4.f;
    modelA.bodyOrigin[2] = 7.f;

    modelA.TransformCheap(palette.data(), true, 1.25f);
    if (modelA.skinPasses != 0)
        return false;

    modelA.EnsureCpuVertices(0);
    if (modelA.skinPasses != 1 || globals.vertexTicket[0] != modelA.skinStamp)
        return false;

    std::array<float, 3> expected0{};
    std::array<float, 3> expected1{};
    std::memcpy(expected0.data(), globals.VertexSlot(0, 0), sizeof(Vec3));
    std::memcpy(expected1.data(), globals.VertexSlot(0, 1), sizeof(Vec3));

    modelA.EnsureCpuVertices(0);
    if (modelA.skinPasses != 1)
        return false;

    // Mutate live scales and evict mesh 0 ticket via another model, then re-materialize A.
    globals.boneScale = 3.f;
    modelA.bodyScale = 9.f;
    modelA.bodyOrigin[0] = 500.f;
    modelB.TransformCheap(palette.data(), true, 0.f);
    modelB.EnsureCpuVertices(0);

    modelA.EnsureCpuVertices(0);
    return modelA.skinPasses == 2 && NearVec3(globals.VertexSlot(0, 0), expected0.data()) &&
           NearVec3(globals.VertexSlot(0, 1), expected1.data());
}

bool DirectSkinVertexLiveScalesContract()
{
    SyntheticGlobals globals(8);
    std::array<BoneRows, kMaxBones> palette{};
    FillBonePalette(palette);

    std::vector<Vertex> verts{{1, {3.f, -1.f, 2.f}}};
    Mesh mesh{static_cast<int>(verts.size()), verts.data()};
    SyntheticBMD model{&globals, 1, &mesh};

    globals.boneScale = 1.f;
    model.bodyScale = 1.f;
    model.bodyOrigin[0] = 1.f;
    model.bodyOrigin[1] = 2.f;
    model.bodyOrigin[2] = 3.f;
    model.TransformCheap(palette.data(), true, 0.f);

    // Mutate live ambient state without calling TransformCheap again.
    globals.boneScale = 1.f;
    model.bodyScale = 2.f;
    model.bodyOrigin[0] = 11.f;
    model.bodyOrigin[1] = -5.f;
    model.bodyOrigin[2] = 8.f;

    Vec3 actual{};
    Vec3 expected{};
    model.SkinVertex(0, 0, palette.data(), true, 1.5f, actual);
    Render::Skeletal::ScalarSkin::Position(
        verts[0].position, palette[1], 1.5f, 1.f, 2.f, model.bodyOrigin, expected);
    if (!NearVec3(actual, expected))
        return false;

    // When BoneScale != 1.f with nonzero _Scale, restScale must stay 1.f.
    globals.boneScale = 1.75f;
    model.SkinVertex(0, 0, palette.data(), false, 2.5f, actual);
    Render::Skeletal::ScalarSkin::Position(
        verts[0].position, palette[1], 1.f, 1.75f, 1.f, nullptr, expected);
    if (!NearVec3(actual, expected))
        return false;

    // Guard null/OOB inputs by zeroing out.
    Vec3 sentinel{9.f, 9.f, 9.f};
    model.SkinVertex(-1, 0, palette.data(), true, 0.f, sentinel);
    if (sentinel[0] != 0.f || sentinel[1] != 0.f || sentinel[2] != 0.f)
        return false;
    sentinel[0] = 5.f;
    model.SkinVertex(0, 5, palette.data(), true, 0.f, sentinel);
    if (sentinel[0] != 0.f || sentinel[1] != 0.f || sentinel[2] != 0.f)
        return false;
    sentinel[1] = 5.f;
    model.SkinVertex(0, 0, nullptr, true, 0.f, sentinel);
    return sentinel[0] == 0.f && sentinel[1] == 0.f && sentinel[2] == 0.f;
}

bool PublicSkinVerticesTicketClearContract()
{
    SyntheticGlobals globals(8);
    std::array<BoneRows, kMaxBones> palette{};
    FillBonePalette(palette);

    std::vector<Vertex> verts{{2, {2.f, 3.f, -1.f}}};
    Mesh mesh{static_cast<int>(verts.size()), verts.data()};
    SyntheticBMD model{&globals, 1, &mesh};

    model.bodyScale = 1.5f;
    model.bodyOrigin[0] = 4.f;
    model.TransformCheap(palette.data(), true, 0.f);
    model.EnsureCpuVertices(0);
    std::array<float, 3> cachedPos{};
    std::memcpy(cachedPos.data(), globals.VertexSlot(0, 0), sizeof(Vec3));

    model.bodyOrigin[0] = 99.f;
    model.SkinVertices(0, palette.data(), true, 0.f);
    if (globals.vertexTicket[0] != 0 || NearVec3(globals.VertexSlot(0, 0), cachedPos.data()))
        return false;

    model.EnsureCpuVertices(0);
    return globals.vertexTicket[0] == model.skinStamp &&
           NearVec3(globals.VertexSlot(0, 0), cachedPos.data());
}

bool EditFlagTwoAndClothParityContract()
{
    SyntheticGlobals globals(8);
    std::array<BoneRows, kMaxBones> palette{};
    FillBonePalette(palette);

    std::vector<Vertex> verts{{1, {1.25f, -3.5f, 2.75f}}, {4, {-2.f, 0.5f, 4.f}}};
    Mesh mesh{static_cast<int>(verts.size()), verts.data()};
    SyntheticBMD model{&globals, 1, &mesh};
    model.PrepareClothStorage();

    globals.boneScale = 1.f;
    model.bodyScale = 1.8f;
    model.bodyOrigin[0] = 12.f;
    model.bodyOrigin[1] = -7.f;
    model.bodyOrigin[2] = 3.5f;

    model.TransformEditMode(palette.data(), true, 1.2f);
    std::array<float, 3> edit0{};
    std::array<float, 3> edit1{};
    std::memcpy(edit0.data(), globals.VertexSlot(0, 0), sizeof(Vec3));
    std::memcpy(edit1.data(), globals.VertexSlot(0, 1), sizeof(Vec3));
    const uint64_t passesAfterEdit = model.skinPasses;
    model.EnsureCpuVertices(0);
    if (model.skinPasses != passesAfterEdit)
        return false;

    model.TransformCheap(palette.data(), true, 1.2f);
    model.EnsureCpuVertices(0);
    if (!NearVec3(globals.VertexSlot(0, 0), edit0.data()) || !NearVec3(globals.VertexSlot(0, 1), edit1.data()))
        return false;

    // Cloth external write-back must survive eviction without triggering re-skinning.
    float* v0 = globals.VertexSlot(0, 0);
    v0[0] = 137.f;
    v0[1] = -42.f;
    v0[2] = 9.f;
    model.MarkCpuVerticesExternallyWritten(0);
    globals.vertexTicket[0] = 0;
    v0[0] = 0.f;
    const uint64_t passesBeforeRestore = model.skinPasses;
    model.EnsureCpuVertices(0);
    return model.skinPasses == passesBeforeRestore && globals.vertexTicket[0] == model.skinStamp &&
           v0[0] == 137.f && v0[1] == -42.f && v0[2] == 9.f;
}

bool CallerSinglePassContract()
{
    SyntheticGlobals globals(8);
    std::array<BoneRows, kMaxBones> palette{};
    FillBonePalette(palette);

    std::vector<Vertex> verts{{0, {1.f, 2.f, 3.f}}, {1, {-1.f, 0.5f, 2.f}}};
    Mesh mesh{static_cast<int>(verts.size()), verts.data()};
    SyntheticBMD model{&globals, 1, &mesh};

    for (bool translate : {true, false})
    {
        model.bodyScale = 1.4f;
        model.bodyOrigin[0] = 6.f;
        model.skinPasses = 0;

        // Baseline: TransformCheap + redundant SkinVertices + consumer EnsureCpuVertices
        model.TransformCheap(palette.data(), translate, 0.f);
        model.SkinVertices(0, palette.data(), translate, 0.f);
        model.EnsureCpuVertices(0);
        if (model.skinPasses != 2)
            return false;
        std::array<float, 3> baseline0{};
        std::array<float, 3> baseline1{};
        std::memcpy(baseline0.data(), globals.VertexSlot(0, 0), sizeof(Vec3));
        std::memcpy(baseline1.data(), globals.VertexSlot(0, 1), sizeof(Vec3));

        // Candidate: TransformCheap + consumer EnsureCpuVertices only
        model.skinPasses = 0;
        model.TransformCheap(palette.data(), translate, 0.f);
        model.EnsureCpuVertices(0);
        if (model.skinPasses != 1 || !NearVec3(globals.VertexSlot(0, 0), baseline0.data()) ||
            !NearVec3(globals.VertexSlot(0, 1), baseline1.data()))
            return false;
    }
    return true;
}

double Percentile(std::vector<double> samples, double pct)
{
    std::sort(samples.begin(), samples.end());
    const size_t idx = std::min(
        samples.size() - 1,
        static_cast<size_t>(std::ceil((pct / 100.0) * static_cast<double>(samples.size()))) - 1);
    return samples[idx];
}

int RunBenchmark()
{
    constexpr int kMeshes = 200;
    constexpr int kVertices = 2000;
    constexpr int kRuns = 7;

    SyntheticGlobals globals(kVertices);
    std::array<BoneRows, kMaxBones> palette{};
    FillBonePalette(palette);

    std::vector<Vertex> verts(kVertices);
    for (int i = 0; i < kVertices; ++i)
    {
        verts[static_cast<size_t>(i)].node = static_cast<short>(i % kMaxBones);
        verts[static_cast<size_t>(i)].position[0] = static_cast<float>(i % 31) * 0.1f;
        verts[static_cast<size_t>(i)].position[1] = static_cast<float>(i % 29) * -0.1f;
        verts[static_cast<size_t>(i)].position[2] = static_cast<float>(i % 23) * 0.05f;
    }
    Mesh mesh{kVertices, verts.data()};
    SyntheticBMD model{&globals, 1, &mesh};
    model.bodyScale = 1.25f;
    model.bodyOrigin[0] = 15.f;
    model.bodyOrigin[1] = -8.f;
    model.bodyOrigin[2] = 4.f;

    std::vector<double> baselineMs;
    std::vector<double> candidateMs;
    baselineMs.reserve(kRuns);
    candidateMs.reserve(kRuns);
    uint64_t baselinePasses = 0;
    uint64_t candidatePasses = 0;
    volatile float sink = 0.f;

    using Clock = std::chrono::steady_clock;
    for (int run = 0; run < kRuns; ++run)
    {
        model.skinPasses = 0;
        const auto t0 = Clock::now();
        for (int m = 0; m < kMeshes; ++m)
        {
            model.TransformCheap(palette.data(), true, 0.f);
            model.SkinVertices(0, palette.data(), true, 0.f);
            model.EnsureCpuVertices(0);
            sink += globals.VertexSlot(0, m % kVertices)[0];
        }
        baselineMs.push_back(std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
        baselinePasses = model.skinPasses;

        model.skinPasses = 0;
        const auto t1 = Clock::now();
        for (int m = 0; m < kMeshes; ++m)
        {
            model.TransformCheap(palette.data(), true, 0.f);
            model.EnsureCpuVertices(0);
            sink += globals.VertexSlot(0, m % kVertices)[0];
        }
        candidateMs.push_back(std::chrono::duration<double, std::milli>(Clock::now() - t1).count());
        candidatePasses = model.skinPasses;
    }

    std::printf("A/B benchmark (%d runs x %d meshes x %d vertices, sink=%.1f)\n",
                kRuns, kMeshes, kVertices, static_cast<double>(sink));
    std::printf("Baseline  (2x skin): p50=%.3f ms  p95=%.3f ms  p99=%.3f ms  passes=%llu\n",
                Percentile(baselineMs, 50.0), Percentile(baselineMs, 95.0), Percentile(baselineMs, 99.0),
                static_cast<unsigned long long>(baselinePasses));
    std::printf("Candidate (1x skin): p50=%.3f ms  p95=%.3f ms  p99=%.3f ms  passes=%llu\n",
                Percentile(candidateMs, 50.0), Percentile(candidateMs, 95.0), Percentile(candidateMs, 99.0),
                static_cast<unsigned long long>(candidatePasses));
    return baselinePasses == static_cast<uint64_t>(kMeshes * 2) &&
                   candidatePasses == static_cast<uint64_t>(kMeshes)
               ? 0
               : 1;
}
}

int main(int argc, char** argv)
{
    if (!TransformCheapAndEnsureContract())
    {
        std::fputs("TransformCheap + EnsureCpuVertices contract failed\n", stderr);
        return 1;
    }
    if (!DirectSkinVertexLiveScalesContract())
    {
        std::fputs("Direct SkinVertex live scale contract failed\n", stderr);
        return 2;
    }
    if (!PublicSkinVerticesTicketClearContract())
    {
        std::fputs("Public SkinVertices ticket clear contract failed\n", stderr);
        return 3;
    }
    if (!EditFlagTwoAndClothParityContract())
    {
        std::fputs("EditFlag == 2 / cloth parity contract failed\n", stderr);
        return 4;
    }
    if (!CallerSinglePassContract())
    {
        std::fputs("Caller single skin pass contract failed\n", stderr);
        return 5;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--bench")
        return RunBenchmark();
    return 0;
}

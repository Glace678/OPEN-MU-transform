// 职责：验证 BoneUBO 启动创建/销毁生命周期对 BMD::CanDrawIndexed 门控的影响，并提供 CPU/GPU 蒙皮准备 A/B 基准。
// 入口：main()（默认执行回归契约测试；传入 --benchmark 时运行 >=5x A/B 延迟基准）。
// 上游：CMake/CTest 与本地独立 C++20 编译回归。
// 下游：Render/Core/BoneUBO.cpp、Render/Models/SkeletalMeshGeometry.h 与受控 RHI 桩实现。
// 不变量：未创建 BoneUBO 时必须安全回退 CPU 路径，创建后启用索引 GPU 蒙皮，销毁必须在 RHI::Shutdown 之前完成。
#include "Render/Core/BoneUBO.h"
#include "Render/Models/SkeletalMeshGeometry.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
namespace Geometry = Render::Skeletal::SkeletalMesh;

constexpr int BoneUboSlot = 2;
constexpr int TransformLimit = 15000;
constexpr int BenchmarkMeshCount = 6;
constexpr int BenchmarkQuadRows = 16;
constexpr int BenchmarkQuadCols = 16;
constexpr int BenchmarkFramesPerRun = 200;
constexpr int BenchmarkRunCount = 11;

struct MockRhiState
{
    bool failCreate = false;
    bool rhiShutdown = false;
    bool destroyedBeforeShutdown = true;
    uint32_t nextHandleId = 1;
    int createCalls = 0;
    int updateCalls = 0;
    int destroyCalls = 0;
    int lastBindingSlot = -1;
    size_t lastCreateBytes = 0;
    size_t lastUpdateBytes = 0;
    std::vector<float> lastUploadedFloats;

    void Reset()
    {
        failCreate = false;
        rhiShutdown = false;
        destroyedBeforeShutdown = true;
        createCalls = 0;
        updateCalls = 0;
        destroyCalls = 0;
        lastBindingSlot = -1;
        lastCreateBytes = 0;
        lastUpdateBytes = 0;
        lastUploadedFloats.clear();
    }
};

MockRhiState g_MockRhi;

struct SyntheticPosition
{
    int Node;
    float Position[3];
};

struct SyntheticNormal
{
    int Node;
    float Normal[3];
};

struct SyntheticUV
{
    float TexCoordU;
    float TexCoordV;
};

struct SyntheticFace
{
    int Polygon;
    int VertexIndex[4];
    int NormalIndex[4];
    int TexCoordIndex[4];
};

struct SyntheticMesh
{
    int NumVertices;
    int NumNormals;
    int NumTexCoords;
    int NumTriangles;
    const SyntheticPosition* Vertices;
    const SyntheticNormal* Normals;
    const SyntheticUV* TexCoords;
    const SyntheticFace* Triangles;
};

struct SyntheticMeshStorage
{
    std::vector<SyntheticPosition> vertices;
    std::vector<SyntheticNormal> normals;
    std::vector<SyntheticUV> uvs;
    std::vector<SyntheticFace> faces;

    SyntheticMesh View() const
    {
        return {static_cast<int>(vertices.size()), static_cast<int>(normals.size()),
                static_cast<int>(uvs.size()),      static_cast<int>(faces.size()),
                vertices.data(),                   normals.data(),
                uvs.data(),                        faces.data()};
    }
};

// Mirrors BMD::CanDrawIndexed() in MuMain/src/source/Render/Models/BMDMeshBuffers.cpp:L186-L191.
struct SyntheticBMDModel
{
    uint32_t vaoStaticGpu = 1;
    uint32_t vboStaticGeom = 2;
    uint32_t ebo = 3;
    std::vector<Geometry::StaticVertex> staticVertices;
    std::vector<uint32_t> staticIndices;
    std::vector<Geometry::IndexRange> indexRanges;

    void BuildFromMeshes(const std::vector<SyntheticMeshStorage>& meshes)
    {
        staticVertices.clear();
        staticIndices.clear();
        indexRanges.clear();
        indexRanges.reserve(meshes.size());
        for (const auto& mesh : meshes)
        {
            indexRanges.push_back(Geometry::AppendIndexedMesh(
                mesh.View(), TransformLimit, GPU_MAX_BONES, staticVertices, staticIndices));
        }
    }

    bool CanDrawIndexed(int meshIndex, bool hasExternalVertices = false) const
    {
        return vaoStaticGpu != 0 && vboStaticGeom != 0 && ebo != 0 && BoneUBO::Instance().IsCreated() &&
               meshIndex >= 0 && static_cast<size_t>(meshIndex) < indexRanges.size() &&
               indexRanges[meshIndex].count != 0 && !hasExternalVertices;
    }
};

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BoneUBO startup contract failed: %s\n", message);
    return condition;
}

SyntheticMeshStorage MakeSyntheticGridMesh(int rows, int cols, int boneOffset)
{
    SyntheticMeshStorage mesh;
    const int vertexCols = cols + 1;
    const int vertexCount = (rows + 1) * vertexCols;
    mesh.vertices.reserve(vertexCount);
    mesh.normals.reserve(vertexCount);
    mesh.uvs.reserve(vertexCount);
    for (int r = 0; r <= rows; ++r)
    {
        for (int c = 0; c <= cols; ++c)
        {
            const int bone = (boneOffset + r * 3 + c) % 64;
            mesh.vertices.push_back({bone, {static_cast<float>(c), static_cast<float>(r), 0.25f * bone}});
            mesh.normals.push_back({bone, {0.0f, 0.0f, 1.0f}});
            mesh.uvs.push_back({static_cast<float>(c) / cols, static_cast<float>(r) / rows});
        }
    }

    mesh.faces.reserve(rows * cols);
    for (int r = 0; r < rows; ++r)
    {
        for (int c = 0; c < cols; ++c)
        {
            const int v0 = r * vertexCols + c;
            const int v1 = v0 + 1;
            const int v2 = v1 + vertexCols;
            const int v3 = v0 + vertexCols;
            mesh.faces.push_back({4, {v0, v1, v2, v3}, {v0, v1, v2, v3}, {v0, v1, v2, v3}});
        }
    }
    return mesh;
}

bool VerifyStartupAndTeardownContract()
{
    g_MockRhi.Reset();
    std::vector<SyntheticMeshStorage> meshes;
    meshes.push_back(MakeSyntheticGridMesh(4, 4, 0));
    SyntheticBMDModel model;
    model.BuildFromMeshes(meshes);

    if (!Check(!BoneUBO::Instance().IsCreated(), "BoneUBO must start uncreated before renderer startup"))
        return false;
    if (!Check(!model.CanDrawIndexed(0), "CanDrawIndexed must be false before BoneUBO::Create()"))
        return false;

    BoneUBO::Instance().Create();
    constexpr size_t expectedBytes = static_cast<size_t>(GPU_MAX_BONES) * 12 * sizeof(float);
    if (!Check(BoneUBO::Instance().IsCreated(), "BoneUBO must report created after startup Create()"))
        return false;
    if (!Check(g_MockRhi.createCalls == 1 && g_MockRhi.lastBindingSlot == BoneUboSlot &&
                   g_MockRhi.lastCreateBytes == expectedBytes,
               "BoneUBO::Create() must allocate slot 2 with full 3x4 affine palette size"))
        return false;
    if (!Check(g_MockRhi.updateCalls == 1 && g_MockRhi.lastUpdateBytes == expectedBytes &&
                   g_MockRhi.lastUploadedFloats.size() == static_cast<size_t>(GPU_MAX_BONES) * 12 &&
                   g_MockRhi.lastUploadedFloats[0] == 1.0f && g_MockRhi.lastUploadedFloats[5] == 1.0f &&
                   g_MockRhi.lastUploadedFloats[10] == 1.0f,
               "BoneUBO::Create() must upload identity rows immediately"))
        return false;
    if (!Check(model.CanDrawIndexed(0), "CanDrawIndexed must be true after BoneUBO::Create()"))
        return false;

    BoneUBO::Instance().Destroy();
    RHI::Shutdown();
    return Check(!BoneUBO::Instance().IsCreated() && g_MockRhi.destroyCalls == 1 &&
                     g_MockRhi.destroyedBeforeShutdown,
                 "BoneUBO::Destroy() must release the uniform block before RHI::Shutdown()");
}

bool VerifyAllocationFailureFallbackContract()
{
    g_MockRhi.Reset();
    g_MockRhi.failCreate = true;
    std::vector<SyntheticMeshStorage> meshes;
    meshes.push_back(MakeSyntheticGridMesh(2, 2, 0));
    SyntheticBMDModel model;
    model.BuildFromMeshes(meshes);

    BoneUBO::Instance().Create();
    const bool guardTriggered = !BoneUBO::Instance().IsCreated();
    const bool cpuFallbackActive = !model.CanDrawIndexed(0);
    BoneUBO::Instance().Destroy();
    RHI::Shutdown();
    return Check(guardTriggered && cpuFallbackActive && g_MockRhi.destroyCalls == 0,
                 "failed BoneUBO allocation must trigger startup guard and preserve CPU fallback");
}

void FillBonePalette(std::array<float, GPU_MAX_BONES * 12>& palette, int frame)
{
    const float angle = static_cast<float>(frame) * 0.03f;
    const float cosA = std::cos(angle);
    const float sinA = std::sin(angle);
    for (int bone = 0; bone < GPU_MAX_BONES; ++bone)
    {
        float* row = palette.data() + bone * 12;
        row[0] = cosA;
        row[1] = -sinA;
        row[2] = 0.0f;
        row[3] = static_cast<float>(bone) * 0.1f;
        row[4] = sinA;
        row[5] = cosA;
        row[6] = 0.0f;
        row[7] = static_cast<float>(frame) * 0.01f;
        row[8] = 0.0f;
        row[9] = 0.0f;
        row[10] = 1.0f;
        row[11] = 0.0f;
    }
}

double RunCpuSkinningPass(const std::vector<SyntheticMeshStorage>& meshes,
                          const std::array<float, GPU_MAX_BONES * 12>& palette,
                          std::vector<Geometry::PreparedVertex>& staging,
                          float& checksumSink)
{
    const auto start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < BenchmarkFramesPerRun; ++frame)
    {
        for (const auto& meshStorage : meshes)
        {
            staging.clear();
            const auto mesh = meshStorage.View();
            Geometry::VisitTriangles(mesh, TransformLimit, [&](const SyntheticFace& face, const int* corners, int count) {
                for (int i = 0; i < count; ++i)
                {
                    const int corner = corners[i];
                    const auto& pos = mesh.Vertices[face.VertexIndex[corner]];
                    const auto& nrm = mesh.Normals[face.NormalIndex[corner]];
                    const auto& uv = mesh.TexCoords[face.TexCoordIndex[corner]];
                    const float* pm = palette.data() + pos.Node * 12;
                    const float* nm = palette.data() + nrm.Node * 12;
                    const float tx = pm[0] * pos.Position[0] + pm[1] * pos.Position[1] + pm[2] * pos.Position[2] + pm[3];
                    const float ty = pm[4] * pos.Position[0] + pm[5] * pos.Position[1] + pm[6] * pos.Position[2] + pm[7];
                    const float tz = pm[8] * pos.Position[0] + pm[9] * pos.Position[1] + pm[10] * pos.Position[2] + pm[11];
                    const float nx = nm[0] * nrm.Normal[0] + nm[1] * nrm.Normal[1] + nm[2] * nrm.Normal[2];
                    const float ny = nm[4] * nrm.Normal[0] + nm[5] * nrm.Normal[1] + nm[6] * nrm.Normal[2];
                    const float nz = nm[8] * nrm.Normal[0] + nm[9] * nrm.Normal[1] + nm[10] * nrm.Normal[2];
                    staging.push_back({{tx, ty, tz}, {uv.TexCoordU, uv.TexCoordV}, {nx, ny, nz}, {1.0f, 1.0f, 1.0f, 1.0f}});
                }
            });
            checksumSink += staging.empty() ? 0.0f : staging.back().position[0];
        }
    }
    const auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::micro>(end - start).count() / BenchmarkFramesPerRun;
}

double RunGpuSkinningPrepPass(const SyntheticBMDModel& model,
                              std::array<float, GPU_MAX_BONES * 12>& palette,
                              uint32_t& poseVersion,
                              uint64_t& drawIndexSink)
{
    const auto start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < BenchmarkFramesPerRun; ++frame)
    {
        ++poseVersion;
        for (size_t meshIndex = 0; meshIndex < model.indexRanges.size(); ++meshIndex)
        {
            if (model.CanDrawIndexed(static_cast<int>(meshIndex)))
            {
                BoneUBO::Instance().UploadBones(palette.data(), GPU_MAX_BONES, poseVersion);
                drawIndexSink += model.indexRanges[meshIndex].count;
            }
        }
    }
    const auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::micro>(end - start).count() / BenchmarkFramesPerRun;
}

double Percentile(std::vector<double> values, double quantile)
{
    std::sort(values.begin(), values.end());
    const double position = quantile * static_cast<double>(values.size() - 1);
    const auto lower = static_cast<size_t>(std::floor(position));
    const auto upper = static_cast<size_t>(std::ceil(position));
    const double weight = position - static_cast<double>(lower);
    return values[lower] * (1.0 - weight) + values[upper] * weight;
}

int RunBenchmark()
{
    g_MockRhi.Reset();
    std::vector<SyntheticMeshStorage> meshes;
    meshes.reserve(BenchmarkMeshCount);
    for (int i = 0; i < BenchmarkMeshCount; ++i)
        meshes.push_back(MakeSyntheticGridMesh(BenchmarkQuadRows, BenchmarkQuadCols, i * 7));

    SyntheticBMDModel model;
    model.BuildFromMeshes(meshes);
    std::array<float, GPU_MAX_BONES * 12> palette{};
    FillBonePalette(palette, 1);

    std::vector<Geometry::PreparedVertex> staging;
    staging.reserve(BenchmarkQuadRows * BenchmarkQuadCols * 6);
    float cpuSink = 0.0f;
    uint64_t gpuSink = 0;
    uint32_t poseVersion = 1;

    BoneUBO::Instance().Create();
    std::vector<double> cpuSamplesUs;
    std::vector<double> gpuSamplesUs;
    cpuSamplesUs.reserve(BenchmarkRunCount);
    gpuSamplesUs.reserve(BenchmarkRunCount);

    for (int run = 0; run < BenchmarkRunCount; ++run)
    {
        if ((run & 1) == 0)
        {
            cpuSamplesUs.push_back(RunCpuSkinningPass(meshes, palette, staging, cpuSink));
            gpuSamplesUs.push_back(RunGpuSkinningPrepPass(model, palette, poseVersion, gpuSink));
        }
        else
        {
            gpuSamplesUs.push_back(RunGpuSkinningPrepPass(model, palette, poseVersion, gpuSink));
            cpuSamplesUs.push_back(RunCpuSkinningPass(meshes, palette, staging, cpuSink));
        }
    }
    BoneUBO::Instance().Destroy();

    const double cpuP50 = Percentile(cpuSamplesUs, 0.50);
    const double cpuP95 = Percentile(cpuSamplesUs, 0.95);
    const double cpuP99 = Percentile(cpuSamplesUs, 0.99);
    const double gpuP50 = Percentile(gpuSamplesUs, 0.50);
    const double gpuP95 = Percentile(gpuSamplesUs, 0.95);
    const double gpuP99 = Percentile(gpuSamplesUs, 0.99);

    std::printf("A/B benchmark (%d runs x %d frames, %d meshes, %zu indices/frame)\n",
                BenchmarkRunCount, BenchmarkFramesPerRun, BenchmarkMeshCount, model.staticIndices.size());
    std::printf("CPU fallback (us/frame): p50=%.2f p95=%.2f p99=%.2f (sink=%.1f)\n",
                cpuP50, cpuP95, cpuP99, cpuSink);
    std::printf("GPU indexed  (us/frame): p50=%.2f p95=%.2f p99=%.2f (indices=%llu)\n",
                gpuP50, gpuP95, gpuP99, static_cast<unsigned long long>(gpuSink));
    std::printf("Speedup (p50): %.2fx\n", cpuP50 / std::max(gpuP50, 0.001));
    return gpuP50 < cpuP50 ? 0 : 1;
}
}  // namespace

namespace RHI
{
BufferHandle CreateUniformBlock(size_t sizeBytes, int bindingSlot)
{
    ++g_MockRhi.createCalls;
    g_MockRhi.lastCreateBytes = sizeBytes;
    g_MockRhi.lastBindingSlot = bindingSlot;
    if (g_MockRhi.failCreate)
        return {};
    return {g_MockRhi.nextHandleId++};
}

void UpdateUniformBlock(BufferHandle handle, const void* data, size_t sizeBytes)
{
    if (!handle.IsValid() || !data || sizeBytes == 0)
        return;
    ++g_MockRhi.updateCalls;
    g_MockRhi.lastUpdateBytes = sizeBytes;
    g_MockRhi.lastUploadedFloats.resize(sizeBytes / sizeof(float));
    std::memcpy(g_MockRhi.lastUploadedFloats.data(), data, sizeBytes);
}

void DestroyUniformBlock(BufferHandle handle)
{
    if (!handle.IsValid())
        return;
    ++g_MockRhi.destroyCalls;
    if (g_MockRhi.rhiShutdown)
        g_MockRhi.destroyedBeforeShutdown = false;
}

void Shutdown()
{
    g_MockRhi.rhiShutdown = true;
}
}  // namespace RHI

int main(int argc, char** argv)
{
    const bool startupOk = VerifyStartupAndTeardownContract();
    const bool failureOk = VerifyAllocationFailureFallbackContract();
    if (!startupOk || !failureOk)
        return 1;
    if (argc > 1 && std::strcmp(argv[1], "--benchmark") == 0)
        return RunBenchmark();
    return 0;
}

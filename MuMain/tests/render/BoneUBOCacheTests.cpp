// 职责：验证 BoneUBO 的销毁重建缓存失效、骨骼数缓存键、缩容尾槽单位矩阵重置与快路径命中。
// 入口：doctest TEST_CASE；使用内存版 RHI UniformBlock 替身捕获真实上传字节。
#include "doctest.h"
#include "Render/Core/BoneUBO.h"

#include <array>
#include <cmath>
#include <cstring>

namespace
{

struct FakeUniformBlockState
{
    uint32_t nextHandleId = 1;
    uint32_t activeHandleId = 0;
    int createCount = 0;
    int updateCount = 0;
    int destroyCount = 0;
    int lastBindingSlot = -1;
    size_t lastUploadSizeBytes = 0;
    std::array<float, GPU_MAX_BONES * 12> gpuBuffer{};

    void Reset()
    {
        nextHandleId = 1;
        activeHandleId = 0;
        createCount = 0;
        updateCount = 0;
        destroyCount = 0;
        lastBindingSlot = -1;
        lastUploadSizeBytes = 0;
        gpuBuffer.fill(0.0f);
    }
};

FakeUniformBlockState g_FakeRhi;

struct ScopedBoneUBOFixture
{
    ScopedBoneUBOFixture()
    {
        BoneUBO::Instance().Destroy();
        g_FakeRhi.Reset();
    }

    ~ScopedBoneUBOFixture()
    {
        BoneUBO::Instance().Destroy();
    }
};

using BonePalette = std::array<float, GPU_MAX_BONES * 12>;

BonePalette MakeTranslationPalette(float txBase, float txStep)
{
    BonePalette palette{};
    for (int bone = 0; bone < GPU_MAX_BONES; ++bone)
    {
        float* row = palette.data() + bone * 12;
        row[0] = 1.0f;
        row[3] = txBase + static_cast<float>(bone) * txStep;
        row[5] = 1.0f;
        row[10] = 1.0f;
    }
    return palette;
}

float SkinVertexX(const std::array<float, GPU_MAX_BONES * 12>& gpuRows, int boneIndex, float localX)
{
    const float* row = gpuRows.data() + boneIndex * 12;
    return row[0] * localX + row[3];
}

void CheckIdentityBoneSlot(const std::array<float, GPU_MAX_BONES * 12>& gpuRows, int boneIndex)
{
    const float* row = gpuRows.data() + boneIndex * 12;
    for (int j = 0; j < 12; ++j)
    {
        const float expected = (j == 0 || j == 5 || j == 10) ? 1.0f : 0.0f;
        CHECK(row[j] == doctest::Approx(expected));
    }
}

}  // namespace

namespace RHI
{

BufferHandle CreateUniformBlock(size_t sizeBytes, int bindingSlot)
{
    g_FakeRhi.createCount++;
    g_FakeRhi.lastBindingSlot = bindingSlot;
    g_FakeRhi.lastUploadSizeBytes = sizeBytes;
    g_FakeRhi.activeHandleId = g_FakeRhi.nextHandleId++;
    g_FakeRhi.gpuBuffer.fill(0.0f);
    return BufferHandle{g_FakeRhi.activeHandleId};
}

void UpdateUniformBlock(BufferHandle handle, const void* data, size_t sizeBytes)
{
    if (!handle.IsValid() || handle.id != g_FakeRhi.activeHandleId || !data)
        return;
    g_FakeRhi.updateCount++;
    g_FakeRhi.lastUploadSizeBytes = sizeBytes;
    const size_t copyBytes = sizeBytes < sizeof(g_FakeRhi.gpuBuffer) ? sizeBytes : sizeof(g_FakeRhi.gpuBuffer);
    std::memcpy(g_FakeRhi.gpuBuffer.data(), data, copyBytes);
}

void DestroyUniformBlock(BufferHandle handle)
{
    if (!handle.IsValid())
        return;
    g_FakeRhi.destroyCount++;
    if (handle.id == g_FakeRhi.activeHandleId)
    {
        g_FakeRhi.activeHandleId = 0;
        g_FakeRhi.gpuBuffer.fill(0.0f);
    }
}

}  // namespace RHI

TEST_CASE("BoneUBO destroy and recreate invalidates cached pointer and version")
{
    ScopedBoneUBOFixture fixture;
    BonePalette palette = MakeTranslationPalette(100.0f, 0.0f);

    BoneUBO::Instance().UploadBones(palette.data(), 20, 7u);
    CHECK(g_FakeRhi.createCount == 1);
    CHECK(g_FakeRhi.updateCount == 2);  // Create identity upload + UploadBones upload
    CHECK(std::fabs(SkinVertexX(g_FakeRhi.gpuBuffer, 0, 0.0f) - 100.0f) == doctest::Approx(0.0f));

    // Destroy simulates GL/RHI context loss; same (ptr, version, numBones) must re-upload.
    BoneUBO::Instance().Destroy();
    CHECK_FALSE(BoneUBO::Instance().IsCreated());
    CHECK(g_FakeRhi.destroyCount == 1);

    BoneUBO::Instance().UploadBones(palette.data(), 20, 7u);
    CHECK(BoneUBO::Instance().IsCreated());
    CHECK(g_FakeRhi.createCount == 2);
    CHECK(g_FakeRhi.updateCount == 4);  // Recreate identity upload + re-uploaded pose
    const float poseError = std::fabs(SkinVertexX(g_FakeRhi.gpuBuffer, 0, 0.0f) - 100.0f);
    CHECK(poseError == doctest::Approx(0.0f));
}

TEST_CASE("BoneUBO grow from 20 to 80 bones with same pointer and version uploads new bones")
{
    ScopedBoneUBOFixture fixture;
    BonePalette palette = MakeTranslationPalette(100.0f, 1.0f);  // bone 50 has tx = 150.0f

    BoneUBO::Instance().UploadBones(palette.data(), 20, 11u);
    CheckIdentityBoneSlot(g_FakeRhi.gpuBuffer, 50);

    // Growing numBones with identical (ptr, version) must miss cache and upload [20..80).
    BoneUBO::Instance().UploadBones(palette.data(), 80, 11u);
    CHECK(g_FakeRhi.updateCount == 3);
    const float bone50Error = std::fabs(SkinVertexX(g_FakeRhi.gpuBuffer, 50, 0.0f) - 150.0f);
    CHECK(bone50Error == doctest::Approx(0.0f));
    CheckIdentityBoneSlot(g_FakeRhi.gpuBuffer, 80);
}

TEST_CASE("BoneUBO shrink from 80 to 20 bones restores identity matrices in shrunk tail")
{
    ScopedBoneUBOFixture fixture;
    BonePalette palette = MakeTranslationPalette(100.0f, 1.0f);  // bone 50 has tx = 150.0f

    BoneUBO::Instance().UploadBones(palette.data(), 80, 21u);
    CHECK(SkinVertexX(g_FakeRhi.gpuBuffer, 50, 0.0f) == doctest::Approx(150.0f));

    // Shrinking numBones must reset [20..80) back to identity so tail bones never leak stale pose.
    BoneUBO::Instance().UploadBones(palette.data(), 20, 22u);
    CHECK(g_FakeRhi.updateCount == 3);
    const float tailLeakError = std::fabs(SkinVertexX(g_FakeRhi.gpuBuffer, 50, 0.0f) - 0.0f);
    CHECK(tailLeakError == doctest::Approx(0.0f));
    for (int bone = 20; bone < 80; ++bone)
        CheckIdentityBoneSlot(g_FakeRhi.gpuBuffer, bone);
}

TEST_CASE("BoneUBO preserves fast-path cache skip, clamps bone count, and ignores invalid inputs")
{
    ScopedBoneUBOFixture fixture;
    BonePalette palette = MakeTranslationPalette(50.0f, 2.0f);

    // Repeated same (ptr, version, clampedNumBones) hits fast path.
    BoneUBO::Instance().UploadBones(palette.data(), GPU_MAX_BONES + 50, 31u);
    CHECK(g_FakeRhi.updateCount == 2);
    CHECK(g_FakeRhi.lastUploadSizeBytes == sizeof(BonePalette));

    BoneUBO::Instance().UploadBones(palette.data(), GPU_MAX_BONES, 31u);
    CHECK(g_FakeRhi.updateCount == 2);  // Clamped count matches -> cache hit

    BoneUBO::Instance().UploadBones(palette.data(), GPU_MAX_BONES + 123, 31u);
    CHECK(g_FakeRhi.updateCount == 2);  // Clamped count matches -> cache hit

    // Invalid inputs must not trigger uploads or mutate cache state.
    BoneUBO::Instance().UploadBones(nullptr, 20, 32u);
    BoneUBO::Instance().UploadBones(palette.data(), 0, 32u);
    BoneUBO::Instance().UploadBones(palette.data(), -5, 32u);
    CHECK(g_FakeRhi.updateCount == 2);

    // Original cached tuple still hits fast path after invalid calls.
    BoneUBO::Instance().UploadBones(palette.data(), GPU_MAX_BONES, 31u);
    CHECK(g_FakeRhi.updateCount == 2);
}

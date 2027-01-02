// Standalone C++20 regression tests for BMD indexed mesh batch splitting (OMU-13).
#include "Render/Models/BMDMeshBatch.h"

#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

namespace
{
constexpr int kRenderTexture = 0x00000002;
constexpr int kRenderChrome = 0x00000004;
constexpr int kRenderBright = 0x00000040;
constexpr int kRenderDark = 0x00000080;
constexpr int kRenderExtra = 0x00000100;
constexpr int kRenderNoDepth = 0x00002000;
constexpr int kAllowedTexturedFlags =
    kRenderTexture | kRenderNoDepth | kRenderExtra | kRenderBright | kRenderDark;
constexpr int kBitmapHide = 9999;

struct SyntheticMesh
{
    short Texture = 0;
    const void* m_csTScript = nullptr;
};

struct BatchRange
{
    int start = 0;
    int end = 0;

    bool operator==(const BatchRange&) const = default;
};

bool Check(bool condition, const char* message)
{
    if (!condition)
        std::fprintf(stderr, "BMD mesh batch contract: %s\n", message);
    return condition;
}

int ResolveTexture(std::uint32_t source, int overrideTexture)
{
    const int base = static_cast<int>(source);
    if (base == kBitmapHide)
        return kBitmapHide;
    return overrideTexture != -1 ? overrideTexture : base;
}

std::vector<BatchRange> CollectBatches(const std::vector<SyntheticMesh>& meshes,
                                       const std::vector<std::uint32_t>& indexTexture,
                                       int blendMeshIndex, int hiddenMesh = -1, int streamMesh = -1,
                                       int renderFlags = kRenderTexture, int explicitTexture = -1,
                                       const std::vector<bool>* indexedMask = nullptr)
{
    std::vector<BatchRange> ranges;
    const int meshCount = static_cast<int>(meshes.size());
    for (int i = 0; i < meshCount; ++i)
    {
        if (i == hiddenMesh)
            continue;
        if (meshes[i].m_csTScript != nullptr)
        {
            ranges.push_back({i, i + 1});
            continue;
        }
        const Render::Models::MeshBatchQuery query{
            i,
            meshCount,
            renderFlags,
            kRenderTexture,
            kAllowedTexturedFlags,
            blendMeshIndex,
            hiddenMesh,
            streamMesh,
            explicitTexture,
            kBitmapHide,
            true,
        };
        const int end = Render::Models::FindIndexedMeshBatchEnd(
            meshes.data(),
            indexTexture.data(),
            query,
            [indexedMask](int candidate) {
                return !indexedMask || (*indexedMask)[static_cast<std::size_t>(candidate)];
            },
            ResolveTexture);
        ranges.push_back({i, end});
        i = end - 1;
    }
    return ranges;
}

bool SharedTextureSplitsOnScrollingMeshIndex()
{
    const std::vector<SyntheticMesh> meshes{{0, nullptr}, {0, nullptr}};
    const std::vector<std::uint32_t> textures{100u, 200u};

    const auto split = CollectBatches(meshes, textures, /*blendMeshIndex=*/1);
    const std::vector<BatchRange> expectedSplit{{0, 1}, {1, 2}};
    if (!Check(split == expectedSplit,
               "Meshes=[{tex:0},{tex:0}] with blendMeshIndex=1 must split into [0,1) and [1,2)"))
        return false;

    const auto merged = CollectBatches(meshes, textures, /*blendMeshIndex=*/-1);
    const std::vector<BatchRange> expectedMerged{{0, 2}};
    return Check(merged == expectedMerged,
                 "Meshes=[{tex:0},{tex:0}] with blendMeshIndex=-1 must still merge into [0,2)");
}

bool BaseScrollingMeshDoesNotAbsorbFollowingMesh()
{
    const std::vector<SyntheticMesh> meshes{{0, nullptr}, {0, nullptr}, {0, nullptr}};
    const std::vector<std::uint32_t> textures{100u, 200u, 300u};

    const auto middleScroll = CollectBatches(meshes, textures, /*blendMeshIndex=*/1);
    const std::vector<BatchRange> expectedMiddle{{0, 1}, {1, 2}, {2, 3}};
    if (!Check(middleScroll == expectedMiddle,
               "scrolling mesh 1 with shared texture 0 must not absorb mesh 2"))
        return false;

    const std::vector<SyntheticMesh> sharedSlot2{{2, nullptr}, {2, nullptr}, {2, nullptr}};
    const auto headScroll = CollectBatches(sharedSlot2, textures, /*blendMeshIndex=*/0);
    const std::vector<BatchRange> expectedHead{{0, 1}, {1, 3}};
    return Check(headScroll == expectedHead,
                 "scrolling mesh 0 with shared texture 2 must isolate [0,1) while [1,3) merges");
}

bool LegacyTextureSlotAndGuardsRemainIntact()
{
    // Mesh 0 and 1 reference texture slot 2, while blendMeshIndex=2 (texture-slot match).
    const std::vector<SyntheticMesh> slotMatch{{2, nullptr}, {2, nullptr}, {0, nullptr}};
    const std::vector<std::uint32_t> textures{100u, 100u, 100u};
    const auto slotBatches = CollectBatches(slotMatch, textures, /*blendMeshIndex=*/2);
    const std::vector<BatchRange> expectedSlot{{0, 1}, {1, 2}, {2, 3}};
    if (!Check(slotBatches == expectedSlot,
               "legacy base/candidate Texture == blendMeshIndex check must still split batches"))
        return false;

    // blendMeshIndex <= -2 forces per-mesh draws.
    const std::vector<SyntheticMesh> pair{{0, nullptr}, {0, nullptr}};
    const auto fullBlend = CollectBatches(pair, textures, /*blendMeshIndex=*/-2);
    if (!Check(fullBlend == std::vector<BatchRange>{{0, 1}, {1, 2}},
               "blendMeshIndex <= -2 must keep meshes unmerged"))
        return false;

    // Scripted mesh and non-textured flags prevent merging.
    const int scriptTag = 1;
    const std::vector<SyntheticMesh> scripted{{0, nullptr}, {0, &scriptTag}, {0, nullptr}};
    const auto scriptedBatches = CollectBatches(scripted, textures, /*blendMeshIndex=*/-1);
    if (!Check(scriptedBatches == std::vector<BatchRange>{{0, 1}, {1, 2}, {2, 3}},
               "scripted mesh must terminate batch extension"))
        return false;

    const auto chromeBatches =
        CollectBatches(pair, textures, /*blendMeshIndex=*/-1, -1, -1, kRenderTexture | kRenderChrome);
    return Check(chromeBatches == std::vector<BatchRange>{{0, 1}, {1, 2}},
                 "non-batchable render flags must keep meshes unmerged");
}

bool StreamHiddenAndIndexedGuardsRemainIntact()
{
    const std::vector<SyntheticMesh> meshes{{0, nullptr}, {0, nullptr}, {0, nullptr}};
    const std::vector<std::uint32_t> textures{100u, 100u, 100u};

    const auto streamBatches = CollectBatches(meshes, textures, -1, -1, /*streamMesh=*/1);
    if (!Check(streamBatches == std::vector<BatchRange>{{0, 1}, {1, 2}, {2, 3}},
               "streamMesh must split batches"))
        return false;

    const auto hiddenBatches = CollectBatches(meshes, textures, -1, /*hiddenMesh=*/1, -1);
    if (!Check(hiddenBatches == std::vector<BatchRange>{{0, 1}, {2, 3}},
               "hiddenMesh must terminate batch extension"))
        return false;

    const std::vector<bool> indexedMask{true, false, true};
    const auto maskBatches =
        CollectBatches(meshes, textures, -1, -1, -1, kRenderTexture, -1, &indexedMask);
    return Check(maskBatches == std::vector<BatchRange>{{0, 1}, {1, 2}, {2, 3}},
                 "non-indexed candidate must terminate batch extension");
}
} // namespace

int main()
{
    const bool ok = SharedTextureSplitsOnScrollingMeshIndex() &&
                    BaseScrollingMeshDoesNotAbsorbFollowingMesh() &&
                    LegacyTextureSlotAndGuardsRemainIntact() &&
                    StreamHiddenAndIndexedGuardsRemainIntact();
    return ok ? 0 : 1;
}

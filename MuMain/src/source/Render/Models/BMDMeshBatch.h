// 职责：判定索引化 BMD 网格可合并绘制的连续范围终点。
// 入口：FindIndexedMeshBatchEnd。
// 上游：ZzzBMD.cpp 中的 BMD::FindMeshBatchEnd。
// 下游：BMD::RenderBody 将 [meshIndex, end) 交给 BMD::RenderMeshRange。
// 不变量：按网格索引或纹理槽命中的 blendMesh、流式网格、隐藏网格与脚本网格均不跨批合并。
#pragma once

namespace Render::Models
{
struct MeshBatchQuery
{
    int meshIndex = 0;
    int numMeshes = 0;
    int renderFlags = 0;
    int requiredTextureFlag = 0;
    int allowedBatchFlags = 0;
    int blendMeshIndex = -1;
    int hiddenMesh = -1;
    int streamMesh = -1;
    int explicitTextureIndex = -1;
    int hideTextureIndex = 0;
    bool shaderReady = false;
};

template <typename Mesh, typename TextureSlot, typename CanDrawFn, typename ResolveTextureFn>
inline int FindIndexedMeshBatchEnd(const Mesh* meshes, const TextureSlot* indexTexture,
                                   const MeshBatchQuery& query, CanDrawFn&& canDrawIndexed,
                                   ResolveTextureFn&& resolveTexture)
{
    int end = query.meshIndex + 1;
    // Only contiguous unscripted textured draws can merge. Preserve primitive order
    // for alpha testing, partial opacity, additive/subtractive passes, and UV scroll.
    if (query.meshIndex < 0 || query.meshIndex >= query.numMeshes ||
        !(query.renderFlags & query.requiredTextureFlag) ||
        (query.renderFlags & ~query.allowedBatchFlags) || !meshes || !indexTexture ||
        !query.shaderReady || !canDrawIndexed(query.meshIndex) ||
        query.meshIndex == query.streamMesh || query.meshIndex == query.blendMeshIndex ||
        query.blendMeshIndex <= -2)
        return end;

    const auto base = meshes[query.meshIndex].Texture;
    if (base < 0 || base >= query.numMeshes || base == query.blendMeshIndex)
        return end;

    const int texture = resolveTexture(indexTexture[base], query.explicitTextureIndex);
    if (texture == query.hideTextureIndex)
        return end;

    for (; end < query.numMeshes; ++end)
    {
        const auto& candidate = meshes[end];
        if (end == query.hiddenMesh || end == query.streamMesh || end == query.blendMeshIndex ||
            candidate.m_csTScript || candidate.Texture < 0 || candidate.Texture >= query.numMeshes ||
            candidate.Texture == query.blendMeshIndex ||
            resolveTexture(indexTexture[candidate.Texture], query.explicitTextureIndex) != texture ||
            !canDrawIndexed(end))
            break;
    }
    return end;
}
} // namespace Render::Models

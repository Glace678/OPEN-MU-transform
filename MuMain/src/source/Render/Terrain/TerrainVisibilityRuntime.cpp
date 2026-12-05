// 职责：维护本帧视锥、CPU/GPU 高度包络以及光照块的可见性记忆。
// 入口：VisitTiles、SnapshotUploadedHeights、TerrainLightChunkMayDraw。
// 上游：ZzzLodTerrain 的地形编辑、VBO 重建和相机矩阵更新。
// 下游：TerrainVisibility 进行包络裁剪；上传过滤复用同一视锥。
// 不变量：块边界共享顶点；光照上传检查相邻四块，透明遍历顺序不变。
#include "stdafx.h"

#include "TerrainVisibilityRuntime.h"
#include "ZzzLodTerrain.h"
#include "Render/Core/GlobalUBO.h"

extern GLuint g_VBO_TerrainPosition;
extern float g_fSpecialHeight;

namespace Render::Terrain::VisibilityRuntime
{
namespace
{
static_assert(TerrainVisibility::VertexSide == TERRAIN_SIZE);
TerrainVisibility s_TerrainVisibility;
Camera::ClipFrustum s_RenderFrustum;
std::array<signed char, TerrainVisibility::ChunksPerSide * TerrainVisibility::ChunksPerSide> s_LightChunkVisibility;
bool s_FilterTerrainLightUploads = false;
HeightGrid s_UploadedTerrainHeights;
}

TerrainVisibility& Envelopes() { return s_TerrainVisibility; }
const Camera::ClipFrustum& Frustum() { return s_RenderFrustum; }
float SpecialHeight() { return g_fSpecialHeight; }

HeightsToSample SourceHeights()
{
    return {BackTerrainHeight, s_UploadedTerrainHeights.data(), TerrainWall, g_VBO_TerrainPosition != 0};
}

void SnapshotUploadedHeights()
{
    std::copy_n(BackTerrainHeight, s_UploadedTerrainHeights.size(), s_UploadedTerrainHeights.begin());
    InvalidateAll();
}

void InvalidateAll() { s_TerrainVisibility.InvalidateAll(); }

void InvalidateVertex(int column, int row)
{
    s_TerrainVisibility.InvalidateVertex(column, row);
}

void BeginLightUpload(bool filter)
{
    s_LightChunkVisibility.fill(-1);
    s_FilterTerrainLightUploads = filter;
}

void EndLightUpload() { s_FilterTerrainLightUploads = false; }

void UpdateRenderFrustum()
{
    const auto& matrices = GlobalUBO::Instance();
    s_RenderFrustum.Build(matrices.GetProj(), matrices.GetView());
}

bool LightChunkMayDraw(int chunkX, int chunkY)
{
    if (!s_FilterTerrainLightUploads)
        return true;

    const auto heights = SourceHeights();
    constexpr int chunks = TerrainVisibility::ChunksPerSide;
    // A chunk-aligned vertex span includes the first row/column, which is
    // also used by the preceding terrain tiles. Test all four owners.
    for (int cy = std::max(0, chunkY - 1); cy <= chunkY; ++cy)
        for (int cx = std::max(0, chunkX - 1); cx <= chunkX; ++cx)
        {
            auto& cached = s_LightChunkVisibility[cy * chunks + cx];
            if (cached < 0)
            {
                auto mask = Camera::ClipFrustum::AllPlanes;
                cached = s_TerrainVisibility.TestChunk(s_RenderFrustum, cx, cy, TERRAIN_SCALE, g_fSpecialHeight,
                                                        {}, heights, mask);
            }
            if (cached)
                return true;
        }
    return false;
}

}

bool TerrainLightChunkMayDraw(int chunkX, int chunkY)
{
    return Render::Terrain::VisibilityRuntime::LightChunkMayDraw(chunkX, chunkY);
}

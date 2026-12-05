// 职责：维护本帧视锥、CPU/GPU 高度包络以及光照块的可见性记忆。
// 入口：VisitTiles、SnapshotUploadedHeights、TerrainLightChunkMayDraw。
// 上游：ZzzLodTerrain 的地形编辑、VBO 重建和相机矩阵更新。
// 下游：TerrainVisibility 进行包络裁剪；上传过滤复用同一视锥。
// 不变量：块边界共享顶点；光照上传检查相邻四块，透明遍历顺序不变。
#pragma once

#include "TerrainVisibility.h"
#include "TerrainConstants.h"

#include <array>

namespace Render::Terrain::VisibilityRuntime
{
using HeightGrid = std::array<float, TerrainVisibility::VertexSide * TerrainVisibility::VertexSide>;

struct HeightsToSample
{
    const float* cpu;
    const float* uploaded;
    const unsigned short* wall;
    bool hasUploadedHeights;

    TerrainVisibility::Heights operator()(int x, int y) const
    {
        const int index = y * TerrainVisibility::VertexSide + x;
        TerrainVisibility::Heights heights;
        heights.Add(cpu[index]);
        if (hasUploadedHeights)
            heights.Add(uploaded[index]);
        heights.special = (wall[index] & TW_HEIGHT) != 0;
        return heights;
    }
};

TerrainVisibility& Envelopes();
const Camera::ClipFrustum& Frustum();
HeightsToSample SourceHeights();
float SpecialHeight();
void UpdateRenderFrustum();
void SnapshotUploadedHeights();
void InvalidateAll();
void InvalidateVertex(int column, int row);
void BeginLightUpload(bool filter);
void EndLightUpload();

template <class Draw>
void VisitTiles(const TerrainVisibility::Padding& padding, const Draw& draw)
{
    const auto heights = SourceHeights();
    Envelopes().Visit(Frustum(), TERRAIN_SCALE, SpecialHeight(), padding, heights, draw);
}
}

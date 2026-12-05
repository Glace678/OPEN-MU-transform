// 职责：在 CPU 地形网格记录动态光、恢复前帧并追踪双缓冲上传范围。
// 入口：InitTerrainLight、CreateTerrainLight、AddTerrainLight、PendingLight。
// 上游：地图装载、地形编辑和固定步长特效重放。
// 下游：ZzzLodTerrain 按可见块使用每个 VBO 自己的脏范围。
// 不变量：恢复不受相机筛选；离屏 GPU 数据保持待更新。
#pragma once

#include "TerrainLightGrid.h"

namespace Render::Terrain::Lighting
{
void ResetPending();
DirtyGrid& PendingLight(int bufferIndex);
}

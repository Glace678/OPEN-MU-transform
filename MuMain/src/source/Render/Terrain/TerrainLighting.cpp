// 职责：在 CPU 地形网格记录动态光、恢复前帧并追踪双缓冲上传范围。
// 入口：InitTerrainLight、CreateTerrainLight、AddTerrainLight、PendingLight。
// 上游：地图装载、地形编辑和固定步长特效重放。
// 下游：ZzzLodTerrain 按可见块使用每个 VBO 自己的脏范围。
// 不变量：恢复不受相机筛选；离屏 GPU 数据保持待更新。
#include "stdafx.h"

#include "TerrainLighting.h"
#include "ZzzLodTerrain.h"
#include "Render/Effects/EffectStep.h"
#include "Engine/Object/ZzzInfomation.h"
#include "World/MapInfra/MapManager.h"

#include <cstring>

extern vec3_t TerrainNormal[TERRAIN_SIZE * TERRAIN_SIZE];
extern bool ActiveTerrain;

namespace
{
namespace Lighting = Render::Terrain::Lighting;
static_assert(Lighting::DirtyGrid::Side == TERRAIN_SIZE);
Lighting::DirtyGrid s_RestoreLight;
Lighting::DirtyGrid s_PendingLight[2];

void MarkUpload(int y, int x, int n)
{
    for (auto& pending : s_PendingLight) pending.Mark(y, x, n);
}

void MarkDynamicLight(int y, int x, int n)
{
    s_RestoreLight.Mark(y, x, n);
    MarkUpload(y, x, n);
}

void SelectTerrainSunVector(vec3_t out)
{
    if (gMapManager.InBattleCastle())
    {
        Vector(0.5f, -1.f, 1.f, out);
    }
    else
    {
        Vector(0.5f, -0.5f, 0.5f, out);
    }
}

void RebuildBakedLight()
{
    ++Render::Effects::Step::mapGeneration;
    std::memcpy(PrimaryTerrainLight, BackTerrainLight, TERRAIN_SIZE * TERRAIN_SIZE * sizeof(vec3_t));
    s_RestoreLight = {};
    for (auto& pending : s_PendingLight) pending.MarkAll();
}
}

void CreateTerrainLight()
{
    vec3_t Light;
    SelectTerrainSunVector(Light);
    for (int y = 0; y < TERRAIN_SIZE; y++)
    {
        for (int x = 0; x < TERRAIN_SIZE; x++)
        {
            int   Index      = TERRAIN_INDEX(x, y);
            float Luminosity = DotProduct(TerrainNormal[Index], Light) + 0.5f;
            if (Luminosity < 0.f)
                Luminosity = 0.f;
            else if (Luminosity > 1.f)
                Luminosity = 1.f;
            for (int i = 0; i < 3; i++)
            {
                BackTerrainLight[Index][i] = TerrainLight[Index][i] * Luminosity;
            }
        }
    }
    RebuildBakedLight();
}

void CreateTerrainLight_Part(int xi, int yi)
{
    if (xi > TERRAIN_SIZE - 4)
        xi = TERRAIN_SIZE - 4;
    else if (xi < 4)
        xi = 4;

    if (yi > TERRAIN_SIZE - 4)
        yi = TERRAIN_SIZE - 4;
    else if (yi < 4)
        yi = 4;

    vec3_t Light;
    SelectTerrainSunVector(Light);
    for (int y = yi - 4; y < yi + 4; y++)
    {
        for (int x = xi - 4; x < xi + 4; x++)
        {
            int   Index      = TERRAIN_INDEX(x, y);
            float Luminosity = DotProduct(TerrainNormal[Index], Light) + 0.5f;
            if (Luminosity < 0.f)
                Luminosity = 0.f;
            else if (Luminosity > 1.f)
                Luminosity = 1.f;
            for (int i = 0; i < 3; i++)
            {
                const float baked             = TerrainLight[Index][i] * Luminosity;
                BackTerrainLight[Index][i]    = baked;
                PrimaryTerrainLight[Index][i] = baked;
            }
        }
        s_RestoreLight.Mark(y, xi - 4, 8);
        MarkUpload(y, xi - 4, 8);
    }
}

namespace
{
void PaintTerrainLight(float x, float y, vec3_t light, int range, vec3_t* buffer, Lighting::Clamp mode)
{
    if (buffer == PrimaryTerrainLight && Render::Effects::Step::recording)
    {
        using namespace Render::Effects::Step;
        const float pos[3] = {x, y, 0.f};
        Kind kind = Kind::SetLight;
        if (mode == Lighting::Clamp::Unit)
            kind = Kind::ClipLight;
        else if (mode == Lighting::Clamp::Positive)
            kind = Kind::AddLight;
        if (Record(kind, range, 0, 0.f, 0.f, pos, light)) return;
    }
    auto dirty = [buffer](int row, int start, int count) {
        if (buffer == PrimaryTerrainLight) MarkDynamicLight(row, start, count);
    };
    Lighting::Paint(x / TERRAIN_SCALE, y / TERRAIN_SCALE, light, range, buffer, mode, dirty);
}
}

void SetTerrainLight(float x, float y, vec3_t light, int range, vec3_t* buffer)
{
    PaintTerrainLight(x, y, light, range, buffer, Lighting::Clamp::None);
}

void AddTerrainLight(float x, float y, vec3_t light, int range, vec3_t* buffer)
{
    PaintTerrainLight(x, y, light, range, buffer, Lighting::Clamp::Positive);
}

void AddTerrainLightClip(float x, float y, vec3_t light, int range, vec3_t* buffer)
{
    PaintTerrainLight(x, y, light, range, buffer, Lighting::Clamp::Unit);
}

void RequestTerrainLight(float xf, float yf, vec3_t Light)
{
    if (SceneFlag == SERVER_LIST_SCENE || SceneFlag == WEBZEN_SCENE || SceneFlag == LOADING_SCENE ||
        ActiveTerrain == false)
    {
        Vector(0.f, 0.f, 0.f, Light);
        return;
    }

    xf     = xf / TERRAIN_SCALE;
    yf     = yf / TERRAIN_SCALE;
    int xi = (int)xf;
    int yi = (int)yf;
    if (xi < 0 || yi < 0 || xi > TERRAIN_SIZE_MASK - 1 || yi > TERRAIN_SIZE_MASK - 1)
    {
        Vector(0.f, 0.f, 0.f, Light);
        return;
    }
    int   Index1 = ((xi) + (yi)*TERRAIN_SIZE);
    int   Index2 = ((xi + 1) + (yi)*TERRAIN_SIZE);
    int   Index3 = ((xi + 1) + (yi + 1) * TERRAIN_SIZE);
    int   Index4 = ((xi) + (yi + 1) * TERRAIN_SIZE);
    float xd     = xf - (float)xi;
    float yd     = yf - (float)yi;
    for (int i = 0; i < 3; i++)
    {
        float left =
            PrimaryTerrainLight[Index1][i] + (PrimaryTerrainLight[Index4][i] - PrimaryTerrainLight[Index1][i]) * yd;
        float right =
            PrimaryTerrainLight[Index2][i] + (PrimaryTerrainLight[Index3][i] - PrimaryTerrainLight[Index2][i]) * yd;
        Light[i] = (left + (right - left) * xd);
    }
}

void InitTerrainLight()
{
    // Restore last frame's actual footprint, even outside the new camera bounds:
    // off-screen CPU samplers and later camera cuts must not see old light.
    s_RestoreLight.Consume(Lighting::AllChunks, [](int first, int n) {
        std::memcpy(PrimaryTerrainLight[first], BackTerrainLight[first], n * sizeof(vec3_t));
        while (n)
        {
            const int x = first % TERRAIN_SIZE;
            const int span = std::min(n, TERRAIN_SIZE - x);
            MarkUpload(first / TERRAIN_SIZE, x, span);
            first += span;
            n -= span;
        }
    });
}

namespace Render::Terrain::Lighting
{
void ResetPending()
{
    for (auto& pending : s_PendingLight)
        pending = {};
}

DirtyGrid& PendingLight(int bufferIndex)
{
    return s_PendingLight[bufferIndex];
}
}

// Purpose: evaluate terrain heights, normals and LOD interpolation.
// Entry points: RequestTerrainHeight, CreateTerrainNormal and PrefixTerrainHeight.
// Collaborators: terrain grid and culling runtime.
// Invariant: public terrain sampling and normal interfaces remain stable.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainVisibilityRuntime.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/MapManager.h"
#include <algorithm>
#include <cmath>

void CreateTerrainNormal()
{
    for (int y = 0; y < TERRAIN_SIZE; y++)
    {
        for (int x = 0; x < TERRAIN_SIZE; x++)
        {
            int    Index = TERRAIN_INDEX(x, y);
            vec3_t v1, v2, v3, v4;
            Vector((x * TERRAIN_SCALE), (y * TERRAIN_SCALE), BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, y)], v4);
            Vector(((x + 1) * TERRAIN_SCALE), (y * TERRAIN_SCALE), BackTerrainHeight[TERRAIN_INDEX_REPEAT((x + 1), y)],
                   v1);
            Vector(((x + 1) * TERRAIN_SCALE), ((y + 1) * TERRAIN_SCALE),
                   BackTerrainHeight[TERRAIN_INDEX_REPEAT((x + 1), (y + 1))], v2);
            Vector((x * TERRAIN_SCALE), ((y + 1) * TERRAIN_SCALE), BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, (y + 1))],
                   v3);
            vec3_t face_normal;
            FaceNormalize(v1, v2, v3, face_normal);
            VectorAdd(TerrainNormal[Index], face_normal, TerrainNormal[Index]);
            FaceNormalize(v3, v4, v1, face_normal);
            VectorAdd(TerrainNormal[Index], face_normal, TerrainNormal[Index]);
        }
    }
}

void CreateTerrainNormal_Part(int xi, int yi)
{
    // Clamp xi and yi to ensure they are within valid range
    constexpr int normalPatchRadiusTiles = 4;
    xi = std::clamp(xi, normalPatchRadiusTiles, TERRAIN_SIZE - normalPatchRadiusTiles);
    yi = std::clamp(yi, normalPatchRadiusTiles, TERRAIN_SIZE - normalPatchRadiusTiles);
    for (int y = yi - 4; y < yi + 4; y++)
    {
        for (int x = xi - 4; x < xi + 4; x++)
        {
            int    Index = TERRAIN_INDEX(x, y);
            vec3_t v1, v2, v3, v4;
            Vector((x * TERRAIN_SCALE), (y * TERRAIN_SCALE), BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, y)], v4);
            Vector(((x + 1) * TERRAIN_SCALE), (y * TERRAIN_SCALE), BackTerrainHeight[TERRAIN_INDEX_REPEAT((x + 1), y)],
                   v1);
            Vector(((x + 1) * TERRAIN_SCALE), ((y + 1) * TERRAIN_SCALE),
                   BackTerrainHeight[TERRAIN_INDEX_REPEAT((x + 1), (y + 1))], v2);
            Vector((x * TERRAIN_SCALE), ((y + 1) * TERRAIN_SCALE), BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, (y + 1))],
                   v3);
            vec3_t face_normal;
            FaceNormalize(v1, v2, v3, face_normal);
            VectorAdd(TerrainNormal[Index], face_normal, TerrainNormal[Index]);
            FaceNormalize(v3, v4, v1, face_normal);
            VectorAdd(TerrainNormal[Index], face_normal, TerrainNormal[Index]);
        }
    }
}

float RequestTerrainHeight(float xf, float yf)
{
    if (SceneFlag == SERVER_LIST_SCENE || SceneFlag == WEBZEN_SCENE || SceneFlag == LOADING_SCENE)
        return 0.0f;
    if (xf < 0.0f || yf < 0.0f)
        return 0.0f;

    xf /= TERRAIN_SCALE;
    yf /= TERRAIN_SCALE;

    unsigned int Index = TERRAIN_INDEX(xf, yf);

    if (Index >= TERRAIN_SIZE * TERRAIN_SIZE)
        return g_fSpecialHeight;

    if ((TerrainWall[Index] & TW_HEIGHT) == TW_HEIGHT)
        return g_fSpecialHeight;

    int          xi     = static_cast<int>(xf);
    int          yi     = static_cast<int>(yf);
    float        xd     = xf - static_cast<float>(xi);
    float        yd     = yf - static_cast<float>(yi);
    unsigned int Index1 = TERRAIN_INDEX_REPEAT(xi, yi);
    unsigned int Index2 = TERRAIN_INDEX_REPEAT(xi, yi + 1);
    unsigned int Index3 = TERRAIN_INDEX_REPEAT(xi + 1, yi);
    unsigned int Index4 = TERRAIN_INDEX_REPEAT(xi + 1, yi + 1);

    if (Index1 >= TERRAIN_SIZE * TERRAIN_SIZE || Index2 >= TERRAIN_SIZE * TERRAIN_SIZE ||
        Index3 >= TERRAIN_SIZE * TERRAIN_SIZE || Index4 >= TERRAIN_SIZE * TERRAIN_SIZE)
        return g_fSpecialHeight;

    float left  = BackTerrainHeight[Index1] + (BackTerrainHeight[Index2] - BackTerrainHeight[Index1]) * yd;
    float right = BackTerrainHeight[Index3] + (BackTerrainHeight[Index4] - BackTerrainHeight[Index3]) * yd;
    return left + (right - left) * xd;
}

void RequestTerrainNormal(float xf, float yf, vec3_t Normal)
{
    xf     = xf / TERRAIN_SCALE;
    yf     = yf / TERRAIN_SCALE;
    int xi = (int)xf;
    int yi = (int)yf;
    VectorCopy(TerrainNormal[TERRAIN_INDEX_REPEAT(xi, yi)], Normal);
}

void AddTerrainHeight(float xf, float yf, float Height, int Range, float* Buffer)
{
    auto rf = (float)Range;

    xf       = xf / TERRAIN_SCALE;
    yf       = yf / TERRAIN_SCALE;
    int  xi  = (int)xf;
    int  yi  = (int)yf;
    int  syi = yi - Range;
    int  eyi = yi + Range;
    auto syf = (float)(syi);
    for (; syi <= eyi; syi++, syf += 1.f)
    {
        int  sxi = xi - Range;
        int  exi = xi + Range;
        auto sxf = (float)(sxi);
        for (; sxi <= exi; sxi++, sxf += 1.f)
        {
            float xd = xf - sxf;
            float yd = yf - syf;
            float lf = (rf - sqrtf(xd * xd + yd * yd)) / rf;
            if (!(lf > 0.f))
                continue;
            Buffer[TERRAIN_INDEX_REPEAT(sxi, syi)] += Height * lf;
            if (Buffer == BackTerrainHeight)
            {
                const int column = sxi & TERRAIN_SIZE_MASK;
                const int row = syi & TERRAIN_SIZE_MASK;
                Render::Terrain::VisibilityRuntime::InvalidateVertex(column, row);
            }
        }
    }
}

namespace
{
float MeasureLodTileNormals(int x, int y)
{
    vec3_t NormalMin, NormalMax;
    NormalMin[0] = 1.f;
    NormalMin[1] = 1.f;
    NormalMin[2] = 1.f;
    NormalMax[0] = -1.f;
    NormalMax[1] = -1.f;
    NormalMax[2] = -1.f;
    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            vec3_t v1, v2, v3;
            Vector((x + j) * TERRAIN_SCALE, (y + i) * TERRAIN_SCALE,
                   BackTerrainHeight[TERRAIN_INDEX_REPEAT(x + j, y + i)], v1);
            Vector((x + j + 1) * TERRAIN_SCALE, (y + i) * TERRAIN_SCALE,
                   BackTerrainHeight[TERRAIN_INDEX_REPEAT(x + j + 1, y + i)], v2);
            Vector((x + j + 1) * TERRAIN_SCALE, (y + i + 1) * TERRAIN_SCALE,
                   BackTerrainHeight[TERRAIN_INDEX_REPEAT(x + j + 1, y + i + 1)], v3);

            int Index = TERRAIN_INDEX(x + j, y + i);
            FaceNormalize(v1, v2, v3, TerrainNormal[Index]);

            vec3_t* Normal = &TerrainNormal[Index];
            if (NormalMin[0] > (*Normal)[0])
                NormalMin[0] = (*Normal)[0];
            if (NormalMax[0] < (*Normal)[0])
                NormalMax[0] = (*Normal)[0];
            if (NormalMin[1] > (*Normal)[1])
                NormalMin[1] = (*Normal)[1];
            if (NormalMax[1] < (*Normal)[1])
                NormalMax[1] = (*Normal)[1];
            if (NormalMin[2] > (*Normal)[2])
                NormalMin[2] = (*Normal)[2];
            if (NormalMax[2] < (*Normal)[2])
                NormalMax[2] = (*Normal)[2];
        }
    }
    return maxf(maxf(absf(NormalMax[0] - NormalMin[0]), absf(NormalMax[1] - NormalMin[1])),
                       absf(NormalMax[2] - NormalMin[2]));
}
}

void CreateLodBuffer()
{
    for (int y = 0; y < TERRAIN_SIZE; y += 4)
    {
        for (int x = 0; x < TERRAIN_SIZE; x += 4)
        {
            const float Delta = MeasureLodTileNormals(x, y);
            if (DetailLowEnable == true)
            {
                LodBuffer[y / 4 * 64 + x / 4] = 4;
            }
            else
            {
                if (Delta >= 1.f)
                    LodBuffer[y / 4 * 64 + x / 4] = 1;
                else if (Delta >= 0.5f)
                    LodBuffer[y / 4 * 64 + x / 4] = 2;
                else
                    LodBuffer[y / 4 * 64 + x / 4] = 4;
                LodBuffer[y / 4 * 64 + x / 4] = 1;
            }
        }
    }
}

void InterpolationHeight(int lod, int x, int y, int xd, float* TerrainHeight)
{
    if (lod >= 4)
    {
        TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 2)] =
            (TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y)] + TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 4)]) *
            0.5f;
    }
    if (lod >= 2)
    {
        TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 1)] =
            (TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y)] + TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 2)]) *
            0.5f;
        TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 3)] =
            (TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 2)] + TerrainHeight[TERRAIN_INDEX_REPEAT(x + xd, y + 4)]) *
            0.5f;
    }
}

void InterpolationWidth(int lod, int x, int y, int yd, float* TerrainHeight)
{
    if (lod >= 4)
    {
        TerrainHeight[TERRAIN_INDEX_REPEAT(x + 2, y + yd)] =
            (TerrainHeight[TERRAIN_INDEX_REPEAT(x, y + yd)] + TerrainHeight[TERRAIN_INDEX_REPEAT(x + 4, y + yd)]) *
            0.5f;
    }
    if (lod >= 2)
    {
        TerrainHeight[TERRAIN_INDEX_REPEAT(x + 1, y + yd)] =
            (TerrainHeight[TERRAIN_INDEX_REPEAT(x, y + yd)] + TerrainHeight[TERRAIN_INDEX_REPEAT(x + 2, y + yd)]) *
            0.5f;
        TerrainHeight[TERRAIN_INDEX_REPEAT(x + 3, y + yd)] =
            (TerrainHeight[TERRAIN_INDEX_REPEAT(x + 2, y + yd)] + TerrainHeight[TERRAIN_INDEX_REPEAT(x + 4, y + yd)]) *
            0.5f;
    }
}

void InterpolationCross(int lod, int x, int y)
{
    BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, y)] =
        (BackTerrainHeight[TERRAIN_INDEX_REPEAT(x - lod, y)] + BackTerrainHeight[TERRAIN_INDEX_REPEAT(x + lod, y)] +
         BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, y - lod)] + BackTerrainHeight[TERRAIN_INDEX_REPEAT(x, y + lod)]) *
        0.25f;
}

void PrefixTerrainHeightEdge(int x, int y, int lod, float* TerrainHeight)
{
    if (lod >= LodBuffer[((y) & 63) * 64 + ((x - 1) & 63)])
        InterpolationHeight(lod, x * 4, y * 4, 0, TerrainHeight);
    if (lod >= LodBuffer[((y) & 63) * 64 + ((x + 1) & 63)])
        InterpolationHeight(lod, x * 4, y * 4, 4, TerrainHeight);
    if (lod >= LodBuffer[((y - 1) & 63) * 64 + ((x) & 63)])
        InterpolationWidth(lod, x * 4, y * 4, 0, TerrainHeight);
    if (lod >= LodBuffer[((y + 1) & 63) * 64 + ((x) & 63)])
        InterpolationWidth(lod, x * 4, y * 4, 4, TerrainHeight);
}

void PrefixTerrainHeight()
{
    Render::Terrain::VisibilityRuntime::InvalidateAll();
    for (int y = 0; y < 64; y++)
    {
        for (int x = 0; x < 64; x++)
        {
            int lod = LodBuffer[((y) & 63) * 64 + ((x) & 63)];
            PrefixTerrainHeightEdge(x, y, lod, BackTerrainHeight);
            if (lod < 2)
                continue;
            if (lod >= 4)
            {
                InterpolationHeight(lod, x * 4, y * 4, 2, BackTerrainHeight);
                InterpolationWidth(lod, x * 4, y * 4, 2, BackTerrainHeight);
            }
            InterpolationHeight(lod, x * 4, y * 4, 1, BackTerrainHeight);
            InterpolationWidth(lod, x * 4, y * 4, 1, BackTerrainHeight);
            InterpolationHeight(lod, x * 4, y * 4, 3, BackTerrainHeight);
            InterpolationWidth(lod, x * 4, y * 4, 3, BackTerrainHeight);
        }
    }
}

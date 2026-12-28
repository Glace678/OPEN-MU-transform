// Purpose: project bitmap decals onto terrain heights.
// Entry points: RenderTerrainBitmap and RenderTerrainAlphaBitmap.
// Collaborators: the terrain height grid and immediate renderer.
// Invariant: the texture transform and corner order match the legacy decals.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Shaders/PassthroughShader.h"
#include <GL/gl.h>
#include "Render/Sprites/GlobalBitmap.h"
#include "TerrainDecalBounds.h"
#include <algorithm>

namespace
{
const BITMAP_t* FindValidDecalBitmap(int texture)
{
    if (texture < 0)
        return nullptr;
    const BITMAP_t* bitmap = Bitmaps.FindTexture(static_cast<GLuint>(texture));
    if (!bitmap || !Render::Terrain::HasValidBitmapExtent(bitmap->Width, bitmap->Height))
        return nullptr;
    return bitmap;
}
}  // namespace

void RenderTerrainBitmapTile(float xf, float yf, float lodf, int lodi, vec3_t c[4], bool LightEnable, float Alpha,
                             float Height = 0.f, const float* FixedColor = nullptr)
{
    int xi = (int)xf;
    int yi = (int)yf;
    if (xi < 0 || yi < 0 || xi >= TERRAIN_SIZE_MASK || yi >= TERRAIN_SIZE_MASK)
        return;
    float TileScale = TERRAIN_SCALE * lodf;
    float sx        = xf * TERRAIN_SCALE;
    float sy        = yf * TERRAIN_SCALE;
    TerrainIndex1   = TERRAIN_INDEX(xi, yi);
    TerrainIndex2   = TERRAIN_INDEX(xi + lodi, yi);
    TerrainIndex3   = TERRAIN_INDEX(xi + lodi, yi + lodi);
    TerrainIndex4   = TERRAIN_INDEX(xi, yi + lodi);
    Vector(sx, sy, BackTerrainHeight[TerrainIndex1] + Height, TerrainVertex[0]);
    Vector(sx + TileScale, sy, BackTerrainHeight[TerrainIndex2] + Height, TerrainVertex[1]);
    Vector(sx + TileScale, sy + TileScale, BackTerrainHeight[TerrainIndex3] + Height, TerrainVertex[2]);
    Vector(sx, sy + TileScale, BackTerrainHeight[TerrainIndex4] + Height, TerrainVertex[3]);

    vec3_t Light[4];
    if (LightEnable)
    {
        VectorCopy(PrimaryTerrainLight[TerrainIndex1], Light[0]);
        VectorCopy(PrimaryTerrainLight[TerrainIndex2], Light[1]);
        VectorCopy(PrimaryTerrainLight[TerrainIndex3], Light[2]);
        VectorCopy(PrimaryTerrainLight[TerrainIndex4], Light[3]);
    }

    // IR::Begin() already binds PassthroughShader with SetUseTexture(true) internally - this is a
    // hot per-tile call (ground-decal effects, grass-adjacent tiling), avoid the redundant rebind.
    IR::Begin(GL_TRIANGLE_FAN);
    for (int i = 0; i < 4; i++)
    {
        if (LightEnable)
        {
            if (Alpha == 1.f)
                IR::Color3fv(Light[i]);
            else
                IR::Color4f(Light[i][0], Light[i][1], Light[i][2], Alpha);
        }
        else if (FixedColor)
        {
            // Legacy path relies on ambient glColor state set once by the caller before this
            // tile loop (RenderTerrainAlphaBitmap). IR::Begin() resets color to white each
            // call, so the caller must pass its intended tint through explicitly.
            IR::Color4f(FixedColor[0], FixedColor[1], FixedColor[2], Alpha);
        }
        IR::TexCoord2f(c[i][0], c[i][1]);
        IR::Vertex3fv(TerrainVertex[i]);
    }
    IR::End();
}

void RenderTerrainBitmap(int Texture, int mxi, int myi, float Rotation)
{
    const BITMAP_t* b = FindValidDecalBitmap(Texture);
    if (!b)
        return;

    glColor3f(1.f, 1.f, 1.f);

    vec3_t Angle;
    Vector(0.f, 0.f, Rotation, Angle);
    float Matrix[3][4];
    AngleMatrix(Angle, Matrix);

    BindTexture(Texture);
    const float TexScaleU = 64.f / b->Width;
    const float TexScaleV = 64.f / b->Height;
    for (float y = 0.f; y < b->Height / 64.f; y += 1.f)
    {
        for (float x = 0.f; x < b->Width / 64.f; x += 1.f)
        {
            vec3_t p1[4], p2[4];
            Vector((x)*TexScaleU, (y)*TexScaleV, 0.f, p1[0]);
            Vector((x + 1.f) * TexScaleU, (y)*TexScaleV, 0.f, p1[1]);
            Vector((x + 1.f) * TexScaleU, (y + 1.f) * TexScaleV, 0.f, p1[2]);
            Vector((x)*TexScaleU, (y + 1.f) * TexScaleV, 0.f, p1[3]);
            for (int i = 0; i < 4; i++)
            {
                p1[i][0] -= 0.5f;
                p1[i][1] -= 0.5f;
                VectorRotate(p1[i], Matrix, p2[i]);
                p2[i][0] += 0.5f;
                p2[i][1] += 0.5f;
            }
            RenderTerrainBitmapTile((float)mxi + x, (float)myi + y, 1.f, 1, p2, true, 1.f);
        }
    }
}

void RenderTerrainAlphaBitmap(int Texture, float xf, float yf, float SizeX, float SizeY, vec3_t Light, float Rotation,
                              float Alpha, float Height)
{
    if (!FindValidDecalBitmap(Texture))
        return;

    const auto transform =
        Render::Terrain::ComputeDecalTransform(xf / TERRAIN_SCALE, yf / TERRAIN_SCALE, SizeX, SizeY, Rotation);
    if (!transform)
        return;

    if (Alpha == 1.f)
        glColor3fv(Light);
    else
        glColor4f(Light[0], Light[1], Light[2], Alpha);

    BindTexture(Texture);
    const auto& bounds = transform->bounds;
    for (int tileOffsetY = bounds.minY; tileOffsetY <= bounds.maxY; ++tileOffsetY)
    {
        for (int tileOffsetX = bounds.minX; tileOffsetX <= bounds.maxX; ++tileOffsetX)
        {
            const auto uvs = Render::Terrain::ComputeDecalTileUvs(*transform, tileOffsetX, tileOffsetY);
            if (Render::Terrain::IsTileOutsideUvBounds(uvs))
                continue;

            vec3_t p2[4];
            for (int i = 0; i < 4; ++i)
                Vector(uvs[i][0], uvs[i][1], 0.f, p2[i]);

            RenderTerrainBitmapTile(static_cast<float>(transform->centerTileX + tileOffsetX),
                                    static_cast<float>(transform->centerTileY + tileOffsetY), 1.f, 1, p2, false, Alpha,
                                    Height, Light);
        }
    }
}

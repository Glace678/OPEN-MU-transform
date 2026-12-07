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
#include <algorithm>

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
    glColor3f(1.f, 1.f, 1.f);

    vec3_t Angle;
    Vector(0.f, 0.f, Rotation, Angle);
    float Matrix[3][4];
    AngleMatrix(Angle, Matrix);

    BindTexture(Texture);
    BITMAP_t* b         = &Bitmaps[Texture];
    float     TexScaleU = 64.f / b->Width;
    float     TexScaleV = 64.f / b->Height;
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
    if (Alpha == 1.f)
        glColor3fv(Light);
    else
        glColor4f(Light[0], Light[1], Light[2], Alpha);

    vec3_t Angle;
    Vector(0.f, 0.f, Rotation, Angle);
    float Matrix[3][4];
    AngleMatrix(Angle, Matrix);

    BindTexture(Texture);
    float mxf = (xf / TERRAIN_SCALE);
    float myf = (yf / TERRAIN_SCALE);
    int   mxi = (int)(mxf);
    int   myi = (int)(myf);

    float Size;
    if (SizeX >= SizeY)
        Size = SizeX;
    else
        Size = SizeY;
    float TexU      = (((float)mxi - mxf) + 0.5f * Size);
    float TexV      = (((float)myi - myf) + 0.5f * Size);
    float TexScaleU = 1.f / Size;
    float TexScaleV = 1.f / Size;
    Size            = (float)((int)Size + 1);
    float Aspect    = SizeX / SizeY;
    for (float y = -Size; y <= Size; y += 1.f)
    {
        for (float x = -Size; x <= Size; x += 1.f)
        {
            vec3_t p1[4], p2[4];
            Vector((TexU + x) * TexScaleU, (TexV + y) * TexScaleV, 0.f, p1[0]);
            Vector((TexU + x + 1.f) * TexScaleU, (TexV + y) * TexScaleV, 0.f, p1[1]);
            Vector((TexU + x + 1.f) * TexScaleU, (TexV + y + 1.f) * TexScaleV, 0.f, p1[2]);
            Vector((TexU + x) * TexScaleU, (TexV + y + 1.f) * TexScaleV, 0.f, p1[3]);
            for (int i = 0; i < 4; i++)
            {
                p1[i][0] -= 0.5f;
                p1[i][1] -= 0.5f;
                VectorRotate(p1[i], Matrix, p2[i]);
                p2[i][0] *= Aspect;
                p2[i][0] += 0.5f;
                p2[i][1] += 0.5f;
                //if((p2[i][0]>=0.f && p2[i][0]<=1.f) || (p2[i][1]>=0.f && p2[i][1]<=1.f)) Clip = true;
            }
            RenderTerrainBitmapTile((float)mxi + x, (float)myi + y, 1.f, 1, p2, false, Alpha, Height, Light);
        }
    }
}

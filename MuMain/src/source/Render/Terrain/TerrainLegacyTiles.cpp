// Purpose: emit the fixed-function terrain material passes.
// Entry points: FaceTexture and RenderFace variants.
// Collaborators: the per-tile geometry scratch and legacy texture bindings.
// Invariant: blended, alpha-tested and after-pass draw order is retained.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainTileUv.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Shaders/PassthroughShader.h"
#include <GL/gl.h>
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "Data/DataHandler/LoadData.h"
#include "Render/Sprites/GlobalBitmap.h"
#include <algorithm>

bool SelectFlag;

int    TerrainIndex1;
int    TerrainIndex2;
int    TerrainIndex3;
int    TerrainIndex4;
int    Index0;
int    Index1;
int    Index2;
int    Index3;
int    Index01;
int    Index12;
int    Index23;
int    Index30;
int    Index02;
vec3_t TerrainVertex[4];
vec3_t TerrainVertex01;
vec3_t TerrainVertex12;
vec3_t TerrainVertex23;
vec3_t TerrainVertex30;
vec3_t TerrainVertex02;
float  TerrainTextureCoord[4][2];
float  TerrainTextureCoord01[2];
float  TerrainTextureCoord12[2];
float  TerrainTextureCoord23[2];
float  TerrainTextureCoord30[2];
float  TerrainTextureCoord02[2];
float  TerrainMappingAlpha01;
float  TerrainMappingAlpha12;
float  TerrainMappingAlpha23;
float  TerrainMappingAlpha30;
float  TerrainMappingAlpha02;

inline void Interpolation(int mx, int my)
{
    Index01 = (my * 2) * 512 + (mx * 2 + 1);
    Index12 = (my * 2 + 1) * 512 + (mx * 2 + 2);
    Index23 = (my * 2 + 2) * 512 + (mx * 2 + 1);
    Index30 = (my * 2 + 1) * 512 + (mx * 2);
    Index02 = (my * 2 + 1) * 512 + (mx * 2 + 1);
    for (int i = 0; i < 3; i++)
    {
        TerrainVertex01[i] = (TerrainVertex[0][i] + TerrainVertex[1][i]) * 0.5f;
        TerrainVertex12[i] = (TerrainVertex[1][i] + TerrainVertex[2][i]) * 0.5f;
        TerrainVertex23[i] = (TerrainVertex[2][i] + TerrainVertex[3][i]) * 0.5f;
        TerrainVertex30[i] = (TerrainVertex[3][i] + TerrainVertex[0][i]) * 0.5f;
        TerrainVertex02[i] = (TerrainVertex[0][i] + TerrainVertex[2][i]) * 0.5f;
    }

    for (int i = 0; i < 2; i++)
    {
        TerrainTextureCoord01[i] = (TerrainTextureCoord[0][i] + TerrainTextureCoord[1][i]) * 0.5f;
        TerrainTextureCoord12[i] = (TerrainTextureCoord[1][i] + TerrainTextureCoord[2][i]) * 0.5f;
        TerrainTextureCoord23[i] = (TerrainTextureCoord[2][i] + TerrainTextureCoord[3][i]) * 0.5f;
        TerrainTextureCoord30[i] = (TerrainTextureCoord[3][i] + TerrainTextureCoord[0][i]) * 0.5f;
        TerrainTextureCoord02[i] = (TerrainTextureCoord[0][i] + TerrainTextureCoord[2][i]) * 0.5f;
    }
}

inline void Vertex0()
{
    glTexCoord2f(TerrainTextureCoord[0][0], TerrainTextureCoord[0][1]);
    glColor3fv(PrimaryTerrainLight[TerrainIndex1]);
    glVertex3fv(TerrainVertex[0]);
}

inline void Vertex1()
{
    glTexCoord2f(TerrainTextureCoord[1][0], TerrainTextureCoord[1][1]);
    glColor3fv(PrimaryTerrainLight[TerrainIndex2]);
    glVertex3fv(TerrainVertex[1]);
}

inline void Vertex2()
{
    glTexCoord2f(TerrainTextureCoord[2][0], TerrainTextureCoord[2][1]);
    glColor3fv(PrimaryTerrainLight[TerrainIndex3]);
    glVertex3fv(TerrainVertex[2]);
}

inline void Vertex3()
{
    glTexCoord2f(TerrainTextureCoord[3][0], TerrainTextureCoord[3][1]);
    glColor3fv(PrimaryTerrainLight[TerrainIndex4]);
    glVertex3fv(TerrainVertex[3]);
}

inline void Vertex01()
{
    glTexCoord2f(TerrainTextureCoord01[0], TerrainTextureCoord01[1]);
    glColor3fv(PrimaryTerrainLight[Index01]);
    glVertex3fv(TerrainVertex01);
}

inline void Vertex12()
{
    glTexCoord2f(TerrainTextureCoord12[0], TerrainTextureCoord12[1]);
    glColor3fv(PrimaryTerrainLight[Index12]);
    glVertex3fv(TerrainVertex12);
}

inline void Vertex23()
{
    glTexCoord2f(TerrainTextureCoord23[0], TerrainTextureCoord23[1]);
    glColor3fv(PrimaryTerrainLight[Index23]);
    glVertex3fv(TerrainVertex23);
}

inline void Vertex30()
{
    glTexCoord2f(TerrainTextureCoord30[0], TerrainTextureCoord30[1]);
    glColor3fv(PrimaryTerrainLight[Index30]);
    glVertex3fv(TerrainVertex30);
}

inline void Vertex02()
{
    glTexCoord2f(TerrainTextureCoord02[0], TerrainTextureCoord02[1]);
    glColor3fv(PrimaryTerrainLight[Index02]);
    glVertex3fv(TerrainVertex02);
}

inline void VertexAlpha0()
{
    glTexCoord2f(TerrainTextureCoord[0][0], TerrainTextureCoord[0][1]);
    float* Light = &PrimaryTerrainLight[TerrainIndex1][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha[TerrainIndex1]);
    glVertex3fv(TerrainVertex[0]);
}

inline void VertexAlpha1()
{
    glTexCoord2f(TerrainTextureCoord[1][0], TerrainTextureCoord[1][1]);
    float* Light = &PrimaryTerrainLight[TerrainIndex2][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha[TerrainIndex2]);
    glVertex3fv(TerrainVertex[1]);
}

inline void VertexAlpha2()
{
    glTexCoord2f(TerrainTextureCoord[2][0], TerrainTextureCoord[2][1]);
    float* Light = &PrimaryTerrainLight[TerrainIndex3][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha[TerrainIndex3]);
    glVertex3fv(TerrainVertex[2]);
}

inline void VertexAlpha3()
{
    glTexCoord2f(TerrainTextureCoord[3][0], TerrainTextureCoord[3][1]);
    float* Light = &PrimaryTerrainLight[TerrainIndex4][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha[TerrainIndex4]);
    glVertex3fv(TerrainVertex[3]);
}

inline void VertexAlpha01()
{
    glTexCoord2f(TerrainTextureCoord01[0], TerrainTextureCoord01[1]);
    float* Light = &PrimaryTerrainLight[Index01][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha01);
    glVertex3fv(TerrainVertex01);
}

inline void VertexAlpha12()
{
    glTexCoord2f(TerrainTextureCoord12[0], TerrainTextureCoord12[1]);
    float* Light = &PrimaryTerrainLight[Index12][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha12);
    glVertex3fv(TerrainVertex12);
}

inline void VertexAlpha23()
{
    glTexCoord2f(TerrainTextureCoord23[0], TerrainTextureCoord23[1]);
    float* Light = &PrimaryTerrainLight[Index23][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha23);
    glVertex3fv(TerrainVertex23);
}

inline void VertexAlpha30()
{
    glTexCoord2f(TerrainTextureCoord30[0], TerrainTextureCoord30[1]);
    float* Light = &PrimaryTerrainLight[Index30][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha30);
    glVertex3fv(TerrainVertex30);
}

inline void VertexAlpha02()
{
    glTexCoord2f(TerrainTextureCoord02[0], TerrainTextureCoord02[1]);
    float* Light = &PrimaryTerrainLight[Index02][0];
    glColor4f(Light[0], Light[1], Light[2], TerrainMappingAlpha02);
    glVertex3fv(TerrainVertex02);
}

inline void VertexBlend0()
{
    glTexCoord2f(TerrainTextureCoord[0][0], TerrainTextureCoord[0][1]);
    float Light = TerrainMappingAlpha[TerrainIndex1];
    glColor3f(Light, Light, Light);
    glVertex3fv(TerrainVertex[0]);
}

inline void VertexBlend1()
{
    glTexCoord2f(TerrainTextureCoord[1][0], TerrainTextureCoord[1][1]);
    float Light = TerrainMappingAlpha[TerrainIndex2];
    glColor3f(Light, Light, Light);
    glVertex3fv(TerrainVertex[1]);
}

inline void VertexBlend2()
{
    glTexCoord2f(TerrainTextureCoord[2][0], TerrainTextureCoord[2][1]);
    float Light = TerrainMappingAlpha[TerrainIndex3];
    glColor3f(Light, Light, Light);
    glVertex3fv(TerrainVertex[2]);
}

inline void VertexBlend3()
{
    glTexCoord2f(TerrainTextureCoord[3][0], TerrainTextureCoord[3][1]);
    float Light = TerrainMappingAlpha[TerrainIndex4];
    glColor3f(Light, Light, Light);
    glVertex3fv(TerrainVertex[3]);
}

void RenderFace(int Texture, int mx, int my)
{
    if (gMapManager.WorldActive == WD_39KANTURU_3RD)
    {
        if (Texture == 3)
            EnableAlphaTest();
        else if (Texture == 100)
            return;
        else
            DisableAlphaBlend();
    }
    else if (gMapManager.WorldActive >= WD_45CURSEDTEMPLE_LV1 && gMapManager.WorldActive <= WD_45CURSEDTEMPLE_LV6)
    {
        if (Texture == 4)
        {
            EnableAlphaTest();
        }
        else
        {
            DisableAlphaBlend();
        }
    }
    else if (gMapManager.WorldActive == WD_51HOME_6TH_CHAR)
    {
        if (Texture == 2)
        {
            EnableAlphaTest();
        }
        else
        {
            DisableAlphaBlend();
        }
    }
    else if (gMapManager.WorldActive == WD_69EMPIREGUARDIAN1 || gMapManager.WorldActive == WD_70EMPIREGUARDIAN2 ||
             gMapManager.WorldActive == WD_71EMPIREGUARDIAN3 || gMapManager.WorldActive == WD_72EMPIREGUARDIAN4 ||
             gMapManager.WorldActive == WD_73NEW_LOGIN_SCENE || gMapManager.WorldActive == WD_74NEW_CHARACTER_SCENE)
    {
        if (Texture == 10)
        {
            EnableAlphaTest();
        }
        else
        {
            DisableAlphaBlend();
        }
    }
#ifdef ASG_ADD_MAP_KARUTAN
    else if (IsKarutanMap())
    {
        if (Texture == 12)
            EnableAlphaTest();
        else
            DisableAlphaBlend();
    }
#endif  // ASG_ADD_MAP_KARUTAN
    else
        DisableAlphaBlend();
    BindTexture(BITMAP_MAPTILE + Texture);

    glBegin(GL_TRIANGLE_FAN);
    Vertex0();
    Vertex1();
    Vertex2();
    Vertex3();
    glEnd();
}

void RenderFace_After(int Texture, int mx, int my)
{
    if (Texture == 100)
        EnableAlphaTest();
    else if (Texture == 101)
        EnableAlphaBlend();
    else
        return;

    BindTexture(BITMAP_MAPTILE + Texture);

    // Per-tile hot path (Kanturu 3rd after-pass) - no redundant SetUseTexture(true)
    // after IR::Begin(), same lesson as the TASK-24 grass/terrain-tile fix.
    IR::Begin(GL_TRIANGLE_FAN);
    IR::TexCoord2f(TerrainTextureCoord[0][0], TerrainTextureCoord[0][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex1]);
    IR::Vertex3fv(TerrainVertex[0]);
    IR::TexCoord2f(TerrainTextureCoord[1][0], TerrainTextureCoord[1][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex2]);
    IR::Vertex3fv(TerrainVertex[1]);
    IR::TexCoord2f(TerrainTextureCoord[2][0], TerrainTextureCoord[2][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex3]);
    IR::Vertex3fv(TerrainVertex[2]);
    IR::TexCoord2f(TerrainTextureCoord[3][0], TerrainTextureCoord[3][1]);
    IR::Color3fv(PrimaryTerrainLight[TerrainIndex4]);
    IR::Vertex3fv(TerrainVertex[3]);
    IR::End();
}

void RenderFaceAlpha(int Texture, int mx, int my)
{
    EnableAlphaTest();
    BindTexture(BITMAP_MAPTILE + Texture);
    glBegin(GL_TRIANGLE_FAN);
    VertexAlpha0();
    VertexAlpha1();
    VertexAlpha2();
    VertexAlpha3();
    glEnd();
}

void RenderFaceBlend(int Texture, int mx, int my)
{
    EnableAlphaBlend();
    BindTexture(BITMAP_MAPTILE + Texture);
    glBegin(GL_TRIANGLE_FAN);
    VertexBlend0();
    VertexBlend1();
    VertexBlend2();
    VertexBlend3();
    glEnd();
}

namespace
{
void EmitLegacyCrywolfSplash(int texture, float tileX, float tileY)
{
    if (gMapManager.WorldActive != WD_34CRYWOLF_1ST || texture != 5 || Hero == nullptr || !rand_fps_check(50))
        return;
    vec3_t position, light;
    Vector(0.30f, 0.40f, 0.20f, light);
    const float x = tileX * TERRAIN_SCALE + static_cast<float>(rand() % 100 + 1);
    const float y = tileY * TERRAIN_SCALE + static_cast<float>(rand() % 100 + 1);
    Vector(x, y, Hero->Object.Position[2] + 10.f, position);
    CreateParticle(BITMAP_SPOT_WATER, position, Hero->Object.Angle, light, 0);
}
}

bool FaceTexture(int texture, float tileX, float tileY, bool water, bool compact)
{
    using namespace Render::Terrain;
    const auto* bitmap = Bitmaps.FindTexture(BITMAP_MAPTILE + texture);
    if (bitmap == nullptr)
        return false;
    const auto density = compact ? TileUvDensity::CompactWater : TileUvDensity::Standard;
    const auto scale = MeasureTileUv(bitmap->TextureNumber, bitmap->Width, bitmap->Height, density);
    if (!scale)
        return false;
    const float width = scale->u;
    const float height = scale->v;
    float u = tileX * width;
    const float v = tileY * height;
    if (!water)
    {
        TEXCOORD(TerrainTextureCoord[0], u, v);
        TEXCOORD(TerrainTextureCoord[1], u + width, v);
        TEXCOORD(TerrainTextureCoord[2], u + width, v + height);
        TEXCOORD(TerrainTextureCoord[3], u, v + height);
        return true;
    }

    EmitLegacyCrywolfSplash(texture, tileX, tileY);
    if (gMapManager.WorldActive == WD_30BATTLECASTLE && texture == 5)
        u -= WaterMove;
    else
        u += WaterMove;
    const float windScale = compact ? 0.008f : 0.002f;
    const float windLeft = TerrainWindAtColumn(TerrainIndex1 % TERRAIN_SIZE, true) * windScale;
    const float windRight = TerrainWindAtColumn(TerrainIndex2 % TERRAIN_SIZE, true) * windScale;
    TEXCOORD(TerrainTextureCoord[0], u, v + windLeft);
    TEXCOORD(TerrainTextureCoord[1], u + width, v + windRight);
    TEXCOORD(TerrainTextureCoord[2], u + width, v + height + windRight);
    TEXCOORD(TerrainTextureCoord[3], u, v + height + windLeft);
    return true;
}

int WaterTextureNumber = 0;

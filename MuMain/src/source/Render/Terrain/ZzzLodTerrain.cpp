// Purpose: drive main and after terrain passes in scene draw order.
// Entry points: RenderTerrain and RenderTerrain_After.
// Collaborators: terrain culling, stream uploads and tile rendering.
// Invariant: base, grass, debug and transparent passes preserve their original order.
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
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "TerrainAnimation.h"
#include "TerrainVisibilityRuntime.h"
#include "Render/Core/BindState.h"
#include "Render/Shaders/TerrainShader.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Camera/CameraProjection.h"
#include "Engine/Pathing/ZzzPath.h"

int  TerrainFlag;
bool ActiveTerrain      = false;
bool TerrainGrassEnable = true;
bool DetailLowEnable    = false;

char          LodBuffer[64 * 64];
vec3_t        TerrainNormal[TERRAIN_SIZE * TERRAIN_SIZE];
vec3_t        PrimaryTerrainLight[TERRAIN_SIZE * TERRAIN_SIZE];
vec3_t        BackTerrainLight[TERRAIN_SIZE * TERRAIN_SIZE];
vec3_t        TerrainLight[TERRAIN_SIZE * TERRAIN_SIZE];
float         PrimaryTerrainHeight[TERRAIN_SIZE * TERRAIN_SIZE];
float         BackTerrainHeight[TERRAIN_SIZE * TERRAIN_SIZE];
unsigned char TerrainMappingLayer1[TERRAIN_SIZE * TERRAIN_SIZE];
unsigned char TerrainMappingLayer2[TERRAIN_SIZE * TERRAIN_SIZE];
float         TerrainMappingAlpha[TERRAIN_SIZE * TERRAIN_SIZE];
float         TerrainGrassTexture[TERRAIN_SIZE * TERRAIN_SIZE];

WORD TerrainWall[TERRAIN_SIZE * TERRAIN_SIZE];
extern int EnableEvent;

float SelectXF;
float SelectYF;
float WaterMove;
int   CurrentLayer;

float g_fSpecialHeight = 1200.f;

const float g_fMinHeight = -500.f;
const float g_fMaxHeight = 1000.f;

extern float RainCurrent;

void InitTerrainShadow()
{
    /*int xi,yi;
    yi = FrustrumBoundMinY*2;
    for(;yi<=FrustrumBoundMaxY*2;yi+=2)
    {
        xi = FrustrumBoundMinX*2;
        for(;xi<=FrustrumBoundMaxX*2;xi+=2)
        {
            int Index1 = (yi  )*512+(xi  );
            int Index2 = (yi  )*512+(xi+1);
            int Index3 = (yi+1)*512+(xi+1);
            int Index4 = (yi+1)*512+(xi  );
            if(TerrainShadow[Index1] >= 1.f)
            {
                Vector(0.f,0.f,0.f,PrimaryTerrainLight[Index1]);
                Vector(0.f,0.f,0.f,PrimaryTerrainLight[Index2]);
                Vector(0.f,0.f,0.f,PrimaryTerrainLight[Index3]);
                Vector(0.f,0.f,0.f,PrimaryTerrainLight[Index4]);
            }
        }
    }*/
}

void Ray(int sx1, int sy1, int sx2, int sy2)
{
    /*int ShadowIndex = (sy1*TERRAIN_SIZE*2+sx1);
    if(TerrainShadow[ShadowIndex]==1.f) return;

    int nx1,ny1,d1,d2,len1,len2;
    int px1 = sx2-sx1;
    int py1 = sy2-sy1;
    if(px1 < 0  ) {px1 = -px1;nx1 =-1             ;} else nx1 = 1;
    if(py1 < 0  ) {py1 = -py1;ny1 =-TERRAIN_SIZE*2;} else ny1 = TERRAIN_SIZE*2;
    if(px1 > py1) {len1 = px1;len2 = py1;d1 = ny1;d2 = nx1;}
    else          {len1 = py1;len2 = px1;d1 = nx1;d2 = ny1;}

    int error = 0,count = 0;
    float Shadow = 0.f;
    do{
        TerrainShadow[ShadowIndex] = Shadow;
        int x = ShadowIndex%(TERRAIN_SIZE*2)/2;
        int y = ShadowIndex/(TERRAIN_SIZE*2)/2;
        if(TerrainWall[TERRAIN_INDEX(x,y)] >= 5) Shadow = 1.f;
        error += len2;
        if(error > len1/2)
        {
            ShadowIndex += d1;
            error -= len1;
        }
        ShadowIndex += d2;
    } while(++count <= len1);*/
}

void InitTerrainRay(int HeroX, int HeroY)
{
    /*TerrainShadow[HeroY*512+HeroX] = 0.f;

    int xi,yi;
    yi = FrustrumBoundMinY*2;
    for(;yi<=FrustrumBoundMaxY*2;yi++)
    {
        xi = FrustrumBoundMinX*2;
        for(;xi<=FrustrumBoundMaxX*2;xi++)
        {
            TerrainShadow[(yi*TERRAIN_SIZE*2+xi)] = -1.f;
        }
    }
    yi = FrustrumBoundMinY*2;
    for(;yi<=FrustrumBoundMaxY*2;yi++)
    {
        xi = FrustrumBoundMinX*2;
        for(;xi<=FrustrumBoundMaxX*2;xi++)
        {
            Ray(HeroX,HeroY,xi,yi);
        }
    }*/
}

namespace
{
using Render::Terrain::TerrainVisibility;

template<class Draw>
void VisitTerrainTiles(const TerrainVisibility::Padding& padding, const Draw& draw)
{
    Render::Terrain::VisibilityRuntime::VisitTiles(padding, draw);
}
}

void RenderTerrainFrustrum(bool EditFlag)
{
    bool useShader = (TerrainShader::Instance().IsCreated() && TerrainFlag != TERRAIN_MAP_GRASS && !EditFlag);
    if (useShader)
    {
        TerrainShader::Instance().Bind();
        // TASK-30 phase 2: WaterMove is recomputed once per frame in RenderTerrain() (map-dependent
        // rate); set it once here rather than per-tile, matching how often the CPU value actually changes.
        TerrainShader::Instance().SetWaterMove(WaterMove);
        BindVAO(g_VAO_Terrain);
        Render::Terrain::BindCurrentTerrainLightBuffer();
    }
    else
    {
        // DXP-22 step 4: the tile loop below falls through to RenderFace/RenderFaceAlpha/
        // RenderFaceBlend's raw glBegin/glEnd fixed-function fallback whenever TerrainFlag ==
        // TERRAIN_MAP_GRASS (grass maps never take the shader branch). Previously BMD::RenderMesh()
        // reflexively unbound its program after every single mesh, which is what happened to keep
        // program 0 in effect here too. Now that that reflexive reset is gone (see ZzzBMD.cpp), a
        // shader program left bound from a prior draw would silently render these FFP tiles through
        // it instead of true fixed-function -- so force it back to 0 explicitly, once per pass
        // (not per-tile, which would reintroduce the TASK-24-style churn this whole task exists to
        // remove). Safe to do unconditionally here even outside the grass case: at pass entry, once
        // per frame, ordinary cache-miss cost either way. See DXP-22-bind-state-monopoly-perf.md.
        UnbindAllShaders();
    }

    const auto padding = TerrainFlag == TERRAIN_MAP_GRASS
                             ? Render::Terrain::GrassPadding() : TerrainVisibility::Padding{};
    VisitTerrainTiles(padding, [EditFlag](int x, int y) {
        RenderTerrainTile(static_cast<float>(x), static_cast<float>(y), x, y, 1.f, 1, EditFlag);
    });

    if (useShader)
    {
        // GLP-16: every tile visited above was gathered into a bucket, not drawn -- draw them
        // all now, once per distinct texture pair, while g_VAO_Terrain and TerrainShader are
        // still bound (FlushTerrainBuckets() rebinds GL_ELEMENT_ARRAY_BUFFER to its own dynamic
        // buffer, which is captured into g_VAO_Terrain's VAO state -- safe, since g_VAO_Terrain's
        // static g_EBO_Terrain binding has no other consumer left after this change; verified via
        // a tree-wide grep for g_VAO_Terrain/g_EBO_Terrain before making this change).
        Render::Terrain::FlushTerrainBuckets();
        BindVAO(0);
        TerrainShader::Instance().Unbind();
    }
    else if (TerrainFlag == TERRAIN_MAP_GRASS && !EditFlag)
    {
        // OMU-14: hoist additive blend toggles for PKField/Doppelganger 2 out of the per-tile
        // loop, flush bucketed grass layers once, and restore alpha testing for downstream passes.
        const bool additiveGrass = gMapManager.IsPKField() || IsDoppelGanger2();
        if (additiveGrass)
            EnableAlphaBlend();
        Render::Terrain::FlushTerrainGrassBuckets();
        if (additiveGrass)
        {
            DisableAlphaBlend();
            EnableAlphaTest();
        }
    }
}

void RenderTerrainFrustrum_After(bool EditFlag)
{
    VisitTerrainTiles({}, [EditFlag](int x, int y) {
        RenderTerrainTile_After(static_cast<float>(x), static_cast<float>(y), x, y, 1.f, 1, EditFlag);
    });
}

void RenderTerrain(bool EditFlag)
{
    Render::Terrain::VisibilityRuntime::BeginLightUpload(!EditFlag);
    UploadTerrainLightVBO();
    Render::Terrain::VisibilityRuntime::EndLightUpload();

    if (!EditFlag)
    {
        constexpr double defaultPeriodMs = 20000.;
        constexpr double tarkanPeriodMs = 40000.;
        constexpr double barracksPeriodMs = 50000.;
        double period = defaultPeriodMs;
        if (gMapManager.WorldActive == WD_8TARKAN)
            period = tarkanPeriodMs;
        else if (gMapManager.WorldActive == WD_42CHANGEUP3RD_2ND)
            period = barracksPeriodMs;
        WaterMove = Render::Terrain::WaterScroll(WorldTime, period);
    }

    if (!EditFlag)
    {
        DisableAlphaBlend();
    }
    else
    {
        SelectFlag = false;
        InitCollisionDetectLineToFace();
    }

    TerrainFlag = TERRAIN_MAP_NORMAL;
    Render::Terrain::PrepareTerrainWind();
    RenderTerrainFrustrum(EditFlag);
    //
    if (EditFlag && SelectFlag)
    {
        RenderTerrainTile(SelectXF, SelectYF, (int)SelectXF, (int)SelectYF, 1.f, 1, EditFlag);
    }
    if (!EditFlag)
    {
        EnableAlphaTest();
        if (TerrainGrassEnable && gMapManager.WorldActive != WD_7ATLANSE && !IsDoppelGanger3())
        {
            TerrainFlag = TERRAIN_MAP_GRASS;
            RenderTerrainFrustrum(EditFlag);
        }
#ifdef _EDITOR
        Render::Terrain::RenderTileGridDebugIfEnabled();
#endif
        DisableDepthTest();
        EnableCullFace();
        RenderPointers();
        EnableDepthTest();
    }
}

void RenderTerrain_After(bool EditFlag)
{
    if (gMapManager.WorldActive != WD_39KANTURU_3RD)
        return;

    TerrainFlag = TERRAIN_MAP_NORMAL;
    RenderTerrainFrustrum_After(EditFlag);
}

OBJECT Sun;

void CreateSun()
{
    //Sun.Type = BITMAP_LIGHT;
    Sun.Scale          = 8.f;
    Sun.AnimationFrame = 1.f;
}

void RenderSun()
{
    EnableAlphaBlend();
    vec3_t Angle;
    float  Matrix[3][4];
    Angle[0] = 0.f;
    Angle[1] = 0.f;
    Angle[2] = g_Camera.Angle[2];
    AngleIMatrix(Angle, Matrix);
    vec3_t p, Position;
    Vector(-900.f, g_Camera.ViewFar * 0.9f, 0.f, p);
    VectorRotate(p, Matrix, Position);
    VectorAdd(g_Camera.Position, Position, Sun.Position);
    Sun.Position[2] = 550.f;
    Sun.Visible     = CameraProjection::TestDepthBuffer(g_Camera, Sun.Position);
    BeginSprite();
    //RenderSprite(&Sun);
    EndSprite();
    DisableAlphaBlend();
}

void RenderSky()
{
    vec3_t Angle;
    float  Matrix[3][4];
    Angle[0] = 0.f;
    Angle[1] = 0.f;
    Angle[2] = g_Camera.Angle[2];
    AngleIMatrix(Angle, Matrix);
    float Aspect = (float)(WindowWidth) / (float)(WindowWidth);
    float Width  = 1780.f * Aspect;

    BeginSprite();
    vec3_t p, Position;
    float  Num = 20.f;
    vec3_t LightTable[21];

    for (int i = 0; i <= Num; i++)
    {
        Vector(((float)i - Num * 0.5f) * (Width / Num), g_Camera.ViewFar * 0.99f, 0.f, p);
        VectorRotate(p, Matrix, Position);
        VectorAdd(g_Camera.Position, Position, Position);
        RequestTerrainLight(Position[0], Position[1], LightTable[i]);
    }

    for (int i = 1; i <= (int)Num; i++)
    {
        if (LightTable[i][0] <= 0.f)
        {
            Vector(0.f, 0.f, 0.f, LightTable[i - 1]);
        }
    }

    for (int i = (int)Num - 1; i >= 0; i--)
    {
        if (LightTable[i][0] <= 0.f)
        {
            Vector(0.f, 0.f, 0.f, LightTable[i + 1]);
        }
    }
    for (float x = 0.f; x < Num; x += 1.f)
    {
        float UV[4][2];
        TEXCOORD(UV[0], (x) * (1.f / Num), 1.f);
        TEXCOORD(UV[1], (x + 1.f) * (1.f / Num), 1.f);
        TEXCOORD(UV[2], (x + 1.f) * (1.f / Num), 0.f);
        TEXCOORD(UV[3], (x) * (1.f / Num), 0.f);

        vec3_t Light[4];
        VectorCopy(LightTable[(int)x], Light[0]);
        VectorCopy(LightTable[(int)x + 1], Light[1]);
        //VectorCopy(LightTable[(int)x+1],Light[2]);
        //VectorCopy(LightTable[(int)x  ],Light[3]);
        Vector(1.f, 1.f, 1.f, Light[2]);
        Vector(1.f, 1.f, 1.f, Light[3]);

        Vector((x - Num * 0.5f + 0.5f) * (Width / Num), g_Camera.ViewFar * 0.9f, 0.f, p);
        VectorRotate(p, Matrix, Position);
        VectorAdd(g_Camera.Position, Position, Position);
        Position[2] = 400.f;
        // NOTE: BITMAP_SKY texture doesn't exist in this codebase - sky rendering disabled
        //RenderSpriteUV(BITMAP_SKY,Position,Width/Num,Height,UV,Light);
    }
    EndSprite();
}

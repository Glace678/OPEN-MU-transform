// Purpose: declare the private cross-unit terrain pipeline interfaces.
// Entry points: terrain drawing, GPU preparation and visibility modules.
// Collaborators: ZzzLodTerrain and TerrainVisibility.
// Invariant: the draw pass owns scratch values until it finishes.


#pragma once

#include "TerrainVisibility.h"

extern int TerrainFlag;
extern bool ActiveTerrain;
extern bool TerrainGrassEnable;
extern bool DetailLowEnable;
extern bool SelectFlag;
extern float WaterMove;
extern float g_fSpecialHeight;
extern float TerrainGrassTexture[TERRAIN_SIZE * TERRAIN_SIZE];
extern vec3_t TerrainNormal[TERRAIN_SIZE * TERRAIN_SIZE];
extern vec3_t TerrainLight[TERRAIN_SIZE * TERRAIN_SIZE];
extern vec3_t PrimaryTerrainLight[TERRAIN_SIZE * TERRAIN_SIZE];
extern unsigned char TerrainMappingLayer1[TERRAIN_SIZE * TERRAIN_SIZE];
extern unsigned char TerrainMappingLayer2[TERRAIN_SIZE * TERRAIN_SIZE];
extern float TerrainMappingAlpha[TERRAIN_SIZE * TERRAIN_SIZE];
extern WORD TerrainWall[TERRAIN_SIZE * TERRAIN_SIZE];
extern char LodBuffer[];
extern int WaterTextureNumber;
extern int TerrainIndex1;
extern int TerrainIndex2;
extern int TerrainIndex3;
extern int TerrainIndex4;
extern vec3_t TerrainVertex[4];
extern float TerrainTextureCoord[4][2];
extern int FrustrumBoundMinX;
extern int FrustrumBoundMinY;
extern int FrustrumBoundMaxX;
extern int FrustrumBoundMaxY;

void RenderFace(int texture, int x, int y);
void RenderFace_After(int texture, int x, int y);
void RenderFaceAlpha(int texture, int x, int y);
void RenderFaceBlend(int texture, int x, int y);
bool FaceTexture(int texture, float x, float y, bool water, bool scale);

namespace Render::Terrain
{
void BindCurrentTerrainLightBuffer();
void PushTerrainDebugGroup(const char* label);
void PopTerrainDebugGroup();
void FlushTerrainBuckets();
void ReleaseTerrainBuckets();
struct WaterWindParams
{
    float phase;
    float radiansPerTile;
    float amplitude;
};

void PrepareTerrainWind();
float TerrainWindAtColumn(int column, bool forWater = false);
WaterWindParams CurrentWaterWind();
float SignedWaterScroll(int worldActive, float waterMove);
TerrainVisibility::Padding GrassPadding();
#ifdef _EDITOR
void RenderTileGridDebugIfEnabled();
#endif
}

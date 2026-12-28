// Purpose: evaluate terrain and grass displacement from the display clock.
// Entry points: PrepareTerrainWind and TerrainWindAtColumn.
// Collaborators: map weather and the grass draw pass.
// Invariant: one frame reuses a single wind sample per terrain column.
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
#include "Render/Sprites/GlobalBitmap.h"
#include <array>
#include <bitset>

extern int EnableEvent;

namespace
{
using Render::Terrain::TerrainVisibility;
Render::Terrain::GrassMotion s_GrassMotion{};
#ifdef ASG_ADD_MAP_KARUTAN
Render::Terrain::GrassMotion s_KarutanWaterMotion{};
bool s_IsKarutanTerrain = false;
#endif
std::array<float, TERRAIN_SIZE> s_GrassColumns;
std::bitset<TERRAIN_SIZE> s_GrassEvaluated;
Render::Terrain::GrassPaddingCache s_GrassPaddingCache{};

}

float Render::Terrain::TerrainWindAtColumn(int column, bool forWater)
{
#ifdef ASG_ADD_MAP_KARUTAN
    if (forWater && s_IsKarutanTerrain)
        return s_KarutanWaterMotion.At(WorldTime, column);
#else
    static_cast<void>(forWater);
#endif
    if (!s_GrassEvaluated[column])
    {
        s_GrassColumns[column] = s_GrassMotion.At(WorldTime, column);
        s_GrassEvaluated.set(column);
    }
    return s_GrassColumns[column];
}

void Render::Terrain::PrepareTerrainWind()
{
    s_GrassEvaluated.reset();
    const double speed = EnableEvent == 0 ? 0.002 : 0.01;
#ifdef ASG_ADD_MAP_KARUTAN
    s_IsKarutanTerrain = IsKarutanMap();
    s_KarutanWaterMotion = {10.f, speed, 50.f};
#endif
    if (gMapManager.WorldActive == WD_57ICECITY || gMapManager.WorldActive == WD_58ICECITY_BOSS)
        s_GrassMotion = {60.f, speed, 50.f};
#ifdef ASG_ADD_MAP_KARUTAN
    else if (s_IsKarutanTerrain)
        s_GrassMotion = {15.f, 0.008, 50.f};
#endif
    else
        s_GrassMotion = {10.f, speed, gMapManager.WorldActive == WD_8TARKAN ? 50.f : 5.f};
}

void Render::Terrain::InvalidateGrassPaddingCache()
{
    s_GrassPaddingCache.Invalidate();
}

Render::Terrain::TerrainVisibility::Padding Render::Terrain::GrassPadding()
{
    static_assert(BITMAP_MAPGRASS < BITMAP_MAPGRASS_END, "BITMAP_MAPGRASS range must be non-empty");
    static_assert(BITMAP_MAPGRASS_END < BITMAP_WATER_BEGIN, "BITMAP_MAPGRASS must not overlap BITMAP_WATER");

    // Bound the scan to BITMAP_MAPGRASS..BITMAP_MAPGRASS_END-1 and cache per map/texture load
    // so water, weather, and player slots neither alias grass height nor cause per-frame misses.
    const float maxHeight = s_GrassPaddingCache.MaxHeight(
        gMapManager.WorldActive, BITMAP_MAPGRASS, BITMAP_MAPGRASS_END,
        [](int slot) -> float {
            const BITMAP_t* bitmap = Bitmaps.FindTexture(static_cast<GLuint>(slot));
            return bitmap ? bitmap->Height : 0.f;
        });
    return {50.f, s_GrassMotion.amplitude, maxHeight};
}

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

Render::Terrain::WaterWindParams Render::Terrain::CurrentWaterWind()
{
    const GrassMotion* motion = &s_GrassMotion;
#ifdef ASG_ADD_MAP_KARUTAN
    if (s_IsKarutanTerrain)
        motion = &s_KarutanWaterMotion;
#endif
    constexpr double tau = 6.2831853071795864769;
    const double phase = std::fmod(WorldTime * motion->radiansPerMillisecond, tau);
    return {static_cast<float>(phase), motion->radiansPerTile, motion->amplitude};
}

float Render::Terrain::SignedWaterScroll(int worldActive, float waterMove)
{
    return worldActive == WD_30BATTLECASTLE ? -waterMove : waterMove;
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

Render::Terrain::TerrainVisibility::Padding Render::Terrain::GrassPadding()
{
    float maxHeight = 0.f;
    // Same byte-sized lookup as rendering; avoid assuming that replacement
    // textures have the original asset dimensions.
    for (int layer = 0; layer <= 255; ++layer)
        if (const BITMAP_t* bitmap = Bitmaps.FindTexture(BITMAP_MAPGRASS + layer))
            maxHeight = std::max(maxHeight, bitmap->Height * 2.f);
    return {50.f, s_GrassMotion.amplitude, maxHeight};
}

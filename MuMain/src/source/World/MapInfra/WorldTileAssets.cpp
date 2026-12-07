// Purpose: select and load map tiles, grass and weather textures.
// Entry points: LoadWorldTileAssets from the world-load phase.
// Collaborators: world capabilities, texture slots and the map asset resolver.
// Invariant: texture slot numbers and authored load order are unchanged.
#include "stdafx.h"

#include "World/MapInfra/WorldAssetManifest.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Render/Textures/ZzzTexture.h"

namespace World::Maps::Assets
{
namespace
{
void LoadTexture(const wchar_t* worldName, const wchar_t* name, int slot, int filter, int wrap)
{
    wchar_t file[64];
    mu_swprintf(file, L"%ls\\%ls", worldName, name);
    LoadBitmap(file, slot, filter, wrap, false);
}

void LoadTile(const wchar_t* worldName, const wchar_t* name, int offset)
{
    LoadTexture(worldName, name, BITMAP_MAPTILE + offset, GL_NEAREST, GL_REPEAT);
}

void LoadGroundTiles(CMapManager& manager, const wchar_t* worldName)
{
    const int world = manager.WorldActive;
    const bool loginWorld = world == WD_73NEW_LOGIN_SCENE || world == WD_74NEW_CHARACTER_SCENE;
    const wchar_t* const names[] = {
        L"TileGrass01.jpg", L"TileGrass02.jpg",
        world == WD_51HOME_6TH_CHAR ? L"AlphaTileGround01.Tga" : L"TileGround01.jpg",
        world == WD_39KANTURU_3RD ? L"AlphaTileGround02.Tga" : L"TileGround02.jpg",
        manager.IsCursedTemple() ? L"AlphaTileGround03.Tga" : L"TileGround03.jpg",
        L"TileWater01.jpg", L"TileWood01.jpg", L"TileRock01.jpg", L"TileRock02.jpg", L"TileRock03.jpg",
        loginWorld ? L"AlphaTile01.Tga" : L"TileRock04.jpg",
    };
    for (int i = 0; i < static_cast<int>(std::size(names)); ++i)
        LoadTile(worldName, names[i], i);

    if (manager.IsPKField() || IsDoppelGanger2())
        LoadBitmap(L"Object64\\song_lava1.jpg", BITMAP_MAPTILE + 11, GL_NEAREST, GL_REPEAT, false);
    else
        LoadTile(worldName, L"TileRock05.jpg", 11);

    bool karutan = false;
#ifdef ASG_ADD_MAP_KARUTAN
    karutan = IsKarutanMap();
#endif
    LoadTile(worldName, karutan ? L"AlphaTile01.Tga" : L"TileRock06.jpg", 12);
    LoadTile(worldName, L"TileRock07.jpg", 13);
}

void LoadExtendedTiles(const wchar_t* worldName)
{
    constexpr int extendedTileCount = 16;
    constexpr int extendedTileOffset = 13;
    for (int i = 1; i <= extendedTileCount; ++i)
    {
        wchar_t name[32];
        mu_swprintf(name, L"ExtTile%02d.jpg", i);
        LoadTile(worldName, name, extendedTileOffset + i);
    }
}

void LoadGrassAndWeather(CMapManager& manager, const wchar_t* worldName, int requestedMap)
{
    const bool alternateGrass = manager.IsPKField() || IsDoppelGanger2();
    LoadTexture(worldName, alternateGrass ? L"TileGrass01_R.jpg" : L"TileGrass01.tga", BITMAP_MAPGRASS,
                alternateGrass ? GL_LINEAR : GL_NEAREST, GL_REPEAT);
    LoadTexture(worldName, L"TileGrass02.tga", BITMAP_MAPGRASS + 1, GL_NEAREST, GL_REPEAT);
    LoadTexture(worldName, L"TileGrass03.tga", BITMAP_MAPGRASS + 2, GL_NEAREST, GL_REPEAT);

    const bool tgaLeaves = requestedMap == WD_0LORENCIA || requestedMap == WD_3NORIA || requestedMap == WD_63PK_FIELD;
    LoadTexture(worldName, L"leaf01.tga", BITMAP_LEAF1, GL_NEAREST, GL_CLAMP_TO_EDGE);
    LoadTexture(worldName, tgaLeaves ? L"leaf01.tga" : L"leaf01.jpg", BITMAP_LEAF1, GL_NEAREST, GL_CLAMP_TO_EDGE);
    LoadTexture(worldName, L"leaf02.jpg", BITMAP_LEAF2, GL_NEAREST, GL_CLAMP_TO_EDGE);

    const wchar_t* rain = M34CryWolf1st::IsCyrWolf1st() ? L"rain011.tga" : L"rain01.tga";
    LoadTexture(L"World1", rain, BITMAP_RAIN, GL_NEAREST, GL_CLAMP_TO_EDGE);
    LoadTexture(L"World1", L"rain02.tga", BITMAP_RAIN_CIRCLE, GL_NEAREST, GL_CLAMP_TO_EDGE);
    LoadTexture(L"World10", L"rain03.tga", BITMAP_RAIN_CIRCLE + 1, GL_NEAREST, GL_CLAMP_TO_EDGE);
}
}

void LoadWorldTileAssets(CMapManager& manager, const wchar_t* worldName, int requestedMap)
{
    LoadGroundTiles(manager, worldName);
    LoadExtendedTiles(worldName);
    LoadGrassAndWeather(manager, worldName, requestedMap);
    if (manager.IsEmpireGuardian())
        LoadTile(worldName, L"AlphaTile01.Tga", 10);
}
}

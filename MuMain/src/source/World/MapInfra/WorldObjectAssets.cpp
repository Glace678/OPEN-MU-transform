// Purpose: load the common ground and object asset contract.
// Entry points: CMapManager::Load.
// Collaborators: world metadata, palettes and terrain model loaders.
// Invariant: world aliases load their original assets in order.
#include "stdafx.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/WorldAssetManifest.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"
#include "Data/DataHandler/LoadData.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Textures/ZzzTexture.h"

#include "World/MapInfra/WorldMetadata.h"

namespace World::Maps::Assets
{
namespace
{
void LoadChaosCastleExtras()
{
    gLoadData.AccessModel(MODEL_ANGEL, L"Data\\Player\\", L"Angel");
    gLoadData.OpenTexture(MODEL_ANGEL, L"Npc\\");

    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);

    LoadWaveFile(SOUND_CHAOSCASTLE, L"Data\\Sound\\iChaosCastle.wav", 1);
}

void LoadHellasExtras()
{
    LoadBitmap(L"Object25\\water1.tga", BITMAP_MAPTILE, GL_LINEAR, GL_REPEAT, false);
    LoadBitmap(L"Object25\\water2.jpg", BITMAP_MAPTILE + 1, GL_NEAREST, GL_CLAMP_TO_EDGE);

    gLoadData.AccessModel(MODEL_CUNDUN_PART1, L"Data\\Monster\\", L"cd71a", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART1, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART2, L"Data\\Monster\\", L"cd71b", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART2, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART3, L"Data\\Monster\\", L"cd71c", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART3, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART4, L"Data\\Monster\\", L"cd71d", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART4, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART5, L"Data\\Monster\\", L"cd71e", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART5, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART6, L"Data\\Monster\\", L"cd71f", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART6, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART7, L"Data\\Monster\\", L"cd71g", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART7, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PART8, L"Data\\Monster\\", L"cd71h", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PART8, L"Monster\\");
    gLoadData.AccessModel(MODEL_CUNDUN_DRAGON_HEAD, L"Data\\Skill\\", L"dragonhead", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_DRAGON_HEAD, L"Skill\\");
    gLoadData.AccessModel(MODEL_CUNDUN_PHOENIX, L"Data\\Skill\\", L"phoenix", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_PHOENIX, L"Skill\\");
    gLoadData.AccessModel(MODEL_CUNDUN_GHOST, L"Data\\Monster\\", L"cundun_gone", -1);
    gLoadData.OpenTexture(MODEL_CUNDUN_GHOST, L"Monster\\");
    Models[MODEL_CUNDUN_PART6].Actions[0].Loop      = false;
    Models[MODEL_CUNDUN_PART6].Actions[0].PlaySpeed = 0.13f;
    Models[MODEL_CUNDUN_PART7].Actions[0].Loop      = false;
    Models[MODEL_CUNDUN_PART7].Actions[0].PlaySpeed = 0.13f;
    Models[MODEL_CUNDUN_PHOENIX].Actions[0].Loop    = true;
    Models[MODEL_CUNDUN_GHOST].Actions[0].Loop      = false;

    LoadWaveFile(SOUND_KALIMA_AMBIENT, L"Data\\Sound\\aKalima.wav", 1);
    LoadWaveFile(SOUND_KALIMA_AMBIENT2, L"Data\\Sound\\aKalima01.wav", 1);
    LoadWaveFile(SOUND_KALIMA_AMBIENT3, L"Data\\Sound\\aKalima02.wav", 1);
    LoadWaveFile(SOUND_KALIMA_WATER_FALL, L"Data\\Sound\\aKalimaWaterFall.wav", 3);
    LoadWaveFile(SOUND_KALIMA_FALLING_STONE, L"Data\\Sound\\aKalimaStone.wav", 3);
    LoadWaveFile(SOUND_DEATH_BUBBLE, L"Data\\Sound\\mDeathBubble.wav", 1);

    LoadWaveFile(SOUND_KUNDUN_AMBIENT1, L"Data\\Sound\\mKundunAmbient1.wav", 1);
    LoadWaveFile(SOUND_KUNDUN_AMBIENT2, L"Data\\Sound\\mKundunAmbient2.wav", 1);
    LoadWaveFile(SOUND_KUNDUN_ROAR, L"Data\\Sound\\mKundunRoar.wav", 1);
    LoadWaveFile(SOUND_KUNDUN_SIGHT, L"Data\\Sound\\mKundunSight.wav", 1);
    LoadWaveFile(SOUND_KUNDUN_SHUDDER, L"Data\\Sound\\mKundunShudder.wav", 1);
    LoadWaveFile(SOUND_KUNDUN_DESTROY, L"Data\\Sound\\mKundunDestory.wav", 1);

    LoadWaveFile(SOUND_SKILL_SKULL, L"Data\\Sound\\eSkull.wav", 1);
    LoadWaveFile(SOUND_GREAT_POISON, L"Data\\Sound\\eGreatPoison.wav", 1);
    LoadWaveFile(SOUND_GREAT_SHIELD, L"Data\\Sound\\eGreatShield.wav", 1);
}

void LoadSharedWaterTextures()
{
    for (int i = 0; i < 32; i++)
    {
        wchar_t FileName[100];
        if (i < 10)
            mu_swprintf(FileName, L"Object8\\wt0%d.jpg", i);
        else
            mu_swprintf(FileName, L"Object8\\wt%d.jpg", i);

        LoadBitmap(FileName, BITMAP_WATER + i, GL_LINEAR, GL_REPEAT, false);
    }
}

void LoadLorenciaObjects()
{
    for (int i = 0; i < 13; i++)
        gLoadData.AccessModel(MODEL_TREE01 + i, L"Data\\Object1\\", L"Tree", i + 1);
    for (int i = 0; i < 8; i++)
        gLoadData.AccessModel(MODEL_GRASS01 + i, L"Data\\Object1\\", L"Grass", i + 1);
    for (int i = 0; i < 5; i++)
        gLoadData.AccessModel(MODEL_STONE01 + i, L"Data\\Object1\\", L"Stone", i + 1);

    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_STONE_STATUE01 + i, L"Data\\Object1\\", L"StoneStatue", i + 1);
    gLoadData.AccessModel(MODEL_STEEL_STATUE, L"Data\\Object1\\", L"SteelStatue", 1);
    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_TOMB01 + i, L"Data\\Object1\\", L"Tomb", i + 1);
    for (int i = 0; i < 2; i++)
        gLoadData.AccessModel(MODEL_FIRE_LIGHT01 + i, L"Data\\Object1\\", L"FireLight", i + 1);
    gLoadData.AccessModel(MODEL_BONFIRE, L"Data\\Object1\\", L"Bonfire", 1);
    gLoadData.AccessModel(MODEL_DUNGEON_GATE, L"Data\\Object1\\", L"DoungeonGate", 1);
    gLoadData.AccessModel(MODEL_TREASURE_DRUM, L"Data\\Object1\\", L"TreasureDrum", 1);
    gLoadData.AccessModel(MODEL_TREASURE_CHEST, L"Data\\Object1\\", L"TreasureChest", 1);
    gLoadData.AccessModel(MODEL_SHIP, L"Data\\Object1\\", L"Ship", 1);

    for (int i = 0; i < 6; i++)
        gLoadData.AccessModel(MODEL_STONE_WALL01 + i, L"Data\\Object1\\", L"StoneWall", i + 1);
    for (int i = 0; i < 4; i++)
        gLoadData.AccessModel(MODEL_MU_WALL01 + i, L"Data\\Object1\\", L"StoneMuWall", i + 1);
    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_STEEL_WALL01 + i, L"Data\\Object1\\", L"SteelWall", i + 1);
    gLoadData.AccessModel(MODEL_STEEL_DOOR, L"Data\\Object1\\", L"SteelDoor", 1);
    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_CANNON01 + i, L"Data\\Object1\\", L"Cannon", i + 1);
    gLoadData.AccessModel(MODEL_BRIDGE, L"Data\\Object1\\", L"Bridge", 1);
    for (int i = 0; i < 4; i++)
        gLoadData.AccessModel(MODEL_FENCE01 + i, L"Data\\Object1\\", L"Fence", i + 1);
    gLoadData.AccessModel(MODEL_BRIDGE_STONE, L"Data\\Object1\\", L"BridgeStone", 1);

    gLoadData.AccessModel(MODEL_STREET_LIGHT, L"Data\\Object1\\", L"StreetLight", 1);
    gLoadData.AccessModel(MODEL_CURTAIN, L"Data\\Object1\\", L"Curtain", 1);
    for (int i = 0; i < 4; i++)
        gLoadData.AccessModel(MODEL_CARRIAGE01 + i, L"Data\\Object1\\", L"Carriage", i + 1);
    for (int i = 0; i < 2; i++)
        gLoadData.AccessModel(MODEL_STRAW01 + i, L"Data\\Object1\\", L"Straw", i + 1);
    for (int i = 0; i < 2; i++)
        gLoadData.AccessModel(MODEL_SIGN01 + i, L"Data\\Object1\\", L"Sign", i + 1);
    for (int i = 0; i < 2; i++)
        gLoadData.AccessModel(MODEL_MERCHANT_ANIMAL01 + i, L"Data\\Object1\\", L"MerchantAnimal", i + 1);
    gLoadData.AccessModel(MODEL_WATERSPOUT, L"Data\\Object1\\", L"Waterspout", 1);
    for (int i = 0; i < 4; i++)
        gLoadData.AccessModel(MODEL_WELL01 + i, L"Data\\Object1\\", L"Well", i + 1);
    gLoadData.AccessModel(MODEL_HANGING, L"Data\\Object1\\", L"Hanging", 1);

    for (int i = 0; i < 5; i++)
        gLoadData.AccessModel(MODEL_HOUSE01 + i, L"Data\\Object1\\", L"House", i + 1);
    gLoadData.AccessModel(MODEL_TENT, L"Data\\Object1\\", L"Tent", 1);
    gLoadData.AccessModel(MODEL_STAIR, L"Data\\Object1\\", L"Stair", 1);

    for (int i = 0; i < 6; i++)
        gLoadData.AccessModel(MODEL_HOUSE_WALL01 + i, L"Data\\Object1\\", L"HouseWall", i + 1);
    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_HOUSE_ETC01 + i, L"Data\\Object1\\", L"HouseEtc", i + 1);
    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_LIGHT01 + i, L"Data\\Object1\\", L"Light", i + 1);
    gLoadData.AccessModel(MODEL_POSE_BOX, L"Data\\Object1\\", L"PoseBox", 1);

    for (int i = 0; i < 7; i++)
        gLoadData.AccessModel(MODEL_FURNITURE01 + i, L"Data\\Object1\\", L"Furniture", i + 1);
    gLoadData.AccessModel(MODEL_CANDLE, L"Data\\Object1\\", L"Candle", 1);
    for (int i = 0; i < 3; i++)
        gLoadData.AccessModel(MODEL_BEER01 + i, L"Data\\Object1\\", L"Beer", i + 1);

    for (int i = MODEL_WORLD_OBJECT; i < MAX_WORLD_OBJECTS; i++)
        gLoadData.OpenTexture(i, L"Object1\\");
}

void LoadIndexedObjects(int iMapWorld)
{
    wchar_t DirName[32];
    mu_swprintf(DirName, L"Data\\Object%d\\", iMapWorld);
    for (int i = MODEL_WORLD_OBJECT; i < MAX_WORLD_OBJECTS; i++)
        gLoadData.AccessModel(i, DirName, L"Object", i + 1);

    mu_swprintf(DirName, L"Object%d\\", iMapWorld);
    for (int i = MODEL_WORLD_OBJECT; i < MAX_WORLD_OBJECTS; i++)
    {
        gLoadData.OpenTexture(i, DirName);
    }
}

void ApplyWorldModelTuning(int world)
{
    if (world == WD_1DUNGEON)
    {
        Models[40].Actions[1].PlaySpeed = 0.4f;
    }
    else if (world == WD_8TARKAN)
    {
        Models[11].StreamMesh = 0;
        Models[12].StreamMesh = 0;
        Models[13].StreamMesh = 0;
        Models[73].StreamMesh = 0;
        Models[75].StreamMesh = 0;
        Models[79].StreamMesh = 0;
    }
    if (world == WD_51HOME_6TH_CHAR)
    {
        Models[MODEL_EAGLE].Actions[0].PlaySpeed = 0.5f;
        Models[MODEL_MAP_TORNADO].Actions[0].PlaySpeed = 0.1f;
    }
    else if (world == WD_57ICECITY)
    {
        Models[16].Actions[0].PlaySpeed = 0.8f;
        Models[16].Actions[1].PlaySpeed = 0.8f;
        Models[17].Actions[0].PlaySpeed = 0.8f;
        Models[17].Actions[1].PlaySpeed = 0.8f;
        Models[17].Actions[2].PlaySpeed = 1.f;
        Models[17].Actions[3].PlaySpeed = 1.f;

        Models[68].Actions[0].PlaySpeed = 0.05f;
    }
#ifdef ASG_ADD_MAP_KARUTAN
    else if (IsKarutanMap())
    {
        Models[66].Actions[0].PlaySpeed = 0.15f;
        Models[66].Actions[1].PlaySpeed = 0.15f;

        Models[107].Actions[0].PlaySpeed = 5.f;
    }
#endif  // ASG_ADD_MAP_KARUTAN
}

}

void LoadWorldObjectAssets(CMapManager& manager)
{
    const int world = manager.WorldActive;
    LoadBitmap(L"Object8\\drop01.jpg", BITMAP_BUBBLE);
    LoadMapPalette(world);

    if (manager.InChaosCastle())
        LoadChaosCastleExtras();
    if (manager.InHellas())
        LoadHellasExtras();
    if (world != WD_7ATLANSE)
        LoadSharedWaterTextures();

    LoadBitmap(L"Object8\\light01.jpg", BITMAP_SHINES, GL_LINEAR, GL_REPEAT);
    if (world == WD_0LORENCIA)
    {
        LoadLorenciaObjects();
        return;
    }

    LoadIndexedObjects(AssetWorldNumber(manager, world));
    ApplyWorldModelTuning(world);
}
}

void CMapManager::Load()
{
    World::Maps::Assets::LoadWorldObjectAssets(*this);
}

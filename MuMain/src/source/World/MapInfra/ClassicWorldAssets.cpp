// Purpose: load models, textures and sounds for Classic world palettes.
// Entry points: the map palette functions.
// Collaborators: WorldAssetManifest and the data loader.
// Invariant: legacy asset order and names are preserved.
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

namespace World::Maps::Assets
{
void LoadLorenciaFauna()
{
    gLoadData.AccessModel(MODEL_BIRD01, L"Data\\Object1\\", L"Bird", 1);
    gLoadData.OpenTexture(MODEL_BIRD01, L"Object1\\");
    gLoadData.AccessModel(MODEL_FISH01, L"Data\\Object1\\", L"Fish", 1);
    gLoadData.OpenTexture(MODEL_FISH01, L"Object1\\");
}

void LoadDungeonFauna()
{
    gLoadData.AccessModel(MODEL_DUNGEON_STONE01, L"Data\\Object2\\", L"DungeonStone", 1);
    gLoadData.OpenTexture(MODEL_DUNGEON_STONE01, L"Object2\\");
    gLoadData.AccessModel(MODEL_BAT01, L"Data\\Object2\\", L"Bat", 1);
    gLoadData.OpenTexture(MODEL_BAT01, L"Object2\\");
    gLoadData.AccessModel(MODEL_RAT01, L"Data\\Object2\\", L"Rat", 1);
    gLoadData.OpenTexture(MODEL_RAT01, L"Object2\\");
}

void LoadDeviasPortals()
{
    vec3_t Pos, Ang;
    gLoadData.AccessModel(MODEL_NPC_SERBIS_DONKEY, L"Data\\Npc\\", L"obj_donkey");
    gLoadData.OpenTexture(MODEL_NPC_SERBIS_DONKEY, L"Npc\\");
    gLoadData.AccessModel(MODEL_NPC_SERBIS_FLAG, L"Data\\Npc\\", L"obj_flag");
    gLoadData.OpenTexture(MODEL_NPC_SERBIS_FLAG, L"Npc\\");

    Vector(0.f, 0.f, 0.f, Ang);
    Vector(0.f, 0.f, 270.f, Pos);
    Pos[0] = 191 * TERRAIN_SCALE;
    Pos[1] = 16 * TERRAIN_SCALE;
    CreateObject(MODEL_NPC_SERBIS_DONKEY, Pos, Ang);
    Pos[0] = 191 * TERRAIN_SCALE;
    Pos[1] = 17 * TERRAIN_SCALE;
    CreateObject(MODEL_NPC_SERBIS_FLAG, Pos, Ang);

    gLoadData.AccessModel(MODEL_WARP, L"Data\\Npc\\", L"warp01");
    gLoadData.AccessModel(MODEL_WARP2, L"Data\\Npc\\", L"warp02");
    gLoadData.AccessModel(MODEL_WARP3, L"Data\\Npc\\", L"warp03");
    gLoadData.OpenTexture(MODEL_WARP, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP2, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP3, L"Npc\\");
    Vector(0.f, 0.f, 10.f, Ang);
    Vector(0.f, 0.f, 0.f, Pos);
    Pos[0] = 53 * TERRAIN_SCALE + 50.f;
    Pos[1] = 92 * TERRAIN_SCALE + 20.f;
    CreateObject(MODEL_WARP, Pos, Ang);
}

void LoadNoriaPortals()
{
    gLoadData.AccessModel(MODEL_BUTTERFLY01, L"Data\\Object1\\", L"Butterfly", 1);
    gLoadData.OpenTexture(MODEL_BUTTERFLY01, L"Object1\\");
    gLoadData.AccessModel(MODEL_WARP, L"Data\\Npc\\", L"warp01");
    gLoadData.AccessModel(MODEL_WARP2, L"Data\\Npc\\", L"warp02");
    gLoadData.AccessModel(MODEL_WARP3, L"Data\\Npc\\", L"warp03");

    gLoadData.OpenTexture(MODEL_WARP, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP2, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP3, L"Npc\\");

    vec3_t Pos, Ang;
    Vector(0.f, 0.f, 10.f, Ang);
    Vector(0.f, 0.f, 0.f, Pos);
    Pos[0] = 223 * TERRAIN_SCALE;
    Pos[1] = 30 * TERRAIN_SCALE;
    CreateObject(MODEL_WARP, Pos, Ang);
}

void LoadMeteoAndBossProps()
{
    for (int i = 0; i < 5; i++)
        gLoadData.AccessModel(MODEL_BIG_METEO1 + i, L"Data\\Object6\\", L"Meteo", i + 1);

    gLoadData.AccessModel(MODEL_BOSS_HEAD, L"Data\\Object6\\", L"BossHead", 1);
    gLoadData.AccessModel(MODEL_PRINCESS, L"Data\\Object6\\", L"Princess", 1);
    for (int i = MODEL_BIG_METEO1; i <= MODEL_PRINCESS; i++)
        gLoadData.OpenTexture(i, L"Object6\\");
}

void LoadStadiumInsects()
{
    gLoadData.AccessModel(MODEL_BUG01, L"Data\\Object7\\", L"Bug", 1);
    gLoadData.OpenTexture(MODEL_BUG01, L"Object7\\");
}

void LoadAtlansWaterAndFish()
{
    for (int i = 1; i < 9; i++)
    {
        gLoadData.AccessModel(MODEL_FISH01 + i, L"Data\\Object8\\", L"Fish", i + 1);
        gLoadData.OpenTexture(MODEL_FISH01 + i, L"Object8\\");
    }

    for (int i = 0; i < 32; i++)
    {
        wchar_t FileName[100];
        if (i < 10)
            mu_swprintf(FileName, L"Object8\\wt0%d.jpg", i);
        else
            mu_swprintf(FileName, L"Object8\\wt%d.jpg", i);

        LoadBitmap(FileName, BITMAP_WATER + i, GL_LINEAR, GL_REPEAT, false);

        if (i < 10)
            mu_swprintf(FileName, L"wt0%d.jpg", i);
        else
            mu_swprintf(FileName, L"wt%d.jpg", i);
        wcscpy(Bitmaps[BITMAP_WATER + i].FileName, FileName);
    }
}

void LoadTarkanDesert()
{
    LoadBitmap(L"Object9\\sand01.jpg", BITMAP_CHROME + 2, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Object9\\sand02.jpg", BITMAP_CHROME + 3, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Object9\\Impack03.jpg", BITMAP_IMPACT, GL_LINEAR, GL_CLAMP_TO_EDGE);
    gLoadData.AccessModel(MODEL_BUG01 + 1, L"Data\\Object9\\", L"Bug", 2);
    gLoadData.OpenTexture(MODEL_BUG01 + 1, L"Object9\\");
}

void LoadIcarusClouds()
{
    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);
    gLoadData.AccessModel(MODEL_CLOUD, L"Data\\Object11\\", L"cloud");
    gLoadData.OpenTexture(MODEL_CLOUD, L"Object11\\");

    LoadBitmap(L"Effect\\cloudLight.jpg", BITMAP_CLOUD + 1, GL_LINEAR, GL_CLAMP_TO_EDGE);
}
}

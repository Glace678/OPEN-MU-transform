// Purpose: load models, textures and sounds for Expansion world palettes.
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
void LoadElbeland()
{
    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\Map_Smoke1.jpg", BITMAP_CHROME + 2, GL_LINEAR, GL_REPEAT);
    gLoadData.AccessModel(MODEL_EAGLE, L"Data\\Object52\\", L"sos3bi01");
    gLoadData.OpenTexture(MODEL_EAGLE, L"Object52\\");
    if (gMapManager.WorldActive == WD_51HOME_6TH_CHAR)
    {
        gLoadData.AccessModel(MODEL_MAP_TORNADO, L"Data\\Object52\\", L"typhoonall");
        gLoadData.OpenTexture(MODEL_MAP_TORNADO, L"Object52\\");

        gLoadData.AccessModel(MODEL_TOTEMGOLEM_PART1, L"Data\\Monster\\", L"totemhead");
        gLoadData.OpenTexture(MODEL_TOTEMGOLEM_PART1, L"Monster\\");
        gLoadData.AccessModel(MODEL_TOTEMGOLEM_PART2, L"Data\\Monster\\", L"totembody");
        gLoadData.OpenTexture(MODEL_TOTEMGOLEM_PART2, L"Monster\\");
        gLoadData.AccessModel(MODEL_TOTEMGOLEM_PART3, L"Data\\Monster\\", L"totemleft");
        gLoadData.OpenTexture(MODEL_TOTEMGOLEM_PART3, L"Monster\\");
        gLoadData.AccessModel(MODEL_TOTEMGOLEM_PART4, L"Data\\Monster\\", L"totemright");
        gLoadData.OpenTexture(MODEL_TOTEMGOLEM_PART4, L"Monster\\");
        gLoadData.AccessModel(MODEL_TOTEMGOLEM_PART5, L"Data\\Monster\\", L"totemleg");
        gLoadData.OpenTexture(MODEL_TOTEMGOLEM_PART5, L"Monster\\");
        gLoadData.AccessModel(MODEL_TOTEMGOLEM_PART6, L"Data\\Monster\\", L"totemleg2");
        gLoadData.OpenTexture(MODEL_TOTEMGOLEM_PART6, L"Monster\\");

        LoadWaveFile(SOUND_ELBELAND_VILLAGEPROTECTION01, L"Data\\Sound\\w52\\SE_Obj_villageprotection01.wav",
                     1);
        LoadWaveFile(SOUND_ELBELAND_WATERFALLSMALL01, L"Data\\Sound\\w52\\SE_Obj_waterfallsmall01.wav", 1);
        LoadWaveFile(SOUND_ELBELAND_WATERWAY01, L"Data\\Sound\\w52\\SE_Obj_waterway01.wav", 1);
        LoadWaveFile(SOUND_ELBELAND_ENTERDEVIAS01, L"Data\\Sound\\w52\\SE_Obj_enterdevias01.wav", 1);
        LoadWaveFile(SOUND_ELBELAND_WATERSMALL01, L"Data\\Sound\\w52\\SE_Obj_watersmall01.wav", 1);
        LoadWaveFile(SOUND_ELBELAND_RAVINE01, L"Data\\Sound\\w52\\SE_Amb_ravine01.wav", 1);
        LoadWaveFile(SOUND_ELBELAND_ENTERATLANCE01, L"Data\\Sound\\w52\\SE_Amb_enteratlance01.wav", 1);
    }
}

void LoadDoppelgangerLava()
{
    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\FireSnuff.jpg", BITMAP_FIRE_SNUFF, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\WATERFALL2.jpg", BITMAP_CHROME3, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\clud64.jpg", BITMAP_CLUD64, GL_LINEAR, GL_CLAMP_TO_EDGE);
}

void LoadVulcanus()
{
    gLoadData.AccessModel(MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_HEAD, L"Data\\Monster\\", L"pk_manhead_green");
    gLoadData.OpenTexture(MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_HEAD, L"Monster\\");

    gLoadData.AccessModel(MODEL_PKFIELD_ASSASSIN_EFFECT_RED_HEAD, L"Data\\Monster\\", L"pk_manhead_red");
    gLoadData.OpenTexture(MODEL_PKFIELD_ASSASSIN_EFFECT_RED_HEAD, L"Monster\\");

    gLoadData.AccessModel(MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_BODY, L"Data\\Monster\\", L"assassin_dieg");
    gLoadData.OpenTexture(MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_BODY, L"Monster\\");

    gLoadData.AccessModel(MODEL_PKFIELD_ASSASSIN_EFFECT_RED_BODY, L"Data\\Monster\\", L"assassin_dier");
    gLoadData.OpenTexture(MODEL_PKFIELD_ASSASSIN_EFFECT_RED_BODY, L"Monster\\");
}

void LoadSwampOfPeace()
{
    LoadBitmap(L"Effect\\Map_Smoke1.jpg", BITMAP_CHROME + 2, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Effect\\Map_Smoke2.tga", BITMAP_CHROME + 3, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Monster\\red_shadows.jpg", BITMAP_SHADOW_PAWN_RED, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Monster\\blue_shadows.jpg", BITMAP_SHADOW_KINGHT_BLUE, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Monster\\green_shadows.jpg", BITMAP_SHADOW_ROOK_GREEN, GL_LINEAR, GL_REPEAT);

    struct ModelAsset
    {
        int id;
        const wchar_t* modelName;
    };
    constexpr ModelAsset assets[]{
        {MODEL_SHADOW_PAWN_ANKLE_LEFT, L"shadow_pawn_7_ankle_left"},
        {MODEL_SHADOW_PAWN_ANKLE_RIGHT, L"shadow_pawn_7_ankle_right"},
        {MODEL_SHADOW_PAWN_BELT, L"shadow_pawn_7_belt"},
        {MODEL_SHADOW_PAWN_CHEST, L"shadow_pawn_7_chest"},
        {MODEL_SHADOW_PAWN_HELMET, L"shadow_pawn_7_helmet"},
        {MODEL_SHADOW_PAWN_KNEE_LEFT, L"shadow_pawn_7_knee_left"},
        {MODEL_SHADOW_PAWN_KNEE_RIGHT, L"shadow_pawn_7_knee_right"},
        {MODEL_SHADOW_PAWN_WRIST_LEFT, L"shadow_pawn_7_wrist_left"},
        {MODEL_SHADOW_PAWN_WRIST_RIGHT, L"shadow_pawn_7_wrist_right"},
        {MODEL_SHADOW_KNIGHT_ANKLE_LEFT, L"shadow_knight_7_ankle_left"},
        {MODEL_SHADOW_KNIGHT_ANKLE_RIGHT, L"shadow_knight_7_ankle_right"},
        {MODEL_SHADOW_KNIGHT_BELT, L"shadow_knight_7_belt"},
        {MODEL_SHADOW_KNIGHT_CHEST, L"shadow_knight_7_chest"},
        {MODEL_SHADOW_KNIGHT_HELMET, L"shadow_knight_7_helmet"},
        {MODEL_SHADOW_KNIGHT_KNEE_LEFT, L"shadow_knight_7_knee_left"},
        {MODEL_SHADOW_KNIGHT_KNEE_RIGHT, L"shadow_knight_7_knee_right"},
        {MODEL_SHADOW_KNIGHT_WRIST_LEFT, L"shadow_knight_7_wrist_left"},
        {MODEL_SHADOW_KNIGHT_WRIST_RIGHT, L"shadow_knight_7_wrist_right"},
        {MODEL_SHADOW_ROOK_ANKLE_LEFT, L"shadow_rock_7_ankle_left"},
        {MODEL_SHADOW_ROOK_ANKLE_RIGHT, L"shadow_rock_7_ankle_right"},
        {MODEL_SHADOW_ROOK_BELT, L"shadow_rock_7_belt"},
        {MODEL_SHADOW_ROOK_CHEST, L"shadow_rock_7_chest"},
        {MODEL_SHADOW_ROOK_HELMET, L"shadow_rock_7_helmet"},
        {MODEL_SHADOW_ROOK_KNEE_LEFT, L"shadow_rock_7_knee_left"},
        {MODEL_SHADOW_ROOK_KNEE_RIGHT, L"shadow_rock_7_knee_right"},
        {MODEL_SHADOW_ROOK_WRIST_LEFT, L"shadow_rock_7_wrist_left"},
        {MODEL_SHADOW_ROOK_WRIST_RIGHT, L"shadow_rock_7_wrist_right"},
        {MODEL_EX01_SHADOW_MASTER_ANKLE_LEFT, L"ex01shadow_rock_7_ankle_left"},
        {MODEL_EX01_SHADOW_MASTER_ANKLE_RIGHT, L"ex01shadow_rock_7_ankle_right"},
        {MODEL_EX01_SHADOW_MASTER_BELT, L"ex01shadow_rock_7_belt"},
        {MODEL_EX01_SHADOW_MASTER_CHEST, L"ex01shadow_rock_7_chest"},
        {MODEL_EX01_SHADOW_MASTER_HELMET, L"ex01shadow_rock_7_helmet"},
        {MODEL_EX01_SHADOW_MASTER_KNEE_LEFT, L"ex01shadow_rock_7_knee_left"},
        {MODEL_EX01_SHADOW_MASTER_KNEE_RIGHT, L"ex01shadow_rock_7_knee_right"},
        {MODEL_EX01_SHADOW_MASTER_WRIST_LEFT, L"ex01shadow_rock_7_wrist_left"},
        {MODEL_EX01_SHADOW_MASTER_WRIST_RIGHT, L"ex01shadow_rock_7_wrist_right"},
    };
    for (const auto& asset : assets)
    {
        gLoadData.AccessModel(asset.id, L"Data\\Monster\\", asset.modelName);
        gLoadData.OpenTexture(asset.id, L"Monster\\");
    }
}

void LoadDoppelgangerSnow()
{
    LoadBitmap(L"Effect\\clouds.jpg", BITMAP_CLOUD, GL_LINEAR, GL_CLAMP_TO_EDGE);
    LoadBitmap(L"Effect\\Map_Smoke1.jpg", BITMAP_CHROME + 2, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Object9\\sand02.jpg", BITMAP_CHROME + 3, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Effect\\Chrome08.jpg", BITMAP_CHROME8, GL_LINEAR, GL_CLAMP_TO_EDGE);
}

void LoadRaklion()
{
    LoadBitmap(L"Effect\\Map_Smoke1.jpg", BITMAP_CHROME + 2, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Object9\\sand02.jpg", BITMAP_CHROME + 3, GL_LINEAR, GL_REPEAT);
    LoadBitmap(L"Effect\\Chrome08.jpg", BITMAP_CHROME8, GL_LINEAR, GL_CLAMP_TO_EDGE);

    gLoadData.AccessModel(MODEL_FALL_STONE_EFFECT, L"Data\\Object47\\", L"Stoneeffec");
    gLoadData.OpenTexture(MODEL_FALL_STONE_EFFECT, L"Object47\\");
    gLoadData.AccessModel(MODEL_WARP, L"Data\\Npc\\", L"warp01");
    gLoadData.AccessModel(MODEL_WARP2, L"Data\\Npc\\", L"warp02");
    gLoadData.AccessModel(MODEL_WARP3, L"Data\\Npc\\", L"warp03");
    gLoadData.OpenTexture(MODEL_WARP, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP2, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP3, L"Npc\\");
    gLoadData.AccessModel(MODEL_WARP4, L"Data\\Npc\\", L"warp01");
    gLoadData.AccessModel(MODEL_WARP5, L"Data\\Npc\\", L"warp02");
    gLoadData.AccessModel(MODEL_WARP6, L"Data\\Npc\\", L"warp03");
    gLoadData.OpenTexture(MODEL_WARP4, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP5, L"Npc\\");
    gLoadData.OpenTexture(MODEL_WARP6, L"Npc\\");
    gLoadData.AccessModel(MODEL_SUMMON, L"Data\\SKill\\", L"nightmaresum");
    gLoadData.OpenTexture(MODEL_SUMMON, L"SKill\\");
    gLoadData.AccessModel(MODEL_STORM2, L"Data\\SKill\\", L"boswind");
    gLoadData.OpenTexture(MODEL_STORM2, L"SKill\\");

    LoadWaveFile(SOUND_KANTURU_3RD_MAYAHAND_ATTACK2, L"Data\\Sound\\w39\\maya_hand_attack-02.wav", 1);

    vec3_t vPos, vAngle;
    if (gMapManager.WorldActive == WD_57ICECITY)
    {
        Vector(0.f, 0.f, 35.f, vAngle);
        Vector(0.f, 0.f, 0.f, vPos);
        vPos[0] = 162 * TERRAIN_SCALE;
        vPos[1] = 83 * TERRAIN_SCALE;
        CreateObject(MODEL_WARP, vPos, vAngle);

        Vector(0.f, 0.f, 80.f, vAngle);
        Vector(0.f, 0.f, 0.f, vPos);
        vPos[0] = 171 * TERRAIN_SCALE;
        vPos[1] = 24 * TERRAIN_SCALE;
        CreateObject(MODEL_WARP4, vPos, vAngle);
    }
    else if (gMapManager.WorldActive == WD_58ICECITY_BOSS)
    {
        Vector(0.f, 0.f, 85.f, vAngle);
        Vector(0.f, 0.f, 0.f, vPos);
        vPos[0] = 169 * TERRAIN_SCALE;
        vPos[1] = 24 * TERRAIN_SCALE;
        CreateObject(MODEL_WARP4, vPos, vAngle);

        Vector(0.f, 0.f, 85.f, vAngle);
        Vector(0.f, 0.f, 0.f, vPos);
        vPos[0] = 170 * TERRAIN_SCALE;
        vPos[1] = 24 * TERRAIN_SCALE;
        CreateObject(MODEL_WARP4, vPos, vAngle);
    }
}
}

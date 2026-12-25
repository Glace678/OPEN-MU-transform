// 职责：处理鱼类及共用鱼槽的地表小动物更新。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "Engine/Object/WorldInstanceStamps.h"
#include "GOBoidInternal.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Audio/DSPlaySound.h"
#include "World/MapInfra/MapManager.h"

namespace mu::boid
{
namespace
{
bool CanSpawnFish(int Index)
{
    return (gMapManager.WorldActive == WD_0LORENCIA && TerrainMappingLayer1[Index] == 5) ||
        (gMapManager.WorldActive == WD_1DUNGEON && TerrainWall[Index] < TW_NOGROUND) ||
        (gMapManager.WorldActive == WD_6STADIUM && TerrainWall[Index] < TW_NOGROUND) ||
        ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
         (TerrainWall[Index] == 0 || TerrainWall[Index] == TW_CHARACTER)) ||
        (gMapManager.InHellas() && (TerrainWall[Index] == 0 || TerrainWall[Index] == TW_CHARACTER)) ||
        (M33Aida::IsInAida() && (TerrainWall[Index] == 0 || TerrainWall[Index] == TW_CHARACTER)) ||
        ((gMapManager.WorldActive == WD_8TARKAN || gMapManager.WorldActive == WD_34CRYWOLF_1ST) &&
         (TerrainWall[Index] == 0 || TerrainWall[Index] == TW_CHARACTER));
}

void InitFish(OBJECT* o)
{
    vec3_t spawnPosition;
    VectorCopy(o->Position, spawnPosition);
    o->Initialize();
    VectorCopy(spawnPosition, o->Position);
    Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Fish, MAX_FISHS>::Birth(Fishs, o);
    o->Live        = true;
    o->Alpha       = 0.f;
    o->AlphaTarget = 1.f;
    o->BlendMesh   = -1;
    Vector(0.5f, 0.5f, 0.5f, o->Light);
    Vector(0.f, 0.f, 0.f, o->Angle);
    o->LightEnable = true;
    o->AlphaEnable = true;
    o->SubType     = 0;
    o->HiddenMesh  = -1;
    o->LifeTime    = SimRandom() % 128;
    o->Scale       = (float)(SimRandom() % 4 + 4) * 0.1f;
    o->Gravity     = 13;
    o->bBillBoard  = true;
}

void InitCrywolfFish(OBJECT* o)
{
    if (Hero->SafeZone != true)
    {
        o->Type     = MODEL_SCOLPION;
        o->Scale    = (float)(SimRandom() % 4 + 8) * 0.1f;
        o->Velocity = (((SimRandom() % 8 + 1)) * 0.1f) / o->Scale;
        VectorCopy(o->Position, o->EyeLeft);
        o->Gravity  = 1;
        o->LifeTime = 100;
        CreateJointFpsChecked(BITMAP_SCOLPION_TAIL, o->Position, o->Position, o->Angle, 0, o, 30.f);
    }
    else
        o->Live = false;
}

void InitAtlansFish(OBJECT* o)
{
    o->Scale = (float)(SimRandom() % 2 + 8) * 0.1f;
    if (Hero->Object.Position[1] * 0.01f < 128)
    {
        o->Type     = MODEL_FISH01 + 1 + 2 + SimRandom() % 4;
        o->Velocity = 1.f / o->Scale;
        if (SimChance(2))
            o->Gravity = 2;
        else
            o->Gravity = 3;
    }
    else
    {
        o->Type = MODEL_FISH01 + 1 + 6 + SimRandom() % 2;
        if (o->Type == MODEL_FISH01 + 7 || o->Type == MODEL_FISH01 + 8)
        {
            o->BlendMesh      = 0;
            o->BlendMeshLight = 1.f;
        }
        o->Velocity = 0.5f / o->Scale;
        if (SimChance(2))
            o->Gravity = 1;
        else
            o->Gravity = 2;
    }
    o->Timer = (float)(SimRandom() % 32) * 0.1f;
    o->Position[2] =
        RequestTerrainHeight(o->Position[0], o->Position[1]) + (float)(SimRandom() % 150 + 50);
}

void SelectFishType(OBJECT* o)
{
    switch (gMapManager.WorldActive)
    {
        case WD_0LORENCIA:
            o->Type        = MODEL_FISH01;
            o->AlphaTarget = (float)(SimRandom() % 2 + 2) * 0.1f;
            o->Velocity    = 0.6f / o->Scale;
            break;
        case WD_1DUNGEON:
            o->Type     = MODEL_RAT01;
            o->Velocity = 0.6f / o->Scale;
            break;
        case WD_6STADIUM:
            o->Type     = MODEL_BUG01;
            o->Velocity = 0.6f / o->Scale;
            break;
        case WD_33AIDA:
        case WD_8TARKAN:
            o->Type     = MODEL_BUG01 + 1;
            o->Scale    = (float)(SimRandom() % 4 + 8) * 0.1f;
            o->Velocity = 2.5f / o->Scale;
            o->Gravity  = 9;
            o->LifeTime = 100;
            VectorCopy(o->Position, o->EyeLeft);
            CreateJointFpsChecked(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 4, o, 30.f);
            break;
        case WD_34CRYWOLF_1ST:
            InitCrywolfFish(o);
            break;
        case WD_7ATLANSE:
        case WD_67DOPPLEGANGER3:
            InitAtlansFish(o);
            break;
    }
}

void InitHellasFish(OBJECT* o)
{
    o->Type     = -1;
    o->Scale    = (float)(SimRandom() % 4 + 8) * 0.1f;
    o->Velocity = 2.5f / o->Scale;
    o->Gravity  = 9;
    o->LifeTime = 70;
    CreateJointFpsChecked(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 8, o, 50.f);
}

void UpdateFishAnimation(OBJECT* o)
{
    if (o->Type >= 0 && o->Type < MAX_MODELS)
    {
        BMD* b           = &Models[o->Type];
        b->CurrentAction = o->CurrentAction;

        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity * 0.5f,
                         o->Position, o->Angle);
    }
    if (o->Type == MODEL_FISH01 + 7 || o->Type == MODEL_FISH01 + 8)
    {
        o->BlendMeshLight = sinf(o->Timer) * 0.4f + 0.5f;
        o->Timer += 0.1f;
    }
}

void MoveFishBody(OBJECT* o, int i)
{
    if (o->Type == MODEL_BUG01 || o->Type == MODEL_SCOLPION)
        SetAction(o, 1);
    else
        SetAction(o, 0);
    MoveBoid(o, i, Fishs, MAX_FISHS);
    AngleMatrix(o->Angle, o->Matrix);
    vec3_t Position, Direction;
    Vector(o->Velocity * (float)(SimRandom() % 4 + 6), 0.f, 0.f, Position);
    VectorRotate(Position, o->Matrix, Direction);
    VectorAddScaled(o->Position, Direction, o->Position, 1.f);
    if (gMapManager.WorldActive != WD_7ATLANSE && gMapManager.InHellas() == false &&
        gMapManager.WorldActive != WD_67DOPPLEGANGER3)
    {
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    }
    o->Direction[0] = o->Position[0] + 3.f * Direction[0];
    o->Direction[1] = o->Position[1] + 3.f * Direction[1];
}

void TurnBlockedFish(OBJECT* o, int Index)
{
    if (gMapManager.WorldActive == WD_8TARKAN || gMapManager.InHellas() || M33Aida::IsInAida())
    {
        if (TerrainWall[Index] == 1 || TerrainWall[Index] >= TW_NOGROUND)
        {
            o->Angle[2] += 180.f;
            if (o->Angle[2] >= 360.f)
                o->Angle[2] -= 360.f;
            o->SubType++;
        }
        else
        {
            if (o->SubType > 0)
                o->SubType--;
        }

        if (gMapManager.InHellas() && o->LifeTime <= 1)
        {
            o->Live = false;
        }
    }
    else if ((o->Type == MODEL_FISH01 && TerrainMappingLayer1[Index] != 5) ||
             (o->Type == MODEL_RAT01 && TerrainWall[Index] >= TW_NOGROUND) ||
             ((gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
              (TerrainWall[Index] == 1 || TerrainWall[Index] >= TW_NOGROUND)))
    {
        o->Angle[2] += 180.f;
        if (o->Angle[2] >= 360.f)
            o->Angle[2] -= 360.f;
        o->SubType++;
    }
    else
    {
        if (o->SubType > 0)
            o->SubType--;
    }
    if (o->SubType >= 2)
        o->Live = false;
}

void TrackFishAndSound(OBJECT* o)
{
    if (o->Type == MODEL_BUG01 + 1 || o->Type == MODEL_SCOLPION)
    {
        VectorCopy(o->Position, o->EyeLeft);
    }

    float dx    = o->Position[0] - Hero->Object.Position[0];
    float dy    = o->Position[1] - Hero->Object.Position[1];
    const float distanceSquared = dx * dx + dy * dy;
    if (distanceSquared >= 1500.f * 1500.f)
        o->Live = false;

    if (distanceSquared < 600.f * 600.f && o->Type == MODEL_RAT01 && SimChance(256))
        PlayBuffer(SOUND_RAT01, o);
}

int FishSlots()
{
    const int world = gMapManager.WorldActive;
    if (world == WD_7ATLANSE || world == WD_67DOPPLEGANGER3 || world == WD_8TARKAN || world == WD_34CRYWOLF_1ST ||
        gMapManager.InHellas())
        return MAX_FISHS;

    return 3;
}

int FishTile(const OBJECT* o)
{
    return TERRAIN_INDEX_REPEAT(static_cast<int>(o->Position[0] / TERRAIN_SCALE),
                                 static_cast<int>(o->Position[1] / TERRAIN_SCALE));
}

void SpawnFish(OBJECT* o)
{
    Vector(Hero->Object.Position[0] + static_cast<float>(SimRandom() % 1024 - 512),
           Hero->Object.Position[1] + static_cast<float>(SimRandom() % 1024 - 512),
           Hero->Object.Position[2], o->Position);
    if (!CanSpawnFish(FishTile(o)))
        return;

    InitFish(o);
    SelectFishType(o);
    if (gMapManager.InHellas())
        InitHellasFish(o);
}

void StepFish(OBJECT* o, int slot)
{
    UpdateFishAnimation(o);
    const bool isFish = o->Type >= MODEL_FISH01 && o->Type <= MODEL_FISH01 + 10;
    if (isFish || o->LifeTime > 0)
    {
        MoveFishBody(o, slot);
        TurnBlockedFish(o, FishTile(o));
        TrackFishAndSound(o);
    }
    else
        SetAction(o, 0);

    o->LifeTime--;
    if (o->LifeTime <= 0 && o->Type != MODEL_BUG01 && SimChance(64))
        o->LifeTime = SimRandom() % 128;
    Alpha(o);
}
}  // namespace

void TickFish()
{
    const int slots = FishSlots();
    for (int slot = 0; slot < slots; ++slot)
    {
        OBJECT* o = &Fishs[slot];
        if (!o->Live)
            SpawnFish(o);
        if (o->Live)
            StepFish(o, slot);
    }
}
}

// 职责：维护环境群落的出生、生命周期与场景事件。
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

int EnableEvent = 0;

namespace mu::boid
{
namespace
{
// 此冷却归环境群时钟所有，以防地图重进或外部画面随机流影响生成。
double lastBahamutMs{};

int TrySpawnBahamut(OBJECT* o)
{
    if (!gMapManager.InHellas())
        return 0;
    constexpr double cooldownMs = 4000.0;
    if (lastBahamutMs >= WorldTime - cooldownMs)
    {
        o->Live = false;
        return 1;
    }

    lastBahamutMs = WorldTime;
    o->Live = true;
    OpenMonsterModel(MONSTER_MODEL_BAHAMUT);
    o->Type = MODEL_BAHAMUT;
    o->Scale = 2.5f + static_cast<float>(SimRandom() % 3 + 6) * 0.05f;
    o->Alpha = 1.f;
    o->AlphaTarget = o->Alpha;
    o->Velocity = static_cast<float>(SimRandom() % 10 + 10) * 0.04f;
    o->Gravity = SimRandom() % 3 - 1.5f;
    o->LightEnable = true;
    o->AlphaEnable = false;
    o->SubType = 0;
    o->HiddenMesh = 5;
    o->BlendMesh = -1;
    o->LifeTime = 200;
    o->CurrentAction = MONSTER01_WALK;
    SetAction(o, o->CurrentAction);
    Vector(0.f, 0.f, 90.f - SimRandom() % 30 - 15, o->Angle);
    Vector(Hero->Object.Position[0] - 1000 - SimRandom() % 200, Hero->Object.Position[1] - 500 + SimRandom() % 200,
           Hero->Object.Position[2] - 800.f, o->Position);
    return 1;
}

void MoveBahamut(OBJECT* o)
{
    o->Angle[2] += o->Gravity;
    if (SimChance(5))
        o->Gravity *= -1;
    if (o->LifeTime < 20)
    {
        o->Alpha *= 1.f / 1.2f;
        o->Velocity += 0.5f;
        o->Angle[0] += 2.f;
    }
    if (o->LifeTime < 0)
        o->Live = false;
}

void EmitMeteor()
{
    vec3_t  Position, Angle, Light;
    if (SimChance(40))
    {
        Vector(Hero->Object.Position[0] + (float)(SimRandom() % 600 - 200),
               Hero->Object.Position[1] + (float)(SimRandom() % 400 + 200), Hero->Object.Position[2] + 300.f, Position);
        Vector(0.f, 0.f, 0.f, Angle);
        Vector(1.f, 1.f, 1.f, Light);
        CreateEffect(MODEL_FIRE, Position, Angle, Light, 3);
        PlayBuffer(SOUND_METEORITE01);
    }
}

void TryCreateEventDragon(OBJECT* o)
{
    if (!SimChance(300))
        return;

    o->Initialize();
    Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Boid, MAX_BOIDS>::Birth(Boids, o);
    o->Live = true;
    OpenMonsterModel(MONSTER_MODEL_DRAGON);
    o->Type        = MODEL_DRAGON_;
    o->Scale       = (float)(SimRandom() % 3 + 6) * 0.1f;
    o->Alpha       = 1.f;
    o->AlphaTarget = 1.f;
    o->Velocity    = 0.5f;
    o->LightEnable = true;
    o->AlphaEnable = false;
    o->SubType     = 0;
    o->HiddenMesh  = -1;
    o->BlendMesh   = -1;
    o->LifeTime    = 128 + SimRandom() % 128;
    o->Timer       = (float)(SimRandom() % 10) * 0.1f;
    Vector(0.f, 0.f, -90.f, o->Angle);
    if (EnableEvent == 3)
    {
        o->SubType = 1;
    }
    Vector(Hero->Object.Position[0] + (float)(SimRandom() % 600 - 100),
           Hero->Object.Position[1] + (float)(SimRandom() % 400 + 200), Hero->Object.Position[2] + 300.f,
           o->Position);
}

bool CanSpawnBoid(int slot, int terrainIndex)
{
    const int world = gMapManager.WorldActive;
    return world == WD_0LORENCIA || world == WD_1DUNGEON || world == WD_3NORIA || world == WD_4LOSTTOWER ||
           world == WD_10HEAVEN ||
           ((world == WD_7ATLANSE || world == WD_67DOPPLEGANGER3) &&
            (TerrainWall[terrainIndex] == 0 || TerrainWall[terrainIndex] == TW_CHARACTER)) ||
           gMapManager.InBloodCastle() || gMapManager.InHellas() ||
           (world == WD_51HOME_6TH_CHAR && slot < 1 && SimChance(500) && !Hero->SafeZone);
}

void InitBoid(OBJECT* o)
{
    o->Initialize();
    Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Boid, MAX_BOIDS>::Birth(Boids, o);
    o->Live        = true;
    o->Velocity    = 1.f;
    o->LightEnable = true;
    o->LifeTime    = 0;
    o->SubType     = 0;
    Vector(0.5f, 0.5f, 0.5f, o->Light);
    o->Alpha         = 0.f;
    o->AlphaTarget   = 1.f;
    o->Gravity       = 13;
    o->AI            = 0;
    o->CurrentAction = 0;
}

void InitBoidFallback(OBJECT* o)
{
    o->AlphaEnable = true;
    o->Scale       = 0.8f;
    o->ShadowScale = 10.f;
    o->HiddenMesh  = -1;
    o->BlendMesh   = -1;
    o->Timer       = (float)(SimRandom() % 314) * 0.01f;
    Vector(Hero->Object.Position[0] + (float)(SimRandom() % 1024 - 512),
           Hero->Object.Position[1] + (float)(SimRandom() % 1024 - 512), Hero->Object.Position[2],
           o->Position);
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + (float)(SimRandom() % 200 + 150);
    Vector(0.f, 0.f, 0.f, o->Angle);
}

int SelectBoidType(OBJECT* o, int i)
{
    int iCreateBoid = 0;
    if (gMapManager.WorldActive == WD_0LORENCIA)
        o->Type = MODEL_BIRD01;
    else if (gMapManager.WorldActive == WD_1DUNGEON || gMapManager.WorldActive == WD_4LOSTTOWER)
        o->Type = MODEL_BAT01;
    else if (gMapManager.WorldActive == WD_3NORIA)
    {
        o->Type        = MODEL_BUTTERFLY01;
        o->Velocity    = 0.3f;
        o->LightEnable = false;
        Vector(1.f, 1.f, 1.f, o->Light);
    }
    else if (gMapManager.InBloodCastle() == true)
    {
        o->Type = MODEL_CROW;
    }
    else if (gMapManager.WorldActive == WD_51HOME_6TH_CHAR)
    {
        o->Type           = MODEL_MAP_TORNADO;
        o->Velocity       = 0.0f;
        o->BlendMeshLight = 0.0f;
        o->HeadAngle[0]   = (SimRandom() % 314) / 100.0f;
        o->Position[1] += 5.0f;
        o->m_bRenderAfterCharacter = true;
    }
    else
    {
        if (iCreateBoid == 0)
        {
            iCreateBoid = CreateDragon(o, i);
        }
        if (iCreateBoid == 0)
        {
            iCreateBoid = CreateAtlanseFish(o);
        }
        if (iCreateBoid == 0)
        {
            iCreateBoid = TrySpawnBahamut(o);
        }
    }
    return iCreateBoid;
}

void StepEventDragon(OBJECT* o, BMD* b, float PlaySpeed)
{
    SetAction(o, MONSTER01_DIE + 1);
    b->CurrentAction = o->CurrentAction;
    b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, PlaySpeed, o->Position,
                     o->Angle);
    AngleMatrix(o->Angle, o->Matrix);
    vec3_t Position, Direction;
    Vector(o->Scale * 40.f, 0.f, 0.f, Position);
    VectorRotate(Position, o->Matrix, Direction);
    VectorAddScaled(o->Position, Direction, o->Position, 1.f);
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 300.f;
    o->Position[2] += -absf(sinf(o->Timer)) * 100.f + 100.f;
    o->Timer += o->Scale * 0.05f;
    --o->LifeTime;
    if (o->LifeTime <= 0)
        o->Live = false;
    if (SimChance(128))
        PlayBuffer(SOUND_MONSTER_BULLATTACK1);
}

void MoveBoidSpecies(OBJECT* o, int i)
{
    switch (o->Type)
    {
        case MODEL_BAT01:
            MoveBat(o);
            break;

        case MODEL_BUTTERFLY01:
            MoveButterFly(o);
            break;

        case MODEL_BIRD01:
        case MODEL_CROW:
            MoveBird(o);
            break;

        case MODEL_SPEARSKILL:
            MoveHeavenBug(o, i);
            break;

        case MODEL_BAHAMUT:
            MoveBahamut(o);
            break;

        case MODEL_EAGLE:
            MoveEagle(o);
            break;
        case MODEL_MAP_TORNADO:
            MoveTornado(o);
            break;
    }
}

void FinishBoidTurn(OBJECT* o, int Index)
{
    if (o->LifeTime <= 0 &&
        (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3) &&
        TerrainWall[Index] == TW_SAFEZONE)
    {
        o->Angle[2] += 180.f;
        if (o->Angle[2] >= 360.f)
            o->Angle[2] -= 360.f;
        o->LifeTime = 10;
        o->SubType++;
    }

    if (o->Type != MODEL_EAGLE && o->Type != MODEL_MAP_TORNADO && o->SubType >= 2)
        o->Live = false;

    --o->LifeTime;
}

void PlayBoidSounds(OBJECT* o, int terrainIndex)
{
    const float dx = o->Position[0] - Hero->Object.Position[0];
    const float dy = o->Position[1] - Hero->Object.Position[1];
    if (dx * dx + dy * dy >= 600.f * 600.f)
        return;

    switch (o->Type)
    {
        case MODEL_BIRD01:
            if (SimChance(512))
                PlayBuffer(SOUND_BIRD01, o);
            if (SimChance(512))
                PlayBuffer(SOUND_BIRD02, o);
            break;
        case MODEL_BAT01:
            if (SimChance(256))
                PlayBuffer(SOUND_BAT01, o);
            break;
        case MODEL_CROW:
            if (TerrainWall[terrainIndex] == TW_SAFEZONE && SimChance(128))
                PlayBuffer(SOUND_CROW, o);
            break;
    }
}

int FlockSlots()
{
    switch (gMapManager.WorldActive)
    {
        case WD_7ATLANSE:
        case WD_67DOPPLEGANGER3:
            return MAX_BOIDS;
        case WD_10HEAVEN:
            return 13;
        case WD_51HOME_6TH_CHAR:
            return 2;
        default:
            return gMapManager.InHellas() ? 2 : 5;
    }
}

void StepBoid(OBJECT* o, int slot, int terrainIndex)
{
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;

    BMD* model = &Models[o->Type];
    float speed = 1.f;
    if (o->Type == MODEL_DRAGON_ || o->Type == MODEL_BAHAMUT)
        speed = 0.5f;

    if (EnableEvent != 0 && o->Type == MODEL_DRAGON_)
    {
        StepEventDragon(o, model, speed);
        Alpha(o);
        return;
    }

    model->CurrentAction = o->CurrentAction;
    if (gMapManager.WorldActive == WD_51HOME_6TH_CHAR && model->Actions != nullptr &&
        model->NumActions > 0 && model->CurrentAction < model->NumActions)
    {
        speed = model->Actions[model->CurrentAction].PlaySpeed;
    }
    model->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, speed, o->Position, o->Angle);
    MoveBoidSpecies(o, slot);
    MoveBoidGroup(o, slot);
    FinishBoidTurn(o, terrainIndex);
    PlayBoidSounds(o, terrainIndex);
    Alpha(o);
}

void TrySpawnBoid(OBJECT* o, int slot, int terrainIndex)
{
    if (EnableEvent != 0)
    {
        TryCreateEventDragon(o);
        return;
    }

    if (!CanSpawnBoid(slot, terrainIndex))
        return;

    InitBoid(o);
    if (SelectBoidType(o, slot) != 1)
        InitBoidFallback(o);
}
}  // namespace

void ResetFlockWorld()
{
    lastBahamutMs = 0.0;
}

void TickFlock()
{
    if (EnableEvent != 0)
        EmitMeteor();

    const int terrainIndex = TERRAIN_INDEX_REPEAT(static_cast<int>(Hero->Object.Position[0] / TERRAIN_SCALE),
                                                   static_cast<int>(Hero->Object.Position[1] / TERRAIN_SCALE));
    const bool hellasRoll = gMapManager.InHellas();
    const int slots = FlockSlots();
    for (int slot = 0; slot < slots; ++slot)
    {
        const bool canCreate = !hellasRoll || SimRandom() % 10 == 0;
        OBJECT* o = &Boids[slot];
        if (!o->Live && canCreate)
            TrySpawnBoid(o, slot, terrainIndex);
        if (o->Live)
            StepBoid(o, slot, terrainIndex);
    }
    // 旧循环在 Hellas 跳出前也消耗一次出生判定。
    if (hellasRoll)
        SimRandom();
}

void DrawEventLight()
{
    if (!EnableEvent)
        return;

    vec3_t light = {-0.3f, -0.3f, -0.2f};
    AddTerrainLight(Hero->Object.Position[0], Hero->Object.Position[1], light, 16, PrimaryTerrainLight);
}
}

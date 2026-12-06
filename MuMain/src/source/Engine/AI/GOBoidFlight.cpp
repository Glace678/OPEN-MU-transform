// 职责：计算飞行、游动和群体转向规则。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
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
constexpr BYTE BOID_FLY = 0, BOID_DOWN = 1, BOID_GROUND = 2, BOID_UP = 3;

int CreateDragon(OBJECT* o, int index)
{
    if (gMapManager.WorldActive != WD_10HEAVEN)
        return 0;

    if (index < 3)
    {
        o->Live = true;
        OpenMonsterModel(MONSTER_MODEL_DRAGON);
        o->Type        = MODEL_DRAGON_;
        o->Scale       = (float)(SimRandom() % 3 + 6) * 0.05f;
        o->Alpha       = 1.f;
        o->AlphaTarget = o->Alpha;
        o->Velocity    = (float)(SimRandom() % 10 + 10) * 0.02f;
        o->Gravity     = (float)(SimRandom() % 10 + 10) * 0.05f;
        o->LightEnable = true;
        o->AlphaEnable = false;
        o->SubType     = 0;
        o->HiddenMesh  = -1;
        o->BlendMesh   = -1;
                o->CurrentAction = MONSTER01_DIE + 1;
        SetAction(o, o->CurrentAction);
        Vector(0.f, 0.f, (float)(SimRandom() % 360), o->Angle);
        Vector(Hero->Object.Position[0] + (float)(SimRandom() % 4000 - 2000),
               Hero->Object.Position[1] + (float)(SimRandom() % 4000 - 2000),
               Hero->Object.Position[2] - 600.f, o->Position);
    }
    else
    {
        o->Type        = MODEL_SPEARSKILL;
        o->Velocity    = 2.2f;
        o->LightEnable = false;
        o->LifeTime    = 240 * 40;
        o->AI          = BOID_GROUND;
        Vector(1.f, 1.f, 1.f, o->Light);

        o->AlphaEnable = true;
        o->Scale       = 0.8f;
        o->ShadowScale = 10.f;
        o->HiddenMesh  = -1;
        o->BlendMesh   = -1;
        o->Timer       = (float)(SimRandom() % 314) * 0.01f;
        Vector(Hero->Object.Position[0] + (float)(SimRandom() % 1024 - 512),
               Hero->Object.Position[1] + (float)(SimRandom() % 1024 - 512), Hero->Object.Position[2], o->Position);

        o->Position[2] = Hero->Object.Position[2];
        if (gMapManager.InBloodCastle() == true)
        {
            CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 3, o, 25.0f);
        }
        else
        {
            CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 1, o, 25.0f);
        }
        Vector(0.f, 0.f, 0.f, o->Angle);
        o->Angle[2] = (float)(SimRandom() % 360);
    }
    return 1;
}

int CreateAtlanseFish(OBJECT* o)
{
    if (gMapManager.WorldActive != WD_7ATLANSE && gMapManager.WorldActive != WD_67DOPPLEGANGER3)
        return 0;

    if (Hero->Object.Position[1] * 0.01f < 128)
    {
        o->Type        = MODEL_FISH01 + 1 + SimRandom() % 2;
        o->Gravity     = 15;
        o->AlphaEnable = true;
        o->Scale       = 0.8f;
        o->ShadowScale = 10.f;
        o->HiddenMesh  = -1;
        o->BlendMesh   = -1;
        o->Timer       = (float)(SimRandom() % 314) * 0.01f;
        if (SimRandom() % 100 < 90)
        {
            o->Velocity = 0.3f;
        }
        else
        {
            o->Velocity = 0.25f;
        }
        o->LightEnable = false;
        Vector(0.f, 0.f, 0.f, o->Angle);
        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(Hero->Object.Position[0] + (float)(SimRandom() % 1024 - 512),
               Hero->Object.Position[1] + (float)(SimRandom() % 1024 - 512), Hero->Object.Position[2], o->Position);

        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + (float)(SimRandom() % 200 + 150);
    }
    else
    {
        o->Live = false;
    }
    return 1;
}

void MoveBat(OBJECT* o)
{
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    o->Position[2] += (-absf(sinf(o->Timer)) * 150.f + 350.f);
    o->Timer += 0.2f;
}

void MoveButterFly(OBJECT* o)
{
    if (SimChance(32))
    {
        o->Angle[2]     = (float)(SimRandom() % 360);
        o->Direction[2] = (float)(SimRandom() % 15 - 7) * 1.f;
    }
    o->Direction[2] += (float)(SimRandom() % 15 - 7) * 0.2f;
    float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 50.f)
    {
        o->Direction[2] *= 0.8f;
        o->Direction[2] += 1.f;
    }
    if (o->Position[2] > Height + 300.f)
    {
        o->Direction[2] *= 0.8f;
        o->Direction[2] -= 1.f;
    }
    o->Position[2] += (float)(SimRandom() % 15 - 7) * 0.3f;
}

void MoveBirdInAir(OBJECT* o)
{
    if (static_cast<unsigned long long>(WorldTime) % 8192 < 2048)
    {
        const float dx = o->Position[0] - Hero->Object.Position[0];
        const float dy = o->Position[1] - Hero->Object.Position[1];
        const float distanceSquared = dx * dx + dy * dy;
        if (distanceSquared >= 200.f * 200.f && distanceSquared <= 400.f * 400.f)
            o->AI = BOID_DOWN;
    }
    o->Velocity = 1.f;
    o->Position[2] += static_cast<float>(SimRandom() % 16 - 8);
    if (o->Position[2] < 200.f)
        o->Direction[2] = 10.f;
    else if (o->Position[2] > 600.f)
        o->Direction[2] = -10.f;
}

void MoveBird(OBJECT* o)
{
    if (o->AI == BOID_FLY)
        MoveBirdInAir(o);
    if (o->AI == BOID_DOWN)
    {
        o->Direction[2] = -20.f;
        float Height    = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->AI            = BOID_UP;
            o->Velocity      = 1.1f;
            o->Direction[2]  = 20.f;
            o->CurrentAction = 0;
        }
    }
    if (o->AI == BOID_GROUND)
    {
        if (Hero->Object.CurrentAction >= PLAYER_WALK_MALE || SimChance(256))
        {
            o->AI            = BOID_UP;
            o->Velocity      = 1.1f;
            o->Direction[2]  = 20.f;
            o->CurrentAction = 0;
        }
    }
    if (o->AI == BOID_UP)
    {
        o->Position[2] += (float)(SimRandom() % 16 - 8);
        o->Velocity -= 0.005f;
        if (o->Velocity <= 1.f)
        {
            o->AI = BOID_FLY;
        }
    }
}

void MoveHeavenBug(OBJECT* o, int index)
{
    const float iFrame = WorldTime / 40.0f;

    o->Position[0] += o->Velocity * (float)sinf(o->Angle[2]);
    o->Position[1] -= o->Velocity * (float)cosf(o->Angle[2]);
    o->Angle[2] += 0.01f * cosf((float)(34571 + iFrame + index * 41273) * 0.0003f) *
                   sinf((float)(17732 + iFrame + index * 5161) * 0.0003f);

    float dx    = o->Position[0] - Hero->Object.Position[0];
    float dy    = o->Position[1] - Hero->Object.Position[1];
    const float distanceSquared = dx * dx + dy * dy;
    if (distanceSquared >= 1500.f * 1500.f)
        o->Live = false;
    if (SimChance(5120))
        o->Live = false;

    if (gMapManager.InBloodCastle() && o->LifeTime <= 0)
        o->Live = false;
}

float AdvanceEagleCourse(OBJECT* o);

void MoveEagle(OBJECT* o)
{
    if (o->SubType == 0 && SimChance(120))
    {
        o->SubType        = 1;
        o->AnimationFrame = 0;
    }
    else if (o->SubType == 1 && o->AnimationFrame == 24)
    {
        o->SubType = 2;
    }
    else if (o->SubType == 2 && o->AnimationFrame == 0)
    {
        o->SubType = 0;
    }
    else if (o->SubType == 0)
    {
        o->AnimationFrame = 0;
    }

    const float angle = AdvanceEagleCourse(o);
    o->Position[0] += o->HeadAngle[0];
    o->Position[1] += o->HeadAngle[1];
    o->Position[2] += sinf(WorldTime * 0.0005f);
    o->Angle[1] += sinf(WorldTime * 0.001f) * 0.4f;
    o->Angle[2] = angle + 270.f;
}

float AdvanceEagleCourse(OBJECT* o)
{
    const float fSeedAngle = WorldTime * 0.001f;
    const float fFlyRange = o->Gravity;
    float fAngle = 0.f;
    if (o->AI == BOID_FLY)
    {
        o->HeadAngle[0] = cosf(fSeedAngle) * fFlyRange;
        o->HeadAngle[1] = sinf(fSeedAngle) * fFlyRange;
        fAngle          = CreateAngle(o->Position[0], o->Position[1], o->Position[0] + o->HeadAngle[0],
                                      o->Position[1] + o->HeadAngle[1]);

        if (o->HeadAngle[2] == 0 && o->HeadAngle[0] > o->HeadAngle[1])
        {
            o->HeadAngle[2] = 1;
        }
        else if (o->HeadAngle[2] == 1 && o->HeadAngle[0] < o->HeadAngle[1])
        {
            o->HeadAngle[2] = 2;
        }
        else if (o->HeadAngle[2] == 2 && o->HeadAngle[0] > o->HeadAngle[1])
        {
            o->AI           = BOID_GROUND;
            o->HeadAngle[2] = 0;

            o->HeadAngle[0] = sinf(fSeedAngle) * fFlyRange;
            o->HeadAngle[1] = cosf(fSeedAngle) * fFlyRange;
            fAngle          = CreateAngle(o->Position[0], o->Position[1], o->Position[0] + o->HeadAngle[0],
                                          o->Position[1] + o->HeadAngle[1]);
        }
    }
    else if (o->AI == BOID_GROUND)
    {
        o->HeadAngle[0] = sinf(fSeedAngle) * fFlyRange;
        o->HeadAngle[1] = cosf(fSeedAngle) * fFlyRange;
        fAngle          = CreateAngle(o->Position[0], o->Position[1], o->Position[0] + o->HeadAngle[0],
                                      o->Position[1] + o->HeadAngle[1]);

        if (o->HeadAngle[2] == 0 && o->HeadAngle[0] < o->HeadAngle[1])
        {
            o->HeadAngle[2] = 1;
        }
        else if (o->HeadAngle[2] == 1 && o->HeadAngle[0] > o->HeadAngle[1])
        {
            o->HeadAngle[2] = 2;
        }
        else if (o->HeadAngle[2] == 2 && o->HeadAngle[0] < o->HeadAngle[1])
        {
            o->AI           = BOID_FLY;
            o->HeadAngle[2] = 0;

            o->HeadAngle[0] = cosf(fSeedAngle) * fFlyRange;
            o->HeadAngle[1] = sinf(fSeedAngle) * fFlyRange;
            fAngle          = CreateAngle(o->Position[0], o->Position[1], o->Position[0] + o->HeadAngle[0],
                                          o->Position[1] + o->HeadAngle[1]);
        }
    }

    return fAngle;
}

void MoveTornado(OBJECT* o)
{
    o->Scale = 1.0f;
    if (SimChance(500))
    {
        o->HeadAngle[0] = (SimRandom() % 314) / 100.0f;
    }
    o->Position[0] += sinf(o->HeadAngle[0]) * 2.0f;
    o->Position[1] += cosf(o->HeadAngle[0]) * 2.0f;
    o->Angle[2] = 0;
    if (o->BlendMeshLight < 1.0f)
        o->BlendMeshLight += 0.1f;
}

void MoveBoidGroup(OBJECT* o, int index)
{
    if (o->AI == BOID_GROUND)
        return;
    if (o->Type != MODEL_BUTTERFLY01 || SimChance(4))
    {
        MoveBoid(o, index, Boids, MAX_BOIDS);
    }

    AngleMatrix(o->Angle, o->Matrix);
    vec3_t p, Direction;
    if (gMapManager.WorldActive == WD_7ATLANSE || gMapManager.WorldActive == WD_67DOPPLEGANGER3)
    {
        if (o->Timer < 5.f)
        {
            if (index < 35)
            {
                Vector(o->Velocity * (float)(SimRandom() % 16 + 8), 0.f, o->Direction[2], Direction);
            }
            else
            {
                Vector(o->Velocity * (float)(SimRandom() % 16 + 16), 0.f, o->Direction[2], Direction);
            }
            o->Gravity = 15;
        }
        else
        {
            Vector(o->Velocity * (float)(SimRandom() % 32 + 32), 0.f, o->Direction[2], Direction);
            o->Gravity = 5;
        }
        o->Timer += 0.1f;
        if (o->Timer >= 10)
        {
            o->Timer = 0.f;
        }
    }
    else
    {
        Vector(o->Velocity * 25.f, 0.f, o->Direction[2], Direction);
    }
    VectorRotate(Direction, o->Matrix, p);
    VectorAddScaled(o->Position, p, o->Position, 1.f);
    o->Direction[0] = o->Position[0] + 3.f * p[0];
    o->Direction[1] = o->Position[1] + 3.f * p[1];

    float dx          = o->Position[0] - Hero->Object.Position[0];
    float dy          = o->Position[1] - Hero->Object.Position[1];
    const float distanceSquared = dx * dx + dy * dy;
    float FlyDistance = 1500.f;
    if (o->Type == MODEL_DRAGON_)
    {
        FlyDistance = 4000.f;
    }
    else if (o->Type == MODEL_BAHAMUT)
    {
        FlyDistance = 3000.f;
    }
    else if (gMapManager.WorldActive != WD_51HOME_6TH_CHAR && SimChance(512))
        o->Live = false;
    if (distanceSquared >= FlyDistance * FlyDistance)
        o->Live = false;
}
}

// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include <optional>
#include "Render/Effects/VisualChance.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "MoveHandlers.h"

namespace Render::Effects::Behaviors
{
bool Move_MODEL_SHIELD_CRASH(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner == nullptr)
    {
        o->LifeTime = 0;
        o->Live     = false;
        return true;
    }
    {
        float  ftmp = 0.f;
        vec3_t nPos, nLight;

        if (o->LifeTime >= 0 && o->LifeTime < 8)
        {
            ftmp = (float)o->LifeTime / 8;
            VectorScale(o->Direction, ftmp, o->Light);
        }

        if (o->LifeTime >= 8 && o->LifeTime < 24)
        {
            ftmp = 1.f - ((float)(o->LifeTime - 24) / 16);
            VectorScale(o->Direction, ftmp, o->Light);
        }

        if ((int)o->LifeTime == 23)
        {
            if (o->SubType == 1)
            {
                Vector(0.3f, 0.3f, 0.8f, nLight);
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Owner->Position, o->Owner->Angle, nLight, 9, o->Owner, -1,
                                       0, 0, 0);
            }
            else if (o->SubType == 2)
            {
                vec3_t vShockColor = {0.8f, 0.3f, 0.3f};
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Owner->Position, o->Owner->Angle, vShockColor, 9, o->Owner,
                                       -1, 0, 0, 0);
            }
            else
            {
                vec3_t vShockColor = {1.f, 1.f, 1.f};
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Owner->Position, o->Owner->Angle, vShockColor, 9, o->Owner,
                                       -1, 0, 0, 0);
            }
        }

        VectorCopy(o->Owner->Position, o->Position);
        VectorCopy(o->Owner->Position, nPos);

        if (o->SubType == 1)
        {
            Vector(0.f, 1.f, 5.f, nLight);
            CreateEffectFpsChecked(MODEL_SKILL_INFERNO, nPos, o->Angle, nLight, 10, o, 30, 0);
            nPos[2] += 120.f;
            CreateParticleFpsChecked(BITMAP_SMOKE, nPos, o->Angle, o->Light, 11, 2.f);
        }
        else if (o->SubType == 2)
        {
            Vector(0.8f, 0.3f, 0.3f, nLight);
            CreateEffectFpsChecked(MODEL_SKILL_INFERNO, nPos, o->Angle, nLight, 10, o, 30, 0);
        }
        else if (o->SubType == 0)
        {
            Vector(0.0f, 0.8f, 1.5f, nLight);
            CreateEffectFpsChecked(MODEL_SKILL_INFERNO, nPos, o->Angle, nLight, 2, o, 30, 0);
            nPos[2] += 120.f;
            CreateParticleFpsChecked(BITMAP_SMOKE, nPos, o->Angle, o->Light, 11, 2.f);
        }
    }
    return true;
}

// MODEL_SHIELD_CRASH2

bool Move_MODEL_SHIELD_CRASH2(OBJECT* o, int index, float Luminosity)
{
    if (o->Owner == nullptr)
    {
        o->LifeTime = 0;
        o->Live     = false;
        return true;
    }
    {
        float ftmp = 0.f;
        if (o->LifeTime >= 0 && o->LifeTime < 8)
        {
            ftmp = (float)o->LifeTime / 8;
            VectorScale(o->Direction, ftmp, o->Light);
        }

        if (o->LifeTime >= 8 && o->LifeTime < 24)
        {
            ftmp = 1.f - ((float)(o->LifeTime - 24) / 16);
            VectorScale(o->Direction, ftmp, o->Light);
        }

        VectorCopy(o->Owner->Position, o->Position);
    }
    return true;
}

// MODEL_IRON_RIDER_ARROW

bool Move_MODEL_MAYASTONE1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    {
        bool success = false;

        VectorCopy(o->HeadAngle, o->Angle);

        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
            success = true;

        if (success)
        {
            o->Position[2] = Height;
            Vector(0.f, 0.f, 0.f, o->Direction);
            vec3_t Position;
            Vector(o->Position[0], o->Position[1], o->Position[2] + 80.f, Position);

            BYTE smokeNum = 15;

            Vector(0.0f, 0.6f, 1.f, Light);
            Vector(0.f, 0.f, 0.f, Angle);
            CreateEffectFpsChecked(MODEL_SKILL_INFERNO, o->Position, Angle, Light, 2, o, 30, 0);

            for (int i = 0; i < smokeNum; ++i)
            {
                Position[0] = o->Position[0] + (rand() % 160 - 80);
                Position[1] = o->Position[1] + (rand() % 160 - 100);
                Position[2] = o->Position[2] + 50;

                Vector(0.3f, 0.5f, 1.0f, Light);
                CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 11,
                                         (float)(rand() % 32 + 80) * 0.025f);
            }

            for (int j = 0; j < 6; j++)
                CreateEffectFpsChecked(MODEL_MAYASTONE4 + rand() % 2, o->Position, o->Angle, Light);

            CreateParticleFpsChecked(BITMAP_EXPLOTION, Position, o->Angle, Light, 0, 4.0f);

            o->Live = false;
        }
    }
    return true;
}

// MODEL_MAYASTONE4, MODEL_MAYASTONE5

bool Move_MODEL_MAYASTONE4(OBJECT* o, int index, float Luminosity)
{
    float Height;
    {
        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
        VectorScale(o->Direction, 0.9f, o->Direction);
        o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity -= (3.f) * FPS_ANIMATION_FACTOR;
        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->Position[2] = Height;
            o->Gravity     = -o->Gravity * 0.5f;
            o->LifeTime -= (4) * FPS_ANIMATION_FACTOR;
            o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
        }
        else
            o->Angle[0] -= (o->Scale * 32.f) * FPS_ANIMATION_FACTOR;

        if (Render::Effects::VisualChance(10))
            CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, o->Light, 15);
    }
    return true;
}

// MODEL_MAYASTONEFIRE

bool Move_MODEL_MAYASTONEFIRE(OBJECT* o, int index, float Luminosity)
{
    {
        VectorCopy(o->HeadAngle, o->Angle);

        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
            o->Live = false;
    }
    return true;
}

// MODEL_MAYAHANDSKILL

bool Move_MODEL_CURSEDTEMPLE_STATUE_PART1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    VectorCopy(o->Light, Light);
    if (o->Position[2] > 290)  //o->StartPosition[2])
    {
        o->Direction[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Angle[2] -= ((float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
    }
    else if (o->Position[2] < 290)
    {
        o->Position[2]  = 290;
        o->Direction[0] = 0;
        o->Direction[1] = 0;
        o->Direction[2] = 0;
        EarthQuake      = (float)(rand() % 4 + 1) * 0.1f;
    }
    else
    {
        o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_XMAS2008_SNOWMAN_HEAD

bool Move_MODEL_DUNGEON_STONE01(OBJECT* o, int index, float Luminosity)
{
    float Height;
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.f) * FPS_ANIMATION_FACTOR;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.4f;
        o->LifeTime -= (4) * FPS_ANIMATION_FACTOR;
        o->Direction[1] -= (2.f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_WARCRAFT

bool Move_MODEL_WARCRAFT(OBJECT* o, int index, float Luminosity)
{
    VectorCopy(o->Owner->Position, o->Position);
    return true;
}

// BITMAP_FIRECRACKERRISE

bool Move_MODEL_GROUND_STONE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    if (o->LifeTime > 32 && o->LifeTime < 37)
    {
        Position[0] = o->Position[0] + 60;
        Position[1] = o->Position[1] - 60;
        Position[2] = o->Position[2] + 50.f;

        Vector(1.f, 0.8f, 0.6f, Light);
        CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 11, 2.f, o);
        CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Position, o->Angle, o->Light, 10);
    }
    //        o->BlendMeshTexCoordU = -(int)WorldTime%2000 * 0.0005f;

    if (o->LifeTime < 8)
    {
        o->Alpha *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
        o->BlendMeshLight *= pow(1.0f / (2.f), FPS_ANIMATION_FACTOR);
    }

    Vector(0.79f, 0.72f, 0.49f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    return true;
}

// BITMAP_TWLIGHT

static void React_Flybigstone1WhenPosition2BeforeHeight(auto& Height, auto& Light, auto& o)
{
    o->Position[2] = Height - 5.f;
    if (o->SubType == 0)
    {
        o->LifeTime   = 15;
        o->DamageTime = 0;
        o->SubType    = 88;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime   = 40;
        o->DamageTime = 25;
        o->SubType    = 99;
    }
    if (o->HiddenMesh != 99 && o->Visible)
    {
        CreateEffectFpsChecked(BITMAP_CRATER, o->Position, o->Angle, o->Light);
        PlayBuffer(SOUND_BC_CATAPULT_HIT, o);

        battleCastle::CollisionEffectToObject(o, 350.f, 250.f, true);

        if (o->SubType == 88 && o->Owner == NULL)
        {
            battleCastle::CollisionHeroCharacter(o->Position, 350.f, PLAYER_HIGH_SHOCK);
        }
        else if (o->SubType == 99 || (o->SubType == 88 && o->Owner != NULL))
        {
            Vector(1.f, 0.3f, 0.1f, Light);
            CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, Light, 7);
        }
    }
    o->HiddenMesh = 99;

    if (Height > 150.f)
    {
        int CollisionX = (int)(o->Position[0] / TERRAIN_SCALE);
        int CollisionY = (int)(o->Position[1] / TERRAIN_SCALE);

        EarthQuake = (float)(rand() % 8 - 8) * 0.1f;
        if (CollisionY < 104 && o->Visible)
        {
            AddTerrainHeight(o->Position[0], o->Position[1], -30.f, 2, BackTerrainHeight);
            CreateTerrainNormal_Part(CollisionX, CollisionY);
            CreateTerrainLight_Part(CollisionX, CollisionY);

            EarthQuake *= pow(1.0f / (2.f), FPS_ANIMATION_FACTOR);
        }
    }
}

static void React_FlyBigStone1OtherwiseSubTypeIs88OrSubTypeIs9(auto& Light, auto& o)
{
    float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->LifeTime < 250 && o->Position[2] < Height + 300.f && o->SubType == 1 && o->Kind != 0 && o->Skill != 0)
    {
        SocketClient->ToGameServer()->SendWeaponExplosionRequest(MAKELONG(o->Skill, o->Kind));
        o->Kind  = 0;
        o->Skill = 0;
    }

    if (o->Position[2] < Height)
    {
        React_Flybigstone1WhenPosition2BeforeHeight(Height, Light, o);
    }
    else
    {
        bool collision;
        if (o->SubType == 1)
        {
            collision = battleCastle::CollisionEffectToObject(o, 200.f, 250.f, false, true);
        }
        else /* if ( o->Visible )*/
        {
            collision = battleCastle::CollisionEffectToObject(o, 200.f, 250.f, false);
        }
        if (collision && o->Visible)
        {
            PlayBuffer(SOUND_BC_CATAPULT_HIT, o);
        }
    }
}

static void React_Flybigstone1WhenSubTypeAtMost1(auto& Light, auto& Luminosity, auto& o)
{
    o->Position[0] += (o->Direction[0] * o->Velocity) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Direction[1] * o->Velocity) * FPS_ANIMATION_FACTOR;
    o->StartPosition[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;

    if (o->Position[2] > 1000.f)
    {
        o->Position[2] = 1000.f;
        o->HiddenMesh  = -2;
    }
    else
    {
        o->HiddenMesh = -1;
        Vector(Luminosity * 1.f, Luminosity * 0.5f, Luminosity * 0.1f, Light);
        CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light, 5, 2.f);
    }

    o->Velocity -= (0.45f) * FPS_ANIMATION_FACTOR;
    if (o->Velocity < 5.f)
        o->Velocity = 5.f;

    o->Direction[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;

    o->Angle[0] += (5.f) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (5.f) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 0)
    {
        o->Position[2] = o->StartPosition[2];
    }
    else if (o->Owner == (&Hero->Object))
    {
        o->Position[2] = o->StartPosition[2];
        if (o->Position[2] > 800.f)
        {
            o->Position[2] = 800.f;
        }
        g_pCatapultWindow->SetCameraPos(o->Position[0], o->Position[1], o->Position[2]);
    }
}

static void React_FlyBigStone1OtherwiseSubTypeIs2(auto& Light, auto& Luminosity, auto& o)
{
    if (o->SubType <= 1)
    {
        React_Flybigstone1WhenSubTypeAtMost1(Light, Luminosity, o);
    }

    if (o->SubType == 88 || o->SubType == 99)
    {
        if (o->SubType == 99 && o->Owner == (&Hero->Object))
        {
            g_pCatapultWindow->SetCameraPos(o->Position[0], o->Position[1], o->Position[2]);
        }

        if (o->LifeTime > o->DamageTime)
        {
            Vector(1.f, 0.6f, 0.2f, Light);
            CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, Light);
            CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light, 2, 2.f);

            if (o->SubType == 88 && o->Owner != NULL)
            {
                battleCastle::CollisionHeroCharacter(o->Position, ((15 - o->LifeTime) * 20) + 350.f, PLAYER_HIGH_SHOCK);
            }
            else if (o->SubType == 99)
            {
                battleCastle::CollisionTempCharacter(o->Position, ((40 - o->LifeTime) * 7) + 350.f, PLAYER_HIGH_SHOCK);
            }
        }
    }
    else
    {
        React_FlyBigStone1OtherwiseSubTypeIs88OrSubTypeIs9(Light, o);
    }
    Vector(-0.5f, -0.5f, -0.5f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
}

bool Move_MODEL_FLY_BIG_STONE1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Matrix[3][4];
    {
        if (o->SubType == 2)
        {
            o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (1.9f) * FPS_ANIMATION_FACTOR;

            o->Angle[0] += (rand() % 20 + 20.f) * FPS_ANIMATION_FACTOR;
            o->Angle[1] += (rand() % 5) * FPS_ANIMATION_FACTOR;

            float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
            if (o->Position[2] < Height)
            {
                o->Position[2] = Height + 50;
                o->Gravity     = -o->Gravity * 0.2f;
                o->LifeTime -= (5) * FPS_ANIMATION_FACTOR;
                o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;

                Vector(0.f, 5.f, 0.f, o->Direction);
            }
            else
                o->Angle[0] -= (o->Scale * 16.f) * FPS_ANIMATION_FACTOR;

            AngleMatrix(o->HeadAngle, Matrix);
            VectorRotate(o->Direction, Matrix, Position);
            VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);

            if (o->LifeTime < 10)
            {
                o->Alpha *= pow(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
            }

            if ((int)o->LifeTime % 3 == 0)
            {
                Vector(1.f, 0.6f, 0.2f, Light);
                CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, Light, 1, 0.2f);
            }
        }
        else
        {
            React_FlyBigStone1OtherwiseSubTypeIs2(Light, Luminosity, o);
        }
    }
    return true;
}

// MODEL_FLY_BIG_STONE2

static void React_FlyBigStone2OtherwiseSubTypeIs88OrSubTypeIs9(auto& Light, auto& o)
{
    float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 300.f && o->SubType == 1 && o->Kind != 0 && o->Skill != 0)
    {
        SocketClient->ToGameServer()->SendWeaponExplosionRequest(MAKELONG(o->Skill, o->Kind));
        o->Kind  = 0;
        o->Skill = 0;
    }

    if (o->Position[2] < Height)
    {
        o->Position[2] = Height - 5.f;
        if (o->SubType == 0)
        {
            o->LifeTime   = 15;
            o->DamageTime = 0;
            o->SubType    = 88;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime   = 40;
            o->DamageTime = 25;
            o->SubType    = 99;
        }
        if (o->HiddenMesh != 99 && o->Visible)
        {
            CreateEffectFpsChecked(BITMAP_CRATER, o->Position, o->Angle, o->Light);
            PlayBuffer(SOUND_BC_CATAPULT_HIT, o);

            if (o->SubType == 88 && o->Owner == NULL)
            {
                battleCastle::CollisionHeroCharacter(o->Position, 350.f, PLAYER_HIGH_SHOCK);
            }
            else if (o->SubType == 99 || (o->SubType == 88 && o->Owner != NULL))
            {
                Vector(1.f, 0.3f, 0.1f, Light);
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, Light, 7);
            }
        }
        o->HiddenMesh = 99;

        if (Height > 150.f)
        {
            int CollisionX = (int)(o->Position[0] / TERRAIN_SCALE);
            int CollisionY = (int)(o->Position[1] / TERRAIN_SCALE);

            EarthQuake = (float)(rand() % 8 - 8) * 0.1f;
            if (CollisionY < 104 && o->Visible)
            {
                AddTerrainHeight(o->Position[0], o->Position[1], -30.f, 2, BackTerrainHeight);
                CreateTerrainNormal_Part(CollisionX, CollisionY);
                CreateTerrainLight_Part(CollisionX, CollisionY);

                EarthQuake *= pow(1.0f / (2.f), FPS_ANIMATION_FACTOR);
            }
        }
    }
}

static void React_FlyBigStone2WhenSubTypeAtMost1(auto& Light, auto& o)
{
    o->Position[0] += (o->Direction[0] * o->Velocity) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Direction[1] * o->Velocity) * FPS_ANIMATION_FACTOR;
    o->StartPosition[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;

    if (o->Position[2] > 1000.f)
    {
        o->Position[2] = 1000.f;
        o->HiddenMesh  = -2;
    }
    else
    {
        o->HiddenMesh = -1;
        Vector(1.f, 1.f, 1.f, Light);

        if (Render::Effects::VisualChance(2))
        {
            CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, Light, 1, 2.f);
        }
    }

    o->Velocity -= (0.45f) * FPS_ANIMATION_FACTOR;
    if (o->Velocity < 5.f)
        o->Velocity = 5.f;

    o->Direction[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;

    o->Angle[0] += (5.f) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (5.f) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 0)
    {
        o->Position[2] = o->StartPosition[2];
    }
    else if (o->Owner == (&Hero->Object))
    {
        o->Position[2] = o->StartPosition[2];
        if (o->Position[2] > 800.f)
        {
            o->Position[2] = 800.f;
        }
        g_pCatapultWindow->SetCameraPos(o->Position[0], o->Position[1], o->Position[2]);
    }
}

bool Move_MODEL_FLY_BIG_STONE2(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->SubType <= 1)
        {
            React_FlyBigStone2WhenSubTypeAtMost1(Light, o);
        }

        Vector(-0.5f, -0.5f, -0.5f, Light);
        if (o->SubType == 88 || o->SubType == 99)
        {
            if (o->SubType == 99 && o->Owner == (&Hero->Object))
            {
                g_pCatapultWindow->SetCameraPos(o->Position[0], o->Position[1], o->Position[2]);
            }

            if (o->LifeTime > o->DamageTime)
            {
                CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, o->Light);

                if (o->SubType == 88 && o->Owner != NULL)
                {
                    battleCastle::CollisionHeroCharacter(o->Position, ((15 - o->LifeTime) * 20) + 350.f,
                                                         PLAYER_HIGH_SHOCK);
                }
                else if (o->SubType == 99)
                {
                    battleCastle::CollisionTempCharacter(o->Position, ((40 - o->LifeTime) * 7) + 350.f,
                                                         PLAYER_HIGH_SHOCK);
                }
            }
        }
        else
        {
            React_FlyBigStone2OtherwiseSubTypeIs88OrSubTypeIs9(Light, o);
        }
        AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_BIG_STONE_PART1, MODEL_BIG_STONE_PART2, MODEL_WALL_PART1, MODEL_WALL_PART2, MODEL_GOLEM_STONE

static std::optional<bool> React_BigStonePart1WhenTypeIsMODELBIGSTONEPART2AndS(auto& Height, auto& o)
{
    o->Direction[2] -= (o->Velocity) * FPS_ANIMATION_FACTOR;
    o->Velocity += (0.3f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        Vector(0.f, 0.f, 0.f, o->Direction);
        Vector(0.f, 0.f, 0.f, o->Angle);
        o->HiddenMesh = 0;

        if (Render::Effects::VisualChance(10))
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 24, 1.25f * o->Scale);
    }
    else
    {
        if (Render::Effects::VisualChance(2))
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 24, 0.2f);
    }
    return true;

    return {};
}

bool Move_MODEL_BIG_STONE_PART1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    float Height;
    if (o->Type == MODEL_BIG_STONE_PART2 && o->SubType == 3)
    {
        if (const auto result = React_BigStonePart1WhenTypeIsMODELBIGSTONEPART2AndS(Height, o))
            return *result;
    }
    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    if (o->Type >= MODEL_WALL_PART1 && o->Type <= MODEL_WALL_PART2)
    {
        VectorScale(o->Direction, 0.9f, o->Direction);
        o->Gravity -= (6.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        VectorScale(o->Direction, 0.9f, o->Direction);
        o->Gravity -= (3.f) * FPS_ANIMATION_FACTOR;
    }
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.2f;
        o->LifeTime -= (5) * FPS_ANIMATION_FACTOR;
        o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Angle[0] -= (o->Scale * 16.f) * FPS_ANIMATION_FACTOR;
    }

    o->Alpha = o->LifeTime / 10.f;
    if (o->Type == MODEL_GOLEM_STONE)
    {
        if (Render::Effects::VisualChance(4))
        {
            CreateParticleFpsChecked(BITMAP_TRUE_FIRE, o->Position, o->Angle, Light, 5, 2.8f);
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 21, 1.8f);
        }
        if (Render::Effects::VisualChance(10))
        {
            CreateParticleFpsChecked(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
        }
    }
    else if (o->Type == MODEL_BIG_STONE_PART1 && o->SubType == 2)
    {
        if (Render::Effects::VisualChance(10))
        {
            Vector(0.2f, 0.5f, 0.35f, Light);
            o->Position[2] = Height;
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 11, 2.f);
        }
    }
    return true;
}

// MODEL_GATE_PART1, MODEL_GATE_PART2, MODEL_GATE_PART3

bool Move_MODEL_GATE_PART1(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Height;
    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    VectorScale(o->Direction, 0.9f, o->Direction);
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 1)
    {
        VectorScale(o->Direction, 1.1f, o->Direction);
    }

    o->Gravity -= (4.f) * FPS_ANIMATION_FACTOR;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.5f;
        o->LifeTime -= (5) * FPS_ANIMATION_FACTOR;
        o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
    }
    else
        o->Angle[0] -= (o->Scale * 16.f) * FPS_ANIMATION_FACTOR;

    if (Render::Effects::VisualChance(10))
    {
        VectorCopy(o->Position, Position);
        CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, Light);
    }
    return true;
}

// MODEL_AURORA

bool Move_MODEL_FALL_STONE_EFFECT(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0 || o->SubType == 1)
        {
            o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
            o->Angle[0] += (0.5f) * FPS_ANIMATION_FACTOR;
            o->Angle[1] += (0.5f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] += (0.5f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 2)
        {
            o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
            o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;

            float fHeight = RequestTerrainHeight(o->Position[0], o->Position[1]);
            if (o->Position[2] < fHeight)
            {
                vec3_t vLight;
                Vector(0.5f, 0.5f, 0.5f, vLight);
                CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, vLight, 11,
                                         (float)(rand() % 20 + 30) * 0.020f);

                int iRand = rand() % 2 + 2;
                for (int i = 0; i < iRand; ++i)
                {
                    float fScale = 0.03f + (rand() % 10) / 40.0f + o->Scale * 0.3f;
                    CreateEffectFpsChecked(MODEL_FALL_STONE_EFFECT, o->Position, o->Angle, o->Light, 3, NULL, -1, 0, 0,
                                           0, fScale);
                }

                o->Live = false;
            }
        }
        else if (o->SubType == 3)
        {
            o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

            o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
            o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
            o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

            float fHeight = RequestTerrainHeight(o->Position[0], o->Position[1]);
            o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            if (o->Position[2] + o->Direction[2] <= fHeight)
            {
                o->Position[2] = fHeight;
                o->HeadAngle[0] *= pow(0.6f, FPS_ANIMATION_FACTOR);
                o->HeadAngle[1] *= pow(0.6f, FPS_ANIMATION_FACTOR);
                o->HeadAngle[2] += (1.0f * o->LifeTime) * FPS_ANIMATION_FACTOR;
                if (o->HeadAngle[2] < 0.5f)
                    o->HeadAngle[2] = 0;

                o->Alpha -= (0.15f) * FPS_ANIMATION_FACTOR;

                o->Light[0] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
            }
        }
    }
    return true;
}

// MODEL_FENRIR_FOOT_THUNDER

bool Move_MODEL_TOWER_GATE_PLANE(OBJECT* o, int index, float Luminosity)
{
    o->LifeTime = 100;
    if (o->Owner != NULL && o->Live == true)
    {
        o->Position[2] = o->StartPosition[2] + sinf(WorldTime * 0.001f) * 200.f + 200.f;
    }
    return true;
}

// BITMAP_CRATER

bool Move_MODEL_STUN_STONE(OBJECT* o, int index, float Luminosity)
{
    float Height;
    if (o->SubType == 0)
    {
        o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity -= (15.f) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 50;
        if (o->Position[2] <= Height)
        {
            o->Position[2] = Height;
            if (o->ExtState == 0)
            {
                CreateEffectFpsChecked(BITMAP_CRATER, o->Position, o->Angle, o->Light, 1);
                o->ExtState = 1;
            }
        }
        else
        {
            VectorAdd(o->Position, o->StartPosition, o->Position);
            VectorScale(o->StartPosition, 0.9f, o->StartPosition);

            o->HeadAngle[0] -= (o->Scale * 32.f) * FPS_ANIMATION_FACTOR;

            if ((int)o->LifeTime % 3 == 0)
            {
                CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, o->Position, o->Angle, o->Light, 1, 1.f);
            }
        }
        o->Light[0] = o->LifeTime / 10.f;
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
        o->Alpha    = o->Light[0];
    }
    else if (o->SubType == 1)
    {
        if ((int)o->LifeTime % 3 == 0)
        {
            CreateEffectFpsChecked(MODEL_STUN_STONE, o->Position, o->Angle, o->Light);
        }
        AddTerrainLight(o->Position[0], o->Position[1], o->Light, 1, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_SKIN_SHELL

bool Move_MODEL_SKIN_SHELL(OBJECT* o, int index, float Luminosity)
{
    float Height;
    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    VectorScale(o->Direction, 0.9f, o->Direction);
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;

    VectorScale(o->Direction, 1.1f, o->Direction);

    o->Gravity -= (3.f) * FPS_ANIMATION_FACTOR;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.2f;
        o->LifeTime -= (5) * FPS_ANIMATION_FACTOR;
        o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
    }
    else
        o->Angle[0] -= (o->Scale * 16.f) * FPS_ANIMATION_FACTOR;

    o->Alpha = o->LifeTime / 10.f;
    return true;
}

// MODEL_MANA_RUNE

bool Move_MODEL_KNIGHT_PLANCRACK_A(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Alpha -= (0.04f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        //if (o->LifeTime < 10)
        {
            o->Alpha *= pow(0.9f, FPS_ANIMATION_FACTOR);
        }
    }
    return true;
}

// MODEL_KNIGHT_PLANCRACK_B

bool Move_MODEL_KNIGHT_PLANCRACK_B(OBJECT* o, int index, float Luminosity)
{
    {
        o->Alpha -= (0.04f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_EFFECT_FLAME_STRIKE

bool Move_MODEL_DOOR_CRUSH_EFFECT_PIECE01(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    float  Matrix[3][4];
    float  Height;
    vec3_t p;
    {
        o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        VectorCopy(o->Light, Light);

        o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 20;

        if (o->Position[2] + o->Direction[2] <= Height)
        {
            o->Position[2] = Height;
            o->HeadAngle[0] *= pow(0.8f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[1] *= pow(0.8f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[2] += (0.6f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            if (o->HeadAngle[2] < 5.0f)
                o->HeadAngle[2] = 0;

            o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;

            if (Render::Effects::VisualChance(4))
            {
                Vector(0.f, (float)(rand() % 80) + 50.f, 0.f, p);
                Vector(0.f, 0.f, (float)(rand() % 360), Angle);
                AngleMatrix(Angle, Matrix);
                VectorRotate(p, Matrix, Position);
                VectorAdd(Position, o->Position, Position);

                CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Position, o->Angle, o->Light, 0);
            }
        }
        else
        {
            if (o->SubType == 0)
            {
                o->Angle[0] += (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
                o->Angle[1] += (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            }
            else
            {
                o->Angle[0] -= (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
                o->Angle[1] -= (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            }
        }

        if (Render::Effects::VisualChance(3))
        {
            CreateParticleFpsChecked(BITMAP_SMOKE + 1, o->Position, o->Angle, o->Light, 6);
        }
    }
    return true;
}

// MODEL_STATUE_CRUSH_EFFECT_PIECE04, MODEL_DOOR_CRUSH_EFFECT_PIECE10

bool Move_MODEL_STATUE_CRUSH_EFFECT_PIECE04(OBJECT* o, int index, float Luminosity)
{
    {
        o->LifeTime -= (1) * FPS_ANIMATION_FACTOR;

        if (o->LifeTime < 40)
        {
            o->Alpha -= (0.1f) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_, MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_, MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_, MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_, MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_, MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE

bool Move_MODEL_VOLCANO_STONE(OBJECT* o, int index, float Luminosity)
{
    {
        float Height;
        o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

        o->Position[0] = o->Position[0] + o->HeadAngle[0];
        o->Position[1] = o->Position[1] + o->HeadAngle[1];
        o->Position[2] = o->Position[2] + o->HeadAngle[2];

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        o->Angle[0] += (0.3f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Angle[1] += (0.3f * o->LifeTime) * FPS_ANIMATION_FACTOR;

        if (o->Position[2] + o->Direction[2] <= Height)
        {
            o->Position[2] = Height;
            o->HeadAngle[0] *= pow(0.6f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[1] *= pow(0.6f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[2] += (1.0f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            if (o->HeadAngle[2] < 0.5f)
                o->HeadAngle[2] = 0;

            o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
        o->Scale -= (0.03f) * FPS_ANIMATION_FACTOR;

        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);
        float fScale = o->Scale * (rand() % 5 + 5) * 0.1f;
        switch (rand() % 3)
        {
            case 0:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK1, o->Position, o->Angle, vLight, 0, fScale);
                break;
            case 1:
                CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, vLight, 4, fScale);
                break;
            case 2:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK3, o->Position, o->Angle, vLight, 0, fScale);
                break;
        }
    }
    return true;
}
}

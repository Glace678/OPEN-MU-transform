// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlameAndWater。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/EffectPresentation.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/TickEmissions.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/EffectRegistry.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/MainScene.h"
#include "ModelMotion.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelMotion::OnBitmapFire1()
{
    Vector(1.f, 1.f, 1.f, Light);
    CreateParticleFpsChecked(BITMAP_FIRE + 1, o->Position, o->Angle, Light, 1);
    Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.3f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    return Outcome::Done;
}

void ModelMotion::HandleEffectBrokenIce0WhenSubTypeIs1()
{
    bool bSuccess = false;

    VectorCopy(o->HeadAngle, o->Angle);

    float fHeight = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < fHeight)
    {
        bSuccess = true;
    }

    if (bSuccess)
    {
        o->Position[2] = fHeight;
        Vector(0.f, 0.f, 0.f, o->Direction);
        vec3_t vPos;
        Vector(o->Position[0], o->Position[1], o->Position[2] + 80.f, vPos);

        Vector(0.0f, 0.6f, 1.f, Light);
        Vector(0.f, 0.f, 0.f, Angle);

        CreateEffectFpsChecked(MODEL_SKILL_INFERNO, o->Position, Angle, Light, 2, o);

        Vector(0.2f, 0.4f, 0.8f, Light);
        for (int i = 0; i < 8; ++i)
        {
            vPos[0] = o->Position[0] + (rand() % 80 - 40);
            vPos[1] = o->Position[1] + (rand() % 80 - 40);
            vPos[2] = o->Position[2] + 50;

            CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, Light, 11, (float)(rand() % 40 + 60) * 0.025f);
        }

        for (int j = 0; j < 6; j++)
        {
            CreateEffectFpsChecked(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, vPos, o->Angle, Light, 0);
        }

        Vector(0.6f, 0.6f, 1.f, Light);
        vPos[0] = o->Position[0];
        vPos[1] = o->Position[1];
        vPos[2] = o->Position[2] + 100;
        CreateParticleFpsChecked(BITMAP_EXPLOTION_MONO, vPos, o->Angle, Light, 1, 1.5f);

        o->Live = false;
    }
}

void ModelMotion::HandleEffectBrokenIce0WhenSubTypeIs0()
{
    o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

    o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    if (o->Position[2] + o->Direction[2] <= Height)
    {
        o->Position[2] = Height;
        o->HeadAngle[0] *= pow(0.6f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[1] *= pow(0.6f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[2] += (1.0f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        if (o->HeadAngle[2] < 0.5f)
            o->HeadAngle[2] = 0;

        o->Alpha -= (0.1f) * FPS_ANIMATION_FACTOR;
    }

    if (Render::Effects::VisualChance(30))
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light);
}

void ModelMotion::HandleEffectBrokenIce0WhenSubTypeIs2()
{
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

    float fHeight = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < fHeight)
    {
        CreateEffectFpsChecked(o->Type, o->Position, o->Angle, o->Light, 0);

        o->Live = false;
    }
}

Outcome ModelMotion::OnModelEffectBrokenIce0()
{
    if (o->SubType == 0)
    {
        HandleEffectBrokenIce0WhenSubTypeIs0();
    }
    else if (o->SubType == 1)
    {
        HandleEffectBrokenIce0WhenSubTypeIs1();
    }
    else if (o->SubType == 2)
    {
        HandleEffectBrokenIce0WhenSubTypeIs2();
    }
    return Outcome::Done;
}

void ModelMotion::HandleIceWhenAnimationFrameAtLeast5F()
{
    o->Velocity = 0.f;
    if (Render::Effects::VisualChance(2))
    {
        vec3_t Position;
        Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
               o->Position[2] + (float)(rand() % 128 + 32), Position);
        CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, o->Light);
    }

    o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
    if (o->Alpha < 0.f)
        o->Live = false;
}

void ModelMotion::HandleIceWhenSubTypeIs1()
{
    o->HeadAngle[2] += (20.f) * FPS_ANIMATION_FACTOR;
    o->Gravity = sinf(WorldTime * 0.01f) * 20.f + 30;

    Vector(60.f, 0.f, 0.f, p);
    AngleMatrix(o->HeadAngle, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->Owner->Position, Position, Position);

    Position[2] += o->Gravity;
    Vector(1.f, 1.f, 1.f, Light);
    CreateParticleFpsChecked(BITMAP_FIRE + 2, Position, o->Angle, Light, 10, 2.f);
}

void ModelMotion::HandleIceWhenOwnerAfterCurrentActionAtLeastPLAYERWALKMALEAndOwn()
{
    o->AnimationFrame      = 0.f;
    o->PriorAnimationFrame = 0.f;
    o->HiddenMesh          = -2;
}

void ModelMotion::HandleIceOtherwiseOwnerAfterCurrentActionNot2()
{
    o->PriorAnimationFrame = 0.f;
    o->AnimationFrame      = 0.f;
    o->HiddenMesh          = -2;
}

void ModelMotion::HandleIceWhenOwnerAfterTypeIsMODELPLAYER()
{
    if ((o->Owner->CurrentAction >= PLAYER_WALK_MALE && o->Owner->CurrentAction <= PLAYER_RUN_RIDE_WEAPON) ||
        (o->Owner->CurrentAction >= PLAYER_FLY_RIDE && o->Owner->CurrentAction <= PLAYER_FLY_RIDE_WEAPON) ||
        (o->Owner->CurrentAction == PLAYER_RAGE_UNI_RUN || o->Owner->CurrentAction == PLAYER_RAGE_UNI_RUN_ONE_RIGHT))
    {
        HandleIceWhenOwnerAfterCurrentActionAtLeastPLAYERWALKMALEAndOwn();
    }
    else
    {
        o->HiddenMesh = -1;
    }
}

void ModelMotion::HandleIceOtherwiseOwnerAfterTypeIsMODELPLAYER()
{
    if (o->Owner->CurrentAction != 2)
    {
        o->HiddenMesh = -1;
    }
    else
    {
        HandleIceOtherwiseOwnerAfterCurrentActionNot2();
    }
}

void ModelMotion::FollowFrozenOwner()
{
    if (!o->Owner)
    {
        o->Live = false;
        return;
    }

    if (o->Owner->Live && g_isCharacterBuff(o->Owner, eDeBuff_Harden))
    {
#ifdef GUILD_WAR_EVENT
        if (o->Owner->Type == MODEL_BALL)
            return;
#endif
        if (o->Owner->Type == MODEL_PLAYER)
        {
            HandleIceWhenOwnerAfterTypeIsMODELPLAYER();
        }
        else
        {
            HandleIceOtherwiseOwnerAfterTypeIsMODELPLAYER();
        }
        VectorCopy(o->Owner->Position, o->Position);
        if (o->AnimationFrame >= 4.f)
            o->AnimationFrame = 4.f;
        o->LifeTime = 10;
    }
    else
    {
        o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
    }

    if (o->SubType == 1)
    {
        HandleIceWhenSubTypeIs1();
    }
}

Outcome ModelMotion::OnModelIce()
{
    //o->Position[0] += (o->Owner->Position[0]-o->Position[0])*0.3f;
    //o->Position[1] += (o->Owner->Position[1]-o->Position[1])*0.3f;
    switch (o->SubType)
    {
        case 0:
            if (o->AnimationFrame >= 5.f)
            {
                HandleIceWhenAnimationFrameAtLeast5F();
            }
            Vector(-Luminosity * 0.4f, -Luminosity * 0.3f, -Luminosity * 0.2f, Light);

            AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
            break;

        case 1:
        case 2:
            FollowFrozenOwner();
            break;
    }
    return Outcome::Done;
}

void ModelMotion::HandleFireWhenSuccess(auto& Height)
{
    o->Position[2] = Height;
    Vector(0.f, 0.f, 0.f, o->Direction);
    vec3_t Position;
    Vector(o->Position[0], o->Position[1], o->Position[2] + 80.f, Position);
    if (o->SubType == 6 || o->SubType == 7 || o->SubType == 8)
    {
        BYTE smokeNum = 15;

        Vector(0.f, 0.5f, 0.f, Light);
        Vector(0.f, 0.f, 0.f, Angle);
        CreateEffectFpsChecked(MODEL_SKILL_INFERNO, o->Position, Angle, Light, 2, o, 30, 0);

        if (o->SubType == 7)
        {
            smokeNum = 7;
        }
        else if (o->SubType == 8)
        {
            smokeNum = 5;
        }

        for (int i = 0; i < smokeNum; ++i)
        {
            Position[0] = o->Position[0] + (rand() % 160 - 80);
            Position[1] = o->Position[1] + (rand() % 160 - 100);
            Position[2] = o->Position[2] + 50;

            Vector(0.1f, 0.5f, 0.1f, Light);
            CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 11, (float)(rand() % 32 + 80) * 0.025f);
        }

        if (o->SubType != 7 && o->SubType != 8)
        {
            for (int j = 0; j < 6; j++)
            {
                CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, Light);
            }
        }
        PlayBuffer(SOUND_DEATH_POISON2);
    }
    else
    {
        for (int j = 0; j < 6; j++)
        {
            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
        }
    }
    CreateParticleFpsChecked(BITMAP_EXPLOTION, Position, o->Angle, Light);

    o->Live = false;
}

void ModelMotion::HandleFireEachIBeforeMAXCHARACTERSCLIENT(auto& i)
{
    CHARACTER* tc       = &CharactersClient[i];
    OBJECT*    to       = &tc->Object;
    float      dx       = o->Position[0] - to->Position[0];
    float      dy       = o->Position[1] - to->Position[1];
    float      Distance = sqrtf(dx * dx + dy * dy);
    if (to->Live && to->Visible && tc != Hero && tc->Dead == 0 && Distance <= 200)
    {
        if (to->Type == MODEL_PLAYER)
        {
            if (tc->Helper.Type == MODEL_HORN_OF_FENRIR)
                SetAction_Fenrir_Damage(tc, to);
            else
                SetAction(to, PLAYER_SHOCK);
        }
        else
        {
            SetAction(to, MONSTER01_SHOCK);
        }
    }
}

void ModelMotion::HandleFireWhenPosition2BeforeHeight(bool& success)
{
    success    = true;
    EarthQuake = (float)(rand() % 4 - 4) * 0.1f;

    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        HandleFireEachIBeforeMAXCHARACTERSCLIENT(i);
    }
}

void ModelMotion::HandleFireWhenWallNotTWNOGROUND(bool& success)
{
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        HandleFireWhenPosition2BeforeHeight(success);
    }
}

void ModelMotion::HandleFireWhenSubTypeIs4(auto& Height, auto& success)
{
    int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
    int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
    int WallIndex = TERRAIN_INDEX_REPEAT(PositionX, PositionY);
    int Wall      = TerrainWall[WallIndex] & TW_NOGROUND;

    if (Wall != TW_NOGROUND)
    {
        HandleFireWhenWallNotTWNOGROUND(success);
    }
    else
    {
        if (o->Position[2] < -200)
        {
            success = true;
            Height  = o->Position[2];
        }
    }
}

void ModelMotion::HandleFireWhenSubTypeIs0OrSubTypeIs2OrSubTypeIs4OrSubTypeIs6OrSu()
{
    bool  success = false;
    float Height  = 0.0f;
    if (o->SubType == 4)
    {
        HandleFireWhenSubTypeIs4(Height, success);
    }
    else
    {
        if (o->SubType == 6 || o->SubType == 7 || o->SubType == 8)
        {
            Vector(0.5f, 0.5f, 1.f, Light);
            CreateSprite(BITMAP_LIGHT, o->Position, 3.f, Light, o);
            Vector(1.f, 1.f, 1.f, Light);
            CreateSprite(BITMAP_SHINY + 1, o->Position, 3.f, Light, o, (float)(rand() % 360), 1);
            CreateSprite(BITMAP_SHINY + 1, o->Position, 4.f, o->Light, o, (float)(rand() % 360));

            VectorCopy(o->HeadAngle, o->Angle);
        }
        float AddHeight = 0.f;
        if (gMapManager.InHellas())
        {
            AddHeight = 50.f;
        }
        Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + AddHeight;
        if (o->Position[2] < Height)
        {
            success = true;
        }
    }

    if (success)
    {
        HandleFireWhenSuccess(Height);
    }
}

void ModelMotion::HandleFireOtherwiseSubTypeIs5()
{
    if (o->SubType == 3)
    {
        o->HiddenMesh     = 0;
        o->BlendMeshLight = 0.f;
    }
    else if (o->SubType == 0)
        o->BlendMeshLight = (float)(rand() % 4 + 4) * 0.1f;
    else if (o->SubType == 6 || o->SubType == 7)
        o->BlendMeshLight = (float)(rand() % 4 + 4) * 0.1f;
    else
        o->BlendMeshLight = 0.f;

    if (o->SubType == 6 || o->SubType == 7 || o->SubType == 8)
    {
        Vector(Luminosity * 0.1f, Luminosity * 1.f, Luminosity * 0.f, Light);
    }
    else
    {
        Vector(Luminosity * 1.f, Luminosity * 0.1f, Luminosity * 0.f, Light);
    }
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    if (o->SubType == 6 || o->SubType == 7)
    {
        for (int j = 0; j < 2; j++)
        {
            Position[0] = o->Position[0] + rand() % 50 - 25;
            Position[1] = o->Position[1];
            Position[2] = o->Position[2];
            CreateParticleFpsChecked(BITMAP_FIRE, Position, o->Angle, Light, 5);
        }
    }
    else if (o->SubType != 3)
    {
        CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light, 5);
    }
    else
    {
        vec3_t Pos;
        vec3_t vRot;
        GetMagicScrew(iIndex * 5371, vRot);
        VectorScale(vRot, 50.f, vRot);
        VectorCopy(o->Position, Pos);
        VectorAdd(Pos, vRot, Pos);

        Vector(0.0f, 0.0f, 0.0f, Angle);
        Vector(1.0f, 1.0f, 1.0f, Light);
        CreateParticleFpsChecked(BITMAP_FIRE, Pos, Angle, Light, 8, o->Scale * 2.5f);
        CreateSprite(BITMAP_SHINY + 1, Pos, o->Scale * 3.0f, Light, NULL, (float)(rand() % 360));
    }

    if (o->SubType == 1)
    {
        CheckTargetRange(o);
    }
}

Outcome ModelMotion::OnModelFire()
{
    if (o->SubType == 0 || o->SubType == 2 || o->SubType == 4 || o->SubType == 6 || o->SubType == 7 || o->SubType == 8)
    {
        HandleFireWhenSubTypeIs0OrSubTypeIs2OrSubTypeIs4OrSubTypeIs6OrSu();
    }
    else if (o->SubType == 5)
    {
        o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Gravity -= (2.f) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->Gravity = 10.f;
            o->Position[2] += (10.f) * FPS_ANIMATION_FACTOR;
            o->Direction[1] *= pow(0.5f, FPS_ANIMATION_FACTOR);
            o->Scale *= pow(1.1f, FPS_ANIMATION_FACTOR);
        }

        int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
        int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
        int WallIndex = TERRAIN_INDEX_REPEAT(PositionX, PositionY);
        int Wall      = TerrainWall[WallIndex] & TW_NOGROUND;

        if ((int)o->LifeTime == 1 || Wall == TW_NOGROUND)
        {
            o->Position[2] = Height;

            Vector(0.f, 0.f, 0.f, o->Direction);
            vec3_t Position;
            Vector(o->Position[0], o->Position[1], o->Position[2] + 80.f, Position);
            CreateParticleFpsChecked(BITMAP_EXPLOTION, Position, o->Angle, Light);
            for (int j = 0; j < 6; j++)
            {
                CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
            }
            o->Live = false;
        }
    }
    else if (o->SubType == 9)
    {
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Direction, 36, 1.0f + o->Scale, o);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Direction, 37, 2.0f + o->Scale, o);
        Vector(1.0f, 0.2f, 0.2f, o->Light);
        AddTerrainLight(o->Position[0], o->Position[1], o->Light, 4, PrimaryTerrainLight);

        float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->Live = false;
            return Outcome::Done;
        }
    }

    if (o->SubType == 5)
    {
        o->HiddenMesh     = 0;
        o->BlendMeshLight = 0.f;

        Vector(Luminosity * 1.f, Luminosity * 0.1f, Luminosity * 0.f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        if ((rand() % 5) != 0)
        {
            CreateParticleFpsChecked(BITMAP_POUNDING_BALL, o->Position, o->Angle, Light);
        }
    }
    else
    {
        HandleFireOtherwiseSubTypeIs5();
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelStreamoficebreath()
{
    {
        if (0 == o->SubType)
        {
            if (o->LifeTime > 1)
            {
                for (INT i_ = 0; i_ < 4; ++i_)
                {
                    const float RANDOMOFFSET_ANGLE    = 15.0f;
                    const float RANDOMOFFSET_SCALE    = 0.01f;
                    const float RANDOMOFFSET_POSITION = 20.0f;
                    const float RANDNUM               = ((float)((rand() % 2000) - 1000) * 0.001f);

                    vec3_t v3ResultAngle, v3ResultPos, v3Light_;
                    float  fResultScale;
                    float  fCurrentOffsetScale, fCurrentOffsetPos, fCurrentOffsetAngle;

                    fCurrentOffsetScale = RANDOMOFFSET_SCALE * RANDNUM;
                    fCurrentOffsetPos   = RANDOMOFFSET_POSITION * RANDNUM;
                    fCurrentOffsetAngle = RANDOMOFFSET_ANGLE * RANDNUM;

                    v3ResultPos[0] = o->StartPosition[0] + fCurrentOffsetPos;
                    v3ResultPos[1] = o->StartPosition[1] + fCurrentOffsetPos;
                    v3ResultPos[2] = o->StartPosition[2] + fCurrentOffsetPos;

                    v3ResultAngle[0] = o->Angle[0] + fCurrentOffsetAngle;
                    v3ResultAngle[1] = o->Angle[1] + fCurrentOffsetAngle;
                    v3ResultAngle[2] = o->Angle[2] + fCurrentOffsetAngle;

                    fResultScale = o->Scale + fCurrentOffsetScale;

                    v3Light_[0] = 0.5f;
                    v3Light_[1] = 0.6f;
                    v3Light_[2] = 0.94f;

                    CreateParticleFpsChecked(BITMAP_RAKLION_CLOUDS, v3ResultPos, v3ResultAngle, v3Light_, 1,
                                             fResultScale);
                }
            }
        }
    }
    return Outcome::Done;
}
}

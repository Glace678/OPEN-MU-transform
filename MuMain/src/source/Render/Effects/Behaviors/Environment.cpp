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
bool Move_MODEL_WARP3(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            float fTemp1 = sinf(WorldTime * 0.0011f) * 0.2f;
            float fTemp2 = sinf(WorldTime * 0.0017f) * 0.2f;
            float fTemp3 = sinf(WorldTime * 0.0013f) * 0.2f;
            Vector(fTemp1 + 0.01f, fTemp2 + 0.01f, fTemp3 + 0.01f, o->Light);
            o->Angle[1] += (4.0f + o->Gravity) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            float fTemp1 = sinf(WorldTime * 0.0011f) * 0.05f;
            Vector(0.0f + fTemp1, 0.2f + fTemp1, 0.1f + fTemp1, o->Light);
            o->Angle[1] += (2.0f + o->Gravity) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// MODEL_GHOST

bool Move_MODEL_GHOST(OBJECT* o, int index, float Luminosity)
{
    {
        if (rand() % 40 == 1)
        {
            o->Velocity = o->Velocity * -1.0f;
            o->Gravity  = o->Velocity * ((float)(rand() % 3) + 5.0f);
        }
        if (rand() % 40 == 1)
        {
            o->Velocity = o->Velocity * -1.0f;
            o->Distance = o->Velocity * ((float)(rand() % 3) + 1.0f);
        }

        vec3_t vTemp;
        VectorSubtract(o->Position, o->StartPosition, vTemp);
        float fTemp = VectorLength(vTemp);

        if (fTemp >= 500.f && o->Kind == 0)
        {
            o->LifeTime = 50;
            o->Kind     = 1;
        }

        o->Angle[2] += (sinf((int)WorldTime % 10000 * 0.0001f) * o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Angle[0] += (sinf((int)WorldTime % 10000 * 0.0001f) * o->Distance / 3.0f) * FPS_ANIMATION_FACTOR;

        Vector(o->BlendMeshLight / 10.f, o->BlendMeshLight / 10.f, o->BlendMeshLight / 4.f, o->Light);
        CreateParticleFpsChecked(BITMAP_LIGHT, o->Position, o->Angle, o->Light, 9, o->Scale);
    }
    return true;
}

// MODEL_TREE_ATTACK

bool Move_MODEL_TREE_ATTACK(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        Vector(1.0f, 1.0f, 1.0f, Light);
        o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
        if (o->Scale >= 1.0f)
        {
            o->Alpha -= (0.07f) * FPS_ANIMATION_FACTOR;
            o->Scale = 1.0f;
        }
    }
    return true;
}

// MODEL_BUTTERFLY01

static void React_Skullotherwisesubtypeis4OtherwiseOwnerIsNullptrOrOwnerAf(auto& Light, auto& o)
{
    switch (o->SubType)
    {
        case 0:
            if (g_isCharacterBuff(o->Owner, eDeBuff_Defense))
            {
                o->LifeTime = 10;
                if (g_isCharacterBuff(o->Owner, eBuff_Cloaking))
                {
                    o->Visible = false;
                    break;
                }
            }
        case 1:
        case 3: {
            for (int i = 0; i < 3; ++i)
            {
                float fParam = (float)i * Q_PI * 2 / 3.0f + o->LifeTime * 0.17f;
                if (o->SubType == 3)
                {
                    fParam = -fParam;
                }
                vec3_t Position;
                float  fDist = 50.f + 20.f * (float)sinf(i * 15.37f + (float)WorldTime * 0.0031f);
                Position[0]  = o->Owner->Position[0] + fDist * (float)sinf(fParam);
                Position[1]  = o->Owner->Position[1] + fDist * (float)cosf(fParam);
                Position[2]  = o->Owner->Position[2] + ((o->SubType == 3) ? 250.0f : 200.0f) * o->Owner->Scale;
                CreateSprite(BITMAP_SKULL, Position, 1.0f, Light, o->Owner, 0.0f);
            }
        }
        break;
        case 5: {
            for (int i = 0; i < 3; ++i)
            {
                float  fParam = (float)i * Q_PI * 2 / 3.0f + o->LifeTime * 0.17f;
                vec3_t Position;
                Position[0]       = o->Owner->Position[0] + 50.0f * (float)sinf(fParam + WorldTime * 0.003f);
                Position[1]       = o->Owner->Position[1] + 50.0f * (float)cosf(fParam + WorldTime * 0.003f);
                Position[2]       = o->Owner->Position[2] + (i + 1) * 50.0f * o->Owner->Scale;
                vec3_t LightFlame = {0.6f, 0.6f, 1.0f};
                CreateParticleFpsChecked(BITMAP_LIGHT, Position, o->Angle, LightFlame, 5, 0.7f);
            }
        }
        break;
        case 2: {
            vec3_t Light;
            Light[0] = Light[1] = Light[2] = 0.1f * (float)o->LifeTime;
            CreateSprite(BITMAP_SKULL, o->Position, 1.5f, Light, o->Owner, 0.0f);
        }
        break;
            /*case 3:
                {
                vec3_t Position;
                VectorCopy( o->Owner->Position, Position);
                Position[2] += 240.0f;
                CreateSprite(BITMAP_SKULL,Position,1.5f,o->Light,o->Owner,0.0f);
                }
                break;*/
    }
}

static void React_SkullOtherwiseSubTypeIs4(auto& Light, auto& o)
{
    if (o->Owner == nullptr || !o->Owner->Live)
    {
        o->LifeTime = 0;
        o->Live     = false;
    }
    else
    {
        React_Skullotherwisesubtypeis4OtherwiseOwnerIsNullptrOrOwnerAf(Light, o);
    }
}

bool Move_BITMAP_SKULL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->SubType == 4)
    {
        o->Direction[1] -= (o->Velocity) * FPS_ANIMATION_FACTOR;
        o->Angle[0] -= (1.f) * FPS_ANIMATION_FACTOR;
        CreateSprite(BITMAP_SKULL, o->Position, 10.0f, o->Light, NULL);
    }
    else
    {
        React_SkullOtherwiseSubTypeIs4(Light, o);
    }
    return true;
}

// MODEL__SPEAR

static void React_PinLightOtherwiseOwnerIsNULLOrOwnerAfter(auto& o)
{
    o->Scale -= (0.02f) * FPS_ANIMATION_FACTOR;
    o->Alpha -= (0.001f) * FPS_ANIMATION_FACTOR;

    OBJECT* Owner  = o->Owner;
    BMD*    pModel = &Models[o->Owner->Type];
    vec3_t  vWorldPos, vRelativePos;
    Vector(0.f, 0.f, 0.f, vRelativePos);

    if (!pModel->Bones[11].Dummy)
    {
        pModel->BodyScale = Owner->Scale;
        pModel->Animation(BoneTransform, Owner->AnimationFrame, Owner->PriorAnimationFrame, Owner->PriorAction,
                          Owner->Angle, Owner->HeadAngle, false, false);
        pModel->TransformByObjectBone(vWorldPos, Owner, 11);
        VectorCopy(vWorldPos, o->Position);

        CreateSprite(BITMAP_PIN_LIGHT, vWorldPos, o->Scale, o->Light, Owner, o->Angle[1]);
    }
}

static void React_PinLightWhenRenderEffectsVisualChance2(auto& o, auto& vWorldPos)
{
    vWorldPos[2] -= 20.f;
    CreateParticleFpsChecked(o->Type, vWorldPos, o->Angle, o->Light, 0, o->Scale);
}

static void React_PinLightWhenPModelAfterBonesIBoneDummy(auto& iBone, auto& o, auto& pModel, auto& vRelativePos,
                                                         auto& vWorldPos)
{
    pModel->TransformPosition(o->Owner->BoneTransform[iBone], vRelativePos, vWorldPos, false);
    VectorScale(vWorldPos, pModel->BodyScale, vWorldPos);
    VectorAdd(vWorldPos, o->Owner->Position, vWorldPos);
    if (Render::Effects::VisualChance(2))
    {
        React_PinLightWhenRenderEffectsVisualChance2(o, vWorldPos);
    }
}

bool Move_BITMAP_PIN_LIGHT(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    switch (o->SubType)
    {
        case 3:
        case 0:
            Position[0] = o->Position[0] + (float)(rand() % 500 - 250);
            Position[1] = o->Position[1] + (float)(rand() % 500 - 250);
            Position[2] = o->Position[2] - (float)(rand() % 100) + 150.0f;
            if (Render::Effects::VisualChance(2))
            {
                if (o->SubType == 3)
                    CreateParticleFpsChecked(o->Type, Position, o->Angle, o->Light, 1, o->Scale);
                else
                    CreateParticleFpsChecked(o->Type, Position, o->Angle, o->Light, 0, o->Scale);
            }
            break;
        case 1:
        case 2:
            if (o->Owner == NULL || o->Owner->Live == false || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS ||
                o->Owner->BoneTransform == NULL || Models[o->Owner->Type].NumBones <= 0)
                o->Live = false;
            else
            {
                o->LifeTime   = 100;
                BMD*   pModel = &Models[o->Owner->Type];
                int    iBone  = rand() % pModel->NumBones;
                vec3_t vRelativePos, vWorldPos;
                Vector(0.f, 0.f, 100.f, vRelativePos);
                if (!pModel->Bones[iBone].Dummy)
                {
                    React_PinLightWhenPModelAfterBonesIBoneDummy(iBone, o, pModel, vRelativePos, vWorldPos);
                }
            }
            break;
        case 4:
            if (o->Owner == NULL || o->Owner->Live == false || o->Alpha <= 0.0f || o->Owner->Type < 0 ||
                o->Owner->Type >= MAX_MODELS || Models[o->Owner->Type].NumBones <= 11)
            {
                o->Live = false;
            }
            else
            {
                React_PinLightOtherwiseOwnerIsNULLOrOwnerAfter(o);
            }
            break;
    }
    return true;
}

// BITMAP_ORORA

bool Move_MODEL_POISON(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    o->BlendMeshLight = o->LifeTime * 0.1f;
    o->Alpha          = o->LifeTime * 0.1f;
    Vector(Luminosity * 0.3f, Luminosity * 1.f, Luminosity * 0.6f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    return true;
}

// MODEL_SAW

bool Move_MODEL_SAW(OBJECT* o, int index, float Luminosity)
{
    o->Angle[2] -= (30.f) * FPS_ANIMATION_FACTOR;
    return true;
}

// MODEL_LASER

static void React_StormVariant8(auto& Light, auto& Luminosity, auto& o)
{
    o->BlendMeshLight     = o->LifeTime * 0.1f;
    o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.1f;

    Vector(-Luminosity * 0.1f, -Luminosity * 0.3f, -Luminosity * 1.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], o->Light, 5, PrimaryTerrainLight);
}

static void React_StormWhenRenderEffectsVisualChance2(auto& Angle, auto& Position, auto& o)
{
    Vector(o->Position[0] - 200.f, o->Position[1], o->Position[2] + 700.f, Position);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->Position, Angle, 0, o, 10.f);
}

static void EmitStormCore(OBJECT* o, float Luminosity, vec3_t Light, vec3_t Angle, vec3_t Position)
{
    o->BlendMeshLight     = o->LifeTime * 0.1f;
    o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.1f;
    //VectorAdd(o->Position,o->Direction,o->Position);
    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 3);
    Vector(90.f, 0.f, o->Angle[2], Angle);
    if (Render::Effects::VisualChance(2))
    {
        React_StormWhenRenderEffectsVisualChance2(Angle, Position, o);
    }
    if (Render::Effects::VisualChance(2))
    {
        Vector(o->Position[0] + 200.f, o->Position[1], o->Position[2] + 700.f, Position);
        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->Position, Angle, 0, o, 10.f);
    }
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (Render::Effects::VisualChance(4))
        CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light, 2);
    Vector(-Luminosity * 0.4f, -Luminosity * 0.3f, -Luminosity * 0.2f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 5, PrimaryTerrainLight);
}

bool Move_MODEL_STORM(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    switch (o->SubType)
    {
        case 0:
            EmitStormCore(o, Luminosity, Light, Angle, Position);
            if (battleCastle::IsBattleCastleStart())
            {
                DWORD att = TERRAIN_ATTRIBUTE(o->Position[0], o->Position[1]);
                if ((att & TW_NOATTACKZONE) == TW_NOATTACKZONE)
                {
                    o->Velocity = 0.f;
                    Vector(0.f, 0.f, 0.f, o->Direction);
                    o->LifeTime *= pow(1.0f / (5.f), FPS_ANIMATION_FACTOR);
                    break;
                }
            }
            if ((int)o->LifeTime % 15 == 0)
                if (o->Owner == &Hero->Object)
                    AttackCharacterRange(o->Skill, o->Position, 150.f, o->Weapon, o->PKKey);
            break;

        case 1:
            o->BlendMeshLight     = o->LifeTime * 0.01f;
            o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.1f;
            o->Angle[2] += (rand() % 30 + 30.f) * FPS_ANIMATION_FACTOR;

            VectorCopy(o->Position, Position);
            Position[2] += 100.f;
            CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, o->Light, 3);
            CreateParticleFpsChecked(BITMAP_BUBBLE, Position, o->Angle, o->Light, 3, 0.1f);

            Vector(-Luminosity * 0.1f, -Luminosity * 0.3f, -Luminosity * 1.f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], o->Light, 5, PrimaryTerrainLight);
            break;

        case 2:
            o->BlendMeshLight     = o->LifeTime * 0.1f;
            o->BlendMeshTexCoordU = -(float)o->LifeTime * 0.1f;

            o->Gravity = (float)(rand() % 360);

            VectorCopy(o->Position, Position);
            Position[2] += 100.f;
            CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, o->Light, 3);
            CreateParticleFpsChecked(BITMAP_BUBBLE, Position, o->Angle, o->Light, 3, 0.1f);

            Vector(-Luminosity * 0.1f, -Luminosity * 0.3f, -Luminosity * 1.f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], o->Light, 5, PrimaryTerrainLight);
            break;
        case 3:
        case 4:
        case 5:
        case 6:
        case 7:
            EarthQuake = (float)(rand() % 8 - 4) * 0.1f;
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 28);
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 29);
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 30);
            if (Render::Effects::VisualChance(2))
                CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light, 2);
            break;
        case 8: {
            React_StormVariant8(Light, Luminosity, o);
        }
        break;
    }
    return true;
}

// MODEL_SUMMON

static void React_Storm2WhenSubTypeIs1(auto& Angle, auto& Light, auto& Position, auto& o)
{
    vec3_t Pos1, Pos2, Direction;

    float Matrix[3][4];

    for (int i = 0; i < 2; i++)
    {
        Angle[0] = o->Angle[0];
        Angle[1] = o->Angle[1];
        Angle[2] = o->Angle[2] / 3.0f + 180.0f * i;

        Vector(0.0f, 200.0f, 0.0f, Direction);
        AngleMatrix(Angle, Matrix);
        VectorRotate(Direction, Matrix, Position);
        VectorAdd(Position, o->Position, Position);

        Vector(0.3f, 0.5f, 0.6f, Light);
        CreateParticleFpsChecked(BITMAP_CLUD64, Position, o->Angle, Light, 1, 1.0f);
    }

    Vector(90.f, 0.f, 0.0f, Angle);

    Pos1[0] = o->Position[0] + rand() % 600 - 300.0f;
    Pos1[1] = o->Position[1] + rand() % 600 - 300.0f;
    Pos1[2] = o->Position[2];

    Pos2[0] = Pos1[0] + rand() % 100 - 50.0f;
    Pos2[1] = Pos1[1] + rand() % 100 - 50.0f;
    Pos2[2] = Pos1[2];

    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Pos1, Pos2, Angle, 20, o, 20.f);

    Pos2[0] = Pos1[0] + rand() % 100 - 50.0f;
    Pos2[1] = Pos1[1] + rand() % 100 - 50.0f;
    Pos2[2] = Pos1[2];
    CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Pos2, o->Angle, Light, 2);

    o->Angle[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    o->Alpha += (0.01f) * FPS_ANIMATION_FACTOR;

    if (o->Light[0] <= 0.05f)
        o->Live = false;
}

bool Move_MODEL_STORM2(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Angle;
    vec3_t Position;
    {
        if (o->SubType == 0)
        {
            o->Angle[1] += (40.0f) * FPS_ANIMATION_FACTOR;

            if (o->LifeTime <= 5)
            {
                o->Light[0] *= pow(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            }
        }
        else if (o->SubType == 1)
        {
            React_Storm2WhenSubTypeIs1(Angle, Light, Position, o);
        }
        else if (o->SubType == 2)
        {
            o->Angle[1] += (40.0f) * FPS_ANIMATION_FACTOR;

            if (o->LifeTime <= 5)
            {
                o->Light[0] *= pow(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            }

            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light, 2);
        }
    }
    return true;
}

// MODEL_STORM3

bool Move_MODEL_STORM3(OBJECT* o, int index, float Luminosity)
{
    vec3_t Angle;
    {
        if (o->LifeTime <= 30)
        {
            o->Light[0] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        }
        o->Angle[1] += (30.0f) * FPS_ANIMATION_FACTOR;

        Vector(90.f, 0.f, o->Angle[2], Angle);

        for (int i = 0; i < 5; i++)
        {
            if (Render::Effects::VisualChance(2))
            {
                vec3_t Pos1, Pos2;

                Pos1[0] = o->StartPosition[0] + rand() % 2000 - 1000.0f;
                Pos1[1] = o->StartPosition[1] + rand() % 2000 - 1000.0f;
                Pos1[2] = o->StartPosition[2];

                Pos2[0] = Pos1[0] + rand() % 200 - 100.0f;
                Pos2[1] = Pos1[1] + rand() % 200 - 100.0f;
                Pos2[2] = Pos1[2];

                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Pos1, Pos2, Angle, 20, o, 20.f);
            }
        }
    }
    return true;
}

// MODEL_MAYASTONE1, MODEL_MAYASTONE2, MODEL_MAYASTONE3

bool Move_MODEL_SKULL(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    float Height;
    if (o->SubType == 1 && o->Owner != NULL)
    {
        if (((int)o->LifeTime % 10) == 0)
        {
            VectorCopy(o->Position, o->m_vDeadPosition);
        }

        VectorCopy(o->Owner->Position, o->StartPosition);
        o->StartPosition[2] += (200.f) * FPS_ANIMATION_FACTOR;

        MoveHumming(o->Position, o->Angle, o->StartPosition, 10.f);

        o->HeadAngle[0] += ((float)(rand() % 32 - 16) * 0.2f) * FPS_ANIMATION_FACTOR;
        o->HeadAngle[2] += ((float)(rand() % 32 - 16) * 0.8f) * FPS_ANIMATION_FACTOR;
        o->Angle[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
        o->Angle[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;
        o->HeadAngle[0] *= pow(0.6f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[2] *= pow(0.8f, FPS_ANIMATION_FACTOR);

        if (o->LifeTime < 10)
        {
            o->Alpha *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->BlendMeshLight *= pow(1.0f / (1.2f), FPS_ANIMATION_FACTOR);

            if (o->Angle[0] <= 80)
            {
                o->Angle[0] += (5.f) * FPS_ANIMATION_FACTOR;
            }
        }
        else
        {
            Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
            if (o->Position[2] < Height + 100.f)
            {
                o->HeadAngle[0] = 0.f;
                o->Angle[0]     = -5.f;
            }
            if (o->Position[2] > Height + 400.f)
            {
                o->HeadAngle[0] = 0.f;
                o->Angle[0]     = 5.f;
            }
        }

        CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, Light, 5, 1.2f);

        Vector(Luminosity, Luminosity * 0.3f, Luminosity * 0.1f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }
    return true;
}

// MODEL_CUNDUN_PART1, MODEL_CUNDUN_PART2, MODEL_CUNDUN_PART3, MODEL_CUNDUN_PART4, MODEL_CUNDUN_PART5, MODEL_CUNDUN_PART6, MODEL_CUNDUN_PART7, MODEL_CUNDUN_PART8, MODEL_ILLUSION_OF_KUNDUN

bool Move_MODEL_DOPPELGANGER_SLIME_CHIP(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    float Height;
    o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Light, Light);

    o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 20;

    if (o->LifeTime < 10)
    {
        o->Light[0] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(0.8f, FPS_ANIMATION_FACTOR);
    }

    if (o->Position[2] + o->Direction[2] <= Height)
    {
        o->Position[2] = Height;
        o->HeadAngle[0] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[1] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[2] += (1.6f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        if (o->HeadAngle[2] < 5.0f)
            o->HeadAngle[2] = 0;
    }
    else
    {
        o->Scale += (sinf(WorldTime * 0.015f) * 0.1f) * FPS_ANIMATION_FACTOR;
    }

    if (o->SubType == 0)
    {
        o->Angle[0] += (0.35f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Angle[1] += (0.35f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Angle[0] -= (0.35f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Angle[1] -= (0.35f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_WATER_WAVE

bool Move_MODEL_STAFF_OF_DESTRUCTION(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t Position;
    float  Height;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        VectorCopy(o->Position, Position);
        Position[2] += 80;
        CreateParticleFpsChecked(BITMAP_EXPLOTION, Position, o->Angle, Light);

        for (int j = 0; j < 6; j++)
        {
            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, o->Light);
        }
        o->Live = false;
    }
    Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 1.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    return true;
}

// MODEL_PIERCING

bool Move_MODEL_CURSEDTEMPLE_HOLYITEM(OBJECT* o, int index, float Luminosity)
{
    {
        if (!o->Owner->Live)
        {
            o->Live = false;
            return true;
        }

        if (o->LifeTime < 10)
            o->LifeTime = 999999;

        BMD*   b = &Models[o->Owner->Type];
        vec3_t vRelativePos, vWorldPos;
        Vector(70.f, 0.f, 0.f, vRelativePos);

        VectorCopy(o->Owner->Position, b->BodyOrigin);
        b->TransformPosition(o->Owner->BoneTransform[20], vRelativePos, vWorldPos, true);

        //vWorldPos[0] = o->Owner->Position[0];
        //vWorldPos[1] = o->Owner->Position[1];

        Vector(1.0f, 1.0f, 1.0f, o->Light);
        VectorCopy(vWorldPos, o->Position);

        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 3.f, o->Position,
                         o->Angle);
    }
    return true;
}

// MODEL_CURSEDTEMPLE_PRODECTION_SKILL

bool Move_MODEL_AIR_FORCE(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    float  Matrix[3][4];
    vec3_t p;
    if (o->Owner == NULL)
    {
        o->Live = false;
        return false;
    }
    if (o->SubType == 0)
    {
        o->BlendMeshLight *= pow(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
        o->Scale += (0.2f) * FPS_ANIMATION_FACTOR;
    }

    if (o->SubType == 1)
    {
        o->BlendMeshLight = o->LifeTime / 10.f;

        VectorCopy(o->Owner->Position, o->Position);
        VectorCopy(o->Owner->Angle, o->Angle);
        Vector(0.f, -70.f, 0.f, p);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        Position[2] += 100.f;
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    return true;
}

// MODEL_PIERCING2

bool Move_BITMAP_TWLIGHT(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            o->Scale -= (0.1f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            o->Scale -= (0.1f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] += (5.f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 2)
        {
            o->Scale -= (0.1f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] += (15.f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 3)
        {
            if (o->Owner == nullptr)
            {
                o->Live = false;
                return true;
            }
            VectorCopy(o->Owner->Position, o->Position);
            o->Scale -= (0.15f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
            if (o->LifeTime >= 20)
            {
                o->Alpha += 0.1f * FPS_ANIMATION_FACTOR;
                o->PKKey += FPS_ANIMATION_FACTOR;
                o->Light[0] = o->EyeRight[0] * (o->PKKey * 0.1f);
                o->Light[1] = o->EyeRight[1] * (o->PKKey * 0.1f);
                o->Light[2] = o->EyeRight[2] * (o->PKKey * 0.1f);
            }
            else if (o->LifeTime <= 10)
            {
                o->PKKey -= FPS_ANIMATION_FACTOR;
                o->Alpha -= 0.1f * FPS_ANIMATION_FACTOR;
                o->Light[0] = o->EyeRight[0] * (o->PKKey * 0.1f);
                o->Light[1] = o->EyeRight[1] * (o->PKKey * 0.1f);
                o->Light[2] = o->EyeRight[2] * (o->PKKey * 0.1f);
            }
        }
    }
    return true;
}

// BITMAP_SHOCK_WAVE

bool Move_MODEL_BATTLE_GUARD2(OBJECT* o, int index, float Luminosity)
{
    vec3_t Position;
    if (o->SubType == 0)
    {
        if ((int)o->LifeTime % 5 == 0)
        {
            VectorCopy(o->Position, Position);

            Position[0] += rand() % 100 - 50.f;
            Position[1] -= rand() % 30 + 15.f;
            CreateEffectFpsChecked(MODEL_FLY_BIG_STONE1, Position, o->Angle, o->Light, 2);
        }
    }
    if (o->LifeTime < 5)
    {
        o->Alpha *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
    }
    return true;
}

// MODEL_ARROW_TANKER_HIT

bool Move_BITMAP_CRATER(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    if (o->LifeTime < 10)
    {
        o->Light[0] = o->LifeTime / 10.f;
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
        o->Alpha    = o->Light[0];
    }
    Vector(-0.5f, -0.5f, -0.5f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, (int)(o->StartPosition[0] - 1), PrimaryTerrainLight);
    return true;
}

// BITMAP_CHROME_ENERGY2

bool Move_MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_HEAD(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    float Height;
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

        vec3_t vLook, vPosition, vLight;
        float  matRotate[3][4];
        Vector(1.f, 1.f, 1.f, vLight);
        Vector(0.0f, 0.0f, 0.0f, vPosition);
        AngleMatrix(o->Angle, matRotate);
        VectorRotate(vPosition, matRotate, vLook);
        VectorAdd(o->Position, vLook, vPosition);
        if (o->Type == MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_HEAD)
        {
            CreateEffectFpsChecked(BITMAP_FIRE_CURSEDLICH, vPosition, o->Angle, vLight, 4, o);
        }
        else
        {
            CreateEffectFpsChecked(BITMAP_FIRE_CURSEDLICH, vPosition, o->Angle, vLight, 3, o);
        }
    }
    return true;
}

// MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_BODY, MODEL_PKFIELD_ASSASSIN_EFFECT_RED_BODY

bool Move_MODEL_PKFIELD_ASSASSIN_EFFECT_GREEN_BODY(OBJECT* o, int index, float Luminosity)
{
    {
        o->m_iAnimation++;

        if (o->LifeTime < 20)
        {
            o->Alpha = 0.1f * o->LifeTime;
        }
    }
    return true;
}

// MODEL_LAVAGIANT_FOOTPRINT_R, MODEL_LAVAGIANT_FOOTPRINT_V
}

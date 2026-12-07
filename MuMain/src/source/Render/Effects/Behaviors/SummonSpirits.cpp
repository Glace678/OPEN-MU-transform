// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include "Render/Effects/OwnerLease.h"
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
static std::optional<bool> React_FireCursedlichWhenSubTypeIs2(auto& o)
{
    if (o->Owner == NULL || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS || Models[o->Owner->Type].NumBones <= 0)
    {
        o->Live = false;
        return true;
    }

    vec3_t vFirePosition;
    for (int i = 0; i < 8; ++i)
    {
        int iNumBones = Models[o->Owner->Type].NumBones;
        Models[o->Owner->Type].TransformByObjectBone(vFirePosition, o->Owner, rand() % iNumBones);

        vec3_t vLightFire;
        Vector(1.0f, 0.2f, 0.0f, vLightFire);
        CreateSprite(BITMAP_LIGHT, vFirePosition, 4.0f, vLightFire, o->Owner);

        vec3_t vLight;
        Vector(1.0f, 1.0f, 1.0f, vLight);
        float fScale = (rand() % 5 + 13) * 0.1f;
        switch (rand() % 3)
        {
            case 0:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK1, vFirePosition, o->Angle, vLight, 0, fScale);
                break;
            case 1:
                CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vFirePosition, o->Angle, vLight, 4, fScale);
                break;
            case 2:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK3, vFirePosition, o->Angle, vLight, 0, fScale);
                break;
        }
    }

    return {};
}

static std::optional<bool> React_FireCursedlichWhenSubTypeIs0(auto& o)
{
    OBJECT* pObject = o->Owner;
    if (pObject == nullptr || pObject->Live == false || pObject->Type < 0 || pObject->Type >= MAX_MODELS ||
        pObject->BoneTransform == nullptr)
    {
        o->Live = false;
        return true;
    }
    BMD* pModel = &Models[pObject->Type];
    if (o->Skill >= pModel->NumBones)
    {
        o->Live = false;
        return true;
    }
    vec3_t vPos, vRelative;
    Vector(0.0f, 0.0f, 0.0f, vRelative);
    pModel->TransformPosition(pObject->BoneTransform[o->Skill], vRelative, vPos, false);
    VectorScale(vPos, pModel->BodyScale, vPos);
    VectorAdd(vPos, pObject->Position, o->Position);

    vec3_t vLight;
    Vector(o->Alpha * 0.3f, o->Alpha * 0.3f, o->Alpha * 0.3f, vLight);
    CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, vLight, 3, 1, pObject);

    return {};
}

static void React_FireCursedlichWhenSubTypeIs12(auto& o)
{
    vec3_t vFirePosition;
    for (int i = 0; i < 1; ++i)
    {
        Vector(o->Position[0] + (rand() % 50 - 25) * 1.0f, o->Position[1] + (rand() % 50 - 25) * 1.0f,
               o->Position[2] + (rand() % 10 + 5) * 1.0f, vFirePosition);
        float fScale = ((rand() % 5 + 13) * 0.05f) * o->Scale;

        switch (rand() % 3)
        {
            case 0:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK1, vFirePosition, o->Angle, o->Light, 1, fScale);
                break;
            case 1:
                CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vFirePosition, o->Angle, o->Light, 5, fScale);
                break;
            case 2:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK3, vFirePosition, o->Angle, o->Light, 1, fScale);
                break;
        }
    }
}

static void React_FireCursedlichWhenSubTypeIs1(auto& o)
{
    vec3_t vFirePosition;
    for (int i = 0; i < 1; ++i)
    {
        Vector(o->Position[0] + (rand() % 100 - 50) * 1.0f, o->Position[1] + (rand() % 100 - 50) * 1.0f,
               o->Position[2] + (rand() % 10 + 5) * 1.0f, vFirePosition);
        float fScale = (rand() % 5 + 13) * 0.1f;
        switch (rand() % 3)
        {
            case 0:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK1, vFirePosition, o->Angle, o->Light, 1, fScale);
                break;
            case 1:
                CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vFirePosition, o->Angle, o->Light, 5, fScale);
                break;
            case 2:
                CreateParticleFpsChecked(BITMAP_FIRE_HIK3, vFirePosition, o->Angle, o->Light, 1, fScale);
                break;
        }
    }
}

bool Move_BITMAP_FIRE_CURSEDLICH(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if (const auto result = React_FireCursedlichWhenSubTypeIs0(o))
            return *result;
    }
    else if (o->SubType == 1)
    {
        React_FireCursedlichWhenSubTypeIs1(o);
    }
    else if (o->SubType == 12)
    {
        React_FireCursedlichWhenSubTypeIs12(o);
    }
    else if (o->SubType == 2)
    {
        if (const auto result = React_FireCursedlichWhenSubTypeIs2(o))
            return *result;
    }
    else if (o->SubType == 3)
    {
        for (int i = 0; i < 2; ++i)
        {
            float fScale = (rand() % 5 + 18) * 0.03f;

            switch (rand() % 3)
            {
                case 0:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK1, o->Position, o->Angle, o->Light, 0, fScale);
                    break;
                case 1:
                    CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, o->Light, 4, fScale);
                    break;
                case 2:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK3, o->Position, o->Angle, o->Light, 0, fScale);
                    break;
            }
        }
    }
    else if (o->SubType == 4)
    {
        for (int i = 0; i < 2; ++i)
        {
            float fScale = (rand() % 5 + 18) * 0.03f;
            Vector(0.6f, 0.9f, 0.1f, o->Light);
            switch (rand() % 3)
            {
                case 0:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK1_MONO, o->Position, o->Angle, o->Light, 0, fScale);
                    break;
                case 1:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK2_MONO, o->Position, o->Angle, o->Light, 4, fScale);
                    break;
                case 2:
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK3_MONO, o->Position, o->Angle, o->Light, 0, fScale);
                    break;
            }
        }
    }
    return true;
}

// MODEL_SUMMONER_WRISTRING_EFFECT

bool Move_MODEL_SUMMONER_WRISTRING_EFFECT(OBJECT* o, int index, float Luminosity)
{
    {
        OBJECT* pObject = o->Owner;
        if (pObject == nullptr || pObject->Type < 0 || pObject->Type >= MAX_MODELS ||
            pObject->BoneTransform == nullptr || Models[pObject->Type].NumBones <= 37 || o->Type < 0 ||
            o->Type >= MAX_MODELS)
        {
            o->Live = false;
            return true;
        }
        BMD* pModel = &Models[pObject->Type];
        //pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
        vec3_t vPos, vRelative;
        Vector(0.0f, 0.0f, 0.0f, vRelative);
        pModel->TransformPosition(pObject->BoneTransform[37], vRelative, vPos, false);
        VectorScale(vPos, pModel->BodyScale, vPos);
        VectorAdd(vPos, pObject->Position, o->Position);

        if (pObject->Live)
            o->LifeTime = 100.f;  //무한

        BMD* b = &Models[o->Type];
        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity / 5.f, o->Position,
                         o->Angle);
    }
    return true;
}

// MODEL_SUMMONER_EQUIP_HEAD_SAHAMUTT

bool Move_MODEL_SUMMONER_EQUIP_HEAD_SAHAMUTT(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        OBJECT* pObject = o->Owner;
        if (pObject == nullptr)
        {
            o->Live = false;
            return true;
        }
        o->Position[0] = pObject->Position[0] + cosf(WorldTime * 0.003f + o->Skill * 0.024f) * 60.0f;
        o->Position[1] = pObject->Position[1] + sinf(WorldTime * 0.003f + o->Skill * 0.024f) * 60.0f;
        o->Position[2] = pObject->Position[2] + (sinf(WorldTime * 0.0010f + o->Skill * 0.024f) + 2.0f) * 80.0f - 60.0f;

        if (o->StartPosition[0] != o->Position[0] - pObject->Position[0])
        {
            float fAngle = CreateAngle(o->StartPosition[0], o->StartPosition[1], o->Position[0] - pObject->Position[0],
                                       o->Position[1] - pObject->Position[1]);
            o->Angle[2]  = fAngle + 0;
        }
        VectorSubtract(o->Position, pObject->Position, o->StartPosition);

        if (o->Kind == 1)
        {
            if (o->Alpha > 0.0f)
                o->Alpha -= 0.03f * FPS_ANIMATION_FACTOR;
            else
                DeleteEffect(MODEL_SUMMONER_EQUIP_HEAD_SAHAMUTT, o->Owner);
        }
        else
        {
            if ((Hero != nullptr && Hero->SafeZone) /* || Render::Effects::VisualChance(100)*/ ||
                sinf(WorldTime * 0.0004f + o->Skill * 0.024f) < 0.3f)
                o->Kind = 1;
            if (o->Alpha < 1.0f)
                o->Alpha += 0.03f * FPS_ANIMATION_FACTOR;
        }

        if (pObject->Live)
            o->LifeTime = 100.f;

        if (Render::Effects::VisualChance(1))
        {
            vec3_t vLight;
            Vector(o->Alpha * 0.3f, o->Alpha * 0.3f, o->Alpha * 0.3f, vLight);
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, o->Position, o->Angle, vLight, 1, 1, pObject);
        }
    }
    else if (o->SubType == 1)
    {
        if (Render::Effects::VisualChance(2))
        {
            OBJECT* pObject = o->Owner;
            if (pObject == nullptr || pObject->Live == false || pObject->Type < 0 || pObject->Type >= MAX_MODELS)
            {
                o->Live = false;
                return true;
            }
            BMD* pModel    = &Models[pObject->Type];
            int  iNumBones = pModel->NumBones;
            if (iNumBones <= 0)
            {
                return true;
            }
            CreateEffectFpsChecked(BITMAP_FIRE_CURSEDLICH, pObject->Position, pObject->Angle, pObject->Light, 0,
                                   pObject, -1, rand() % iNumBones);
        }
    }
    return true;
}

// MODEL_SUMMONER_EQUIP_HEAD_NEIL

bool Move_MODEL_SUMMONER_EQUIP_HEAD_NEIL(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        OBJECT* pObject = o->Owner;
        if (pObject == nullptr)
        {
            o->Live = false;
            return true;
        }
        o->Position[0] = pObject->Position[0] + cosf(WorldTime * 0.003f + o->Skill * 0.024f) * 60.0f;
        o->Position[1] = pObject->Position[1] + sinf(WorldTime * 0.003f + o->Skill * 0.024f) * 60.0f;
        o->Position[2] = pObject->Position[2] + (sinf(WorldTime * 0.0010f + o->Skill * 0.024f) + 2.0f) * 80.0f - 60.0f;

        if (o->StartPosition[0] != o->Position[0] - pObject->Position[0])
        {
            float fAngle = CreateAngle(o->StartPosition[0], o->StartPosition[1], o->Position[0] - pObject->Position[0],
                                       o->Position[1] - pObject->Position[1]);
            o->Angle[2]  = fAngle + 0;
        }
        VectorSubtract(o->Position, pObject->Position, o->StartPosition);

        if (o->Kind == 1)
        {
            if (o->Alpha > 0.0f)
                o->Alpha -= 0.03f * FPS_ANIMATION_FACTOR;
            else
                DeleteEffect(MODEL_SUMMONER_EQUIP_HEAD_NEIL, o->Owner);
        }
        else
        {
            if ((Hero != nullptr && Hero->SafeZone) /* || Render::Effects::VisualChance(100)*/ ||
                sinf(WorldTime * 0.0004f + o->Skill * 0.024f) < 0.3f)
                o->Kind = 1;
            if (o->Alpha < 1.0f)
                o->Alpha += 0.03f * FPS_ANIMATION_FACTOR;
        }

        if (pObject->Live)
            o->LifeTime = 100.f;

        vec3_t vLight;
        Vector(o->Alpha, o->Alpha, o->Alpha, vLight);
        if (Render::Effects::VisualChance(1))
        {
            CreateParticleFpsChecked(BITMAP_LIGHT + 2, o->Position, o->Angle, o->Light, 3, 0.30f, pObject);
        }

        if (Render::Effects::VisualChance(2))
        {
            CreateParticleFpsChecked(BITMAP_LIGHT + 2, o->Position, o->Angle, o->Light, 3, 0.30f, pObject);
        }
        //DeleteJoint(MODEL_SPEARSKILL, o, 15);
    }
    else if (o->SubType == 1)
    {
        OBJECT* pObject = o->Owner;
        if (pObject == nullptr || pObject->Live == false)
        {
            o->Live = false;
            return true;
        }
        vec3_t vColor;
        Vector(1.0f, 1.0f, 1.0f, vColor);
        CreateParticleFpsChecked(BITMAP_LIGHT + 2, pObject->Position, pObject->Angle, vColor, 5, 0.1f, pObject);
    }
    return true;
}

// MODEL_SUMMONER_CASTING_EFFECT1, MODEL_SUMMONER_CASTING_EFFECT11, MODEL_SUMMONER_CASTING_EFFECT111, MODEL_SUMMONER_CASTING_EFFECT2, MODEL_SUMMONER_CASTING_EFFECT22, MODEL_SUMMONER_CASTING_EFFECT222, MODEL_SUMMONER_CASTING_EFFECT4

bool Move_MODEL_SUMMONER_CASTING_EFFECT1(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->LifeTime < 20)
            o->BlendMeshLight -= 0.03f * FPS_ANIMATION_FACTOR;
        else if (o->BlendMeshLight < 0.5f)
            o->BlendMeshLight += 0.05f * FPS_ANIMATION_FACTOR;

        switch (o->Type)
        {
            case MODEL_SUMMONER_CASTING_EFFECT1:
                o->Angle[2] -= (3.0f) * FPS_ANIMATION_FACTOR;
                break;
            case MODEL_SUMMONER_CASTING_EFFECT11:
                o->Angle[2] += (3.0f) * FPS_ANIMATION_FACTOR;
                break;
            case MODEL_SUMMONER_CASTING_EFFECT111:
                o->Angle[2] -= (3.0f) * FPS_ANIMATION_FACTOR;
                break;
            case MODEL_SUMMONER_CASTING_EFFECT2:
                o->Angle[2] += (3.0f) * FPS_ANIMATION_FACTOR;
                break;
            case MODEL_SUMMONER_CASTING_EFFECT22:
                o->Angle[2] -= (3.0f) * FPS_ANIMATION_FACTOR;
                break;
            case MODEL_SUMMONER_CASTING_EFFECT222:
                o->Angle[2] += (3.0f) * FPS_ANIMATION_FACTOR;
                break;
            case MODEL_SUMMONER_CASTING_EFFECT4:
                o->Scale += (0.6f) * FPS_ANIMATION_FACTOR;
                break;
        }
    }
    return true;
}

// MODEL_SUMMONER_SUMMON_SAHAMUTT

static void React_SummonerSummonSahamuttOtherwiseCurrentActionIs0AndAlph(auto& Matrix, auto& o)
{
    SetAction(o, 1);
    if (o->AnimationFrame >= 12.0f)
    {
        o->AnimationFrame = 12.0f;
    }

    if (o->AnimationFrame >= 11.0f)
    {
        if (o->Alpha > 0)
            o->Alpha -= (0.3f) * FPS_ANIMATION_FACTOR;
        else
            o->Alpha = 0;
    }
    else if (o->AnimationFrame < 3.0f && o->Alpha < 0.7f)
    {
        o->Alpha += (0.05f) * FPS_ANIMATION_FACTOR;
    }

    if (o->AnimationFrame > 4.0f && o->AnimationFrame < 12.0f)
    {
        AngleMatrix(o->Angle, Matrix);
        vec3_t vMoveDir, Position;
        if (o->AnimationFrame < 10.0f)
        {
            Vector(0, o->Distance / -13.0f, 0, vMoveDir);
        }
        else
        {
            Vector(0, o->Distance / -45.0f, 0, vMoveDir);
        }
        VectorRotate(vMoveDir, Matrix, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    if (o->AnimationFrame <= 4.0f)
    {
        o->Angle[2] = CreateAngle2D(o->Position, o->HeadTargetAngle);
        float dx    = o->HeadTargetAngle[0] - o->Position[0];
        float dy    = o->HeadTargetAngle[1] - o->Position[1];
        o->Distance = sqrtf(dx * dx + dy * dy);
    }
}

bool Move_MODEL_SUMMONER_SUMMON_SAHAMUTT(OBJECT* o, int index, float Luminosity)
{
    float Matrix[3][4];
    {
        vec3_t vTempPosition;
        VectorCopy(o->Position, vTempPosition);

        if (o->LifeTime < 20)
        {
            SetAction(o, 0);
            o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->CurrentAction == 0 && o->Alpha < 0.3f)
        {
            o->Alpha += (0.05f) * FPS_ANIMATION_FACTOR;
            {
                o->Angle[2] = CreateAngle2D(o->Position, o->HeadTargetAngle);
                float dx    = o->HeadTargetAngle[0] - o->Position[0];
                float dy    = o->HeadTargetAngle[1] - o->Position[1];
                o->Distance = sqrtf(dx * dx + dy * dy);
            }
        }
        else
        {
            React_SummonerSummonSahamuttOtherwiseCurrentActionIs0AndAlph(Matrix, o);
        }
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);

        VectorSubtract(vTempPosition, o->Position, vTempPosition);

        if (o->AnimationFrame >= 11.0f)
        {
            CreateBomb3(o->Position, o->SubType);
            if (Render::Effects::VisualChance(2))
                PlayBuffer(SOUND_SUMMON_EXPLOSION);
        }

        BMD* pModel = &Models[o->Type];
        pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                          o->HeadAngle);
        vec3_t vPos, vRelative, vLight;
        Vector(0.0f, 0.0f, 0.0f, vRelative);
        int iPositions[] = {13, 23, 39, 49, 3, 4, 5, 61};
        for (int i = 0; i < 8; ++i)
        {
            pModel->TransformPosition(BoneTransform[iPositions[i]], vRelative, vPos, false);
            VectorAdd(vPos, vTempPosition, vPos);
            Vector(o->Alpha * 0.3f, o->Alpha * 0.3f, o->Alpha * 0.3f, vLight);
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vPos, o->Angle, vLight, 2, 5, o);
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vPos, o->Angle, vLight, 2, 4, o);
            CreateParticleFpsChecked(BITMAP_FIRE_CURSEDLICH, vPos, o->Angle, vLight, 2, 3, o);
        }
    }
    return true;
}

// MODEL_SUMMONER_SUMMON_NEIL

bool Move_MODEL_SUMMONER_SUMMON_NEIL(OBJECT* o, int index, float Luminosity)
{
    float Matrix[3][4];
    {
        if (o->LifeTime < 20)
            o->Alpha -= 0.05f * FPS_ANIMATION_FACTOR;
        else if (o->Alpha < 0.7f)
            o->Alpha += 0.04f * FPS_ANIMATION_FACTOR;

        if (o->AnimationFrame > 8 && o->Skill == 0)
        {
            o->Skill = 1;
            CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_NIFE1, o->HeadTargetAngle, o->Angle, o->Light,
                                   o->SubType);
            if (o->SubType >= 1)
                CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_NIFE2, o->HeadTargetAngle, o->Angle, o->Light,
                                       o->SubType);
            if (o->SubType >= 2)
                CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_NIFE3, o->HeadTargetAngle, o->Angle, o->Light,
                                       o->SubType);
        }
        if (o->AnimationFrame > 10 && o->Skill == 1)
        {
            o->Skill = 2;

            AngleMatrix(o->Angle, Matrix);
            vec3_t vMoveDir, vPosition;
            Vector(0, -60.0f, 0, vMoveDir);
            VectorRotate(vMoveDir, Matrix, vPosition);
            VectorAdd(o->Position, vPosition, vPosition);
            CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_GROUND1, vPosition, o->Angle, o->Light, o->SubType, o);

            CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_GROUND1, o->HeadTargetAngle, o->Angle, o->Light,
                                   o->SubType);
            if (o->SubType >= 1)
                CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_GROUND2, o->HeadTargetAngle, o->Angle, o->Light,
                                       o->SubType);
            if (o->SubType >= 2)
                CreateEffectFpsChecked(MODEL_SUMMONER_SUMMON_NEIL_GROUND3, o->HeadTargetAngle, o->Angle, o->Light,
                                       o->SubType);

            PlayBuffer(SOUND_SUMMON_REQUIEM);
        }
        // 			if (o->AnimationFrame > 11 && o->AnimationFrame < 12)
        // 				EarthQuake = (float)(-rand()%2-5)*0.1f;
    }
    return true;
}

// MODEL_SUMMONER_SUMMON_LAGUL

bool Move_MODEL_SUMMONER_SUMMON_LAGUL(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            int anEffectVolume[3] = {5, 4, 3};
            int volumeIndex       = static_cast<int>(o->PKKey);
            if (volumeIndex < 0 || volumeIndex >= 3)
            {
                volumeIndex = 0;
            }
            if (rand() % anEffectVolume[volumeIndex] == 0)
            {
                vec3_t vPos, vLight;

                VectorCopy(o->HeadTargetAngle, vPos);
                vPos[0] += (float)(rand() % 500 - 250);
                vPos[1] += (float)(rand() % 500 - 250);
                Vector(1.0f, 1.0f, 1.0f, vLight);
                CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 57, 3.5f);

                VectorCopy(o->HeadTargetAngle, vPos);
                vPos[0] += (float)(rand() % 400 - 200);
                vPos[1] += (float)(rand() % 400 - 200);
                Vector(0.6f, 0.1f, 1.f, vLight);
                CreateEffectFpsChecked(BITMAP_CLOUD, vPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 2.0f);

                Vector(0.6f, 0.1f, 1.f, vLight);
                CreateParticleFpsChecked(BITMAP_TWINTAIL_WATER, vPos, o->Angle, vLight, 1);
            }
        }
        else if (o->SubType == 1)
        {
            SetAction(o, 0);

            if (o->LifeTime < 30)
                o->Alpha = o->LifeTime / 40.f;
            else if (o->LifeTime > 144)
                o->Alpha = (160 - o->LifeTime) / 20.f;
        }
    }
    return true;
}

// BITMAP_MAGIC

static void React_AliceDrainLifeEachIBeforeICnt(auto& pSourceObj, auto& vLight, auto& vSourcePos)
{
    VectorCopy(pSourceObj->Position, vSourcePos);
    vSourcePos[0] += ((float)((rand() % 80 - 40)));
    vSourcePos[1] += ((float)((rand() % 60 - 30)));
    vSourcePos[2] += (80.0f + ((float)((rand() % 180 - 100))));
    Vector(1.0f, 0.2f, 0.2f, vLight);
    CreateParticleFpsChecked(BITMAP_LIGHT + 2, vSourcePos, pSourceObj->Angle, vLight, 7, 1.8f);
}

static void React_AliceDrainLifeWhenRenderEffectsVisualChance2(auto& pSourceObj, auto& pTargetObj, auto& vLight,
                                                               auto& vSourcePos, auto& vTargetPos)
{
    VectorCopy(pSourceObj->Position, vSourcePos);
    vSourcePos[2] += 80.0f;
    Vector(1.0f, 0.0f, 0.1f, vLight);
    CreateJointFpsChecked(BITMAP_JOINT_ENERGY, vTargetPos, vSourcePos, pTargetObj->Angle, 45, pSourceObj, 10.0f, -1, 0,
                          0, -1, vLight);
}

static void React_AliceDrainLifeWhenLifeTimeAtMost60(auto& iCnt, auto& pTargetObj, auto& vLight, auto& vTargetPos)
{
    for (int i = 0; i < iCnt; i++)
    {
        VectorCopy(pTargetObj->Position, vTargetPos);
        vTargetPos[0] += ((float)((rand() % 80 - 40)));
        vTargetPos[1] += ((float)((rand() % 60 - 30)));
        vTargetPos[2] += (80.0f + ((float)((rand() % 180 - 100))));
        Vector(1.0f, 0.2f, 0.2f, vLight);
        CreateParticleFpsChecked(BITMAP_LIGHT + 2, vTargetPos, pTargetObj->Angle, vLight, 7, 1.8f);
    }
}

static void SpawnSiphonGhosts(OBJECT* o, OBJECT* pSourceObj, BMD* pSourceModel, OBJECT* pTargetObj, vec3_t vLight,
                              vec3_t vRelativePos, vec3_t vSourcePos, vec3_t vTargetPos)
{
    if (!pSourceObj->BoneTransform || pSourceModel->NumBones <= 18)
        return;
    constexpr int ghostCounts[] = {0, 1, 1, 1, 3, 3, 3, 3, 3, 4};
    const int     iCnt2         = ghostCounts[rand() % 10];

    float  fMatrix[3][4];
    vec3_t vDir;
    for (int i = 0; i < iCnt2; i++)
    {
        VectorCopy(pSourceObj->Position, pSourceModel->BodyOrigin);
        pSourceModel->TransformPosition(pSourceObj->BoneTransform[18], vRelativePos, vSourcePos, true);

        AngleMatrix(pSourceObj->Angle, fMatrix);
        vDir[0] = fMatrix[0][1];
        vDir[1] = fMatrix[1][1];
        vDir[2] = fMatrix[2][1];

        VectorNormalize(vDir);

        vSourcePos[0] = vSourcePos[0] + ((vDir[0]) * 100.0f) + (float)((rand() % 10) * 5);
        vSourcePos[1] = vSourcePos[1] + ((vDir[1]) * 100.0f) + (float)((rand() % 10) * 5);
        vSourcePos[2] += (float)((rand() % 10) * 5);

        VectorCopy(pTargetObj->Position, vTargetPos);
        vTargetPos[2] += 100.f + (float)(((rand() % 10 - 5)) * 4);  // 80~120

        Vector(0.8f, 0.1f, 0.2f, vLight);
        CreateJointFpsChecked(BITMAP_DRAIN_LIFE_GHOST, vSourcePos, vTargetPos, o->Angle, 0, pSourceObj, 40.f, 0, 0, 0,
                              -1, vLight);
    }
}

bool Move_MODEL_ALICE_DRAIN_LIFE(OBJECT* o, int index, float Luminosity)
{
    {
        int iNumBones = 0;

        vec3_t vSourcePos, vTargetPos, vLight, vRelativePos;
        Vector(0.0f, 0.0f, 0.0f, vRelativePos);

        OBJECT* pSourceObj = o->Owner;
        OBJECT* pTargetObj = Render::Effects::LinkedEffectOwner(o);
        if (!pTargetObj)
            return true;
        if (pSourceObj->Type < 0 || pSourceObj->Type >= MAX_MODELS || pTargetObj->Type < 0 ||
            pTargetObj->Type >= MAX_MODELS)
        {
            return true;
        }
        BMD* pSourceModel = &Models[pSourceObj->Type];
        BMD* pTargetModel = &Models[pTargetObj->Type];

        constexpr int counts[] = {0, 1, 1, 1, 1, 1, 1, 1, 2, 2};
        int           iCnt     = counts[rand() % 10];
        for (int n = 0; n < iCnt; ++n)
            React_AliceDrainLifeEachIBeforeICnt(pSourceObj, vLight, vSourcePos);
        if (o->LifeTime <= 60)
        {
            React_AliceDrainLifeWhenLifeTimeAtMost60(iCnt, pTargetObj, vLight, vTargetPos);
        }

        if (o->LifeTime <= 70 && o->LifeTime >= 66)
        {
            SpawnSiphonGhosts(o, pSourceObj, pSourceModel, pTargetObj, vLight, vRelativePos, vSourcePos, vTargetPos);
        }

        if ((int)o->LifeTime == 64)
        {
            VectorCopy(pSourceObj->Position, pSourceModel->BodyOrigin);
            pSourceModel->TransformPosition(pSourceObj->BoneTransform[18], vRelativePos, vSourcePos, true);

            iNumBones = pTargetModel->NumBones;

            for (int i = 0; i < iNumBones; i++)
            {
                VectorCopy(pTargetObj->Position, pTargetModel->BodyOrigin);
                pTargetModel->TransformPosition(pTargetObj->BoneTransform[i], vRelativePos, vTargetPos, true);

                Vector(0.4f, 0.4f, 0.8f, vLight);
                //CreateParticle( BITMAP_LIGHT, vTargetPos, pTargetObj->Angle, vLight, 14, 3.5f);

                if (Render::Effects::VisualChance(2))
                {
                    React_AliceDrainLifeWhenRenderEffectsVisualChance2(pSourceObj, pTargetObj, vLight, vSourcePos,
                                                                       vTargetPos);
                }
            }
        }
    }
    return true;
}

// MODEL_ALICE_BUFFSKILL_EFFECT, MODEL_ALICE_BUFFSKILL_EFFECT2

static void React_AlicebuffskilleffectwhensubtypeiEachIBefore3(auto& Matrix, auto& o, auto& vAngle, auto& vLight,
                                                               auto& vPos, auto& vWorldPos)
{
    Vector((float)(rand() % 90), 0.f, (float)(rand() % 360), vAngle);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(vPos, Matrix, vWorldPos);
    VectorSubtract(o->Position, vWorldPos, vWorldPos);

    if (o->SubType == 0)
    {
        Vector(0.7f, 0.5f, 0.7f, vLight);
    }
    else if (o->SubType == 1)
    {
        Vector(1.0f, 1.0f, 1.0f, vLight);
    }
    else if (o->SubType == 2)
    {
        Vector(0.8f, 0.5f, 0.2f, vLight);
    }

    if (o->SubType == 0 || o->SubType == 2)
    {
        CreateJointFpsChecked(BITMAP_JOINT_HEALING, vWorldPos, o->Position, vAngle, 15, o, 5.f, 0, 0, 0, 0, vLight);
    }
    else if (o->SubType == 1)
    {
        CreateJointFpsChecked(BITMAP_JOINT_HEALING, vWorldPos, o->Position, vAngle, 16, o, 5.f, 0, 0, 0, 0, vLight);
    }
}

static void React_AlicebuffskilleffectwhensubtypeiOtherwiseLifeTimeAfter20(auto& o)
{
    o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight -= (0.05f) * FPS_ANIMATION_FACTOR;
    if (o->Alpha < 0.f)
    {
        o->Live = false;
    }
}

static std::optional<bool> React_AlicebuffskilleffectwhensubtypeiWhenOwnerIsNULLOrOwnerAfterLiveI(auto& o)
{
    o->Live = false;
    return true;

    return {};
}

static void React_AlicebuffskilleffectwhensubtypeiWhenLifeTimeAfter20(auto& o)
{
    o->Alpha += (0.05f) * FPS_ANIMATION_FACTOR;
    o->BlendMeshLight += (0.05f) * FPS_ANIMATION_FACTOR;
}

static void React_AlicebuffskilleffectwhensubtypeiWhenSubTypeIs0OrSubTypeIs2(auto& o, auto& vLight)
{
    CreateSprite(BITMAP_LIGHT, o->Position, 5.f, vLight, o, 0.f, 0);
    CreateSprite(BITMAP_LIGHT, o->Position, 5.f, vLight, o, 0.f, 0);
}

static void React_AlicebuffskilleffectwhensubtypeiWhenSubTypeIs1(auto& o, auto& vLight)
{
    CreateSprite(BITMAP_LIGHT, o->Position, 5.f, vLight, o, 0.f, 1);
    CreateSprite(BITMAP_LIGHT, o->Position, 5.f, vLight, o, 0.f, 1);
}

static void EmitOrbitingBuffGlints(auto& o, auto& vLight, auto& fRot)
{
    if (o->SubType == 0)
    {
        Vector(0.7f * o->Alpha, 0.6f * o->Alpha, 0.9f * o->Alpha, vLight);
    }
    else if (o->SubType == 1)
    {
        Vector(1.0f * o->Alpha, 1.0f * o->Alpha, 1.0f * o->Alpha, vLight);
    }
    else if (o->SubType == 2)
    {
        Vector(0.8f * o->Alpha, 0.5f * o->Alpha, 0.2f * o->Alpha, vLight);
    }

    if (o->SubType == 0 || o->SubType == 2)
    {
        CreateSprite(BITMAP_SHINY + 5, o->Position, 2.0f, vLight, o, fRot);
        CreateSprite(BITMAP_SHINY + 5, o->Position, 1.0f, vLight, o, -fRot);
    }
    else if (o->SubType == 1)
    {
        CreateSprite(BITMAP_SHINY + 5, o->Position, 2.0f, vLight, o, fRot, 1);
        CreateSprite(BITMAP_SHINY + 5, o->Position, 1.0f, vLight, o, -fRot, 1);
    }
}

static std::optional<bool> React_AliceBuffskillEffectWhenSubTypeIs0OrSubTypeIs1OrSubT(auto& o)
{
    if (o->Owner == NULL || o->Owner->Live == false)
    {
        if (const auto result = React_AlicebuffskilleffectwhensubtypeiWhenOwnerIsNULLOrOwnerAfterLiveI(o))
            return result;
    }

    VectorCopy(o->Owner->Position, o->Position);
    o->Position[2] += (100) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime > 20)
    {
        React_AlicebuffskilleffectwhensubtypeiWhenLifeTimeAfter20(o);
    }
    else
    {
        React_AlicebuffskilleffectwhensubtypeiOtherwiseLifeTimeAfter20(o);
    }

    if (o->Type == MODEL_ALICE_BUFFSKILL_EFFECT)
    {
        o->Angle[2] += (8.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->Type == MODEL_ALICE_BUFFSKILL_EFFECT2)
    {
        o->Angle[2] -= (8.f) * FPS_ANIMATION_FACTOR;
    }

    o->Scale += (0.035f) * FPS_ANIMATION_FACTOR;

    float  fRot = (WorldTime * 0.0006f) * 360.0f;
    vec3_t vLight;

    // flare01
    if (o->SubType == 0)
    {
        Vector(0.8f * o->Alpha, 0.1f * o->Alpha, 0.9f * o->Alpha, vLight);
    }
    else if (o->SubType == 1)
    {
        Vector(1.0f * o->Alpha, 1.0f * o->Alpha, 1.0f * o->Alpha, vLight);
    }
    else if (o->SubType == 2)
    {
        Vector(0.8f * o->Alpha, 0.5f * o->Alpha, 0.2f * o->Alpha, vLight);
    }

    if (o->SubType == 0 || o->SubType == 2)
    {
        React_AlicebuffskilleffectwhensubtypeiWhenSubTypeIs0OrSubTypeIs2(o, vLight);
    }
    else if (o->SubType == 1)
    {
        React_AlicebuffskilleffectwhensubtypeiWhenSubTypeIs1(o, vLight);
    }

    // shiny04
    EmitOrbitingBuffGlints(o, vLight, fRot);

    vec3_t vAngle, vPos, vWorldPos;
    float  Matrix[3][4];
    Vector(0.f, -200.f, 0.f, vPos);
    for (int i = 0; i < 3; ++i)
    {
        React_AlicebuffskilleffectwhensubtypeiEachIBefore3(Matrix, o, vAngle, vLight, vPos, vWorldPos);
    }

    return {};
}

static void React_AliceBuffskillEffectOtherwiseOwnerIsNULLOrOwnerAfter(auto& o)
{
    o->LifeTime = 100;

    BMD* pModel = &Models[o->Owner->Type];
    int  iBone  = rand() % pModel->NumBones;

    vec3_t vRelativePos, vWorldPos;
    Vector(0.f, 0.f, 0.f, vRelativePos);

    if (!pModel->Bones[iBone].Dummy)
    {
        pModel->TransformPosition(o->Owner->BoneTransform[iBone], vRelativePos, vWorldPos, false);
        VectorScale(vWorldPos, pModel->BodyScale, vWorldPos);
        VectorAdd(vWorldPos, o->Owner->Position, vWorldPos);

        if (o->SubType == 3)
        {
            CreateParticleFpsChecked(BITMAP_LIGHT + 2, vWorldPos, o->Angle, o->Light, 6, o->Scale);
            iBone = rand() % pModel->NumBones;
            pModel->TransformPosition(o->Owner->BoneTransform[iBone], vRelativePos, vWorldPos, false);
            VectorScale(vWorldPos, pModel->BodyScale, vWorldPos);
            VectorAdd(vWorldPos, o->Owner->Position, vWorldPos);
            CreateParticleFpsChecked(BITMAP_LIGHT + 2, vWorldPos, o->Angle, o->Light, 6, o->Scale);
        }
        else if (o->SubType == 4)
        {
            if (Render::Effects::VisualChance(2))
            {
                vWorldPos[2] -= 20.f;
                CreateParticleFpsChecked(BITMAP_TWINTAIL_WATER, vWorldPos, o->Angle, o->Light, 2);
            }
        }
    }
}

bool Move_MODEL_ALICE_BUFFSKILL_EFFECT(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0 || o->SubType == 1 || o->SubType == 2)
        {
            if (const auto result = React_AliceBuffskillEffectWhenSubTypeIs0OrSubTypeIs1OrSubT(o))
                return *result;
        }
        else if (o->SubType == 3 || o->SubType == 4)
        {
            if (o->Owner == NULL || o->Owner->Live == false)
            {
                o->Live = false;
            }
            else
            {
                React_AliceBuffskillEffectOtherwiseOwnerIsNULLOrOwnerAfter(o);
            }
        }
    }
    return true;
}

// MODEL_LIGHTNING_SHOCK

bool Move_MODEL_SUMMON(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->LifeTime >= 30)
        {
            o->Light[0] *= pow(1.03f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.03f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.03f, FPS_ANIMATION_FACTOR);
        }
        else
        {
            o->Light[0] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
        }
        o->Angle[2] += (1.0f) * FPS_ANIMATION_FACTOR;
    }
    return true;
}

// MODEL_STORM2
}

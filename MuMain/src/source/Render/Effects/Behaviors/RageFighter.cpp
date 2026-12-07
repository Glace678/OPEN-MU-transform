// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include <optional>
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
bool Move_MODEL_DARKLORD_SKILL(OBJECT* o, int index, float Luminosity)
{
    return true;
}

// MODEL_GROUND_STONE, MODEL_GROUND_STONE2

bool Move_BITMAP_DAMAGE_01_MONO(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Scale += (5.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->Scale += (0.5f) * FPS_ANIMATION_FACTOR;
        if (o->Scale > 3.5f)
        {
            //o->Scale = 6.0f;

            o->Light[0] *= pow(0.5f, FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(0.5f, FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(0.5f, FPS_ANIMATION_FACTOR);
        }
    }
    return true;
}

// BITMAP_FLARE

bool Move_MODEL_WOLF_HEAD_EFFECT(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    vec3_t p;
    {
        if (o->SubType == 0)
        {
            o->BlendMeshLight = (float)o->LifeTime / 20.0f;
            o->Alpha          = o->BlendMeshLight;
            vec3_t Angle;
            if (o->LifeTime >= 3)
            {
                VectorCopy(o->Owner->Angle, Angle);
                int   nRandom = rand() % 6;
                float _Value  = 7.0f + rand() % 3;
                if (nRandom / 3)
                    o->Owner->Angle[2] = Angle[2] + (_Value * (nRandom % 3 * 2 + 1));
                else
                    o->Owner->Angle[2] = Angle[2] - (_Value * (nRandom % 3 * 2 + 1));

                int _Temp = rand() % 3;
                if (_Temp == 1)
                    o->Owner->Angle[0] = Angle[0] + (_Value * (nRandom % 3 * 2 + 1));
                else if (_Temp == 2)
                    o->Owner->Angle[0] = Angle[0] - (_Value * (nRandom % 3 * 2 + 1));

                for (int i = 0; i < 3; i++)
                {
                    BMD* b = &Models[o->Owner->Type];
                    b->TransformByObjectBone(p, o->Owner, 27);
                    VectorCopy(p, o->Position);
                    o->Scale = 1.5f;
                    Vector(0.2f, 0.3f, 1.0f, Light);
                    p[1] += rand() % 20 - 10;
                    p[2] += rand() % 28 + 6;
                    CreateJointFpsChecked(BITMAP_PIN_LIGHT, p, p, o->Owner->Angle, 0, o->Owner, 5.0f);
                }
                CreateEffectFpsChecked(MODEL_WOLF_HEAD_EFFECT, o->Owner->Position, o->Owner->Angle, o->Owner->Light, 1,
                                       o->Owner);
                CreateEffectFpsChecked(MODEL_WOLF_HEAD_EFFECT, o->Owner->Position, o->Owner->Angle, o->Owner->Light, 2,
                                       o->Owner);
                o->Owner->Angle[2] = Angle[2];
                o->Owner->Angle[0] = Angle[0];
            }
        }
        else if (o->SubType == 1)
        {
            o->Owner->Velocity += (2.5f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 2)
        {
            o->Owner->Velocity += (5.5f) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// BITMAP_SBUMB

bool Move_BITMAP_SBUMB(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->LifeTime < 17)
        {
            vec3_t vLight, vPosition;
            Vector(1.0f, 1.0f, 1.0f, vLight);
            if (o->Owner->m_sTargetIndex < 0)
                return true;

            VectorCopy(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, vPosition);
            Vector(vPosition[0] + rand() % 80 - 40, vPosition[1] + rand() % 80 - 40, vPosition[2] + rand() % 120 + 30,
                   vPosition);
            float Scale = 1.5f + (rand() % 10 * 0.02f);
            CreateParticleFpsChecked(BITMAP_SBUMB, vPosition, o->Angle, vLight, 0, Scale * o->Scale, o->Owner);
        }
        if ((int)o->LifeTime == 15 || (int)o->LifeTime == 9 || (int)o->LifeTime == 6)
        {
            StopBuffer(SOUND_RAGESKILL_THRUST_ATTACK, true);
            PlayBuffer(SOUND_RAGESKILL_THRUST_ATTACK);
        }
    }
    return true;
}

// MODEL_DOWN_ATTACK_DUMMY_L

bool Move_MODEL_DOWN_ATTACK_DUMMY_L(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->Owner->Live)
        {
            BMD* pModel = &Models[o->Type];
            pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                              o->HeadAngle, false, false);

            if (o->AnimationFrame >= 8.0f || !o->Owner->Live)
                o->Live = false;

            if (o->AnimationFrame >= 5.0f && o->LifeTime > 50)
            {
                if (o->Owner->m_sTargetIndex < 0)
                    return true;
                CreateBomb3(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, 3, 0.9f);
                StopBuffer(SOUND_RAGESKILL_STAMP_ATTACK, true);
                PlayBuffer(SOUND_RAGESKILL_STAMP_ATTACK);
                o->LifeTime = 40;
            }

            vec3_t _StartPos, _EndPos;
            pModel->TransformByObjectBone(_StartPos, o, 0);
            CreateJointFpsChecked(BITMAP_FORCEPILLAR, _StartPos, _StartPos, o->Angle, 0, o, 50.0f);

            VectorCopy(o->Owner->Angle, o->Angle);
            VectorCopy(o->Owner->Position, o->Position);

            vec3_t Light;
            Vector(0.47f, 0.36f, 0.24f, Light);
            pModel->TransformByObjectBone(_EndPos, o, 0);
            CreateSprite(BITMAP_FLARE, _EndPos, 5.0f, Light, o);
        }
        else
        {
            o->Live = false;
        }
    }
    return true;
}

// MODEL_DOWN_ATTACK_DUMMY_R

bool Move_MODEL_DOWN_ATTACK_DUMMY_R(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->Owner->Live)
        {
            BMD* pModel = &Models[o->Type];
            pModel->Animation(BoneTransform, o->AnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                              o->HeadAngle, false, false);

            if (o->AnimationFrame >= 6.0f || !o->Owner->Live)
            {
                o->Live = false;
                CreateEffectFpsChecked(MODEL_DOWN_ATTACK_DUMMY_L, o->Owner->Position, o->Owner->Angle, o->Owner->Light,
                                       0, o->Owner);
            }

            if (o->AnimationFrame >= 3.0f && o->LifeTime > 50)
            {
                if (o->Owner->m_sTargetIndex < 0)
                    return true;
                CreateBomb3(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, 3, 0.9f);
                StopBuffer(SOUND_RAGESKILL_STAMP_ATTACK, true);
                PlayBuffer(SOUND_RAGESKILL_STAMP_ATTACK);
                o->LifeTime = 40;
            }

            vec3_t _StartPos, _EndPos;
            pModel->TransformByObjectBone(_StartPos, o, 0);
            CreateJointFpsChecked(BITMAP_FORCEPILLAR, _StartPos, _StartPos, o->Angle, 1, o, 50.0f);

            VectorCopy(o->Owner->Angle, o->Angle);
            VectorCopy(o->Owner->Position, o->Position);

            vec3_t Light;
            Vector(0.47f, 0.36f, 0.24f, Light);
            pModel->TransformByObjectBone(_EndPos, o, 0);
            CreateSprite(BITMAP_FLARE, _EndPos, 5.0f, Light, o);
        }
        else
        {
            o->Live = false;
        }
    }
    return true;
}

// BITMAP_SWORDEFF

bool Move_BITMAP_SWORDEFF(OBJECT* o, int index, float Luminosity)
{
    vec3_t Light;
    Vector(1.f, 1.f, 1.f, Light);
    {
        if (o->Owner->AnimationFrame > Models[o->Owner->Type].Actions[PLAYER_SKILL_GIANTSWING].NumAnimationKeys)
            o->Live = false;

        BMD*   b = &Models[o->Owner->Type];
        vec3_t _StartPos, _EndPos;
        b->TransformByObjectBone(_StartPos, o->Owner, 5);
        b->TransformByObjectBone(_EndPos, o->Owner, 4);
        CreateJointFpsChecked(BITMAP_SWORDEFF, _StartPos, _EndPos, o->Owner->Angle, 0, o->Owner, 100.0f);

        if (o->Owner->AnimationFrame > 6 && o->LifeTime > 50)
        {
            vec3_t Light, Angle;
            Vector(0.4f, 0.5f, 1.0f, Light);
            VectorCopy(o->Owner->Angle, Angle);

            vec3_t position, Relative;
            Vector(-180.0f, 100.0f, 0.0f, Relative);
            b->TransformByObjectBone(position, o->Owner, 0, Relative);

            Vector(60.0f, 0.0f, Angle[2] - 180, Angle);
            CreateEffectFpsChecked(MODEL_SHOCKWAVE01, position, Angle, Light, 0, o->Owner, -1, 0, 0, 0, 1.0f);
            CreateEffectFpsChecked(MODEL_WOLF_HEAD_EFFECT2, o->Position, o->Angle, o->Light, 3, o->Owner);

            if (o->Owner->m_sTargetIndex < 0)
                return true;

            CreateEffectFpsChecked(BITMAP_DAMAGE1, CharactersClient[o->Owner->m_sTargetIndex].Object.Position, Angle,
                                   Light, 0, o->Owner, -1, 0, 0, 0, 1.4f);
            StopBuffer(SOUND_RAGESKILL_GIANTSWING_ATTACK, true);
            PlayBuffer(SOUND_RAGESKILL_GIANTSWING_ATTACK);
            o->LifeTime = 45;
        }

        if (o->Owner->AnimationFrame > 11 && o->LifeTime > 20)
        {
            vec3_t Light, Angle, vPosition;
            Vector(0.5f, 0.5f, 1.0f, Light);
            VectorCopy(o->Owner->Angle, Angle);
            vec3_t position, Relative;
            Vector(-80.0f, 120.0f, 0.0f, Relative);
            b->TransformByObjectBone(position, o->Owner, 4, Relative);
            Vector(90.f, 0.0f, Angle[2] - 180, Angle);
            CreateEffectFpsChecked(MODEL_SHOCKWAVE02, position, Angle, Light, 0, o->Owner, -1, 0, 0, 0, 0.5f);
            CreateEffectFpsChecked(MODEL_WOLF_HEAD_EFFECT2, o->Position, o->Angle, o->Light, 5, o->Owner);

            Vector(1.0f, 1.0f, 1.0f, Light);
            Vector(-80.0f, 20.0f, 0.0f, vPosition);
            b->TransformByObjectBone(vPosition, o->Owner, 4, vPosition);
            Vector(90.0f, Angle[1], Angle[2], Angle);
            CreateEffectFpsChecked(MODEL_SHOCKWAVE_SPIN01, vPosition, Angle, Light, 0, o->Owner, -1, 0, 0, 0, 0.5f);
            CreateEffectFpsChecked(MODEL_SHOCKWAVE_SPIN01, vPosition, Angle, Light, 1, o->Owner, -1, 0, 0, 0, 0.9f);

            if (o->Owner->m_sTargetIndex < 0)
                return true;

            VectorCopy(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, vPosition);
            CreateEffectFpsChecked(BITMAP_SHINY + 4, vPosition, o->Angle, Light, 0, o->Owner, -1, 0, 0, 0, 1.9f);
            StopBuffer(SOUND_RAGESKILL_GIANTSWING_ATTACK, true);
            PlayBuffer(SOUND_RAGESKILL_GIANTSWING_ATTACK);
            o->LifeTime = 20;
        }
    }
    return true;
}

// MODEL_SHOCKWAVE01

bool Move_BITMAP_DAMAGE1(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->LifeTime < 17)
        {
            if ((int)o->LifeTime % 4 != 0)
                return true;

            vec3_t vLight, vPosition;
            Vector(0.6f, 0.94f, 1.0f, vLight);

            if (o->Owner->m_sTargetIndex < 0)
                return true;

            VectorCopy(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, vPosition);
            Vector(vPosition[0] + rand() % 90 - 40, vPosition[1] + rand() % 90 - 40, vPosition[2] + rand() % 100 + 50,
                   vPosition);
            float Scale = 1.5f + (rand() % 5 * 0.01f);
            CreateParticleFpsChecked(BITMAP_DAMAGE1, vPosition, o->Angle, vLight, 0, Scale * o->Scale, o->Owner);
        }
    }
    return true;
}

// MODEL_SHOCKWAVE_SPIN01

static void React_WindfoceWhenSubTypeIs0OrSubTypeIs4OrSubT(auto& o)
{
    o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
    if (o->Scale > 3)
    {
        o->Scale = 3;
    }
    o->Alpha *= pow(0.92f, FPS_ANIMATION_FACTOR);
    VectorScale(o->Light, 0.9f, o->Light);
    if ((int)o->LifeTime == 40 || (int)o->LifeTime == 30)
    {
        vec3_t vLight;
        if (o->SubType == 0)
        {
            Vector(0.5f, 0.55f, 1.0f, vLight);
        }
        else if (o->SubType == 4)
        {
            Vector(0.85f, 0.2f, 1.0f, vLight);
        }
        else if (o->SubType == 5)
        {
            Vector(1.0f, 0.2f, 0.0f, vLight);
        }
        CreateEffectFpsChecked(MODEL_WINDFOCE, o->Position, o->Angle, vLight, 3, o, -1, 0, 0, 0, 1.0f);
    }
}

bool Move_MODEL_WINDFOCE(OBJECT* o, int index, float Luminosity)
{
    {
        o->Angle[2] = -(int)WorldTime * 0.3f;

        if (o->SubType == 0 || o->SubType == 4 || o->SubType == 5)
        {
            React_WindfoceWhenSubTypeIs0OrSubTypeIs4OrSubT(o);
        }
        else if (o->SubType == 1)  //지속적인거
        {
            if (o->Owner != NULL && o->Owner->Live == true &&
                (g_isCharacterBuff(o->Owner, eBuff_Att_up_Ourforces) ||
                 g_isCharacterBuff(o->Owner, eBuff_Hp_up_Ourforces) ||
                 g_isCharacterBuff(o->Owner, eBuff_Def_up_Ourforces)))
            {
                o->LifeTime = 10;
            }
            else
            {
                o->LifeTime = 0;
                return true;
            }

            if (g_isCharacterBuff(o->Owner, eBuff_Cloaking))
                return true;

            Vector(0.6f, 0.6f, 1.0f, o->Light);
            auto fFadeInOut = (float)(sinf(WorldTime * 0.001f) + 1.0f);
            VectorScale(o->Light, fFadeInOut * 0.25f + 0.2f, o->Light);
            o->Scale = 1.0f;
            VectorCopy(o->Owner->Position, o->Position);
        }
        else if (o->SubType == 2)
        {
            o->Angle[2] = -(int)WorldTime * 0.9f;
            o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
            if (o->Scale > 3)
            {
                o->Scale = 3;
            }
            o->Alpha *= pow(0.92f, FPS_ANIMATION_FACTOR);
            VectorScale(o->Light, 0.85f, o->Light);

            if ((int)o->LifeTime == 60 || (int)o->LifeTime == 50)
            {
                vec3_t vLight;
                Vector(1.0f, 0.5f, 0.0f, vLight);
                CreateEffectFpsChecked(MODEL_WINDFOCE, o->Position, o->Angle, vLight, 3, o, -1, 0, 0, 0, 1.0f);
            }
        }
        else if (o->SubType == 3)
        {
            o->Angle[2] = -(int)WorldTime * 0.9f;
            o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
            if (o->Scale > 3)
            {
                o->Scale = 3;
            }
            o->Alpha *= pow(0.92f, FPS_ANIMATION_FACTOR);
            VectorScale(o->Light, 0.85f, o->Light);
        }
    }
    return true;
}

// BITMAP_LIGHT_RED

bool Move_MODEL_WINDFOCE_MIRROR(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->Owner == NULL || o->Owner->Live == false || !g_isCharacterBuff(o->Owner, eBuff_Def_up_Ourforces))
        {
            o->Live = false;
            return true;
        }
        o->Angle[2] = (int)WorldTime * 0.4f;
        o->Scale *= pow(1.015f, FPS_ANIMATION_FACTOR);

        if (o->Scale > 1.5f)
        {
            o->Scale = 1.5f;
        }
        VectorScale(o->Light, 0.9f, o->Light);
        VectorCopy(o->Owner->Position, o->Position);
    }
    return true;
}

// BITMAP_SWORD_EFFECT_MONO

bool Move_MODEL_WOLF_HEAD_EFFECT2(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 4 || o->SubType == 6)
        {
            o->Owner->Velocity += (2.5f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 3)
        {
            o->BlendMeshLight = (float)o->LifeTime / 20.0f;
            o->Alpha          = o->BlendMeshLight;

            VectorCopy(o->Owner->Angle, o->Angle);

            vec3_t Angle;
            if (o->LifeTime >= 3)
            {
                VectorCopy(o->Owner->Angle, Angle);
                int   nRandom = rand() % 6;
                float _Value  = 2.0f + rand() % 3;
                if (nRandom / 3)
                    o->Owner->Angle[2] = Angle[2] + (_Value * (nRandom % 3 * 2 + 1));
                else
                    o->Owner->Angle[2] = Angle[2] - (_Value * (nRandom % 3 * 2 + 1));

                int _Temp = rand() % 3;
                if (_Temp == 1)
                    o->Owner->Angle[0] = Angle[0] + (_Value * (nRandom % 3 * 2 + 1));
                else if (_Temp == 2)
                    o->Owner->Angle[0] = Angle[0] - (_Value * (nRandom % 3 * 2 + 1));

                vec3_t pos;
                BMD*   b = &Models[o->Owner->Type];
                Vector(0.0f, 0.0f, 0.0f, pos);
                if (o->SubType == 5)
                    b->TransformByObjectBone(pos, o->Owner, 27, pos);
                else
                    b->TransformByObjectBone(pos, o->Owner, 4, pos);

                VectorCopy(pos, o->Position);

                CreateEffectFpsChecked(MODEL_WOLF_HEAD_EFFECT2, o->Owner->Position, o->Owner->Angle, o->Owner->Light, 4,
                                       o->Owner);
                CreateEffectFpsChecked(MODEL_WOLF_HEAD_EFFECT2, o->Owner->Position, o->Owner->Angle, o->Owner->Light, 6,
                                       o->Owner);
                o->Owner->Angle[2] = Angle[2];
                o->Owner->Angle[0] = Angle[0];
            }
        }
        else if (o->SubType == 4)
        {
            VectorCopy(o->Owner->Angle, o->Angle);
        }
        else if (o->SubType == 5)
        {
            vec3_t pos;
            BMD*   b = &Models[o->Owner->Type];
            Vector(0.0f, 0.0f, 0.0f, pos);
            b->TransformByObjectBone(pos, o->Owner, 27, pos);
            VectorCopy(pos, o->Position);
            VectorCopy(o->Owner->Angle, o->Angle);
        }
    }
    return true;
}

// MODEL_SHOCKWAVE_GROUND01

static void React_DragonkickdummywhenownerafterlivEachJBefore2(auto& o, auto& vPosition)
{
    vec3_t vPos;
    float  fLuminosity = (float)sinf((WorldTime) * 0.002f) * 0.2f;
    VectorCopy(vPosition, vPos);
    vPos[2] += 30.0f;
    float fScale = ((float)(rand() % 40 + 50) * 0.01f * 1.5f) * o->Scale * 1.8f;
    for (int i = 0; i < 4; ++i)
    {
        CreateParticleFpsChecked(BITMAP_ENERGY, vPos, o->Angle, o->Light, 7, fScale);
        CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1, vPos, o->Angle, o->Light, 0, fScale * 0.9f);

        CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, o->Light, 3, 1.0f + (fLuminosity * 0.05f));
        CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, o->Light, 8, 1.0f + (fLuminosity * 0.05f));

        if (i % 2)
        {
            CreateParticleFpsChecked(BITMAP_SPARK, vPos, o->Angle, o->Light, 13);
        }

        if (i % 2)
        {
            Vector(vPos[0] + rand() % 40 + 20.0f, vPos[1] + rand() % 30 + 10.0f, vPos[2] + rand() % 30 + 25.0f, vPos);
        }
        else
        {
            Vector(vPos[0] - rand() % 20 - 10.0f, vPos[1] + rand() % 30 - 10.0f, vPos[2] + rand() % 30 + 30.0f, vPos);
        }
    }
}

static std::optional<bool> React_DragonKickDummyWhenOwnerAfterLive(auto& o)
{
    vec3_t _StartPos, _EndPos;
    BMD*   pModel = &Models[o->Type];

    if (o->Owner->AnimationFrame > 4 && o->Owner->AnimationFrame < 5)
    {
        float fDelay          = o->Velocity * 10.0f;
        float fActionSpeed    = pModel->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
        float fSpeedPerFrame  = fActionSpeed / fDelay;
        float fAnimationFrame = o->Owner->AnimationFrame - fActionSpeed;
        o->AlphaTarget        = fSpeedPerFrame * (o->Velocity / pModel->Actions[o->CurrentAction].PlaySpeed);

        pModel = &Models[o->Owner->Type];
        for (int i = 0; i < fDelay; i++)
        {
            pModel->Animation(BoneTransform, fAnimationFrame, o->Owner->PriorAnimationFrame, o->Owner->PriorAction,
                              o->Owner->Angle, o->Owner->HeadAngle, false, false);

            pModel->TransformByObjectBone(_StartPos, o, 1);
            pModel->TransformByObjectBone(_EndPos, o, 2);

            CreateJointFpsChecked(BITMAP_GROUND_WIND, _StartPos, _EndPos, o->Angle, i, o, 150.0f);
            fAnimationFrame += fSpeedPerFrame;
        }
    }

    vec3_t vPosition;
    if (o->Owner->m_sTargetIndex < 0)
        return true;
    VectorCopy(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, vPosition);
    if (o->Owner->AnimationFrame > 5)
    {
        for (int j = 0; j < 2; ++j)
        {
            React_DragonkickdummywhenownerafterlivEachJBefore2(o, vPosition);
        }
    }
    VectorCopy(o->Owner->Angle, o->Angle);
    VectorCopy(o->Owner->Position, o->Position);

    if (o->Owner->AnimationFrame > 8)
    {
        o->LifeTime = 150;
    }
    if ((int)o->LifeTime == 150)
    {
        PlayBuffer(SOUND_RAGESKILL_DRAGONKICK_ATTACK);
    }

    return {};
}

bool Move_MODEL_DRAGON_KICK_DUMMY(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->Owner->AnimationFrame > Models[o->Owner->Type].Actions[PLAYER_SKILL_DRAGONKICK].NumAnimationKeys ||
            o->Owner->CurrentAction != PLAYER_SKILL_DRAGONKICK)
        {
            o->LifeTime = 0;
            o->Live     = false;
            return true;
        }

        if (o->Owner->Live)
        {
            if (const auto result = React_DragonKickDummyWhenOwnerAfterLive(o))
                return *result;
        }
        else
        {
            o->LifeTime = 0;
            o->Live     = false;
        }
    }
    return true;
}

// BITMAP_LAVA

bool Move_MODEL_DRAGON_LOWER_DUMMY(OBJECT* o, int index, float Luminosity)
{
    {
        BMD* pModel           = &Models[o->Type];
        pModel->CurrentAction = o->CurrentAction;
        pModel->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, o->Velocity, o->Position,
                              o->Angle);

        if (o->AnimationFrame > 1 && o->AnimationFrame < 6)
        {
            vec3_t temp;
            VectorCopy(o->Position, temp);
            temp[2] = 250.0f;
            CreateParticleFpsChecked(BITMAP_SPARK, temp, o->Angle, o->Light, 12, 1.5f);
        }

        if (o->AnimationFrame > 1 && o->LifeTime > 80)
        {
            vec3_t vLight;
            Vector(1.0f, 1.0f, 1.0f, vLight);
            CreateEffectFpsChecked(BITMAP_LIGHT_RED, o->Position, o->Angle, vLight, 1, o, -1, 0, 0, 0, 15.0f);
            o->LifeTime = 80;
        }
        o->Alpha *= pow(0.96f, FPS_ANIMATION_FACTOR);
    }
    return true;
}

// MODEL_TARGETMON_EFFECT
}

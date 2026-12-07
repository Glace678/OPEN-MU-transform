// 职责：处理该视觉族的出生或固定步动作。
// 入口：SpiritRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/JointRibbonGpu.h"
#include "Render/Effects/EffectStep.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include <SDL3/SDL.h>
#include "Core/Utilities/Log/ErrorReport.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/JointTrail.h"
#include "Render/Effects/RibbonRuntime.h"
#include "Scenes/SceneConstants.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "GameLogic/Pets/CSPetSystem.h"
#include "Scenes/MainScene.h"
extern float      g_fBoneSave[10][3][4];
extern int        EditFlag;
extern EGameScene SceneFlag;
extern float      FPS_ANIMATION_FACTOR;
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointMotion::HandleJointSpiritWhenScaleIs80F()
{
    if (o->SubType == 5)
        CreateEffectFpsChecked(MODEL_LASER, o->Position, o->Angle, o->Light, 3);
    else
    {
        CreateEffectFpsChecked(MODEL_LASER, o->Position, o->Angle, o->Light);
    }

    if (battleCastle::IsBattleCastleStart())
    {
        DWORD att = TERRAIN_ATTRIBUTE(o->Position[0], o->Position[1]);
        if ((att & TW_NOATTACKZONE) == TW_NOATTACKZONE)
        {
            o->Velocity = 0.f;
            o->LifeTime *= powf(1.f / 5.f, FPS_ANIMATION_FACTOR);
            return Outcome::Done;
        }
    }

#ifndef CSK_EVIL_SKILL
    if ((int)o->LifeTime % 15 == 0)
    {
        if (o->Target == &Hero->Object)
            AttackCharacterRange(o->Skill, o->Position, 150.f, o->Weapon, o->PKKey, o->m_bySkillSerialNum);
    }
#endif  // CSK_EVIL_SKILL

    return Outcome::Resume;
}

Outcome JointMotion::HandleJointSpiritWhen0IsSubTypeOrSubTypeIs5OrSubTypeIs19()
{
    if (o->Scale == 80.f)
    {
        if (const auto result = HandleJointSpiritWhenScaleIs80F(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 19)
    {
        CreateEffect(MODEL_SKULL, o->Position, o->Angle, o->Light);
    }
    if (o->Target != nullptr)
    {
        VectorCopy(o->Target->Position, o->TargetPosition);
        o->TargetPosition[2] += 80.f;
    }

    Distance = sqrtf(dx * dx + dy * dy);
    if (o->SubType == 5)
    {
        MoveHumming(o->Position, o->Angle, o->TargetPosition, 2.f);
    }
    else
    {
        MoveHumming(o->Position, o->Angle, o->TargetPosition, 10.f);
    }
    if (!o->Collision && Distance <= o->Velocity * 2.f * FPS_ANIMATION_FACTOR)
    {
        o->Collision = true;
    }

    if (o->SubType == 5)
    {
    }
    else
    {
        o->Direction[0] += ((float)(rand() % 32 - 16) * 0.2f);
        o->Direction[2] += ((float)(rand() % 32 - 16) * 0.8f);
        o->Angle[0] += (o->Direction[0]) * FPS_ANIMATION_FACTOR;
        o->Angle[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
        o->Direction[0] *= 0.6f;  // powf(0.6f, FPS_ANIMATION_FACTOR);
        o->Direction[2] *= 0.8f;  // powf(0.8f, FPS_ANIMATION_FACTOR);
    }

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 100.f)
    {
        o->Direction[0] = 0.f;
        o->Angle[0]     = -5.f;
    }
    if (o->Position[2] > Height + 400.f)
    {
        o->Direction[0] = 0.f;
        o->Angle[0]     = 5.f;
    }

    //light
    if (o->SubType != 19)
    {
        Luminosity = o->LifeTime * 0.1f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
        Luminosity = -(float)(rand() % 4 + 4) * 0.01f;
        Vector(Luminosity, Luminosity, Luminosity, Light);
        TrackJointLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    }

    return Outcome::Resume;
}

void JointMotion::HandleJointSpiritWhenSubTypeIs2OrSubTypeIs6OrSubTypeIs7OrSubTypeIs21OrS()
{
    vec3_t Angle;

    switch (o->SubType)
    {
        case 2:
            Vector(1.f, 0.5f, 0.1f, Light);
            break;
        case 21:
            Vector(0.1f, 0.5f, 1.f, Light);
            break;
        case 22:
        case 23:
            switch (o->Skill)
            {
                case 0:
                    Vector(1.0f, 1.0f, 1.0f, Light);
                    break;
                case 1:
                    Vector(1.0f, 1.0f, 1.0f, Light);
                    break;
            }
            break;
        case 7:
        case 6:
            switch (o->Skill)
            {
                case 0:
                    Vector(0.3f, 0.3f, 1.f, Light);
                    break;
                case 1:
                    Vector(0.5f, 0.5f, 0.5f, Light);
                    break;
            }
            break;
    }

    if (o->LifeTime < 10)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
        VectorCopy(o->Light, Light);
    }
    else if (o->LifeTime > 18 && o->LifeTime < 20 && (o->SubType == 2 || o->SubType == 21))
    {
        Vector(0.f, 0.f, (float)(rand() % 360), Angle);

        Position[0] = o->StartPosition[0] + rand() % 200 - 100;
        Position[1] = o->StartPosition[1] + rand() % 200 - 100;
        Position[2] = o->StartPosition[2] - 200;

        if (o->SubType == 2)
            CreateJointFpsChecked(BITMAP_FLARE, Position, Position, Angle, 2, NULL, 40);
    }

    if (o->SubType == 22 || o->SubType == 23)
    {
        TrackJointSprite(BITMAP_FLAME, o->Position, (o->Scale + (20 - o->LifeTime) / 5), Light, o->Target,
                         (float)(rand() % 360), 0);
    }
    else
        TrackJointSprite(BITMAP_LIGHT, o->Position, (4.0f + (20 - o->LifeTime) / 5), Light, o->Target,
                         (float)(rand() % 360), 0);

    o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
}

void JointMotion::HandleJointSpiritWhenSubTypeIs3OrSubTypeIs13()
{
    float Scale = 3.f;
    if (o->SubType != 13 || o->LifeTime > 28)
    {
        vec3_t vRot;
        GetMagicScrew(iIndex, vRot);
        VectorScale(vRot, 50.f, vRot);
        VectorAdd(o->Position, vRot, o->Position);
        Vector(1.0f, 0.5f, 0.1f, Light);
    }
    else if (o->Target != NULL)
    {
        if (Render::Effects::VisualChance(2))
        {
            if (o->Angle[0] < -90)
                o->Angle[0] += (20.f);
            else
                o->Angle[0] -= (20.f);
        }
        float Distance;
        if (o->SubType == 13)
        {
            VectorCopy(o->Target->Position, Position);
            Position[0] += (rand() % 150 - 70.f) * FPS_ANIMATION_FACTOR;
            Position[1] += (rand() % 150 - 70.f) * FPS_ANIMATION_FACTOR;
            Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
            Distance = MoveHumming(o->Position, o->Angle, Position, (o->Velocity - 20));
        }
        else
        {
            Distance = MoveHumming(o->Position, o->Angle, o->Target->Position, (o->Velocity - 20));
        }
        if (o->Velocity > 50.f)
            o->Velocity = 50.f;
        else
            o->Velocity += FPS_ANIMATION_FACTOR;

        if (Distance < 50.f)
        {
            o->LifeTime -= FPS_ANIMATION_FACTOR;
        }
        if (o->LifeTime < 10)
        {
            VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
            VectorCopy(o->Light, Light);
        }
        if (o->SubType == 13)
        {
            VectorCopy(o->Light, Light);

            Scale = 2.f * (o->LifeTime / 10) + 2.f;
        }
    }
    TrackJointSprite(BITMAP_LIGHT, o->Position, Scale, Light, o->Target, (float)(rand() % 360), 0);
    TrackJointSprite(BITMAP_SHINY + 1, o->Position, Scale / 2.f, Light, o->Target, (float)(rand() % 360), 0);
}

void JointMotion::HandleJointSpiritWhenSubTypeIs15()
{
    Vector(1, 1, 1, Light);
    vec3_t Position;
    VectorCopy(o->Position, Position);
    o->PKKey += (30) * FPS_ANIMATION_FACTOR;

    if (o->LifeTime < 35)
    {
        CreateParticleFpsChecked(BITMAP_FIRE, Position, o->Angle, Light, 7, 1.0f);

        if (Render::Effects::VisualChance(2))  //if ((int)o->LifeTime % 2 == 0)
        {
            Position[0] -= (sinf(o->Angle[2]) * (40.0f - o->PKKey * 0.1f)) * FPS_ANIMATION_FACTOR;
            Position[1] += (cosf(o->Angle[2]) * (40.0f - o->PKKey * 0.1f)) * FPS_ANIMATION_FACTOR;
            Position[2] = 350;
            vec3_t Angle;

            for (int i = 0; i < 2; ++i)
            {
                Vector(0.f, 0.f, i * 3.f, Angle);
                CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 14, NULL, 0.9f);
            }
        }
        if (o->Target != NULL)
        {
            if (o->Target->Angle[0] != 0)
                o->Target->Angle[0] = 0;
            if (o->Target->LifeTime > 5)
                o->Target->Alpha = 1.0f;
            VectorCopy(o->Position, Position);
            Position[0] += (sinf(o->Angle[2]) * (30.0f + o->PKKey * 0.1f)) * FPS_ANIMATION_FACTOR;
            Position[1] -= (cosf(o->Angle[2]) * (30.0f + o->PKKey * 0.1f)) * FPS_ANIMATION_FACTOR;
            //Position[2] = 350;
            VectorCopy(Position, o->Target->Position);
            if (o->Target->Angle[0] != 0)
                o->Target->Angle[0] = 0;
            o->Target->Angle[1] = 0;
        }
    }

    o->Position[0] += (sinf(o->Angle[2]) * (30.0f + o->PKKey * 0.1f)) * FPS_ANIMATION_FACTOR;
    o->Position[1] -= (cosf(o->Angle[2]) * (30.0f + o->PKKey * 0.1f)) * FPS_ANIMATION_FACTOR;
}

Outcome JointMotion::HandleJointSpiritWhenSubTypeIs24()
{
    if (o->Target == NULL || o->Target->Live == false)
    {
        o->Live = false;
        return Outcome::Done;
    }

    vec3_t vPos;
    VectorCopy(o->TargetPosition, vPos);
    vPos[2] += (80.f) * FPS_ANIMATION_FACTOR;

    MoveHumming(o->Position, o->Angle, vPos, 5.f);

    o->Direction[0] += ((float)(rand() % 32 - 16) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Direction[2] += ((float)(rand() % 32 - 16) * 0.8f) * FPS_ANIMATION_FACTOR;
    o->Angle[0] += (o->Direction[0]) * FPS_ANIMATION_FACTOR;
    o->Angle[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    o->Direction[0] *= powf(0.6f, FPS_ANIMATION_FACTOR);
    o->Direction[2] *= powf(0.8f, FPS_ANIMATION_FACTOR);

    if (o->LifeTime < 30)
        Luminosity = o->LifeTime / 30.f;
    else if (o->LifeTime > 144)
        Luminosity = (160 - o->LifeTime) / 15.f;
    else
        Luminosity = 1.0f;
    Vector(0.7f * Luminosity, 0.7f * Luminosity, 0.9f * Luminosity, o->Light);

    if (o->Target != NULL)
    {
        VectorCopy(o->Position, o->Target->Position);
        VectorCopy(o->Angle, o->Target->Angle);
    }

    return Outcome::Resume;
}

void JointMotion::HandleJointSpiritWhenSubTypeIs25()
{
    if (o->LifeTime < 10)
    {
        VectorScale(o->Light, powf(1.f / 1.45f, FPS_ANIMATION_FACTOR), o->Light);

        if (o->Light[0] < 0.2f)
            o->Live = false;
    }
    else
    {
        o->Position[0] += (rand() % 16 - 8.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 16 - 8.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (o->Velocity) * FPS_ANIMATION_FACTOR;
        //o->Velocity += FPS_ANIMATION_FACTOR * 1.f;

        o->Scale += (3.0f) * FPS_ANIMATION_FACTOR;
    }

    TrackJointSprite(BITMAP_LIGHT, o->Position, 0.5f, o->Light, o->Target);
    TrackJointSprite(BITMAP_DS_SHOCK, o->Position, 0.15f, o->Light, o->Target);

    if ((int)o->LifeTime == 10)
    {
        CreateEffectFpsChecked(BITMAP_FIRECRACKER0002, o->Position, o->Angle, o->Light, o->Skill);
    }
}

void JointMotion::HandleJointSpiritWhenSubTypeIs18()
{
    o->Velocity += FPS_ANIMATION_FACTOR * 3.0f;
    o->Angle[0] = -90.0f;

    int add = (int)o->LifeTime % 12;
    if (add <= 5)
        o->PKKey += (6) * FPS_ANIMATION_FACTOR;
    else
        o->PKKey -= (6) * FPS_ANIMATION_FACTOR;

    o->Angle[0] -= (o->PKKey) * FPS_ANIMATION_FACTOR;
    o->Angle[2] += (10) * FPS_ANIMATION_FACTOR;

    if (o->Target != NULL)
    {
        if (o->Target->LifeTime > 5)
            o->Target->Alpha = 1.0f;
        VectorCopy(o->Position, o->Target->Position);
    }

    VectorCopy(o->Position, Position);
    Vector(1, 1, 1, Light);
    CreateParticleFpsChecked(BITMAP_SMOKE, Position, o->Angle, Light, 19, 7.f);
}

void JointMotion::HandleJointSpiritWhenSubTypeIs11()
{
    Vector(1, 1, 1, Light);
    vec3_t Position;
    VectorCopy(o->Position, Position);

    o->Angle[0] = (float)o->LifeTime;  // 임시로 -_-
    CreateParticleFpsChecked(BITMAP_FIRE + 1, Position, o->Angle, Light, 5, 0.9f);
    if (Render::Effects::VisualChance(200))
    {
        CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, o->Angle, 12, NULL, 0.9f);
    }

    o->Position[0] += (cosf(o->Angle[2]) * 20.0f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (sinf(o->Angle[2]) * 20.0f) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleJointSpiritWhenSubTypeIs14()
{
    Vector(1, 1, 1, Light);
    vec3_t Position;
    VectorCopy(o->Position, Position);

    o->Angle[0] -= (2.0f) * FPS_ANIMATION_FACTOR;
    int r = rand() % 5;
    if (r == 0)
        CreateParticleFpsChecked(BITMAP_WATERFALL_3, o->Position, o->Angle, o->Light, 2);
    else if (r <= 2)
        CreateParticleFpsChecked(BITMAP_WATERFALL_4, o->Position, o->Angle, o->Light, 2);
    else
        CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, o->Light, 4);
}

void JointMotion::HandleJointSpiritWhenSubTypeIs17()
{
    Vector(1, 1, 1, Light);
    vec3_t Position, Angle;
    VectorCopy(o->Position, Position);

    if ((int)o->LifeTime == 100)  //% 10 == 0)
    {
        for (int i = 0; i < 120; ++i)
        {
            Vector(0.f, 0.f, i * 3.f, Angle);
            CreateJointFpsChecked(BITMAP_JOINT_SPIRIT, Position, o->Position, Angle, 16, NULL, 0.9f);
        }
    }
}

void JointMotion::HandleJointSpiritWhenSubTypeIs12()
{
    Vector(1, 1, 1, Light);
    vec3_t Position;
    VectorCopy(o->Position, Position);

    Vector(1.0f, 0.2f, 0.1f, Light);

    CreateParticleFpsChecked(BITMAP_SMOKE + 3, Position, o->Angle, Light, 0, (float)(rand() % 32 + 48) * 0.01f);

    Vector(1, 1, 1, Light);
    CreateParticleFpsChecked(BITMAP_FIRE + 1, Position, o->Angle, Light, 6, 0.6f);
}

void JointMotion::HandleJointSpiritWhenSubTypeIs9()
{
    o->Position[0] += (rand() % 10 - 5.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 10 - 5.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->Velocity) * FPS_ANIMATION_FACTOR;
    o->Velocity += FPS_ANIMATION_FACTOR * 1.f;

    if (o->LifeTime < 10)
    {
        VectorScale(o->Light, powf(1.f / 1.15f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleJointSpiritWhenSubTypeIs16()
{
    Vector(1, 1, 1, Light);
    vec3_t Position;
    VectorCopy(o->Position, Position);

    o->Angle[0] = (float)o->LifeTime;
    CreateParticleFpsChecked(BITMAP_WATERFALL_5, o->Position, o->Angle, o->Light, 4);
    o->Position[0] += (cosf(o->Angle[2]) * 30.0f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (sinf(o->Angle[2]) * 30.0f) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleJointSpiritWhenLifeTimeBefore42()
{
    o->Velocity = 50.f;
    if (o->Angle[0] <= 180.0f)
        o->Angle[0] = 180.0f;
    if (o->Angle[0] <= 360.0f)
        o->Angle[0] += (rand() % 3 + 2.0f) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleJointSpiritWhen1IsSubType()
{
    Vector(.8f, 0.4f, 1.f, Light);
    TrackJointSprite(BITMAP_LIGHT, o->Position, 4.0f, Light, o->Target, (float)(rand() % 360), 0);
}

void JointMotion::HandleJointSpiritOtherwiseLifeTimeBefore42()
{
    o->Velocity = 10.f;
    o->Angle[0] = 110.0f;
}

void JointMotion::HandleJointSpiritWhen10IsSubType()
{
    o->Velocity = 50.f;
    o->Angle[2] -= (50.0f) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleJointSpiritWhenSubTypeIs20()
{
    if (o->LifeTime < 42)
    {
        o->Velocity = 50.f;
        if (o->Angle[0] <= 180.0f)
            o->Angle[0] = 180.0f;
        if (o->Angle[0] <= 360.0f)
            o->Angle[0] += (rand() % 3 + 2.0f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Velocity = 10.f;
        o->Angle[0] = 110.0f;
    }
}

void JointMotion::HandleJointSpiritWhen8IsSubType()
{
    if (o->LifeTime < 42)
    {
        HandleJointSpiritWhenLifeTimeBefore42();
    }
    else
    {
        HandleJointSpiritOtherwiseLifeTimeBefore42();
    }
}

Outcome JointMotion::OnBitmapJointSpirit()
{
    if (0 == o->SubType || o->SubType == 5 || o->SubType == 19)
    {
        if (const auto result = HandleJointSpiritWhen0IsSubTypeOrSubTypeIs5OrSubTypeIs19(); result != Outcome::Resume)
            return result;
    }
    else if (1 == o->SubType)
    {
        HandleJointSpiritWhen1IsSubType();
    }
    else if (o->SubType == 3 || o->SubType == 13)
    {
        HandleJointSpiritWhenSubTypeIs3OrSubTypeIs13();
    }
    else if (o->SubType == 2 || o->SubType == 6 || o->SubType == 7 || o->SubType == 21 || o->SubType == 22 ||
             o->SubType == 23)
    {
        HandleJointSpiritWhenSubTypeIs2OrSubTypeIs6OrSubTypeIs7OrSubTypeIs21OrS();
    }
    else if (8 == o->SubType)
    {
        HandleJointSpiritWhen8IsSubType();
    }
    else if (10 == o->SubType)
    {
        HandleJointSpiritWhen10IsSubType();
    }
    else if (o->SubType == 9)
    {
        HandleJointSpiritWhenSubTypeIs9();
    }
    else if (o->SubType == 11)
    {
        HandleJointSpiritWhenSubTypeIs11();
    }
    else if (o->SubType == 12)
    {
        HandleJointSpiritWhenSubTypeIs12();
    }
    else if (o->SubType == 14)
    {
        HandleJointSpiritWhenSubTypeIs14();
    }
    else if (o->SubType == 15)
    {
        HandleJointSpiritWhenSubTypeIs15();
    }
    else if (o->SubType == 16)
    {
        HandleJointSpiritWhenSubTypeIs16();
    }
    else if (o->SubType == 17)
    {
        HandleJointSpiritWhenSubTypeIs17();
    }
    else if (o->SubType == 18)
    {
        HandleJointSpiritWhenSubTypeIs18();
    }
    else if (o->SubType == 20)
    {
        HandleJointSpiritWhenSubTypeIs20();
    }
    else if (o->SubType == 24)
    {
        if (const auto result = HandleJointSpiritWhenSubTypeIs24(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 25)
    {
        HandleJointSpiritWhenSubTypeIs25();
    }
    return Outcome::Done;
}
}

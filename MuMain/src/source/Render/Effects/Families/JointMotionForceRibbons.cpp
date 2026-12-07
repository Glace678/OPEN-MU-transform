// 职责：处理该视觉族的出生或固定步动作。
// 入口：ForceRibbons。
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
void JointMotion::HandleJointForceWhenIntNumTailsBeforeMaxTails1()
{
    VectorCopy(o->Position, Light);
    AngleMatrix(o->Direction, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->TargetPosition, Position, o->Position);
    AngleMatrix(o->Angle, Matrix);
    CreateTail(o, Matrix);

    o->Direction[2] -= (11.f) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 10)
    {
        if (Render::Effects::VisualChance(2))
        {
            CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, o->Light, 0);
        }

        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Light, o->Position, o->Angle, 3, NULL, rand() % 10 + 5.f, 5, 10);
        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Light, o->Position, o->Angle, 3, NULL, rand() % 8 + 4.f, 5, 10);
    }
    else if (o->SubType == 8)
    {
        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 3, NULL, rand() % 10 + 5.f, 5,
                              10);
        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 3, NULL, rand() % 8 + 4.f, 5,
                              10);
    }
}

void JointMotion::HandleJointForceWhenMBySkillSerialNumIs0()
{
    if (o->LifeTime < 10)
        Luminosity = o->Light[0] / 1.5f;
    else
        Luminosity = o->LifeTime / 30.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
}

void JointMotion::HandleJointForceWhenLifeTimeBefore10()
{
    o->Light[0] = o->Light[0] / 1.5f;
    o->Light[1] = o->Light[1] / 1.5f;
    o->Light[2] = o->Light[2] / 1.5f;
}

void JointMotion::HandleJointForceWhenSubTypeIs10()
{
    if (o->m_bySkillSerialNum == 0)
    {
        HandleJointForceWhenMBySkillSerialNumIs0();
    }
    else
    {
        if (o->LifeTime < 10)
        {
            HandleJointForceWhenLifeTimeBefore10();
        }
    }
}

static bool FinishForcePulse(JOINT* o, int step, float radius)
{
    if (o->Target != &Hero->Object || o->LifeTime <= 18 || step % 5 != 0)
        return false;
    if (!battleCastle::IsBattleCastleStart() ||
        (TERRAIN_ATTRIBUTE(o->Position[0], o->Position[1]) & TW_NOATTACKZONE) != TW_NOATTACKZONE)
    {
        AttackCharacterRange(o->Skill, o->Position, radius, o->Weapon, o->PKKey);
        return false;
    }
    o->Velocity = 0.f;
    o->LifeTime *= powf(1.f / 5.f, FPS_ANIMATION_FACTOR);
    return true;
}

void JointMotion::HandleJointForceWhenSubTypeIs10OrSubTypeIs8()
{
    Vector(0.f, -145.f, 0.f, p);

    for (int j = 0; j < 8; ++j)
    {
        if ((int)o->NumTails < o->MaxTails - 1)
        {
            HandleJointForceWhenIntNumTailsBeforeMaxTails1();
        }
        if (o->SubType == 10)
        {
            if (FinishForcePulse(o, j, 225.f))
                break;
        }
    }
    if (o->SubType == 10)
    {
        HandleJointForceWhenSubTypeIs10();
    }
}

static void EmitForceSparks(JOINT* o, vec3_t Light)
{
    if (Render::Effects::VisualChance(2))
    {
        CreateParticle(BITMAP_FIRE, o->Position, o->Angle, o->Light, 0);
    }

    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Light, o->Position, o->Angle, 3, NULL, rand() % 10 + 5.f, 5,
                          10);  //  전기
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Light, o->Position, o->Angle, 3, NULL, rand() % 8 + 4.f, 5,
                          10);  //  전기
}

void JointMotion::HandleJointForceWhenSubTypeIs0()
{
    Vector(0.f, -145.f, 0.f, p);

    for (int j = 0; j < 8; ++j)
    {
        if ((int)o->NumTails < o->MaxTails - 1)
        {
            VectorCopy(o->Position, Light);
            AngleMatrix(o->Direction, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(o->TargetPosition, Position, o->Position);
            AngleMatrix(o->Angle, Matrix);
            CreateTail(o, Matrix);

            o->Direction[2] -= (11.f) * FPS_ANIMATION_FACTOR;
            if (o->SubType == 0)
            {
                EmitForceSparks(o, Light);
            }
        }
        if (o->SubType == 0)
        {
#ifndef SV_RANGE_ATTACK_CHECK
            if (FinishForcePulse(o, j, 150.f))
                break;
#endif  // SV_RANGE_ATTACK_CHECK
        }
    }
    if (o->LifeTime < 10)
        Luminosity = o->Light[0] / 1.5f;
    else
        Luminosity = o->LifeTime / 30.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
}

void JointMotion::HandleJointForceWhenSubTypeAtLeast2AndSubTypeAtMost6()
{
    o->Velocity += FPS_ANIMATION_FACTOR * o->Direction[2];
    if (o->LifeTime < 15)
    {
        o->Direction[2] += (0.5f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Direction[2] += (o->Direction[0]) * FPS_ANIMATION_FACTOR;
    }
    if (o->SubType != 4)
    {
        if (o->NumTails >= o->MaxTails - 1)
        {
            o->m_bCreateTails = false;
        }
    }
    if (o->LifeTime < o->MultiUse)
    {
        VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
    }
    if ((int)o->LifeTime % 5 == 0 && o->SubType == 2)
    {
        CreateEffectFpsChecked(MODEL_SKILL_INFERNO, o->StartPosition, o->HeadAngle, o->Light, 6, NULL, 20, 0);
    }
    else if (o->SubType == 4)
    {
        Vector(0.1f, 0.6f, 1.f, Light);

        CreateJointFpsChecked(BITMAP_FLARE_BLUE, o->Position, o->Position, o->Angle, 6, NULL, 30.0f);
        TrackJointSprite(BITMAP_LIGHT, o->Position, 1.6f, Light, NULL);
        TrackJointSprite(BITMAP_SHINY + 1, o->Position, 1.5f, Light, NULL, JointTimeMs() * 0.1f);
    }
}

Outcome JointMotion::OnBitmapJointForce()
{
    if (o->SubType == 10 || o->SubType == 8)
    {
        HandleJointForceWhenSubTypeIs10OrSubTypeIs8();
    }
    else if (o->SubType == 0)
    {
        HandleJointForceWhenSubTypeIs0();
    }
    else if (o->SubType == 1)
    {
        if (o->Target == NULL)
        {
            o->Live = false;
            return Outcome::Done;
        }
        o->Live = o->Target->Live;
        VectorCopy(o->Target->Position, o->Position);

        o->Scale -= (1.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (100.f) * FPS_ANIMATION_FACTOR;

        if (o->LifeTime < 15)
        {
            VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
        }
    }
    else if (o->SubType >= 2 && o->SubType <= 6)
    {
        HandleJointForceWhenSubTypeAtLeast2AndSubTypeAtMost6();
    }
    else if (o->SubType == 7 || o->SubType == 20)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * o->Direction[2];
        if (o->LifeTime < 20)
        {
            o->Direction[2] += (0.5f) * FPS_ANIMATION_FACTOR;
        }
        else
        {
            o->Direction[2] += (o->Direction[0]) * FPS_ANIMATION_FACTOR;
        }
        if (o->NumTails >= o->MaxTails - 1)
        {
            o->m_bCreateTails = false;
        }
        if (o->LifeTime < o->MultiUse)
        {
            VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
        }
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 3.f;
    }
    return Outcome::Done;
}

void JointMotion::HandleFlareForceWhenSubTypeIs5OrSubTypeIs6OrSubTypeIs7()
{
    if (o->Target && o->Target->BoneTransform && o->Target->Type >= 0 && o->Target->Type < MAX_MODELS &&
        o->MultiUse >= 0.f && o->MultiUse < Models[o->Target->Type].NumBones)
    {
        vec3_t Direction, Angle;

        Vector(0.f, 20.f, 0.f, p);
        VectorCopy(o->Direction, Direction);
        BMD* b = &Models[o->Target->Type];
        VectorCopy(o->Target->Position, b->BodyOrigin);
        b->TransformPosition(o->Target->BoneTransform[(int)o->MultiUse], p, o->StartPosition, true);
        VectorCopy(o->StartPosition, o->Position);

        o->NumTails          = -1;
        int MaxTails         = std::min<int>(o->MaxTails, o->Weapon);
        o->MaxTails          = MaxTails;
        o->TargetPosition[1] = o->TargetPosition[2];

        for (int i = 0; i < MaxTails; ++i)
        {
            VectorRotate(Direction, o->Target->BoneTransform[(int)o->MultiUse], Position);
            VectorAddScaled(o->StartPosition, Position, o->StartPosition, FPS_ANIMATION_FACTOR);

            if (o->SubType % 2)
            {
                o->TargetPosition[1] += (40.f);
            }
            else
            {
                o->TargetPosition[1] -= (40.f);
            }

            Vector(o->TargetPosition[1], 0.f, 0.f, Angle);
            AngleMatrix(Angle, Matrix);
            Vector(0.f, 0.f, o->TargetPosition[0], p);
            VectorRotate(p, Matrix, Position);
            VectorAdd(o->StartPosition, Position, o->Position);

            CreateTail(o, o->Target->BoneTransform[0]);  //(int)o->MultiUse]);

            o->TargetPosition[0] -= (0.15f) * FPS_ANIMATION_FACTOR;

            if (o->PKKey == -1)
                Direction[1] -= (0.1f) * FPS_ANIMATION_FACTOR;

            if ((i % 2) == 0)
            {
                TrackJointSprite(BITMAP_FLARE, o->StartPosition, o->Light[0] / 2.f, o->Light, NULL);
            }
        }
        o->MaxTails++;
    }
    else
    {
        o->Live = false;
    }
    if (o->LifeTime < 7)
    {
        VectorScale(o->Light, powf(1.f / 1.5f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleFlareForceWhenWeaponAtMost0()
{
    vec3_t Angle;
    for (int i = 1; i < o->MultiUse; ++i)
    {
        AngleMatrix(o->Angle, Matrix);
        CreateTail(o, Matrix);
        Vector(0.f, o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
        VectorRotate(p, Matrix, Position);
        VectorAdd(o->StartPosition, Position, o->StartPosition);

        if (o->SubType == 2 || o->SubType == 4)
        {
            o->TargetPosition[1] -= (20.f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType >= 11 && o->SubType <= 13)
        {
            o->TargetPosition[1] -= (20.f) * FPS_ANIMATION_FACTOR;
        }
        else
        {
            o->TargetPosition[1] += (20.f) * FPS_ANIMATION_FACTOR;
        }
        Vector(0.f, o->TargetPosition[1], o->Angle[2], Angle);
        AngleMatrix(Angle, Matrix);
        Vector(0.f, 0.f, o->TargetPosition[0], p);
        VectorRotate(p, Matrix, Position);

        if (o->SubType == 3 || o->SubType == 4)
        {
            VectorSubtract(o->StartPosition, Position, Position);
        }
        else
        {
            VectorAdd(o->StartPosition, Position, Position);
        }

        o->Position[0] = Position[0];
        o->Position[1] = Position[1];
        o->Position[2] = Position[2];
        o->Velocity -= FPS_ANIMATION_FACTOR * 2.f;
        o->TargetPosition[0] -= (2.5f) * FPS_ANIMATION_FACTOR;
    }
    o->MultiUse += (2) * FPS_ANIMATION_FACTOR;
}

Outcome JointMotion::OnBitmapFlareForce()
{
    if (o->SubType == 5 || o->SubType == 6 || o->SubType == 7)
    {
        HandleFlareForceWhenSubTypeIs5OrSubTypeIs6OrSubTypeIs7();
    }
    else if (o->NumTails < o->MaxTails - 1)
    {
        if (o->SubType == 0)
        {
            for (int i = 1; i < o->MultiUse; ++i)
            {
                AngleMatrix(o->Angle, Matrix);

                CreateTail(o, Matrix);
                Vector(0.f, o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
                VectorRotate(p, Matrix, Position);
                VectorAdd(o->StartPosition, Position, o->StartPosition);

                o->Position[0] = o->StartPosition[0];
                o->Position[1] = o->StartPosition[1];
                o->Position[2] = o->StartPosition[2];
                o->Velocity -= FPS_ANIMATION_FACTOR * 2.f;
            }
            o->MultiUse += (2) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType >= 1 && o->SubType <= 4 || (o->SubType >= 11 && o->SubType <= 13))
        {
            if (o->Weapon <= 0)
            {
                HandleFlareForceWhenWeaponAtMost0();
            }
            else
            {
                o->Weapon -= FPS_ANIMATION_FACTOR;
            }
        }
    }

    if ((o->SubType >= 0 && o->SubType <= 4 || (o->SubType >= 11 && o->SubType <= 13)) && o->LifeTime < 10)
    {
        VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
    }
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapForcepillar()
{
    {
        if (o->Target == nullptr || !o->Target->Live ||
            (o->Target->Type != MODEL_DOWN_ATTACK_DUMMY_L && o->Target->Type != MODEL_DOWN_ATTACK_DUMMY_R))
        {
            o->Live = false;
            return Outcome::Stop;
        }
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);

        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 0);
    }
    return Outcome::Done;
}
}

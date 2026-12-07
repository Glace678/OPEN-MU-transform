// 职责：处理该视觉族的出生或固定步动作。
// 入口：EnergyRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "VariantTable.h"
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
void JointMotion::HandleJointEnergyOtherwiseSubTypeIs44AndLifeTimeAtMost120AndLifeTimeAtLeast1()
{
    if (o->SubType == 12 || o->SubType == 13 || o->SubType == 16 || o->SubType == 46)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 7.f;
        if (o->Velocity >= 40.f)
            o->Velocity = 40.f;
    }
    else
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
        if (o->Velocity >= 30.f)
            o->Velocity = 30.f;
    }

    float fOldAngle = o->Angle[2];
    if (o->SubType == 6 || o->SubType == 9)
    {
        VectorCopy(o->TargetPosition, Position);
        Distance = MoveHumming(o->Position, o->Angle, Position, o->Velocity);
    }
    else if (o->SubType == 7)
    {
        o->Position[2] += (o->Velocity) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 44)
    {
        VectorCopy(o->Target->Position, o->TargetPosition);
        o->TargetPosition[2] += 120.f;
        Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);
    }
    else
    {
        VectorCopy(o->Target->Position, o->TargetPosition);
        o->TargetPosition[2] += 120.f;
        Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);
    }
    if (Distance <= 35.f)
    {
        o->Live = false;
        CreateParticleFpsChecked(BITMAP_LIGHTNING + 1, o->Position, o->Angle, o->Light, 1);
        PlayBuffer(SOUND_GET_ENERGY);
    }
    else if (Distance <= 70.0f && fabs(fOldAngle - o->Angle[2]) > 20.0f)
    {
        if (o->Velocity >= 20.f)
            o->Velocity -= FPS_ANIMATION_FACTOR * 10.f;
    }
}

void JointMotion::HandleJointEnergyWhenLifeTimeAtLeast100AndSubTypeNot44()
{
    if (o->SubType == 0)
    {
        o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (6.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 45)
    {
        o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (6.f) * FPS_ANIMATION_FACTOR;

        //o->TargetPosition[2] += (120.f);
    }
    else if (o->SubType == 12)
    {
        o->Angle[2] += (15.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += (o->MultiUse * (rand() % 5)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->MultiUse * (rand() % 5)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (6.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 16 || o->SubType == 46)
    {
        o->Angle[2] -= (o->MultiUse * 20.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += (o->MultiUse * (rand() % 5 + 3)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->MultiUse * (rand() % 5 + 3)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (8.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 13)
    {
        o->Angle[2] -= (20.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += (o->MultiUse * (rand() % 5)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->MultiUse * (rand() % 5)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (6.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 44)
    {
        o->Angle[2] -= (20.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] +=
            (o->MultiUse * (rand() % 5) + cosf(Q_PI / (float)(rand() % 180) * 20.0f)) * FPS_ANIMATION_FACTOR;
        o->Position[1] +=
            (o->MultiUse * (rand() % 5) + sinf(Q_PI / (float)(rand() % 180) * 20.0f)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (6.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Angle[2] -= (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (5.f) * FPS_ANIMATION_FACTOR;
    }
}

void JointMotion::HandleJointEnergyOtherwiseLifeTimeAtLeast20()
{
    o->Velocity += FPS_ANIMATION_FACTOR * 12.f;
    if (o->Velocity >= 20.f)
        o->Velocity = 20.f;

    //o->Angle[0] = o->TargetPosition[0]-o->Position[0];
    //o->Angle[1] = o->TargetPosition[1]-o->Position[1];
    //o->Angle[2] = o->TargetPosition[2]-o->Position[2];

    o->Position[0] += (cosf(Q_PI / (float)(rand() % 180 + 150))) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (sinf(Q_PI / (float)(rand() % 180 + 150))) * FPS_ANIMATION_FACTOR;
    //o->Position[2] += (cosf(Q_PI / (float)(rand()%180))) * FPS_ANIMATION_FACTOR;

    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);
}

void JointMotion::HandleJointEnergyVariant46()
{
    if (o->LifeTime >= 100 && o->SubType != 44)
    {
        HandleJointEnergyWhenLifeTimeAtLeast100AndSubTypeNot44();
    }
    else if (o->SubType == 44 && o->LifeTime <= 120 && o->LifeTime >= 10)
    {
        if (o->LifeTime >= 20)
        {
            o->Velocity += FPS_ANIMATION_FACTOR * 10.f;
            if (o->Velocity >= 20.f)
                o->Velocity = 20.f;

            VectorCopy(o->Target->Position, o->TargetPosition);
            o->TargetPosition[2] += 120.f;
            Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);
        }
        else
        {
            HandleJointEnergyOtherwiseLifeTimeAtLeast20();
        }
    }
    else
    {
        HandleJointEnergyOtherwiseSubTypeIs44AndLifeTimeAtMost120AndLifeTimeAtLeast1();
    }
    Luminosity = (float)(rand() % 4 + 8) * 0.03f;
    Vector(Luminosity * 0.4f, Luminosity, Luminosity * 0.8f, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

    if (o->SubType == 6 || o->SubType == 9)
    {
        CreateParticleFpsChecked(BITMAP_LIGHTNING + 1, o->Position, o->Angle, o->Light, 3, 0.05f);
    }
    else if (o->SubType == 12 || o->SubType == 13)
    {
        TrackJointSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, NULL);
        TrackJointSprite(BITMAP_SHINY + 1, o->Position, 1.f, o->Light, NULL, (float)(rand() % 360));
    }
    else if (o->SubType == 44)
    {
        TrackJointSprite(BITMAP_LIGHT, o->Position, 0.2f, o->Light, NULL);
        TrackJointSprite(BITMAP_SHINY + 1, o->Position, 0.1f, o->Light, NULL, (float)(rand() % 360));
    }
    else if (o->SubType == 16)
    {
        Vector(0.4f, 0.8f, 1.0f, Light);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 31, 0.8f);
    }
    else if (o->SubType == 46)
    {
        Vector(0.4f, 1.0f, 0.4f, Light);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, Light, 31, 0.8f);
    }
    else if (o->SubType == 45)
    {
        Vector(1.f, 1.f, 1.f, Light);
        TrackJointSprite(BITMAP_FLARE_RED, o->Position, 0.3f, Light, o->Target);
    }
    else
    {
        CreateParticleFpsChecked(BITMAP_LIGHTNING + 1, o->Position, o->Angle, o->Light);
    }
}

void JointMotion::HandleJointEnergyVariant43()
{
    o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
    if (o->Velocity >= 40.f)
    {
        o->Velocity = 40.f;
    }

    VectorCopy(o->Target->Position, o->TargetPosition);
    o->TargetPosition[2] += 100.f;
    float TargetAngle;
    TargetAngle = CreateAngle2D(o->Position, o->TargetPosition);
    o->Angle[2] = TargetAngle;
    Distance    = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);

    if (Distance <= 60.f)
    {
        o->Live = false;
        vec3_t vPos;
        VectorCopy(o->Position, vPos);
        vPos[2] -= (60.f) * FPS_ANIMATION_FACTOR;
        CreateBomb(vPos, true, 4);
    }
    else if (Distance >= 550.0f)
    {
        o->Live = false;
    }

    Luminosity = (float)(rand() % 4 + 8) * 0.03f;
    Vector(Luminosity * 1.0f, Luminosity * 0.4, Luminosity * 0.3f, Light);

    TrackJointLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);

    float  fLumi;
    vec3_t vPos, vLight;
    VectorCopy(o->Position, vPos);
    fLumi = (sinf(JointTimeMs() * 0.002f) + 1.f) * 0.1f;
    Vector(2.0f + fLumi, 1.0f + fLumi, 1.0f + fLumi, vLight);
    TrackJointSprite(BITMAP_POUNDING_BALL, vPos, 0.7f + fLumi, vLight, NULL, (JointTimeMs() / 10.0f));
    fLumi = (sinf(JointTimeMs() * 0.002f) + 1.f) * 1.0f;
    Vector(2.0f + (rand() % 10) * 0.03f, 0.4f + (rand() % 10) * 0.03f, 0.4f + (rand() % 10) * 0.03f, vLight);
    TrackJointSprite(BITMAP_LIGHT, vPos, 2.0f, vLight, NULL, -(JointTimeMs() * 0.1f));
    TrackJointSprite(BITMAP_LIGHT, vPos, 2.0f, vLight, NULL, (JointTimeMs() * 0.12f));
    Vector(1.0f, 0.6f, 0.4f, vLight);
    CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 31, 1.0f);
}

void JointMotion::HandleJointEnergyVariant42()
{
    if (o->LifeTime >= 60)
    {
        o->Position[2] += (1.f) * FPS_ANIMATION_FACTOR;
        o->Light[0] += (0.4f * 0.005f) * FPS_ANIMATION_FACTOR;
        o->Light[1] += (0.3f * 0.005f) * FPS_ANIMATION_FACTOR;
        o->Light[2] += (2.2f * 0.005f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        Vector(0.4f, 0.3f, 2.2f, o->Light);
        o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
        if (o->Velocity >= 30.f)
        {
            o->Velocity = 30.f;
        }
    }

    float fOldAngle = o->Angle[2];
    VectorCopy(o->Target->Position, o->TargetPosition);
    o->TargetPosition[2] += 260.f;
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);

    if (Distance <= 35.f)
    {
        o->Live = false;
        PlayBuffer(SOUND_GET_ENERGY);
    }
    else if (Distance <= 70.0f && fabs(fOldAngle - o->Angle[2]) > 20.0f)
    {
        if (o->Velocity >= 20.f)
            o->Velocity -= FPS_ANIMATION_FACTOR * 10.f;
    }

    Luminosity = (float)(rand() % 4 + 8) * 0.03f;
    Vector(Luminosity * 0.4f, Luminosity, Luminosity * 0.8f, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

    CreateParticleFpsChecked(BITMAP_LIGHTNING + 1, o->Position, o->Angle, o->Light, 5, 0.12f);
}

void JointMotion::HandleJointEnergyWhenTargetAfterTypeAtLeast0AndTargetAfterTypeBeforeMAX()
{
    Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                      o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
    Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, o->PKKey);
}

Outcome JointMotion::HandleJointEnergyWhenTargetIsNullptrOrTargetAfterLive()
{
    o->Live = false;
    return Outcome::Stop;

    return Outcome::Resume;
}

Outcome JointMotion::JointEnergyBySubtype_2BySubtype_2()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
    if (o->SubType == 8)
    {
        o->Scale += (10.1f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_20()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft2);
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_26()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft3);
    return Outcome::Resume;
    //. Right
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_3()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeRight);
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_21()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeRight2);
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_54()
{
    switch (o->PKKey)
    {
        case 0:
            UpdateJointTargetPosition(o, &OBJECT::EyeRight2);
            break;
        case 1:
            UpdateJointTargetPosition(o, &OBJECT::EyeLeft2);
            break;
        case 2:
            UpdateJointTargetPosition(o, &OBJECT::EyeRight3);
            break;
        case 3:
            UpdateJointTargetPosition(o, &OBJECT::EyeLeft3);
            break;
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_27()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeRight3);
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_55()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_56()
{
    UpdateJointTargetPosition(o, &OBJECT::EyeRight);
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_57()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        HandleJointEnergyWhenTargetAfterTypeAtLeast0AndTargetAfterTypeBeforeMAX();
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_48()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 24);
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_49()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 28);
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_50()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 32);
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_51()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 44);
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_52()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 48);
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_2BySubtype_53()
{
    if (o->Target->Type >= 0 && o->Target->Type < MAX_MODELS)
    {
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);
        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 52);
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointMotion::*)()> variantsJointEnergyBySubtype_2BySubtype[] = {
    {2, &JointMotion::JointEnergyBySubtype_2BySubtype_2},   {4, &JointMotion::JointEnergyBySubtype_2BySubtype_2},
    {5, &JointMotion::JointEnergyBySubtype_2BySubtype_2},   {8, &JointMotion::JointEnergyBySubtype_2BySubtype_2},
    {10, &JointMotion::JointEnergyBySubtype_2BySubtype_2},  {14, &JointMotion::JointEnergyBySubtype_2BySubtype_2},
    {17, &JointMotion::JointEnergyBySubtype_2BySubtype_2},  {18, &JointMotion::JointEnergyBySubtype_2BySubtype_2},
    {28, &JointMotion::JointEnergyBySubtype_2BySubtype_2},  {22, &JointMotion::JointEnergyBySubtype_2BySubtype_2},
    {24, &JointMotion::JointEnergyBySubtype_2BySubtype_2},  {20, &JointMotion::JointEnergyBySubtype_2BySubtype_20},
    {30, &JointMotion::JointEnergyBySubtype_2BySubtype_20}, {26, &JointMotion::JointEnergyBySubtype_2BySubtype_26},
    {32, &JointMotion::JointEnergyBySubtype_2BySubtype_26}, {3, &JointMotion::JointEnergyBySubtype_2BySubtype_3},
    {11, &JointMotion::JointEnergyBySubtype_2BySubtype_3},  {15, &JointMotion::JointEnergyBySubtype_2BySubtype_3},
    {19, &JointMotion::JointEnergyBySubtype_2BySubtype_3},  {29, &JointMotion::JointEnergyBySubtype_2BySubtype_3},
    {23, &JointMotion::JointEnergyBySubtype_2BySubtype_3},  {25, &JointMotion::JointEnergyBySubtype_2BySubtype_3},
    {47, &JointMotion::JointEnergyBySubtype_2BySubtype_3},  {21, &JointMotion::JointEnergyBySubtype_2BySubtype_21},
    {31, &JointMotion::JointEnergyBySubtype_2BySubtype_21}, {54, &JointMotion::JointEnergyBySubtype_2BySubtype_54},
    {27, &JointMotion::JointEnergyBySubtype_2BySubtype_27}, {33, &JointMotion::JointEnergyBySubtype_2BySubtype_27},
    {55, &JointMotion::JointEnergyBySubtype_2BySubtype_55}, {56, &JointMotion::JointEnergyBySubtype_2BySubtype_56},
    {57, &JointMotion::JointEnergyBySubtype_2BySubtype_57}, {48, &JointMotion::JointEnergyBySubtype_2BySubtype_48},
    {49, &JointMotion::JointEnergyBySubtype_2BySubtype_49}, {50, &JointMotion::JointEnergyBySubtype_2BySubtype_50},
    {51, &JointMotion::JointEnergyBySubtype_2BySubtype_51}, {52, &JointMotion::JointEnergyBySubtype_2BySubtype_52},
    {53, &JointMotion::JointEnergyBySubtype_2BySubtype_53},
};
}
Outcome JointMotion::JointEnergyBySubtype_2()
{
    if (o->Target == nullptr || !o->Target->Live)
    {
        if (const auto result = HandleJointEnergyWhenTargetIsNullptrOrTargetAfterLive(); result != Outcome::Resume)
            return result;
    }
    {
        static constexpr auto index   = SortVariants(variantsJointEnergyBySubtype_2BySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    switch (o->SubType)
    {
        case 2:
        case 3:
            Luminosity = sinf(JointTimeMs() * 0.002f) * 0.3f + 0.8f;
            Vector(Luminosity * 0.5f, Luminosity * 0.1f, Luminosity, Light);
            VectorMul(Light, o->Light, Light);
            CreateParticle(BITMAP_LIGHTNING + 1, o->Position, o->Angle, Light);
            break;
        case 14:
        case 15:
            Luminosity = sinf(JointTimeMs() * 0.002f) * 0.3f + 0.8f;
            Vector(Luminosity, Luminosity * 0.1f, Luminosity * 0.1f, Light);
            CreateParticleFpsChecked(BITMAP_LIGHTNING + 1, o->Position, o->Angle, Light, 4);
            break;
        case 22:
        case 23:
            Luminosity = sinf(JointTimeMs() * 0.002f) * 0.2f + 0.8f;
            Vector(Luminosity, Luminosity, Luminosity, Light);
            VectorMul(Light, o->Light, Light);
            CreateParticleFpsChecked(BITMAP_LIGHTNING + 1, o->Position, o->Angle, Light, 4);
            break;
        case 24:
        case 25:
            Luminosity = sinf(JointTimeMs() * 0.002f) * 0.1f + 0.2f;
            Vector(Luminosity, Luminosity, Luminosity, Light);
            VectorMul(Light, o->Light, Light);
            TrackJointSprite(BITMAP_FLARE + 1, o->Position, Luminosity, Light, o->Target);
            break;
        case 54:
            Luminosity = sinf(JointTimeMs() * 0.002f) * 0.1f;
            Vector(Luminosity, Luminosity, Luminosity, Light);
            VectorMul(Light, o->Light, Light);
            TrackJointSprite(BITMAP_BLUR, o->Position, Luminosity, Light, o->Target);
            break;
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_0()
{
    {
        HandleJointEnergyVariant46();
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_42()
{
    {
        HandleJointEnergyVariant42();
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointEnergyBySubtype_43()
{
    {
        HandleJointEnergyVariant43();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointMotion::*)()> variantsJointEnergyBySubtype[] = {
    {2, &JointMotion::JointEnergyBySubtype_2},   {3, &JointMotion::JointEnergyBySubtype_2},
    {4, &JointMotion::JointEnergyBySubtype_2},   {5, &JointMotion::JointEnergyBySubtype_2},
    {8, &JointMotion::JointEnergyBySubtype_2},   {10, &JointMotion::JointEnergyBySubtype_2},
    {11, &JointMotion::JointEnergyBySubtype_2},  {14, &JointMotion::JointEnergyBySubtype_2},
    {15, &JointMotion::JointEnergyBySubtype_2},  {17, &JointMotion::JointEnergyBySubtype_2},
    {18, &JointMotion::JointEnergyBySubtype_2},  {19, &JointMotion::JointEnergyBySubtype_2},
    {20, &JointMotion::JointEnergyBySubtype_2},  {21, &JointMotion::JointEnergyBySubtype_2},
    {26, &JointMotion::JointEnergyBySubtype_2},  {27, &JointMotion::JointEnergyBySubtype_2},
    {28, &JointMotion::JointEnergyBySubtype_2},  {29, &JointMotion::JointEnergyBySubtype_2},
    {30, &JointMotion::JointEnergyBySubtype_2},  {31, &JointMotion::JointEnergyBySubtype_2},
    {32, &JointMotion::JointEnergyBySubtype_2},  {33, &JointMotion::JointEnergyBySubtype_2},
    {22, &JointMotion::JointEnergyBySubtype_2},  {23, &JointMotion::JointEnergyBySubtype_2},
    {24, &JointMotion::JointEnergyBySubtype_2},  {25, &JointMotion::JointEnergyBySubtype_2},
    {47, &JointMotion::JointEnergyBySubtype_2},  {48, &JointMotion::JointEnergyBySubtype_2},
    {49, &JointMotion::JointEnergyBySubtype_2},  {50, &JointMotion::JointEnergyBySubtype_2},
    {51, &JointMotion::JointEnergyBySubtype_2},  {52, &JointMotion::JointEnergyBySubtype_2},
    {53, &JointMotion::JointEnergyBySubtype_2},  {54, &JointMotion::JointEnergyBySubtype_2},
    {55, &JointMotion::JointEnergyBySubtype_2},  {56, &JointMotion::JointEnergyBySubtype_2},
    {57, &JointMotion::JointEnergyBySubtype_2},  {0, &JointMotion::JointEnergyBySubtype_0},
    {1, &JointMotion::JointEnergyBySubtype_0},   {6, &JointMotion::JointEnergyBySubtype_0},
    {9, &JointMotion::JointEnergyBySubtype_0},   {12, &JointMotion::JointEnergyBySubtype_0},
    {13, &JointMotion::JointEnergyBySubtype_0},  {16, &JointMotion::JointEnergyBySubtype_0},
    {44, &JointMotion::JointEnergyBySubtype_0},  {45, &JointMotion::JointEnergyBySubtype_0},
    {46, &JointMotion::JointEnergyBySubtype_0},  {42, &JointMotion::JointEnergyBySubtype_42},
    {43, &JointMotion::JointEnergyBySubtype_43},
};
}
Outcome JointMotion::OnBitmapJointEnergy()
{
    {
        static constexpr auto index   = SortVariants(variantsJointEnergyBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}
}

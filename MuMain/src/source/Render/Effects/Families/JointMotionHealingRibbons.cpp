// 职责：处理该视觉族的出生或固定步动作。
// 入口：HealingRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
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
void JointMotion::HandleJointHealingWhenSubTypeIs8OrSubTypeIs13OrSubTypeIs17()
{
    VectorCopy(o->TargetPosition, p);

    if (o->LifeTime > 10)
    {
        MoveHumming(o->Position, o->Angle, p, 10.f);
    }
    else if (o->LifeTime < 6)
    {
        VectorScale(o->Light, powf(1.f / 1.8f, FPS_ANIMATION_FACTOR), o->Light);
    }

    if (o->SubType == 13)
        TrackJointSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, NULL);
    else
        TrackJointSprite(BITMAP_LIGHT, o->Position, 1.f, o->Light, NULL);
}

void JointMotion::HandleJointHealingOtherwiseSubTypeIs16()
{
    if (o->SubType == 6 || o->SubType == 7)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 2.f;
    }
    else
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 4.f;
    }

    if (o->SubType == 6 || o->SubType == 7 || o->SubType == 12)
    {
        VectorCopy(o->TargetPosition, p);
    }
    else
    {
        if (o->SubType == 8 || o->SubType == 13 || o->SubType == 17)
        {
            HandleJointHealingWhenSubTypeIs8OrSubTypeIs13OrSubTypeIs17();
        }
        else
        {
            VectorCopy(o->Target->Position, p);
            p[2] += 120.f * FPS_ANIMATION_FACTOR;

            MoveHumming(o->Position, o->Angle, p, 10.f);
        }
    }
    Luminosity = (12 - o->LifeTime) * 0.1f;
    switch (o->SubType)
    {
        case 1:
            Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, o->Light);
            break;
        case 2:
            Vector(Luminosity * 0.4f, Luminosity * 1.f, Luminosity * 0.6f, o->Light);
            break;
        case 3:
            Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.4f, o->Light);
            break;
        case 11:
            Vector(Luminosity * 0.9f, Luminosity * 0.49f, Luminosity * 0.04f, o->Light);
            break;
        case 12:
            Vector(Luminosity * 0.9f, Luminosity * 0.39f, Luminosity * 0.03f, o->Light);
            break;
    }
    if (o->SubType == 6)
    {
        if (o->LifeTime <= 10)
        {
            float  fAlpha = (float)(6 - abs(o->LifeTime - 6)) * 0.15f;
            vec3_t Light;
            Light[0] = Light[1] = Light[2] = fAlpha;
            TrackJointSprite(BITMAP_SHINY + 1, p, (float)(rand() % 8 + 8) * 0.05f, Light, o->Target,
                             (float)(rand() % 360));
        }
    }
    else if (o->SubType != 7 && o->SubType != 8 && o->SubType != 12)
    {
        if ((int)o->LifeTime == 1)
        {
            TrackJointSprite(BITMAP_SHINY + 1, p, (float)(rand() % 8 + 8) * 0.2f, o->Light, o->Target,
                             (float)(rand() % 360));
        }
        if (o->SubType == 11)
        {
            Luminosity = (float)(rand() % 4 + 4) * 0.01f;
            Vector(Luminosity, Luminosity, Luminosity, Light);
            TrackJointLight(p[0], p[1], Light, 1, PrimaryTerrainLight);
        }
    }
}

void JointMotion::HandleJointHealingWhenSubTypeIs10()
{
    VectorSubtract(o->TargetPosition, o->Target->Position, Position);
    VectorCopy(o->Target->Position, o->TargetPosition);
    for (int j = o->NumTails; j >= 0; --j)
    {
        for (int k = 0; k < 4; k++)
            VectorSubtract(At(o, j)[k], Position, At(o, j)[k]);
    }

    o->Position[0] = o->TargetPosition[0] + sinf(o->MultiUse * 0.1f) * o->Direction[0];
    o->Position[1] = o->TargetPosition[1] + cosf(o->MultiUse * 0.1f) * o->Direction[0];
    o->Position[2] = o->TargetPosition[2] + (300 * (o->LifeTime / 80.f));

    if (o->Collision)
    {
        o->MultiUse += (2) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->MultiUse -= (2) * FPS_ANIMATION_FACTOR;
    }
    o->Direction[0] -= (1.f) * FPS_ANIMATION_FACTOR;

    if (o->Direction[0] < 0)
    {
        o->Direction[0] = 0.f;
        o->LifeTime     = 0;
    }

    if (o->LifeTime < 40)
    {
        VectorScale(o->Light, powf(1.f / 1.1f, FPS_ANIMATION_FACTOR), o->Light);
    }
    else if (o->LifeTime > 68)
    {
        VectorScale(o->Light, powf(1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleJointHealingWhenSubTypeIs9()
{
    // Ancient blur
    VectorSubtract(o->TargetPosition, o->Target->Position, Position);
    VectorCopy(o->Target->Position, o->TargetPosition);
    for (int j = o->NumTails; j >= 0; --j)
    {
        for (int k = 0; k < 4; k++)
            VectorSubtract(At(o, j)[k], Position, At(o, j)[k]);
    }

    o->Position[0] = o->TargetPosition[0] + sinf(o->MultiUse * 0.1f) * o->Direction[0];
    o->Position[1] = o->TargetPosition[1] + cosf(o->MultiUse * 0.1f) * o->Direction[0];
    o->Position[2] = o->TargetPosition[2] + 10 + (90 - o->LifeTime);

    o->MultiUse += 2 * FPS_ANIMATION_FACTOR;
    o->Direction[0] -= 1.f * FPS_ANIMATION_FACTOR;

    if (o->Direction[0] < 0)
    {
        o->Direction[0] = 0.f;
        o->LifeTime     = 0;
    }

    if (o->LifeTime < 50)
    {
        VectorScale(o->Light, powf(1.f / 1.1f, FPS_ANIMATION_FACTOR), o->Light);
    }
    else if (o->LifeTime > 80)
    {
        VectorScale(o->Light, powf(1.25f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

Outcome JointMotion::OnBitmapJointHealing()
{
    if (o->SubType == 4)
    {
        VectorCopy(o->Target->Position, o->Position);
        VectorAdd(o->TargetPosition, o->Position, o->Position);

        o->Position[2] += o->Velocity * FPS_ANIMATION_FACTOR;
        o->Velocity += FPS_ANIMATION_FACTOR * 10.f;
        Luminosity = (12 - o->LifeTime) * 0.1f;
        Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, o->Light);
    }
    else if (o->SubType == 5)
    {
        Luminosity = (12 - o->LifeTime) * 0.1f;
        Vector(Luminosity * 0.4f, Luminosity * 0.6f, Luminosity * 1.f, o->Light);
    }
    else if (o->SubType == 9)
    {
        HandleJointHealingWhenSubTypeIs9();
    }
    else if (o->SubType == 10)
    {
        HandleJointHealingWhenSubTypeIs10();
    }
    else if (o->SubType == 14)
    {
        if (o->LifeTime < 5)
        {
            float fLumi = o->LifeTime / 5.f;
            VectorScale(o->Light, powf(fLumi, FPS_ANIMATION_FACTOR), o->Light);
        }
        o->Scale *= powf(1.05f, FPS_ANIMATION_FACTOR);
        VectorCopy(o->Target->Position, o->Position);
    }
    else if (o->SubType == 15)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 4.f;

        VectorCopy(o->Target->Position, p);

        MoveHumming(o->Position, o->Angle, p, 10.f);

        VectorScale(o->Light, powf(1.f / 1.08f, FPS_ANIMATION_FACTOR), o->Light);

        TrackJointSprite(BITMAP_SHINY + 1, p, (float)(rand() % 4 + 4) * 0.2f, o->Light, o->Target,
                         (float)(rand() % 360));
    }
    else if (o->SubType == 16)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 4.f;

        VectorCopy(o->Target->Position, p);

        MoveHumming(o->Position, o->Angle, p, 10.f);

        VectorScale(o->Light, powf(1.f / 1.08f, FPS_ANIMATION_FACTOR), o->Light);

        TrackJointSprite(BITMAP_SHINY + 1, p, (float)(rand() % 4 + 4) * 0.2f, o->Light, o->Target,
                         (float)(rand() % 360), 1);
    }
    else
    {
        HandleJointHealingOtherwiseSubTypeIs16();
    }
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapLight()
{
    if (o->SubType == 0)
    {
        if (o->LifeTime > 16)
        {
            AngleMatrix(o->Angle, Matrix);

            for (int i = 0; i < 10; ++i)
            {
                CreateTail(o, Matrix);

                Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
                vec3_t vPos;
                VectorRotate(p, Matrix, vPos);
                VectorAdd(o->Position, vPos, o->Position);
            }
        }
    }
    else if (o->SubType == 1)
    {
        if (o->Skill == 0 || o->LifeTime > 3)
        {
            AngleMatrix(o->Angle, Matrix);

            for (int i = 0; i < 5; ++i)
            {
                CreateTail(o, Matrix);

                Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
                vec3_t vPos;
                VectorRotate(p, Matrix, vPos);
                VectorAdd(o->Position, vPos, o->Position);
                o->Velocity += FPS_ANIMATION_FACTOR * 0.5f;
            }
        }
    }

    VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapPinLight()
{
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 0.1f;
        VectorScale(o->Light, powf(0.9f, FPS_ANIMATION_FACTOR), o->Light);
    }
    return Outcome::Done;
}
}

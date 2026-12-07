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
#include "JointBirth.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
void JointBirth::HandleJointHealingWhenSubTypeIs10()
{
    o->LifeTime     = 80;
    o->MaxTails     = 20;
    o->NumTails     = 0;
    o->MultiUse     = (int)o->Angle[2];
    o->Velocity     = 0.f;
    o->Direction[0] = 80.f;
    if (o->MultiUse == 225 || o->MultiUse == 405)
    {
        o->Collision = true;
    }
    else
    {
        o->Collision = false;
    }
    o->Light[0] = 1.f / (11.f);
    o->Light[1] = 0.5f / (11.f);
    o->Light[2] = 1.f / (11.f);
    VectorCopy(o->Target->Position, o->TargetPosition);
    VectorCopy(o->TargetPosition, o->Position);
}

void JointBirth::HandleJointHealingWhenSubTypeIs9()
{
    o->LifeTime     = 90;
    o->MaxTails     = 20;
    o->NumTails     = 0;
    o->MultiUse     = (int)o->Angle[2];
    o->Velocity     = 0.f;
    o->Direction[0] = 50.f;
    o->Light[0]     = 1.f / (11.f);
    o->Light[1]     = 0.5f / (11.f);
    o->Light[2]     = 1.f / (11.f);
    VectorCopy(o->Target->Position, o->TargetPosition);
    VectorCopy(o->TargetPosition, o->Position);
}

void JointBirth::HandleJointHealingWhenSubTypeIs8()
{
    o->LifeTime = 17;
    o->MaxTails = 3;
    o->Light[0] = 0.5f;
    o->Light[1] = 0.5f;
    o->Light[2] = (rand() % 128) / 255.f + 0.5f;
    VectorCopy(birthTargetPosition, o->TargetPosition);
    o->TargetPosition[2] += 100.f;
}

void JointBirth::HandleJointHealingWhenSubTypeIs13()
{
    o->LifeTime = 17;
    o->MaxTails = 10;
    o->Light[0] = 1.0f;
    o->Light[1] = 0.3f;
    o->Light[2] = 0.2f;
    VectorCopy(birthTargetPosition, o->TargetPosition);
    o->TargetPosition[2] += 200.f;
}

void JointBirth::HandleJointHealingWhenSubTypeIs17()
{
    o->LifeTime = 17;
    o->MaxTails = 3;
    o->Light[0] = (rand() % 128) / 255.f + 0.6f;
    o->Light[1] = 0.1f;
    o->Light[2] = 0.f;
    VectorCopy(birthTargetPosition, o->TargetPosition);
    o->TargetPosition[2] += 100.f;
}

void JointBirth::HandleJointHealingWhenSubTypeIs14()
{
    o->LifeTime = 10;
    o->MaxTails = 10;
    o->Light[0] = 0.8f;
    o->Light[1] = 1.0f;
    o->Light[2] = 0.8f;
    VectorCopy(birthTargetPosition, o->TargetPosition);
}

Outcome JointBirth::OnBitmapJointHealing()
{
    o->LifeTime = 12;
    o->Scale    = Scale;
    o->MaxTails = 2;
    o->Velocity = 0.f;

    if (o->SubType == 4)
    {
        o->LifeTime = 30;
        Vector((float)(rand() % 64 - 32), -10.f, 0.f, o->TargetPosition);
    }
    else if (o->SubType == 5)
    {
        o->Scale += rand() % 10 - 5;
        o->Velocity = (float)(rand() % 20 + 6);
        o->LifeTime = rand() % 8 + 8;
        o->MaxTails = 8;
        Vector(1.f, 1.f, 1.f, o->Light);
    }
    else if (o->SubType == 6)
    {
        o->MaxTails = 4;
        Vector(1.f, 1.f, 0.5f, o->Light);
    }
    else if (o->SubType == 7)
    {
        o->MaxTails = 4;
        Vector(1.f, 1.f, 0.f, o->Light);
    }
    else if (o->SubType == 8)
    {
        HandleJointHealingWhenSubTypeIs8();
    }
    else if (o->SubType == 9)
    {
        HandleJointHealingWhenSubTypeIs9();
    }
    else if (o->SubType == 10)
    {
        HandleJointHealingWhenSubTypeIs10();
    }
    else if (o->SubType == 13)
    {
        HandleJointHealingWhenSubTypeIs13();
    }
    else if (o->SubType == 14)
    {
        HandleJointHealingWhenSubTypeIs14();
    }
    else if (o->SubType == 15)
    {
        o->LifeTime = 10;
        o->Scale    = Scale;
        o->MaxTails = 2;
        o->Velocity = 0.f;
    }
    else if (o->SubType == 16)
    {
        o->LifeTime   = 10;
        o->Scale      = Scale;
        o->MaxTails   = 2;
        o->Velocity   = 0.f;
        o->RenderType = RENDER_TYPE_ALPHA_BLEND_MINUS;
    }
    else if (o->SubType == 17)
    {
        HandleJointHealingWhenSubTypeIs17();
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapLight()
{
    o->m_bCreateTails = false;
    if (o->SubType == 0)
    {
        o->LifeTime = 20;
        o->MaxTails = 30;
        o->Scale    = Scale;

        o->Velocity = rand() % 10 + 10.f;
        Vector(-(float)(rand() % 40) + 30.f, 0.f, (float)(rand() % 360), o->Angle);
        Vector(0.f, 0.f, 0.f, o->Direction);
        Vector(0.1f, 0.5f, 1.f, o->Light);

        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 10;
        o->MaxTails = 20;
        o->Scale    = Scale;
        o->Skill    = rand() % 5;

        o->Velocity = rand() % 5 + 1.f;
        Vector(30.f, 0.f, (float)(rand() % 360), o->Angle);
        Vector(0.f, 0.f, 0.f, o->Direction);
        Vector(1.f, 0.8f, 0.6f, o->Light);

        VectorCopy(o->Position, o->StartPosition);
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapPinLight()
{
    {
        o->Scale    = Scale;
        o->Velocity = (float)(rand() % 60 + 15);
        o->LifeTime = rand() % 3 + 1;
        o->MaxTails = 5;
    }
    return Outcome::Done;
}
}

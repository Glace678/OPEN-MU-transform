// 职责：处理该视觉族的出生或固定步动作。
// 入口：ForceRibbons。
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
void JointBirth::HandleJointForceWhenSubTypeAtLeast2AndSubTypeAtMost6()
{
    o->LifeTime     = 20;
    o->Scale        = Scale;
    o->Velocity     = 8.f;
    o->Direction[0] = 3.5f;
    o->Direction[2] = 1.f;
    o->MaxTails     = 12;
    o->NumTails     = -1;
    o->MultiUse     = 5;
    if (o->SubType == 3)
    {
        o->TexType       = BITMAP_FLARE;
        o->MultiUse      = 10;
        o->Velocity      = 10.f;
        o->Direction[2]  = 2.f;
        o->m_byReverseUV = 0;
        o->Direction[0]  = 10.5f;
    }
    else if (o->SubType == 4)
    {
        o->LifeTime     = 20;
        o->MaxTails     = 13;
        o->TexType      = BITMAP_HOLE;
        o->Direction[0] = 15.5f;
        o->Direction[2] = 3.f;
        o->MultiUse     = 10;
    }
    else if (o->SubType == 5)
    {
        o->TexType = BITMAP_LAVA;
    }
    else if (o->SubType == 6)
    {
        o->TexType  = BITMAP_LAVA;
        o->Velocity = 20.f;
        o->LifeTime = 16;
    }
    else
    {
        o->Position[2] += 10.f;
        o->TexType      = BITMAP_INFERNO;
        o->LifeTime     = 15;
        o->MultiUse     = 5;
        o->Direction[0] = 5.f;
        o->Direction[2] = 5.f;
    }
    Vector(0.f, 0.f, o->Angle[2], o->HeadAngle);
    VectorCopy(o->Position, o->StartPosition);
}

void JointBirth::HandleJointForceWhenSubTypeIs0OrSubTypeIs10()
{
    o->LifeTime       = 20;
    o->m_bCreateTails = false;
    o->Scale          = Scale;
    o->Velocity       = 0.f;
    o->MaxTails       = 18;
    o->NumTails       = -1;

    Vector(0.f, -180.f, 0.f, p);
    VectorCopy(o->Position, o->TargetPosition);
    o->Angle[2] += 30.f;
    VectorCopy(o->Angle, o->Direction);

    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->Position, Position, o->Position);
}

Outcome JointBirth::OnBitmapJointForce()
{
    if (o->SubType == 0 || o->SubType == 10)
    {
        HandleJointForceWhenSubTypeIs0OrSubTypeIs10();
    }
    else if (o->SubType == 1)
    {
        o->Scale           = Scale;
        o->MaxTails        = 15;
        o->LifeTime        = 30;
        o->Velocity        = 0.f;
        o->byOnlyOneRender = 1;
        o->Weapon          = 0;

        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(0.f, 0.f, 0.f, o->Direction);

        if (!CopyJointTargetTransform(o))
            return Outcome::Stop;
    }
    else if (o->SubType >= 2 && o->SubType <= 6)
    {
        HandleJointForceWhenSubTypeAtLeast2AndSubTypeAtMost6();
    }
    else if (o->SubType == 7)
    {
        o->Scale        = Scale;
        o->Velocity     = 8.f;
        o->Direction[0] = 3.5f;
        o->Direction[2] = 1.f;
        o->MaxTails     = 13;
        o->NumTails     = -1;
        o->MultiUse     = 5;

        o->TexType  = BITMAP_INFERNO;
        o->Velocity = 10.f;
        o->LifeTime = 20;
    }
    else if (o->SubType == 8)  // SubType : 7
    {
        o->LifeTime       = 20;
        o->m_bCreateTails = false;
        o->Scale          = Scale;
        o->Velocity       = 0.f;
        o->MaxTails       = 18;
        o->NumTails       = -1;

        Vector(0.f, -180.f, 0.f, p);
        VectorCopy(o->Position, o->TargetPosition);
        o->Angle[2] += 30.f;
        VectorCopy(o->Angle, o->Direction);

        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p, Matrix, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 20)  // SubType : 7
    {
        o->Scale        = Scale;
        o->Velocity     = 8.f;
        o->Direction[0] = 3.5f;
        o->Direction[2] = 1.f;
        o->MaxTails     = 15;
        o->NumTails     = -1;
        o->MultiUse     = 5;

        o->TexType  = BITMAP_INFERNO;
        o->Velocity = 10.f;
        o->LifeTime = 20;
    }
    return Outcome::Done;
}

void JointBirth::HandleFlareForceWhenSubTypeAtLeast1AndSubTypeAtMost4OrSubTypeAtLeast11()
{
    o->TexType           = BITMAP_JOINT_THUNDER;
    o->Velocity          = -3.f;
    o->TargetPosition[0] = 80.f;
    o->TargetPosition[1] = 180.f;
    o->Weapon            = rand() % 3 + 2;
    if (o->SubType == 2 || o->SubType == 4 || (o->SubType >= 11 && o->SubType <= 13))
    {
        switch (o->SubType)
        {
            case 11:
                Vector(0.7f, 1.0f, 0.7f, o->Light);
                break;
            case 12:
                Vector(1.0f, 0.6f, 0.6f, o->Light);
                break;
            case 13:
                Vector(0.7f, 0.7f, 1.0f, o->Light);
                break;
        }

        o->TargetPosition[1] = -180.f;
    }

    if (o->SubType == 3 || o->SubType == 4)
    {
        o->Weapon = 0;
    }

    o->LifeTime += o->Weapon;

    AngleMatrix(o->TargetPosition, Matrix);
    Vector(0.f, 0.f, o->TargetPosition[0], p);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->StartPosition, Position, o->Position);
}

Outcome JointBirth::OnBitmapFlareForce()
{
    o->LifeTime       = 20;
    o->m_bCreateTails = false;
    o->MaxTails       = 30;
    o->Scale          = Scale;
    o->MultiUse       = 1;
    o->Velocity       = -3.f;
    o->Position[2] += 150.f * FPS_ANIMATION_FACTOR;
    Vector(0.f, 0.f, 0.f, o->Direction);
    Vector(0.f, 0.f, 0.f, o->TargetPosition);
    Vector(1.f, 0.8f, 1.f, o->Light);
    VectorCopy(o->Position, o->StartPosition);
    o->Weapon = 0;

    if (o->SubType >= 1 && o->SubType <= 4 || (o->SubType >= 11 && o->SubType <= 13))
    {
        HandleFlareForceWhenSubTypeAtLeast1AndSubTypeAtMost4OrSubTypeAtLeast11();
    }
    else if (o->SubType != 0)
    {
        o->LifeTime          = 15;
        o->Skill             = 0;
        o->MaxTails          = 1;
        o->Weapon            = 30;
        o->MultiUse          = SkillIndex;
        o->Velocity          = 0.f;
        o->TargetPosition[0] = 30.f;
        o->TargetPosition[2] = (float)(o->SubType * 90);
        Vector(1.f, 0.8f, 1.f, o->Light);
        Vector(0.f, -4.f, 0.f, o->Direction);
        VectorCopy(o->Position, o->StartPosition);

        if (o->PKKey != -1)
            o->Direction[1] = 0.f;
    }

    if (o->SubType >= 5 && o->SubType <= 7)
    {
        o->TexType = BITMAP_FIRECRACKER;
    }
    else if (o->SubType == 0)
    {
        o->TexType = BITMAP_JOINT_THUNDER;
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapForcepillar()
{
    {
        o->RenderType     = RENDER_TYPE_ALPHA_BLEND;
        o->RenderFace     = RENDER_FACE_TWO;
        o->Scale          = Scale;
        o->LifeTime       = 7;
        o->MaxTails       = 5;
        o->m_bCreateTails = true;
        Vector(0.95f, 0.72f, 0.48f, o->Light);
    }
    return Outcome::Done;
}
}

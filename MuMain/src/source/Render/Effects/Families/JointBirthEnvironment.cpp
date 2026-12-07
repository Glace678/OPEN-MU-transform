// 职责：处理该视觉族的出生或固定步动作。
// 入口：Environment。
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
#include "JointBirth.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointBirth::OnBitmap2LineGhost()
{
    {
        if (o->SubType == 0)
        {
            o->RenderType = RENDER_TYPE_ALPHA_BLEND_MINUS;
            o->Velocity   = 40.f + rand() % 20;
            if (Render::Effects::VisualChance(2))
                o->LifeTime = 67;
            else
                o->LifeTime = 75;
            o->MaxTails       = 26;
            o->Scale          = Scale + (rand() % 200 + 1);
            o->Direction[0]   = 0;
            o->m_sTargetIndex = 2;

            if (rand() % 3 < 2)
            {
                Vector(0.5f, 0.5f, 0.5f, o->Light);
                CreateEffect(MODEL_DESAIR, o->Position, o->Angle, o->Light, 0, NULL, -1, 0, 0, 0, 1.f, i);
            }
        }
        else if (o->SubType == 1)
        {
            o->RenderType = RENDER_TYPE_ALPHA_BLEND;
            o->Scale      = Scale;
            o->LifeTime   = 25 + rand() % 10;
            o->MaxTails   = 15;
            o->Velocity   = 20.f + rand() % 10;
            VectorCopy(o->Position, o->TargetPosition);

            vec3_t vAngle, vDir, vRandPos;
            Vector(0.f, 0.f, (float)(rand() % 360), vAngle);
            AngleMatrix(vAngle, Matrix);
            Vector(0.f, 300.0f, 0.f, vDir);
            VectorRotate(vDir, Matrix, vRandPos);

            o->Position[0] += vRandPos[0];
            o->Position[1] += vRandPos[1];
            o->Position[2]       = (rand() % 100) + 200;
            o->TargetPosition[2] = o->Position[2] - (rand() % 100 - 100) * (Render::Effects::VisualChance(2) ? 1 : -1);

            VectorSubtract(o->TargetPosition, o->Position, o->Direction);

            o->Angle[2] = CreateAngle2D(o->Position, o->TargetPosition);
        }
    }
    return Outcome::Done;
}

void JointBirth::HandleFlashWhenSubTypeAtMost3OrSubTypeIs5()
{
    o->MaxTails      = 10;
    o->LifeTime      = 40;
    o->Velocity      = 70.f;
    o->Scale         = Scale;
    o->m_byReverseUV = rand() % 2;
    o->MultiUse      = 150;
    o->PKKey         = 0;
    if (o->SubType == 2)
    {
        o->Velocity = 30.f;
        o->MultiUse = 300;
        o->TexType  = BITMAP_FLARE_FORCE;
    }
    else if (o->SubType == 3)
    {
        o->Velocity = 30.f;
        o->MultiUse = 300;
        o->TexType  = BITMAP_FLARE_BLUE;
    }

    if (o->SubType == 5)
    {
        o->TexType       = BITMAP_FLARE;
        o->MaxTails      = 15;
        o->Velocity      = rand() % 20 + 10.f;
        o->m_byReverseUV = 2;
    }
    else
    {
        Vector(90.f, 0.f, 0.f, o->Angle);
    }
    VectorCopy(o->Angle, o->HeadAngle);
}

Outcome JointBirth::OnBitmapFlash()
{
    if (o->SubType <= 3 || o->SubType == 5)
    {
        HandleFlashWhenSubTypeAtMost3OrSubTypeIs5();
    }
    else if (o->SubType == 4)
    {
        o->Scale           = Scale;
        o->MaxTails        = 20;
        o->LifeTime        = 30;
        o->Velocity        = 0.f;
        o->byOnlyOneRender = 1;
        o->Weapon          = 0;
        o->TexType         = BITMAP_FLARE_BLUE;

        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(0.f, 0.f, 0.f, o->Direction);

        if (!CopyJointTargetTransform(o))
            return Outcome::Stop;
    }
    else if (o->SubType == 6)
    {
        o->Scale    = Scale;
        o->MaxTails = 30;
        o->LifeTime = 25;
        o->Weapon   = o->LifeTime;
        o->Velocity = (float)(70 + rand() % 3) * Q_PI / 180;

        Vector(0.8f, 0.8f, 1.0f, o->Light);
        Vector(0.f, -(40.f + (float)(rand() % 4)), sinf(o->Velocity) * 10.f, o->Direction);
        o->Position[1] -= 20.f;
        o->Position[2] += 130.f;
        VectorCopy(o->Position, o->StartPosition);
        VectorCopy(birthAngle, o->Angle);
        AngleMatrix(o->Angle, Matrix);
        o->m_bCreateTails = false;
        o->m_byReverseUV  = 3;
        CreateTailAxis(o, Matrix, 1);
        o->NumTails = 0;
    }
    else if (o->SubType == 7)
    {
        //6 Opener
        o->m_bCreateTails = false;
        o->LifeTime       = 0;
        for (int i = 0; i < 3; ++i)
        {
            vec3_t Pos;
            AngleMatrix(o->Angle, Matrix);
            Vector((i - 1) * 100, -50.f, 0.f, Pos);
            VectorRotate(Pos, Matrix, Position);
            VectorAdd(Position, o->Position, Pos);
            CreateJoint(BITMAP_FLASH, Pos, Pos, o->Angle, 6, NULL, 40.f);
        }
    }
    return Outcome::Done;
}
}

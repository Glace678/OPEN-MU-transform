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
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointMotion::OnBitmap2LineGhost()
{
    {
        if (o->SubType == 0)
        {
            if ((int)o->LifeTime % 16 <= 7)
            {
                o->m_sTargetIndex = 10;
                o->Angle[2] += (o->m_sTargetIndex) * FPS_ANIMATION_FACTOR;
            }
            else
            {
                o->m_sTargetIndex = -10;
                o->Angle[2] += (o->m_sTargetIndex) * FPS_ANIMATION_FACTOR;
            }
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 59, 1.0f);
        }
        else if (o->SubType == 1)
        {
            float TargetAngleH;
            TargetAngleH = CreateAngle2D(o->Position, o->TargetPosition);
            o->Angle[2]  = TargetAngleH - 65;

            float  TargetAngleV;
            vec3_t Range;
            VectorSubtract(o->Position, o->TargetPosition, Range);
            float Distance = sqrtf(Range[0] * Range[0] + Range[1] * Range[1]);
            if (Distance > 60)
            {
                TargetAngleV = 360.f - CreateAngle(o->Position[2], Distance, o->TargetPosition[2], 0.f);
                o->Angle[0]  = TurnAngle2(o->Angle[0], TargetAngleV, 3.0f);
            }
            else
            {
                o->Angle[2] = TargetAngleH - 90;
            }
        }
    }
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapBlur1()
{
    for (int j = 0; j < o->MaxTails; j++)
    {
        if (o->SubType == 2)
        {
        }
        else if (o->Target != nullptr)
        {
            VectorCopy(o->Target->Position, o->TargetPosition);
            o->TargetPosition[2] += 80.f;
        }

        Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 25.f);
        //float Distance = MoveHumming(o,0.f);
        const float safeScale = o->Scale != 0.f ? o->Scale : 1.f;
        o->Direction[0] += (float)(FPS_ANIMATION_FACTOR * (rand() % 256 - 128) / safeScale);
        o->Direction[2] += (float)(FPS_ANIMATION_FACTOR * (rand() % 256 - 128) / safeScale);
        VectorScale(o->Direction, powf(0.8f, FPS_ANIMATION_FACTOR), o->Direction);

        vec3_t Angle;
        VectorAdd(o->Angle, o->Direction, Angle);
        float Matrix[3][4];
        AngleMatrix(Angle, Matrix);
        CreateTail(o, Matrix);

        if (Distance <= o->Velocity * 2.f * FPS_ANIMATION_FACTOR)
        {
            vec3_t Position;
            if (Render::Effects::VisualChance(2))
            {
                Vector((float)(rand() % 64 - 32), (float)(rand() % 64 - 32), (float)(rand() % 64 - 32), Position);
                VectorAdd(Position, o->TargetPosition, Position);
                CreateParticleFpsChecked(BITMAP_FIRE, o->Position, o->Angle, o->Light);
            }

            /*o->TargetCharacter->TargetCharacter = o->OwnerCharacter;
        if(o->TargetCharacter->Object.CurrentAction != PLAYER_SHOCK)
        {
        Damage(o->Position,o->TargetCharacter,o->Velocity*2.f,rand()%15+5,true);
    }*/
            break;
        }
        //light
        Luminosity = (float)(rand() % 4 + 4) * 0.05f;
        if (o->Type == BITMAP_JOINT_LASER + 1)
        {
            if (o->SubType == 1)
            {
                Vector(Luminosity * 1.f, Luminosity * .1f, Luminosity * .1f, Light);
            }
            else
            {
                Vector(Luminosity * 1.f, Luminosity * 0.6f, Luminosity * 0.3f, Light);
            }
        }
        else
        {
            Vector(Luminosity * 0.f, Luminosity * 0.1f, Luminosity * 0.2f, Light);
        }
        TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        Vector(0.f, -o->Velocity, 0.f, Position);
        VectorRotate(Position, Matrix, p);
        VectorAddScaled(o->Position, p, o->Position, FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

void JointMotion::HandleFlashWhenTargetNotNULL()
{
    BMD* b = &Models[MODEL_SHADOW_BODY];
    b->Animation(BoneTransform, 0.f, 0.f, 0, o->Target->Angle, o->Target->HeadAngle, false, true);
    // DXP-20 increment 2: this Transform() call feeds nothing but

    // draw or OBB dependency for this model, so it's a genuine standalone win.
    // Map editor keeps the full path for OBB accuracy (o->Target->OBB is a
    // real game object's picking box).
    if (EditFlag == 2)
    {
        b->Transform(BoneTransform, o->Target->BoundingBoxMin, o->Target->BoundingBoxMax, &o->Target->OBB, false);
    }
    else
    {
        b->TransformCheap(BoneTransform, o->Target->BoundingBoxMin, o->Target->BoundingBoxMax, &o->Target->OBB, false);
        b->SkinVertices(0, BoneTransform, false, 0.f);
    }

    if (o->SubType == 0)
    {
        b->RenderMeshEffect(0, MODEL_SKIN_SHELL);
    }
    else if (o->SubType == 1)
    {
        b->RenderMeshEffect(0, MODEL_SKIN_SHELL, 1);
    }
}

void JointMotion::HandleFlashWhenPosition2BeforeHeight()
{
    o->Position[2] = Height;
    if (o->m_bCreateTails && o->PKKey != 1)
    {
        if (o->SubType < 2)
        {
            if (o->Target != NULL)
            {
                HandleFlashWhenTargetNotNULL();
            }
        }
        else
        {
            if (o->SubType == 5)
            {
                Vector(1.f, 0.8f, 0.3f, Light);
            }
            else
            {
                Vector(0.3f, 0.8f, 1.f, Light);
            }
            CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, Light, 4);
        }
    }
    if (o->SubType == 5)
    {
        o->PKKey    = 1;
        o->Velocity = -20.f;
    }
    else
    {
        o->m_bCreateTails = false;
    }

    VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
}

void JointMotion::HandleFlashWhenSubTypeAtMost3OrSubTypeIs5()
{
    if (o->SubType == 2)
    {
        o->Angle[2] += (rand() % 10 + 10.f) * FPS_ANIMATION_FACTOR;
    }

    o->Velocity += FPS_ANIMATION_FACTOR * 10.f;
    if (o->m_bCreateTails)
    {
        AngleMatrix(o->Angle, Matrix);
        CreateTail(o, Matrix);
    }

    o->Velocity += FPS_ANIMATION_FACTOR * 10.f;
    AngleMatrix(o->HeadAngle, Matrix);
    Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
    VectorRotate(p, Matrix, Position);
    VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]) - o->MultiUse;
    if (o->Position[2] < Height)
    {
        HandleFlashWhenPosition2BeforeHeight();
    }
    if (o->SubType < 2)
    {
        TrackJointSprite(BITMAP_FLARE, o->Position, 1.f, o->Light, NULL, (float)(rand() % 360));
    }
    else if (o->SubType == 5)
    {
        TrackJointSprite(BITMAP_FLARE, o->Position, 2.5f, o->Light, NULL, (float)(rand() % 360));
    }
    else
    {
        Vector(0.f, 1.f, 1.f, Light);
        TrackJointSprite(BITMAP_SHINY + 2, o->Position, 1.6f, Light, NULL, (float)(rand() % 360));
    }
}

Outcome JointMotion::OnBitmapFlash()
{
    if (o->SubType <= 3 || o->SubType == 5)
    {
        HandleFlashWhenSubTypeAtMost3OrSubTypeIs5();
    }
    else if (o->SubType == 4)
    {
        if (o->Target == NULL)
        {
            o->Live = false;
            return Outcome::Done;
        }
        o->Live = o->Target->Live;
        VectorCopy(o->Target->Position, o->Position);

        if (o->LifeTime < 15)
        {
            VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
        }
    }
    else if (o->SubType == 6)
    {
        int fr = rand() % 5 - 2;
        //			o->Direction[0] += (fr) * FPS_ANIMATION_FACTOR;
        o->Direction[1] += (fr)*FPS_ANIMATION_FACTOR;
        o->Direction[2] -= (10.f) * FPS_ANIMATION_FACTOR;

        AngleMatrix(o->Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);

        if ((o->Weapon - o->LifeTime) < 10)
        {
            CreateParticleFpsChecked(BITMAP_EXPLOTION + 1, o->StartPosition, o->Angle, o->Light, 0, 3.f);
            o->Scale = 100.f;
        }
        else
        {
            o->Scale = 40.f;
        }

        float height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] <= height)
        {
            vec3_t tPos;
            VectorCopy(o->Position, tPos);
            CreateJointFpsChecked(BITMAP_JOINT_THUNDER, o->Position, o->Position, o->Angle, 4, NULL, 60.f);
            Vector(1.f, 1.f, 1.f, Light);
            if (o->Direction[2] <= 0)
                o->Direction[2] = sinf(o->Velocity) * 20.f;
            o->Position[2] = height + 5.f;

            tPos[2] = o->Position[2] + 30.f;
            CreateParticleFpsChecked(BITMAP_ADV_SMOKE + 1, tPos, o->Angle, o->Light, 2, 3.f);
        }

        CreateTailAxis(o, Matrix, 1);

        if (o->LifeTime < (o->Weapon / 2))
        {
            VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
        }
    }
    return Outcome::Done;
}
}

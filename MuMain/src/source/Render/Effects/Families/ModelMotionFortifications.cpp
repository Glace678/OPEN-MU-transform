// 职责：处理该视觉族的出生或固定步动作。
// 入口：Fortifications。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/EffectPresentation.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/TickEmissions.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/EffectRegistry.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/MainScene.h"
#include "ModelMotion.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelMotion::OnModelWoosistone()
{
    if (o->SubType == 1)
    {
        o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

        o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        if (o->Position[2] + o->Direction[2] <= Height)
        {
            o->Position[2] = Height;
            o->HeadAngle[0] *= pow(0.6f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[1] *= pow(0.6f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[2] += (1.0f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            if (o->HeadAngle[2] < 0.5f)
                o->HeadAngle[2] = 0;

            o->Alpha -= (0.1f) * FPS_ANIMATION_FACTOR;
        }
    }
    else
    {
        o->Direction[2] -= (2.0f) * FPS_ANIMATION_FACTOR;
        CheckTargetRange(o);
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelGate()
{
    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    VectorScale(o->Direction, 0.9f, o->Direction);
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 1)
    {
        VectorScale(o->Direction, 1.1f, o->Direction);
    }

    o->Gravity -= (4.f) * FPS_ANIMATION_FACTOR;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.5f;
        o->LifeTime -= (5) * FPS_ANIMATION_FACTOR;
        o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
    }
    else
        o->Angle[0] -= (o->Scale * 16.f) * FPS_ANIMATION_FACTOR;

    if (Render::Effects::VisualChance(10))
    {
        CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, Light);
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelStoneCoffin()
{
    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    VectorScale(o->Direction, 0.9f, o->Direction);
    o->Position[2] += (o->Gravity) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 1)
    {
        VectorScale(o->Direction, 1.1f, o->Direction);
    }

    o->Gravity -= (3.f) * FPS_ANIMATION_FACTOR;
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.2f;
        o->LifeTime -= (5) * FPS_ANIMATION_FACTOR;
        o->Angle[0] -= (o->Scale * 128.f) * FPS_ANIMATION_FACTOR;
    }
    else
        o->Angle[0] -= (o->Scale * 16.f) * FPS_ANIMATION_FACTOR;

    o->Alpha = o->LifeTime / 10.f;
    if (Render::Effects::VisualChance(10))
    {
        CreateParticleFpsChecked(BITMAP_SMOKE + 1, Position, o->Angle, Light);
    }
    return Outcome::Done;

    if (o->SubType <= 1)
    {
        o->Scale += (o->Velocity) * FPS_ANIMATION_FACTOR;
        o->Velocity += (0.02f) * FPS_ANIMATION_FACTOR;
        if (o->LifeTime < 7)
        {
            o->BlendMeshLight *= pow(1.0f / (1.8f), FPS_ANIMATION_FACTOR);
        }
    }
    else if (o->SubType == 2)
    {
        o->Scale += (o->Velocity) * FPS_ANIMATION_FACTOR;
        o->Velocity -= (0.06f) * FPS_ANIMATION_FACTOR;
        if (o->LifeTime < 8)
        {
            o->BlendMeshLight *= pow(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
        }
    }
    else
    {
        o->Scale += (o->Velocity) * FPS_ANIMATION_FACTOR;
        o->Velocity += (0.04f) * FPS_ANIMATION_FACTOR;
        if (o->LifeTime < 8)
        {
            o->BlendMeshLight *= pow(1.0f / (1.8f), FPS_ANIMATION_FACTOR);
        }
    }
    return Outcome::Done;
}
}

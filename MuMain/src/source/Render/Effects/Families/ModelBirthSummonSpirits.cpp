// 职责：处理该视觉族的出生或固定步动作。
// 入口：SummonSpirits。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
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
#include "ModelBirth.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelBirth::OnBitmapFireCursedlich()
{
    if (o->SubType == 0)
    {
        o->BlendMesh = -2;
        o->LifeTime  = 10;
        o->Scale     = 0.7f;
        VectorCopy(Position, o->Position);
        Vector(0.f, 0.f, 0.f, o->Direction);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 50;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 20;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 10;
    }
    else if (o->SubType == 12)
    {
        o->LifeTime = 20;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerWristringEffect()
{
    o->BlendMesh = -2;
    o->LifeTime  = 100;
    o->Scale     = 0.7f;
    VectorCopy(Position, o->Position);
    Vector(0.f, 0.f, 0.f, o->Direction);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerEquipHeadSahamutt()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 100;
        o->Scale    = 0.8f;
        Vector(0.f, 0.f, 0.f, o->Direction);
        o->Alpha        = 0.0f;
        OBJECT* pObject = o->Owner;
        o->Position[0]  = pObject->Position[0] + cosf(WorldTime * 0.003f) * 40.0f;
        o->Position[1]  = pObject->Position[1] + sinf(WorldTime * 0.003f) * 40.0f;
        o->Position[2]  = pObject->Position[2] + (sinf(WorldTime * 0.0010f) + 2.0f) * 80.0f - 60.0f;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 100000;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerEquipHeadNeil()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 100;
        o->Scale    = 0.8f;
        o->Alpha    = 0.0f;
        Vector(0.f, 0.f, 0.f, o->Direction);
        OBJECT* pObject = o->Owner;
        o->Position[0]  = pObject->Position[0] + cosf(WorldTime * 0.003f) * 40.0f;
        o->Position[1]  = pObject->Position[1] + sinf(WorldTime * 0.003f) * 40.0f;
        o->Position[2]  = pObject->Position[2] + (sinf(WorldTime * 0.0010f) + 2.0f) * 80.0f - 60.0f;
        CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 15, o, 40.0f, -1, 0, 0);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 100000;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerEquipHeadLagul()
{
    {
        o->LifeTime = 100;
        o->Scale    = 0.8f;
        Vector(0.f, 0.f, 0.f, o->Direction);
        o->Alpha        = 0.0f;
        OBJECT* pObject = o->Owner;
        o->Position[0]  = pObject->Position[0] + cosf(WorldTime * 0.003f) * 40.0f;
        o->Position[1]  = pObject->Position[1] + sinf(WorldTime * 0.003f) * 40.0f;
        o->Position[2]  = pObject->Position[2] + (sinf(WorldTime * 0.0010f) + 2.0f) * 80.0f - 60.0f;
        CreateJoint(MODEL_SPEARSKILL, o->Position, o->Position, o->Angle, 17, o, 40.0f, -1, 0, 0);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerCastingEffect1()
{
    {
        o->LifeTime = 40;
        if (o->SubType == 0)
            o->Scale = 1.0f;
        o->Alpha = 1.0f;
        Vector(0.f, 0.f, 0.f, o->Direction);
        o->BlendMesh      = 0;
        o->BlendMeshLight = 0.0f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerCastingEffect4()
{
    o->LifeTime = 25;
    o->Scale    = 1.0f;
    o->Alpha    = 1.0f;
    Vector(0.f, 0.f, 0.f, o->Direction);
    o->BlendMesh      = 0;
    o->BlendMeshLight = 0.0f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerSummonSahamutt()
{
    o->LifeTime = 80;
    if (o->SubType == 2)
        o->Scale = 0.7f;
    else if (o->SubType == 1)
        o->Scale = 0.5f;
    else if (o->SubType == 0)
        o->Scale = 0.35f;
    o->Alpha    = 0.0f;
    o->Velocity = 0.5f;

    VectorCopy(Light, o->HeadTargetAngle);
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerSummonNeil()
{
    o->LifeTime = 80;
    o->Scale    = 1.0f;
    o->Alpha    = 0.0f;
    o->Velocity = 0.35f;
    o->Skill    = 0;
    o->Position[2] += (10.0f) * FPS_ANIMATION_FACTOR;

    VectorCopy(Light, o->HeadTargetAngle);
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummonerSummonLagul()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 160;
        o->Scale    = 1.0f;
        o->Velocity = 0.5f;
        VectorCopy(Position, o->HeadTargetAngle);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 160;
        o->Alpha    = 0.0f;
        if (lease->stamp.kind == Render::Effects::AttachmentKind::Joint)
        {
            BindJointTarget(reinterpret_cast<JOINT*>(o->Owner), o);
        }
        BindEffectOwner(o, nullptr);

        for (int i = 48; i <= 53; ++i)
        {
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, i, o, 10.f);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelAliceDrainLife()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 70;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelAliceBuffskillEffect()
{
    {
        if (o->SubType == 0 || o->SubType == 1 || o->SubType == 2)
        {
            o->LifeTime = 34;
            o->Position[2] += (100) * FPS_ANIMATION_FACTOR;
            VectorCopy(Light, o->Light);
            o->AlphaEnable    = true;
            o->Alpha          = 0.f;
            o->BlendMeshLight = 0.f;
            o->Angle[2]       = 0.f;
            o->Scale          = 0.1f;
        }
        else if (o->SubType == 3 || o->SubType == 4)
        {
            o->LifeTime = 100;

            if (o->SubType == 3)
            {
                o->Scale = 1.5f;
            }
            else if (o->SubType == 4)
            {
                o->Scale = 1.f;
            }
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelAliceBuffskillEffect2()
{
    {
        o->LifeTime = 35;
        o->Position[2] += (100) * FPS_ANIMATION_FACTOR;
        VectorCopy(Light, o->Light);
        o->AlphaEnable    = true;
        o->Alpha          = 0.f;
        o->BlendMeshLight = 0.f;
        o->Angle[2]       = 0.f;
        o->Scale          = 0.15f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSummon()
{
    {
        o->LifeTime  = 60;
        o->BlendMesh = 0;
        if (o->SubType == 0)
            o->Scale = 0.7f;
        else
            o->Scale = 1.2f;
        o->Angle[2] += (rand() % 360) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}
}

// 职责：处理该视觉族的出生或固定步动作。
// 入口：HomingProjectiles。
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
Outcome ModelBirth::OnModelDragon()
{
    {
        o->CollisionRange = true;
        o->Kind           = 0;
        o->Timer          = 0.0f;

        o->Velocity = 1.0f;
        o->Angle[1] = 0.0f;
        o->LifeTime = 1000;
        o->Gravity  = 1.0f;
        o->Distance = 1.0f;
        o->Position[2] += 3400.f;
        Vector(0.f, -35.0f, 0.f, o->Direction);
        VectorCopy(o->Position, o->StartPosition);
        Vector(1.0f, 1.0f, 1.0f, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSpear()
{
    o->Angle[0] = o->Angle[1] = o->Angle[2] = 0.0f;
    o->LifeTime                             = 5;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSpearskill()
{
    o->LifeTime     = 20;
    o->Scale        = 1.5f;
    o->Direction[0] = 5.0f * sinf(o->Angle[2] * Q_PI / 180.0f);
    o->Direction[1] = -5.0f * cosf(o->Angle[2] * Q_PI / 180.0f);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelTail()
{
    o->BlendMesh = -2;
    o->LifeTime  = 6;
    o->Scale     = 1.f;
    o->Gravity   = 80.f;
    Vector(0.5f, 0.5f, 0.5f, o->Light);
    Vector(0.f, 0.f, 45.f, o->Angle);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPiercing()
{
    o->LifeTime       = 100;
    o->BlendMesh      = 0;
    o->BlendMeshLight = 1.f;
    o->Gravity        = 0;

    switch (o->SubType)
    {
        case 0: {
            o->Scale = 12.f;
            VectorCopy(o->Owner->Position, o->StartPosition);
        }
        break;
        case 1:
            o->HiddenMesh = 0;
            o->Scale      = 24.f;
            break;
        case 2:
            o->HiddenMesh = 0;
            o->Scale      = 12.f;
            o->LifeTime   = 10;
            break;
        case 3: {
            o->Scale = 10.f;
            Vector(0.9f, 0.4f, 0.6f, o->Light);
            VectorCopy(o->Owner->Position, o->StartPosition);
        }
        break;
    }

    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 0, o, o->Scale, 30, SubType);
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 1, o, o->Scale, 30, SubType);
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 2, o, o->Scale, 30, SubType);
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 3, o, o->Scale, 30, SubType);
    PlayBuffer(SOUND_FLASH);
    o->Scale = 1.f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPiercing1()
{
    o->Velocity = 1.f;
    o->LifeTime = 30;
    AngleMatrix(o->Angle, Matrix);
    Vector(-10.f, -60.f, 135.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

    o->Scale        = 0.8f;
    o->Direction[1] = -70.f;

    CreateEffect(MODEL_PIERCING, o->Position, o->Angle, o->Light, SubType, o);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPiercing2()
{
    o->Scale = 2.0f;
    if (o->SubType == 1)
        o->LifeTime = 6;
    else if (o->SubType == 2)
    {
        o->Scale    = 3.0f;
        o->LifeTime = 10;
    }
    else
        o->LifeTime = 10;
    o->BlendMesh = -2;
    Vector(0.f, -60.f, 0.f, o->Direction);
    VectorCopy(o->Position, o->StartPosition);
    o->Position[2] += (130.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPierPart()
{
    if (o->SubType == 0)
    {
        o->LifeTime   = 20;
        o->Gravity    = 2.f;
        o->Velocity   = 10.f;
        o->HiddenMesh = 1;
        o->Scale      = 1.2f;
        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(0.f, -26.f, 0.f, o->Direction);
        VectorCopy(Light, o->StartPosition);
        VectorCopy(o->Angle, o->HeadAngle);
        Vector(0.f, 0.f, Angle[2], o->Angle);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime   = o->Owner->LifeTime;
        o->HiddenMesh = 0;
        o->Scale      = 0.5f;
        o->Alpha      = (float)((20 - o->LifeTime) / 5.f);
        Vector(0.f, 0.f, 0.f, o->Direction);

        CreateParticle(BITMAP_FIRE + 1, o->Position, o->Angle, o->Light, 0, 1.f, o);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime   = 20;
        o->Velocity   = 50.f;
        o->HiddenMesh = -2;
        o->Position[2] -= (20.f) * FPS_ANIMATION_FACTOR;

        Vector(0.f, -40.f, 0.f, o->Direction);
        VectorCopy(o->Angle, o->HeadAngle);
        Vector(0.f, 0.f, Angle[2], o->Angle);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowTankerHit()
{
    {
        o->LifeTime = 100;
        o->Scale    = 1.0f;

        Vector(1.f, 1.f, 1.f, o->Light);

        VectorCopy(Angle, o->m_vDeadPosition);
        VectorCopy(Position, o->StartPosition);

        if (o->SubType == 0)
        {
            Vector(40.f, 0.f, 90.f, o->Angle);
            Vector(0.0f, -80.0f, 0.0f, o->Direction);
        }
        else if (o->SubType == 1)
        {
            Vector(40.f, 0.f, -90.f, o->Angle);
            Vector(0.0f, -80.0f, 0.0f, o->Direction);
        }
        else if (o->SubType == 2)
        {
            Vector(40.f, 0.f, 0.f, o->Angle);
            Vector(0.0f, -80.0f, 0.0f, o->Direction);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillJavelin()
{
    {
        o->LifeTime = 35;
        o->Gravity  = 2.f;
        o->Velocity = 10.f;
        o->Scale    = 1.2f;

        Vector(0.f, -5.f, 0.f, o->Direction);
        VectorCopy(o->Angle, o->HeadAngle);
        VectorCopy(o->Owner->Position, o->StartPosition);
        o->Position[2] += (150.f) * FPS_ANIMATION_FACTOR;

        float Ang = rand() % 80 + 10;

        o->HeadAngle[2] += (o->SubType * Ang - Ang) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelProjectile()
{
    {
        o->LifeTime = 50;
        o->Gravity  = 0.0f;
        o->Velocity = 70.0f;
        VectorCopy(Position, o->StartPosition);
    }
    return Outcome::Done;
}
}

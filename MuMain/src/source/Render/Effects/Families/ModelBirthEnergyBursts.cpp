// 职责：处理该视觉族的出生或固定步动作。
// 入口：EnergyBursts。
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
Outcome ModelBirth::OnBitmapSpark1()
{
    o->LifeTime = 10;

    //o->Position[2] += 100.f;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapBossLaser()
{
    o->LifeTime = 20;
    switch (Type)
    {
        case BITMAP_BOSS_LASER:
            Vector(0.5f, 0.7f, 1.f, o->Light);
            Vector(0.f, -50.f, 0.f, p1);
            o->Scale = 16.f;

            if (SubType == 1)
            {
                Vector(0.f, -50.f, 0.f, p1);
                o->Scale = 3.0f;
                Vector(1.0f, 1.0f, 1.0f, o->Light);
            }
            else if (SubType == 2)
            {
                o->LifeTime = 35;
                Vector(0.f, -50.f, 0.f, p1);
                o->Scale = 2.5f;
                Vector(1.0f, 1.0f, 1.0f, o->Light);
            }
            break;
        case BITMAP_BOSS_LASER + 1:
            Vector(1.f, 0.4f, 0.2f, o->Light);
            Vector(0.f, -50.f, 0.f, p1);
            o->Scale = 16.f;
            break;
        case BITMAP_BOSS_LASER + 2:
            Vector(1.f, 0.4f, 0.2f, o->Light);
            Vector(0.f, -15.f, 0.f, p1);
            o->Scale = 5.f;
            break;
    }

    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, o->Direction);
    if (o->Owner == &Hero->Object)
    {
        VectorCopy(o->Position, Position);
        Vector(0.f, -150.f, 0.f, p1);
        AngleMatrix(o->Angle, Matrix);
        vec3_t Direction;
        VectorRotate(p1, Matrix, Direction);
        int Number = 4;
        for (int j = 0; j < Number; j++)
        {
            VectorAdd(Position, Direction, Position);
            AttackCharacterRange(o->Skill, Position, 150.f, o->Weapon, o->PKKey);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapSpark2()
{
    o->LifeTime = 100;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWave()
{
    o->BlendMesh      = 0;
    o->BlendMeshLight = 1.5f;
    o->Scale          = 0.5f;
    o->LifeTime       = 15;
    o->Position[2] -= (15.f) * FPS_ANIMATION_FACTOR;

    Vector(1.f, 1.f, 1.f, o->Light);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillBlast()
{
    o->LifeTime  = 30;
    o->BlendMesh = 0;
    o->Scale     = (float)(rand() % 8 + 10) * 0.1f;
    o->Position[0] += (float)(rand() % 100 + 200);
    o->Position[1] += (float)(rand() % 100 - 50);
    o->Position[2] += (float)(rand() % 500 + 300);
    Vector(0.f, 0.f, -50.f - rand() % 50, o->Direction);
    Vector(0.f, 20.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->EyeLeft);
    CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 5, o, 100.f);
    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWaveForce()
{
    o->BlendMesh      = -2;
    o->Scale          = 0.9f;
    o->Velocity       = 0.5f;
    o->LifeTime       = 12;
    o->Skill          = 0;
    o->PKKey          = -1;
    o->Scale          = PKKey / 100.f;
    o->BlendMeshLight = 0.1f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelLaser()
{
    if (o->SubType == 0 || o->SubType == 3)
    {
        o->LifeTime       = 1;
        o->BlendMesh      = 0;
        o->BlendMeshLight = o->Light[0];
        o->Scale          = 1.3f;
        o->RenderType     = RENDER_DARK;
    }
    else
    {
        o->LifeTime       = 30;
        o->Velocity       = 1.f;
        o->BlendMesh      = 0;
        o->BlendMeshLight = 1.f;
        o->Scale          = 1.3f;
        o->RenderType     = RENDER_DARK;

        o->Position[2] += (150.f) * FPS_ANIMATION_FACTOR;
        Vector(0.f, -1.f, 0.f, o->Direction);
        Vector(1.f, 0.f, 0.f, o->Light);
        Vector(30.f, 0.f, Angle[2], o->Angle);

        CreateJoint(BITMAP_JOINT_FORCE, o->Position, o->Position, o->Angle, 1, o, 180.f);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillWheel1()
{
    o->LifeTime = 5;
    CharacterMachine->PacketSerial++;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillWheel2()
{
    o->LifeTime = 25;  //
    o->Weapon   = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapSwordForce()
{
    o->LifeTime = 30;
    if (o->SubType == 0 || o->SubType == 1)
        Vector(0.8f, 0.8f, 0.8f, o->Light);
    Vector(0.f, 0.f, Angle[2] + 45.f, o->HeadAngle);
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCombo()
{
    o->LifeTime       = 20;
    o->Gravity        = 0.1f;
    o->BlendMesh      = -2;
    o->BlendMeshLight = 1.f;
    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->StartPosition);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 0)
    {
        for (int j = 0; j < 60; ++j)
        {
            CreateJoint(BITMAP_LIGHT, o->Position, o->Position, o->Angle, 0, NULL, (float)(rand() % 40 + 70));
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWaves()
{
    o->LifeTime       = 20;
    o->Gravity        = 0.1f;
    o->BlendMesh      = -2;
    o->BlendMeshLight = 1.f;
    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->StartPosition);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 0)
    {
        for (int j = 0; j < 60; ++j)
        {
            CreateJoint(BITMAP_LIGHT, o->Position, o->Position, o->Angle, 0, NULL, (float)(rand() % 40 + 70));
        }
    }
    else if (o->SubType == 1)
    {
        o->LifeTime   = 15;
        o->RenderType = RENDER_NODEPTH;
        o->Position[2] += (80.f) * FPS_ANIMATION_FACTOR;
        o->Scale   = 0.1f + rand() % 50 / 100.f;
        o->Gravity = 0.01f;

        o->Angle[0] = 90.f;
        o->Angle[2] = Angle[2];

        for (int j = 0; j < 2; ++j)
        {
            CreateJoint(BITMAP_PIERCING, o->Position, o->Position, o->Angle, 0, NULL, (float)(rand() % 40 + 70));
        }

        o->Position[0] += (rand() % 100 - 50.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 100 - 50.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2 || o->SubType == 3 || o->SubType == 4)
    {
        o->LifeTime = 15;
        o->PKKey    = -1;
        o->Scale    = PKKey * 0.05f;
        o->Gravity  = 0.01f;
        o->Position[2] -= (50.f) * FPS_ANIMATION_FACTOR;

        o->Angle[0] = 90.f;
        o->Angle[2] = Angle[2];
    }
    else if (o->SubType == 5 || o->SubType == 6)
    {
        o->LifeTime = 10;
        o->PKKey    = -1;
        o->Scale    = PKKey * 0.05f;
        o->Gravity  = 0.08f;
        o->Position[2] -= (50.f) * FPS_ANIMATION_FACTOR;

        o->Angle[0] = -90.f;
        o->Angle[2] = Angle[2];
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFlareForce()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 0;
        if (o->Owner != NULL)
        {
            CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 1, o->Owner, 100.f);
            CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 0, o->Owner, 250.f);
            CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 2, o->Owner, 100.f);
            CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 3, o->Owner, 100.f);
            CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 4, o->Owner, 100.f);
        }
    }
    else if (o->SubType == 1)
    {
        CreateJoint(BITMAP_FLARE_FORCE, o->Position, o->Position, o->Angle, 5, o->Owner, 20.f, PKKey, SkillIndex);
        CreateJoint(BITMAP_FLARE_FORCE, o->Position, o->Position, o->Angle, 6, o->Owner, 20.f, PKKey, SkillIndex);
        CreateJoint(BITMAP_FLARE_FORCE, o->Position, o->Position, o->Angle, 7, o->Owner, 20.f, PKKey, SkillIndex);
    }
    else if (o->SubType >= 2 && o->SubType <= 4)
    {
        CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 8 + (o->SubType - 2), o->Owner,
                    100.f);  // 8, 9, 10
        CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 0, o->Owner, 150.f);
    }
    else if (o->SubType >= 5 && o->SubType <= 7)
    {
        CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 11 + (o->SubType - 5), o->Owner,
                    100.f);  // 12, 13, 14
        CreateJoint(BITMAP_FLARE_FORCE, Position, Position, Angle, 1, o->Owner, 100.f);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFlare()
{
    if (SubType == 1 || SubType == 2)
    {
        o->LifeTime = 30;
    }
    else if (SubType == 3)
    {
        o->LifeTime = 60;
    }
    else
    {
        o->LifeTime = 30;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSwordForce()
{
    o->Velocity = 0.25f;
    if (o->SubType == 0 || o->SubType == 2)
    {
        o->LifeTime = 15;
        o->Scale    = 0.f;

        o->Position[2] += (100.f) * FPS_ANIMATION_FACTOR;
        Vector(0.f, -10.f, 0.f, o->Direction);
    }
    else if (o->SubType == 1 || o->SubType == 3)
    {
        o->LifeTime = 5;
        o->Scale    = 3.5f;
    }
    o->BlendMesh      = 0;
    o->BlendMeshLight = 1.0f;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapSwordEffectMono()
{
    {
        o->LifeTime = 15;
        VectorCopy(Light, o->Light);
        o->Scale = Scale;
    }
    return Outcome::Done;
}
}

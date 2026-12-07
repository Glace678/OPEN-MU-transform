// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlameAndWater。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "VariantTable.h"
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
#include "ModelBirth.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelBirth::OnBitmapFire1()
{
    o->LifeTime = 10;
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, -60.f, 0.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR) o->Position[2] +=
        (130.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFlame()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 40;
        o->Weapon   = CharacterMachine->PacketSerial;
    }
    else if (o->SubType == 1 || o->SubType == 2)
    {
        o->LifeTime = 10;
        Vector(0.f, 0.f, 0.f, o->Angle);
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 15;
    }
    else if (o->SubType == 4)
    {
        o->Scale    = 0.01f;
        o->LifeTime = 10;
        Vector(0.f, 0.f, 0.f, o->Angle);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 20;
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = 40;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelRaklionBossCrackeffect()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 40;
        o->Scale    = Scale + 1.f;
        o->Position[2] += (30.f) * FPS_ANIMATION_FACTOR;
        o->Angle[2] = rand() % 360;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelRaklionBossMagic()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 35;
        o->Scale    = Scale;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapFireHik2Mono()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 60;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 20;
        Vector(0.f, 0.f, 0.f, o->Angle);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapCloud()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 60;
        o->Scale    = Scale;
        o->Angle[2] = (float)(rand() % 360);
    }
    return Outcome::Done;
}

void ModelBirth::HandleSkillInfernoVariant10()
{
    o->LifeTime       = 12;
    o->HiddenMesh     = SkillIndex;
    o->Skill          = 0;
    o->PKKey          = -1;
    o->Distance       = PKKey;
    o->Scale          = PKKey / 100.f;
    o->BlendMeshLight = 0.1f;
}

void ModelBirth::HandleSkillInfernoVariant9()
{
    o->LifeTime = 13;
    Vector(0.1f, 1.0f, 0.2f, o->Light);
    o->Scale          = 0.45f;
    o->BlendMeshLight = 0.1f;
    o->Gravity        = 2.0f;
}

void ModelBirth::HandleSkillInfernoWhenOwnerIsHerObjectAndSubTypeBefore2()
{
    o->Weapon = CharacterMachine->PacketSerial;

    AttackCharacterRange(o->Skill, o->Position, 400.f, o->Weapon, o->PKKey);
}

Outcome ModelBirth::SkillInfernoBySubtype_0()
{
    Vector(0.8f, 0.8f, 0.8f, o->Light);
    o->LifeTime = 15;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_1()
{
    Vector(1.0f, .5f, .2f, o->Light);
    o->LifeTime = 35;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_2()
{
    o->LifeTime       = 12;
    o->HiddenMesh     = SkillIndex;
    o->Skill          = 0;
    o->PKKey          = -1;
    o->Distance       = PKKey;
    o->Scale          = PKKey / 100.f;
    o->BlendMeshLight = 0.1f;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_8()
{
    o->LifeTime       = 12;
    o->HiddenMesh     = SkillIndex;
    o->Skill          = 0;
    o->PKKey          = -1;
    o->Distance       = PKKey;
    o->Scale          = PKKey / 100.f;
    o->BlendMeshLight = 0.1f;
    o->Velocity *= 4;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_3()
{
    Vector(0.8f, 0.8f, 0.8f, o->Light);
    o->LifeTime   = 4;
    o->HiddenMesh = 1;
    o->Scale      = 0.02f;
    o->Velocity   = 1.f;
    Vector(90.f, 0.f, 0.f, o->Angle);
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_4()
{
    Vector(0.8f, 0.8f, 0.8f, o->Light);
    o->LifeTime   = 35;
    o->HiddenMesh = 1;
    o->Scale      = 0.1f;
    o->Gravity    = 0.f;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_5()
{
    Vector(0.8f, 0.8f, 0.8f, o->Light);
    o->LifeTime = 15;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_6()
{
    o->LifeTime       = 5;
    o->HiddenMesh     = SkillIndex;
    o->Skill          = 0;
    o->PKKey          = -1;
    o->Distance       = PKKey;
    o->Scale          = PKKey / 100.f;
    o->Velocity       = 0.1f;
    o->BlendMeshLight = 0.1f;
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_9()
{
    {
        HandleSkillInfernoVariant9();
    }
    return Outcome::Resume;
}
Outcome ModelBirth::SkillInfernoBySubtype_10()
{
    {
        HandleSkillInfernoVariant10();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ModelBirth::*)()> variantsSkillInfernoBySubtype[] = {
    {0, &ModelBirth::SkillInfernoBySubtype_0}, {1, &ModelBirth::SkillInfernoBySubtype_1},
    {2, &ModelBirth::SkillInfernoBySubtype_2}, {8, &ModelBirth::SkillInfernoBySubtype_8},
    {3, &ModelBirth::SkillInfernoBySubtype_3}, {4, &ModelBirth::SkillInfernoBySubtype_4},
    {5, &ModelBirth::SkillInfernoBySubtype_5}, {6, &ModelBirth::SkillInfernoBySubtype_6},
    {9, &ModelBirth::SkillInfernoBySubtype_9}, {10, &ModelBirth::SkillInfernoBySubtype_10},
};
}
Outcome ModelBirth::OnModelSkillInferno()
{
    o->BlendMesh = -2;
    o->Scale     = 0.9f;
    o->Velocity  = 0.5f;
    {
        static constexpr auto index   = SortVariants(variantsSkillInfernoBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    if (o->Owner == &Hero->Object && o->SubType < 2)
    {
        HandleSkillInfernoWhenOwnerIsHerObjectAndSubTypeBefore2();
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelIce()
{
    switch (o->SubType)
    {
        case 0:
            o->LifeTime  = 50;
            o->Scale     = 0.8f;
            o->Velocity  = 1.f;
            o->Angle[0]  = 0.f;
            o->BlendMesh = 0;
            break;

        case 1:
        case 2:
            o->LifeTime       = 20;
            o->Scale          = 0.8f;
            o->Angle[0]       = -20.f;
            o->BlendMesh      = 0;
            o->BlendMeshLight = 0.5f;
            o->Gravity        = 5.f;
            Vector(0.f, 0.f, (float)(rand() % 360), o->HeadAngle);

            for (int i = 0; i < 3; ++i)
            {
                vec3_t Position;
                Vector(o->Position[0] + (float)(rand() % 64 - 32), o->Position[1] + (float)(rand() % 64 - 32),
                       o->Position[2] + (float)(rand() % 128 + 32), Position);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, o->Light);
            }
            Vector(0.4f, 0.3f, 0.2f, Light);
            AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);

            VectorCopy(o->Position, o->StartPosition);
            break;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWaterWave()
{
    o->BlendMesh      = -2;
    o->BlendMeshLight = 0.2f;
    o->Scale          = 0.4f;
    o->LifeTime       = 20;
    o->Gravity        = 120.f;
    o->Velocity       = -40.f;
    Vector(0.f, o->Velocity, 0.f, o->Direction);
    Vector(1.f, 1.f, 1.f, o->Light);
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Done;
}

void ModelBirth::HandleFireWhenSubTypeIs6()
{
    o->LifeTime   = 40;
    o->HiddenMesh = -2;
    o->Scale      = (float)(rand() % 8 + 15) * 0.1f;
    o->PKKey      = -1;
    o->Velocity   = PKKey;
    o->Position[0] += (float)(rand() % 100 + 200);
    o->Position[1] += (float)(rand() % 100 - 50);
    o->Position[2] += (float)(rand() % 300 + 500);
    Vector(0.f, 0.f, -50.f - rand() % 50, o->Direction);
    Vector(0.f, 20.f, 0.f, o->HeadAngle);

    CreateJoint(BITMAP_SMOKE, o->Position, o->Position, o->HeadAngle, 0, o, 100.f);
}

void ModelBirth::HandleFireWhenSubTypeIs8()
{
    o->LifeTime   = 40;
    o->HiddenMesh = -2;
    o->Scale      = (float)(rand() % 8 + 15) * 0.1f;
    o->PKKey      = -1;
    o->Velocity   = PKKey;
    //					o->Position[0] += rand()%100+200;
    //					o->Position[1] += rand()%100-50;
    o->Position[2] += (float)(rand() % 300 + 500);
    Vector(0.f, 0.f, -50.f - rand() % 50, o->Direction);
    Vector(0.f, (float)(5 + rand() % 5), 0.f, o->HeadAngle);

    CreateJoint(BITMAP_SMOKE, o->Position, o->Position, o->HeadAngle, 0, o, 60.f);
}

void ModelBirth::HandleFireWhenSubTypeIs7()
{
    o->LifeTime   = 40;
    o->HiddenMesh = -2;
    o->Scale      = (float)(rand() % 8 + 15) * 0.1f;
    o->PKKey      = -1;
    o->Velocity   = PKKey;
    o->Position[0] += (float)(rand() % 100 + 200);
    o->Position[1] += (float)(rand() % 100 - 50);
    o->Position[2] += (float)(rand() % 300 + 500);
    Vector(0.f, 0.f, -50.f - rand() % 50, o->Direction);
    Vector(0.f, 20.f, 0.f, o->HeadAngle);
}

Outcome ModelBirth::OnModelFire()
{
    o->BlendMesh = 1;
    if (o->SubType == 0)
    {
        o->LifeTime = 40;
        o->Scale    = (float)(rand() % 8 + 10) * 0.1f;
        o->Position[0] += 130.f + (float)(rand() % 32);
        o->Position[2] += 400.f;
        Vector(0.f, 0.f, -50.f, o->Direction);
        Vector(0.f, 20.f, 0.f, o->Angle);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 40;
        o->Scale    = (float)(rand() % 8 + 10) * 0.1f;
        Vector(0.f, 0.f, -50.f, o->Direction);
        //o->Angle[0] = -20.f;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 80;
        o->Scale    = 0.3f;
        Vector(0.f, -12.f, 0.f, o->Direction);
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 40;
        o->Scale    = (float)(rand() % 10 + 15) * 0.1f;
        o->Position[0] += 130.f + (float)(rand() % 32);
        o->Position[2] += 400.f;
        Vector(0.f, -(rand() % 20 + 10.f), -(rand() % 10 + 20.f), o->Direction);
        Vector(0.f, 20.f, 0.f, o->Angle);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 40;
        o->Gravity  = 5.f;
        Vector(0.f, -30.f, 0.f, o->Direction);
    }
    else if (o->SubType == 6)
    {
        HandleFireWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        HandleFireWhenSubTypeIs7();
    }
    else if (o->SubType == 8)
    {
        HandleFireWhenSubTypeIs8();
    }
    else if (o->SubType == 9)
    {
        o->BlendMeshLight = 0.f;
        o->LifeTime       = 600;
        o->Scale          = (float)(rand() % 10 + 20) * 0.13f;
        o->Position[0] += (130.f + rand() % 32) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (400.f + rand() % 32) * FPS_ANIMATION_FACTOR;
        Vector(0.f, -rand() % 5 - 8.0f, -10.f - rand() % 10, o->Direction);
        Vector(0.f, 0.f, 0.f, o->Angle);
    }
    else
    {
        o->LifeTime = 60;
        o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
        o->Position[2] += (120.f) * FPS_ANIMATION_FACTOR;
        Vector(0.f, -50.f, 0.f, o->Direction);
    }
    return Outcome::Done;
}

void ModelBirth::HandleIceSmallWhenTypeIsMODELICESMALL()
{
    o->BlendMesh      = 0;
    o->BlendMeshLight = 0.3f;
    Vector(0.f, (float)(rand() % 256 + 64) * 0.1f, 0.f, p1);
    o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 13)
    {
        Vector(0.f, (float)(rand() % 256 + 64) * 0.2, 0.f, p1);
        o->LifeTime = rand() % 16 + 32;
        o->Scale    = (float)(rand() % 4 + 15) * 0.05f;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p1, Matrix, o->Direction);
        o->Gravity = (float)(rand() % 16 + 28);
    }
    //						o->Scale += 50.f;
}

Outcome ModelBirth::OnModelIceSmall()
{
    if (o->Type == MODEL_BIG_STONE1 || o->Type == MODEL_BIG_STONE2)
    {
        Vector((float)(rand() % 128 - 64), (float)(rand() % 128 - 64), (float)(rand() % 180), p1);
        VectorAddScaled(o->Position, p1, o->Position, FPS_ANIMATION_FACTOR);
    }

    if (Type == MODEL_ICE_SMALL)
    {
        HandleIceSmallWhenTypeIsMODELICESMALL();
    }
    else if (Type == MODEL_EFFECT_SAPITRES_ATTACK_2)
    {
        o->BlendMesh      = 0;
        o->BlendMeshLight = 1.0f;
        Vector(0.f, (float)(rand() % 256 + 64) * 0.1f, 0.f, p1);
        o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (o->SubType == 1)
        {
            Vector(0.f, 0.f, 0.f, p1);
        }
        else
        {
            Vector(0.f, (float)(rand() % 256 + 64) * 0.1f, 0.f, p1);
        }
    }
    if (o->SubType == 13)
    {
        o->LifeTime = rand() % 16 + 100;
        o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p1, Matrix, o->Direction);
        o->Gravity = (float)(rand() % 16 + 8);
    }
    else if (Type == MODEL_EFFECT_SAPITRES_ATTACK_2 && o->SubType == 14)
    {
        o->LifeTime = rand() % 5 + 15;
        o->Angle[0] = (float)(rand() % 60 - 30);
        o->Angle[1] = (float)(rand() % 60 - 30);
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p1, Matrix, o->Direction);
        VectorNormalize(o->Direction);
        o->Gravity = 0.f;
    }
    else
    {
        o->LifeTime = rand() % 16 + 32;
        o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p1, Matrix, o->Direction);
        o->Gravity = (float)(rand() % 16 + 8);
    }
    return Outcome::Done;
}

Outcome ModelBirth::HandleEffectBrokenIce0WhenSubTypeIs0()
{
    o->Direction[0] = 0;
    o->Direction[1] = 0;
    o->Direction[2] = 0;

    o->LifeTime = rand() % 16 + 35;
    o->Scale    = (float)(rand() % 13 + 3) * 0.2f;
    o->Gravity  = (float)(rand() % 3 + 3);

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 128 + 64) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->HeadAngle);
    o->HeadAngle[2] += (25.0f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ModelBirth::OnModelEffectBrokenIce0()
{
    if (o->SubType == 0)
    {
        if (const auto result = HandleEffectBrokenIce0WhenSubTypeIs0(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 40;
        o->Scale    = Scale + (float)(rand() % 8 + 15) * 0.1f;
        Vector(0.f, 0.f, -60.f, o->Direction);
        Vector(0.f, 30.f, 0.f, o->HeadAngle);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 100;
        o->Scale    = Scale;
        o->Gravity  = 20.f + (float)(rand() % 20) * 0.5f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCloud()
{
    o->LifeTime  = 2;
    o->BlendMesh = 0;
    o->Scale     = 10.f;
    o->Position[1] += (200.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (190.f) * FPS_ANIMATION_FACTOR;
    o->LightEnable = false;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapBlizzard()
{
    {
        o->LifeTime = rand() % 15 + 15;
        o->Gravity  = -20.f;
        o->Velocity = (float)(rand() % 360);
        Vector(0.f, 0.f, 0.f, o->Light);

        int rangeX, rangeY, rangeZ;
        if (o->SubType == 1)
        {
            rangeX   = 300;
            rangeY   = 150;
            rangeZ   = 700;
            o->Scale = 0.5f;
            o->Gravity -= (rand() % 20 + 10) * FPS_ANIMATION_FACTOR;
        }
        else
        {
            rangeX   = 200;
            rangeY   = 100;
            rangeZ   = 500;
            o->Scale = 0.f;
        }

        o->Position[0] = o->Position[0] + rand() % rangeX - rangeY;
        o->Position[1] = o->Position[1] + rand() % rangeX - rangeY;
        o->Position[2] = o->Position[2] + 500.f;
        o->Position[0] += (100.f) * FPS_ANIMATION_FACTOR;

        VectorCopy(o->Position, o->StartPosition);
        PlayBuffer(SOUND_METEORITE01);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBlizzard()
{
    if (o->SubType == 0 || o->SubType == 2)
    {
        o->BlendMesh = -2;
        o->LifeTime  = rand() % 15 + 15;
        o->Gravity   = -20.f;
        o->Velocity  = (float)(rand() % 360);
        Vector(0.f, 0.f, 0.f, o->Light);

        int rangeX, rangeY, rangeZ;

        rangeX   = 300;
        rangeY   = 150;
        rangeZ   = 700;
        o->Scale = 0.5f;
        o->Gravity -= (rand() % 30 + 10) * FPS_ANIMATION_FACTOR;

        o->Position[0] = o->Position[0] + rand() % rangeX - rangeY;
        o->Position[1] = o->Position[1] + rand() % rangeX - rangeY;
        o->Position[2] = o->Position[2] + 600.f;
        o->Position[0] += (100.f) * FPS_ANIMATION_FACTOR;

        VectorCopy(o->Position, o->StartPosition);

        if (o->SubType == 2)
        {
            CreateJoint(BITMAP_JOINT_THUNDER + 1, o->Position, o->Position, o->Angle, 4, o, 60.f + rand() % 10);
            if (Render::Effects::VisualChance(2))
                CreateJoint(BITMAP_JOINT_THUNDER + 1, o->Position, o->Position, o->Angle, 4, o, 60.f + rand() % 10);
        }
    }
    else if (o->SubType == 1)
    {
        o->BlendMesh = -2;
        o->LifeTime  = 20;
        o->Velocity  = 0.f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelNightwater01()
{
    {
        o->LifeTime = 25;
        o->Alpha    = 1.f;
        o->Angle[2] = rand() % 360;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectFlameStrike()
{
    if (o->SubType == 0)
    {
        o->Alpha        = 0;
        o->LifeTime     = 35;
        o->Velocity     = Models[o->Owner->Type].Actions[PLAYER_SKILL_FLAMESTRIKE].PlaySpeed;
        o->AI           = 0;
        o->m_iAnimation = rand();
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStreamoficebreath()
{
    {
        const float LENSCALAR             = 50.0f;
        const float RANDOMOFFSET_ANGLE    = 5.0f;
        const float RANDOMOFFSET_SCALE    = 0.01f;
        const float RANDOMOFFSET_POSITION = 20.0f;
        const float RANDNUM               = ((float)((rand() % 2000) - 1000) * 0.001f);

        // 1. Set Value
        o->LifeTime = 17;
        o->Light[0] = 0.6f;
        o->Light[1] = 0.6f;
        o->Light[2] = 0.6f;

        // 2. Calculate Position
        vec3_t v3Len_, v3LenBasis_, v3PosBasis_;
        float  matRotation[3][4];

        Vector(0.0f, -1.0f, 0.0f, v3LenBasis_);
        AngleMatrix(o->Angle, matRotation);
        VectorRotate(v3LenBasis_, matRotation, v3Len_);

        v3PosBasis_[0] = o->Position[0] + (v3Len_[0] * LENSCALAR);
        v3PosBasis_[1] = o->Position[1] + (v3Len_[1] * LENSCALAR);
        v3PosBasis_[2] = o->Position[2] + (v3Len_[2] * LENSCALAR);

        VectorCopy(v3PosBasis_, o->StartPosition);
        // 3. Reality Position, Angle, Scaling
        for (INT i_ = 0; i_ < 4; ++i_)
        {
            vec3_t v3ResultAngle, v3ResultPos;
            float  fResultScale;
            float  fCurrentOffsetScale, fCurrentOffsetPos, fCurrentOffsetAngle;
            fCurrentOffsetScale = RANDOMOFFSET_SCALE * RANDNUM;
            fCurrentOffsetPos   = RANDOMOFFSET_POSITION * RANDNUM;
            fCurrentOffsetAngle = RANDOMOFFSET_ANGLE * RANDNUM;

            v3ResultPos[0] = v3PosBasis_[0] + fCurrentOffsetPos;
            v3ResultPos[1] = v3PosBasis_[1] + fCurrentOffsetPos;
            v3ResultPos[2] = v3PosBasis_[2] + fCurrentOffsetPos;

            v3ResultAngle[0] = o->Angle[0] + fCurrentOffsetAngle;
            v3ResultAngle[1] = o->Angle[1] + fCurrentOffsetAngle;
            v3ResultAngle[2] = o->Angle[2] + fCurrentOffsetAngle;

            fResultScale = o->Scale + fCurrentOffsetScale;

            CreateParticle(BITMAP_RAKLION_CLOUDS, v3ResultPos, v3ResultAngle, o->Light, 0, fResultScale);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModel1Streambreathfire()
{
    {
        o->LifeTime = 30;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelLavagiantFootprintR()
{
    {
        o->LifeTime = 200;
        VectorCopy(Position, o->Position);
        VectorCopy(Light, o->Light);
        o->Alpha       = 1.0f;
        o->Position[2] = 0.0f;
        o->m_dwTime    = timeGetTime();
        o->Scale       = o->Scale;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectFireHik3Mono()
{
    {
        int iRandNum = (rand() % 100);

        if (iRandNum > 20)
        {
            CreateParticle(BITMAP_FIRE_HIK3_MONO, o->Position, o->Angle, o->Light, 1, o->Scale);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapWaterfall4()
{
    {
        o->LifeTime = 80;
        o->Scale    = (rand() % 20 * 0.01f) + 0.1f;
        o->Angle[0] = (float)(rand() % 360);
        o->Distance = rand() % 10 + 5.0f;
        o->Timer    = (float)(rand() % 360);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapLava()
{
    {
        o->LifeTime = 999;
        VectorCopy(o->Owner->Position, o->StartPosition);
        o->Scale    = Scale;
        o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_DRAGONLORE].PlaySpeed;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelVolcanoOfMonk()
{
    {
        if (o->SubType == 1)
        {
            o->Scale = Scale;
            VectorCopy(Light, o->Light);
            VectorCopy(Position, o->Position);
            o->Position[2]                       = RequestTerrainHeight(o->Position[0], o->Position[1]);
            Models[o->Type].Actions[0].PlaySpeed = 0.1f;
            o->LifeTime                          = 100;
            o->Velocity                          = 0.6f;
            vec3_t vLight;
            Vector(1.0f, 1.0f, 1.0f, vLight);
            for (int cnt = 0; cnt < 4; ++cnt)
            {
                CreateEffect(MODEL_VOLCANO_STONE, o->Position, o->Angle, vLight, o->SubType, o, -1, 0, 0, 0, 1.0f);
            }
            CreateEffect(BITMAP_LIGHT_RED, o->Position, o->Angle, vLight, 3, o, -1, 0, 0, 0, 3.0f);
        }
        else if (o->SubType == 2 || o->SubType == 3)
        {
            o->LifeTime = 20 + rand() % 10;
            if (o->SubType == 3)
            {
                o->LifeTime = 30 + rand() % 20;
            }
            VectorCopy(Light, o->Light);
            VectorCopy(Position, o->Position);
        }
    }
    return Outcome::Done;
}
}

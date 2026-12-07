// 职责：处理该视觉族的出生或固定步动作。
// 入口：Archery。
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
Outcome ModelBirth::OnModelArrowAutoload()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 40;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 40;
            o->Scale    = 1.2f;
            Vector(1.0f, 0.8f, 0.2f, o->Light);
            VectorCopy(o->Light, o->Direction);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelInfinityArrow()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 40;
            CreateEffect(MODEL_INFINITY_ARROW, Owner->Position, o->Angle, o->Light, 1, Owner);
            CreateEffect(MODEL_INFINITY_ARROW1, Owner->Position, o->Angle, o->Light, 0, Owner);
            CreateEffect(MODEL_INFINITY_ARROW2, Owner->Position, o->Angle, o->Light, 0, Owner);
            CreateEffect(MODEL_INFINITY_ARROW3, Owner->Position, o->Angle, o->Light, 0, Owner);
            CreateEffect(MODEL_INFINITY_ARROW4, Owner->Position, o->Angle, o->Light, 0, Owner);
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 40;
            o->Scale    = 1.0f;
            Vector(1.f, 1.f, 1.f, o->Light);
            VectorCopy(o->Light, o->Direction);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelInfinityArrow1()
{
    {
        o->LifeTime = 40.f;
        o->Scale    = 1.f;
        Vector(1.f, 1.f, 1.f, o->Light);
        VectorCopy(o->Light, o->Direction);

        if (o->SubType == 1 || o->SubType == 2 || o->SubType == 3)
        {
            o->LifeTime = 60.0f;
            o->Scale    = 1.f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelIronRiderArrow()
{
    {
        o->LifeTime = 12;
        o->Scale    = 0.5f;
        o->Velocity = 70.f;
        Vector(0.8f, 1.0f, 0.8f, o->Light);

        vec3_t  vDir;
        vec34_t vMat;
        Vector(0.f, -1.f, 0.f, vDir);
        AngleMatrix(o->Angle, vMat);
        VectorRotate(vDir, vMat, o->Direction);
        CreateJoint(BITMAP_JOINT_HEALING, o->Position, o->Position, o->Angle, 14, o, 30.f);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelKentaurosArrow()
{
    {
        o->LifeTime = 34;
        o->Scale    = 0.7f;
        o->Velocity = 70.f;
        o->Alpha    = 0.f;
        Vector(1.0f, 1.0f, 1.0f, o->Light);
        /*
                                       vec3_t vDir;
                                       vec34_t vMat;
                                       Vector(0.f, -1.f, 0.f, vDir);
                                       AngleMatrix(o->Angle, vMat);
                                       VectorRotate(vDir, vMat, o->Direction);
                                       CreateJoint ( BITMAP_FLARE+1, o->Position, o->Position, o->Angle, 17, o, 15.f, 40 );
                                       */
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowsre06()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 30;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 40;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 30;
            VectorCopy(Position, o->Position);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowBestCrossbow()
{
    o->LifeTime  = 30;
    o->BlendMesh = -2;
    o->Scale     = 1.f;
    o->Position[2] += (130.f) * FPS_ANIMATION_FACTOR;
    Vector(0.f, -70.f, 0.f, o->Direction);
    VectorCopy(o->Position, o->EyeLeft);
    CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 5, o, 100.f);

    if (o->SubType != 0)
    {
        CreateEffect(MODEL_PIERCING, o->Position, o->Angle, o->Light, 0, o);
        o->AttackPoint[0] = 0;
        o->Kind           = 1;
    }

    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowDouble()
{
    o->LifeTime  = 30;
    o->BlendMesh = -2;
    o->Scale     = 1.f;
    o->Position[2] += (130.f) * FPS_ANIMATION_FACTOR;
    Vector(0.f, -70.f, 0.f, o->Direction);
    VectorCopy(o->Position, o->EyeLeft);
    CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 5, o, 100.f);

    if (o->SubType != 0)
    {
        CreateEffect(MODEL_PIERCING, o->Position, o->Angle, o->Light, 0, o);
        o->AttackPoint[0] = 0;
        o->Kind           = 1;
    }

    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowHoly()
{
    o->LifeTime  = 30;
    o->BlendMesh = -2;
    o->Scale     = 1.f;
    o->Position[2] += (130.f) * FPS_ANIMATION_FACTOR;

    Vector(0.f, -60.f, 0.f, o->Direction);
    AngleMatrix(o->Angle, Matrix);
    Vector(-10.f, -100.f, 15.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorCopy(o->Position, o->StartPosition);
    VectorAdd(o->StartPosition, p2, o->StartPosition);

    Vector(0.f, 0.f, o->Angle[2], Angle);

    if (o->SubType == 1)
    {
        for (int i = 0; i < 3; ++i)
        {
            if (i == 1)
                CreateJoint(BITMAP_FLARE, o->StartPosition, o->StartPosition, Angle, 25, o, 50.f, -1, 1);
            else
                CreateJoint(BITMAP_FLARE, o->StartPosition, o->StartPosition, Angle, 25, o, 50.f);
        }
    }
    else
    {
        for (int i = 0; i < 4; ++i)
        {
            if (i == 1)
                CreateJoint(BITMAP_FLARE, o->StartPosition, o->StartPosition, Angle, 11, o, 50.f, -1, 1);
            else
                CreateJoint(BITMAP_FLARE, o->StartPosition, o->StartPosition, Angle, 11, o, 50.f);
        }
    }

    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELDARKSCREAMOrTypeIsMODELDARKSCREAMFIRE()
{
    o->LifeTime     = 19;
    o->Scale        = 2.3f;
    o->Direction[1] = -35.f;
    //					o->Direction[1] = -5.f;
    if (Type == MODEL_DARK_SCREAM)
    {
        o->Scale       = 0.9f;
        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 3.f;
        vec3_t Light;
        Vector(0.0f, 1.0f, 0.0f, Light);
        if (SubType == 0)
        {
            CreateJoint(BITMAP_JOINT_FORCE, o->Position, o->Position, o->Angle, 7, o, 150.f, 40);
        }
        else if (SubType == 1)
        {
            CreateJoint(BITMAP_JOINT_FORCE, o->Position, o->Position, o->Angle, 20, o, 400.f, 40);
        }
        o->Position[2] += (20.f) * FPS_ANIMATION_FACTOR;
        vec3_t ap, P, dp;
        VectorCopy(o->Position, ap);
        Vector(0.f, -20.f, 0.f, P);
        AngleMatrix(o->Angle, o->Matrix);
        VectorRotate(P, o->Matrix, dp);
        VectorAdd(dp, o->Position, o->Position);
        CreateParticle(BITMAP_BLUE_BLUR, o->Position, o->Angle, Light, 1, 1.f);
    }
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWAndSubTypeIs3OrSubTypeIs4()
{
    o->LifeTime = 40;
    o->Scale    = 1.5f;
    o->Gravity  = (rand() % 100 + 50) / 15.f;
    VectorCopy(Hero->Object.Position, o->StartPosition);
    if (o->SubType == 3)
    {
        o->Direction[1] = -(rand() % 30 + 50.f);
        o->Angle[0]     = -(rand() % 20 + 45.f);
    }
    else
    {
        o->Direction[1] = -(rand() % 15 + 55.f);
        o->Angle[0]     = -10.f;
    }
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWRING()
{
    o->BlendMesh    = 0;
    o->Scale        = 1.0f;
    o->Direction[1] = -70.f;
    o->Angle[1]     = (float)(rand() % 360);
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 15, o, 50.f, 40);
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWTANKER()
{
    o->Angle[0] -= (18.0f) * FPS_ANIMATION_FACTOR;
    o->Scale        = 1.0f;
    o->Direction[1] = -42.0f;
    o->Direction[2] = 4.0f;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWWING()
{
    o->Scale        = 1.8f;
    o->Direction[1] = -50.f;
    o->Gravity      = -10.f;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELMULTISHOT1()
{
    o->LifeTime  = 16;
    o->BlendMesh = -2;
    o->Scale     = 0.f;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELMULTISHOT2()
{
    o->LifeTime  = 13;
    o->BlendMesh = -2;
    o->Scale     = 0.f;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELMULTISHOT3()
{
    o->LifeTime  = 12;
    o->BlendMesh = -2;
    o->Scale     = 0.f;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWSPARK()
{
    o->Scale        = 1.0f;
    o->Direction[1] = -70.f;
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 14, o, 50.f, 40);
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWDARKSTINGER()
{
    o->Scale        = 0.8f;
    o->Direction[1] = -70.f;
    o->LifeTime     = 30;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWGAMBLE()
{
    o->Scale        = 0.8f;
    o->Direction[1] = -70.f;
    o->LifeTime     = 30;
}

void ModelBirth::HandleMultiShot1WhenSubTypeIs2()
{
    CreateEffect(MODEL_PIERCING, o->Position, o->Angle, o->Light, 0, o);
    o->AttackPoint[0] = 0;
    o->Kind           = 1;
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELARROWNATUREAndSubTypeIs1()
{  //. 녹색 띠 생성
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 13, o, 20.f, 40);
}

void ModelBirth::HandleMultiShot1WhenTypeIsMODELLACEARROW()
{
    o->BlendMesh = 1;
    o->Angle[1]  = (float)(rand() % 360);
    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 12, o, 40.f, 80);
}

void ModelBirth::HandleMultiShot1OtherwiseTypeIsMODELARROWGAMBLE()
{
    o->Scale        = 0.8f;
    o->Direction[1] = -70.f;
}

void ModelBirth::SetArrowFlightProfile()
{
    if (Type == MODEL_ARROW_WING)
    {
        HandleMultiShot1WhenTypeIsMODELARROWWING();
    }
    else if (Type == MODEL_ARROW_TANKER)
    {
        HandleMultiShot1WhenTypeIsMODELARROWTANKER();
    }
    else if (Type == MODEL_MULTI_SHOT1)
    {
        HandleMultiShot1WhenTypeIsMODELMULTISHOT1();
    }
    else if (Type == MODEL_MULTI_SHOT2)
    {
        HandleMultiShot1WhenTypeIsMODELMULTISHOT2();
    }
    else if (Type == MODEL_MULTI_SHOT3)
    {
        HandleMultiShot1WhenTypeIsMODELMULTISHOT3();
    }
    else if (Type == MODEL_DARK_SCREAM || Type == MODEL_DARK_SCREAM_FIRE)
    {
        HandleMultiShot1WhenTypeIsMODELDARKSCREAMOrTypeIsMODELDARKSCREAMFIRE();
    }
    else if (Type == MODEL_ARROW_SPARK)
    {
        HandleMultiShot1WhenTypeIsMODELARROWSPARK();
    }
    else if (Type == MODEL_ARROW_DARKSTINGER)
    {
        HandleMultiShot1WhenTypeIsMODELARROWDARKSTINGER();
    }
    else if (Type == MODEL_ARROW_GAMBLE)
    {
        HandleMultiShot1WhenTypeIsMODELARROWGAMBLE();
    }
    else
    {
        HandleMultiShot1OtherwiseTypeIsMODELARROWGAMBLE();
    }
}

Outcome ModelBirth::OnModelMultiShot1()
{
    if (Type == MODEL_ARROW)
        o->BlendMesh = 1;
    else if (Type == MODEL_ARROW_NATURE)
        o->BlendMesh = -2;
    else if (Type == MODEL_ARROW_THUNDER || Type == MODEL_ARROW_LASER || Type == MODEL_ARROW_V ||
             Type == MODEL_ARROW_WING)
        o->BlendMesh = 0;

    o->Velocity = 1.f;
    o->LifeTime = 30;
    AngleMatrix(o->Angle, Matrix);
    Vector(-10.f, -60.f, 135.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorAdd(o->Position, p2, o->Position);
    SetArrowFlightProfile();

    if (o->SubType == 2)
    {
        HandleMultiShot1WhenSubTypeIs2();
    }
    //. Create Effect
    if (Type == MODEL_ARROW_NATURE && o->SubType == 1)
    {
        HandleMultiShot1WhenTypeIsMODELARROWNATUREAndSubTypeIs1();
    }

    if (Type == MODEL_ARROW && (o->SubType == 3 || o->SubType == 4))
    {
        HandleMultiShot1WhenTypeIsMODELARROWAndSubTypeIs3OrSubTypeIs4();
    }
    else if (Type == MODEL_LACEARROW)
    {
        HandleMultiShot1WhenTypeIsMODELLACEARROW();
    }
    else if (Type == MODEL_ARROW_RING)
    {
        HandleMultiShot1WhenTypeIsMODELARROWRING();
    }
    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowBomb()
{
    o->Velocity = 1.f;
    o->LifeTime = 30;
    AngleMatrix(o->Angle, Matrix);
    Vector(-10.f, -60.f, 135.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

    o->BlendMesh    = 0;
    o->Scale        = 1.f;
    o->Direction[1] = -30.f;
    o->Gravity      = -10.f;
    o->LifeTime     = 40;

    if (o->SubType == 2)
    {
        o->AttackPoint[0] = 0;
        o->Kind           = 1;
    }

    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapShotgun()
{
    {
        o->LifeTime = 10;
        o->Velocity = 1.f;
        Vector(0.f, -30.f, 0.f, o->Direction);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, -20.f, 50.f, p1);
        VectorRotate(p1, Matrix, p2);
        VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

        vec3_t Angle, Pos, p3;
        Vector(-20.f, -20.f, 60.f, p1);
        VectorRotate(p1, Matrix, p2);
        VectorAdd(Position, p2, Pos);
        VectorCopy(o->Angle, Angle);
        for (int i = 0; i < 20; ++i)
        {
            Angle[0] = o->Angle[0] + rand() % 20 + 5;
            Angle[1] += i * 18;
            CreateJoint(BITMAP_JOINT_SPARK, Pos, Pos, Angle, 1);
        }

        Vector(30.f, -20.f, 60.f, p3);
        VectorRotate(p3, Matrix, p2);
        VectorAdd(Position, p2, Pos);
        VectorCopy(o->Angle, Angle);

        for (int i = 0; i < 20; ++i)
        {
            Angle[0] = o->Angle[0] + rand() % 20 + 5;
            Angle[1] += i * 18;
            CreateJoint(BITMAP_JOINT_SPARK, Pos, Pos, Angle, 1);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowDrill()
{
    if (o->SubType == 0 || o->SubType == 2)
    {
        o->LifeTime  = 30;
        o->BlendMesh = -2;
        o->Scale     = 1.f;
        o->Gravity   = -10.f;
        o->Position[2] += (130.f) * FPS_ANIMATION_FACTOR;

        if (o->SubType != 0)
        {
            CreateEffect(MODEL_PIERCING, o->Position, o->Angle, o->Light, 0, o);
            o->AttackPoint[0] = 0;
            o->Kind           = 1;
        }

        Vector(0.f, -70.f, 0.f, o->Direction);
        VectorCopy(o->Position, o->EyeLeft);
        CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 5, o, 100.f);

        o->Weapon = CharacterMachine->PacketSerial;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelArrowImpact()
{
    o->Velocity     = 1.f;
    o->LifeTime     = 20;
    o->Scale        = 1.8f;
    o->BlendMesh    = -2;
    o->Direction[1] = -30.f;

    Vector(0.3f, 0.8f, 1.f, o->Light);

    AngleMatrix(o->Angle, Matrix);
    Vector(-10.f, -80.f, 200.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

    o->Angle[0] = -30.f;
    CreateJoint(BITMAP_FLASH, o->Position, o->Position, o->Angle, 4, o, 40.f, 50);

    o->Weapon = CharacterMachine->PacketSerial;
    return Outcome::Done;
}
}

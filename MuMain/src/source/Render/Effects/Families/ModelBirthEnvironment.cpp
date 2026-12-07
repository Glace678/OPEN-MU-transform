// 职责：处理该视觉族的出生或固定步动作。
// 入口：Environment。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "VariantTable.h"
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
Outcome ModelBirth::OnModelWarp3()
{
    o->LifeTime  = 0xffffff;
    o->BlendMesh = -2;
    o->Scale     = 0.6f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWarp2()
{
    {
        Vector(0.0f, 0.0f, 0.0f, o->Light);
        o->BlendMesh = -2;
        o->LifeTime  = 0xffffff;
        o->Scale     = 1.3f + (float)(rand() % 50) / 100.f;
        o->Gravity   = (float)(rand() % 80) / 10.f;
        o->Velocity  = (float)(rand() % 100) / 1000.f + 0.01f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelGhost()
{
    {
        o->Kind           = 0;
        o->BlendMeshLight = 1.0f;
        o->Velocity       = 1.0f;
        o->LifeTime       = 1000;
        o->Gravity        = 1.0f;
        o->Distance       = 1.0f;
        o->Position[2] += ((float)(rand() % 200) - 100.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 200) - 100.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += ((float)(rand() % 200) - 100.f) * FPS_ANIMATION_FACTOR;
        o->Angle[2] += ((float)(rand() % 360)) * FPS_ANIMATION_FACTOR;
        Vector(0.f, (float)(rand() % 8) * 0.1f - 5.0f, 0.f, o->Direction);
        o->Scale = o->Scale + (float)(rand() % 5) / 40.f;
        VectorCopy(o->Position, o->StartPosition);
        Vector(0.01f, 0.01f, 0.03f, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelTreeAttack()
{
    o->Position[2] += (20.0f) * FPS_ANIMATION_FACTOR;
    o->LifeTime    = 20;
    o->LightEnable = false;
    o->Scale       = 0.05f;
    return Outcome::Done;
}

Outcome ModelBirth::On9()
{
    o->LifeTime = 30;
    o->Scale    = (rand() % 3) / 10.f + 0.6f;
    o->Velocity = 10.f;
    o->PKKey    = 0;
    Vector(-0.1f, -0.1f, -0.5f, o->Direction);
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapSkull()
{
    o->LifeTime = 1000;
    if (1 == o->SubType)
    {
        o->LifeTime -= (60) * FPS_ANIMATION_FACTOR;
    }
    else if (2 == o->SubType)
    {
        o->LifeTime = 8;
        o->Position[2] += (150.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 20;
        o->Velocity = 2.f;
        Vector(0.f, -10.f, 0.f, o->Direction);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapLight()
{
    if (o->SubType == 0)
    {

        Vector(0.3f, 0.3f, 0.3f, o->Light);
        float fAngle  = 70.0f * Q_PI / 180.0f;
        float fAngle2 = 30.0f;  //( float)( rand() % 360);
        //float fSpeed = ( float)( 18 + rand() % 10);
        float fSpeed    = (float)(9 + rand() % 5) * 0.5f;
        o->Direction[0] = fSpeed * cosf(fAngle) * sinf(fAngle2 * Q_PI / 180.0f);
        o->Direction[1] = fSpeed * cosf(fAngle) * cosf(fAngle2 * Q_PI / 180.0f);
        o->Direction[2] = fSpeed * sinf(fAngle);
        o->Scale        = 3.f;

        o->LifeTime = 400;
    }
    else if (o->SubType == 1 || o->SubType == 2)
    {
        o->LifeTime = 1000;
        o->Velocity = 0.f;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 30;
        o->Velocity = 0.f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapShiny6()
{
    switch (o->SubType)
    {
        case 0:
            o->LifeTime = 24;
            break;
        case 1:
        case 2:
            o->LifeTime = 100;
            break;
        case 3:
            o->LifeTime   = 24;
            o->RenderType = RENDER_TYPE_ALPHA_BLEND_MINUS;
            break;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapPinLight()
{
    switch (o->SubType)
    {
        case 3:
        case 0:
            o->LifeTime = 40;
            break;
        case 1:
        case 2:
            o->LifeTime = 100;
            break;
        case 4: {
            o->Alpha    = 1.0f;
            o->LifeTime = 30;
            o->Scale += ((float)(rand() % 5) / 10.0f) * FPS_ANIMATION_FACTOR;
            o->Angle[1] = rand() % 360;
        }
        break;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStaffOfDestruction()
{
    o->LifeTime  = 30;
    o->BlendMesh = -2;
    o->Scale     = 1.f;
    o->Position[2] += (280.f) * FPS_ANIMATION_FACTOR;
    o->Angle[0] += (20.f) * FPS_ANIMATION_FACTOR;
    Vector(0.f, -80.f, -10.f, o->Direction);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBossAttack()
{
    o->LifeTime     = 50;
    o->Scale        = 0.8f;
    o->Velocity     = 1.f;
    o->Angle[0]     = 0.f;
    o->BlendMesh    = 0;
    o->Direction[1] = -50.f;
    o->Gravity      = -10.f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBigMeteo1()
{
    o->LifeTime = 100;
    o->Scale    = (float)(rand() % 10 + 4) * 0.1f;
    Vector(0.f, -15.f / o->Scale, -30.f / o->Scale, o->Direction);
    o->SubType = 1;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSaw()
{
    o->LifeTime = 10;
    o->Position[2] += (130.f) * FPS_ANIMATION_FACTOR;
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, -60.f, 0.f, p1);
    VectorRotate(p1, Matrix, o->Direction);
    return Outcome::Done;
}

Outcome ModelBirth::StormBySubtype_0()
{
    o->LifeTime  = 59;
    o->BlendMesh = 0;
    Vector(0.f, -10.f, 0.f, o->Direction);

    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
    o->Weapon      = CharacterMachine->PacketSerial++;
    return Outcome::Resume;
}
Outcome ModelBirth::StormBySubtype_1()
{
    o->LifeTime   = 30;
    o->HiddenMesh = -2;
    o->Scale      = 1.f;
    o->BlendMesh  = 0;
    Vector(0.f, 0.f, 0.f, o->Direction);
    return Outcome::Resume;
}
Outcome ModelBirth::StormBySubtype_2()
{
    o->LifeTime   = 59;
    o->HiddenMesh = -2;
    o->Scale      = 1.f;
    o->BlendMesh  = 0;
    Vector(0.f, -10.f, 0.f, o->Direction);
    Vector(1.f, 1.f, 1.f, o->Light);
    return Outcome::Resume;
}
Outcome ModelBirth::StormBySubtype_3()
{
    {
        o->LifeTime   = 60;
        o->HiddenMesh = -2;
        o->Scale      = 1.0f;

        if (o->SubType == 3)
        {
            Vector(0.f, -12.f, 0.f, o->Direction);
        }
        else if (o->SubType == 4)
        {
            Vector(7.f, -6.f, 0.f, o->Direction);
        }
        else if (o->SubType == 5)
        {
            Vector(-7.f, -6.f, 0.f, o->Direction);
        }
        else if (o->SubType == 6)
        {
            Vector(4.f, 5.f, 0.f, o->Direction);
        }
        else
        {
            Vector(-4.f, 5.f, 0.f, o->Direction);
        }
    }
    return Outcome::Resume;
}
Outcome ModelBirth::StormBySubtype_8()
{
    {
        o->LifeTime  = 100;
        o->BlendMesh = 0;
        o->Scale     = 2.0f;
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ModelBirth::*)()> variantsStormBySubtype[] = {
    {0, &ModelBirth::StormBySubtype_0}, {1, &ModelBirth::StormBySubtype_1}, {2, &ModelBirth::StormBySubtype_2},
    {3, &ModelBirth::StormBySubtype_3}, {4, &ModelBirth::StormBySubtype_3}, {5, &ModelBirth::StormBySubtype_3},
    {6, &ModelBirth::StormBySubtype_3}, {7, &ModelBirth::StormBySubtype_3}, {8, &ModelBirth::StormBySubtype_8},
};
}
Outcome ModelBirth::OnModelStorm()
{
    {
        static constexpr auto index   = SortVariants(variantsStormBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStorm2()
{
    {
        if (o->SubType == 0)
        {
            o->Angle[0]  = 90.0f;
            o->LifeTime  = 35;
            o->BlendMesh = 0;
            o->Scale     = 0.5 + rand() % 10 / 100.0f;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime  = 60;
            o->BlendMesh = 0;
            o->Gravity   = rand() % 10 + 30.0f;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime  = 100;
            o->Angle[0]  = 90.0f;
            o->BlendMesh = 0;
            o->Scale     = 1.0f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelStorm3()
{
    {
        o->LifeTime  = 50;
        o->BlendMesh = 0;
        o->Angle[0]  = 90.0f;
        o->Scale     = 3.5f;
        VectorCopy(Hero->Object.Position, o->StartPosition);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSnow1()
{
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, -40.f, 150.f, p1);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
    o->Direction[1] = -40.f;
    o->Direction[2] = 10.f;
    o->LifeTime     = 20;
    o->Scale        = 1.2f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkull()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 1;
        o->Scale    = 2.3f;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime       = 49;
        o->Scale          = 2.f;
        o->BlendMesh      = -2;
        o->BlendMeshLight = 0.5f;
        Vector(0.f, 0.f, 0.f, o->HeadAngle);
        Vector(0.f, -45.f, 0.f, o->Direction);
        VectorCopy(o->Position, o->StartPosition);
        VectorCopy(o->Position, o->m_vDeadPosition);

        VectorCopy(o->Position, o->EyeLeft);
        VectorCopy(o->Position, o->EyeRight);

        CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 10, o, 30.f);
        CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 11, o, 30.f);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelTotemgolemPart1()
{
    o->LifeTime = 30 + (rand() % 30);
    o->Scale    = 0.17f;  //0.1f+(rand()%6)*0.1f;
    o->Velocity = 0.f;
    o->PKKey    = -1;
    o->Owner    = Owner;
    o->Gravity  = 3.5f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 64 + 48) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->HeadAngle);
    o->HeadAngle[2] = 15;

    o->SubType = rand() % 2;

    o->Light[0] = o->Light[1] = o->Light[2] = 0.5 + (rand() % 6) * 0.1f;
    o->Direction[0]                         = 0;
    o->Direction[1]                         = 0;
    o->Direction[2]                         = 0;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCondraArmL()
{
#ifdef ASG_ADD_KARUTAN_MONSTERS

    o->LifeTime = 30 + (rand() % 30);
    o->Scale    = 1.4f;
    o->Velocity = 0.f;
    o->PKKey    = -1;
    o->Owner    = Owner;
    o->Gravity  = 3.5f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 64 + 48) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->HeadAngle);
    o->HeadAngle[2] = 15;

    o->SubType = rand() % 2;

    o->Light[0] = o->Light[1] = o->Light[2] = 0.5 + (rand() % 6) * 0.1f;
    o->Direction[0]                         = 0;
    o->Direction[1]                         = 0;
    o->Direction[2]                         = 0;
    return Outcome::Done;
#endif  // ASG_ADD_KARUTAN_MONSTERS
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDoppelgangerSlimeChip()
{
    o->LifeTime = 30 + (rand() % 10);
    o->Scale    = 0.1f + (rand() % 7) * 0.1f;
    o->Velocity = 0.f;
    o->PKKey    = -1;
    o->Owner    = Owner;
    o->Gravity  = 4.0f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 64 + 48) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->HeadAngle);
    o->HeadAngle[2] = 35 + rand() % 5;

    o->SubType = rand() % 2;

    VectorCopy(Light, o->Light);
    o->Direction[0] = 0;
    o->Direction[1] = 0;
    o->Direction[2] = 0;

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShadowPawnAnkleLeft()
{
    o->LifeTime = 30 + (rand() % 30);
    o->Scale    = 1.1f;  //0.1f+(rand()%6)*0.1f;
    o->Velocity = 0.f;
    o->PKKey    = -1;
    o->Owner    = Owner;
    o->Gravity  = 3.5f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 64 + 48) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->HeadAngle);
    o->HeadAngle[2] = 15;

    o->SubType = rand() % 2;

    o->Light[0] = o->Light[1] = o->Light[2] = 0.5 + (rand() % 6) * 0.1f;
    o->Direction[0]                         = 0;
    o->Direction[1]                         = 0;
    o->Direction[2]                         = 0;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShadowRookAnkleLeft()
{
    o->LifeTime = 30 + (rand() % 30);
    o->Scale    = 1.3f;  //0.1f+(rand()%6)*0.1f;
    o->Velocity = 0.f;
    o->PKKey    = -1;
    o->Owner    = Owner;
    o->Gravity  = 3.5f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 64 + 48) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->HeadAngle);
    o->HeadAngle[2] = 15;

    o->SubType = rand() % 2;

    o->Light[0] = o->Light[1] = o->Light[2] = 0.5 + (rand() % 6) * 0.1f;
    o->Direction[0]                         = 0;
    o->Direction[1]                         = 0;
    o->Direction[2]                         = 0;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBone1()
{
    switch (Type)
    {
        case MODEL_BONE1:
            o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
        case MODEL_BONE2:
            o->Position[2] += (100.f) * FPS_ANIMATION_FACTOR;
        case MODEL_BIG_STONE1:
        case MODEL_BIG_STONE2:
            if (o->SubType == 5)
            {
                o->LifeTime = 60;
                o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
                VectorCopy(o->Position, o->StartPosition);
                VectorCopy(o->Owner->Position, o->Position);
                return Outcome::Done;
            }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSnow2()
{
    if (o->SubType == 5)
    {
        o->LifeTime = 60;
        o->Scale    = (float)(rand() % 4 + 8) * 0.1f;
        return Outcome::Done;
    }
    else if (o->SubType == 11)
    {
        o->LifeTime = 40;
        o->Scale    = (float)(rand() % 4 + 8) * 0.8f;
        o->Angle[2] = (float)(rand() % 360);
        return Outcome::Done;
    }
    else if (o->SubType == 10)
    {
        Vector(0.f, (float)(rand() % 256 + 64) * 0.2, 0.f, p1);
        o->LifeTime = rand() % 16 + 32;
        o->Scale    = (float)(rand() % 4 + 15) * 0.05f;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p1, Matrix, o->Direction);
        o->Gravity = (float)(rand() % 16 + 28);
        return Outcome::Done;
    }
    else if (o->SubType == 12)
    {
        Vector(0.f, (float)(rand() % 256 + 64) * 0.1f, 0.f, p1);
        o->LifeTime = rand() % 16 + 32;
        o->Scale    = (float)(rand() % 4 + 15) * 0.1f;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(p1, Matrix, o->Direction);
        o->Gravity = (float)(rand() % 16 + 8);
        return Outcome::Done;
    }
    else if (o->SubType == 13 || o->SubType == 14)
    {
        o->Direction[0] = 0;
        o->Direction[1] = 0;
        o->Direction[2] = 0;

        o->LifeTime = rand() % 16 + 20;
        o->Scale    = (float)(rand() % 13 + 3) * 0.08f;
        o->Scale *= Scale;
        o->Gravity = (float)(rand() % 3 + 3);

        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, (float)(rand() % 128 + 64) * 0.1f, 0.f, p1);
        VectorRotate(p1, Matrix, o->HeadAngle);
        o->HeadAngle[2] += (15.0f) * FPS_ANIMATION_FACTOR;
        return Outcome::Done;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPkfieldAssassinEffectGreenHead()
{
    {
        o->LifeTime = 50 + (rand() % 30);
        o->Scale    = 1.0f;
        o->Velocity = 1.0f;
        o->PKKey    = -1;
        o->Owner    = Owner;
        o->Gravity  = 3.5f;

        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, (float)(rand() % 64 + 25) * 0.2f, 0.f, p1);
        VectorRotate(p1, Matrix, o->HeadAngle);
        o->HeadAngle[2] = 25;

        o->SubType = rand() % 2;

        o->Direction[0] = 0;
        o->Direction[1] = 0;
        o->Direction[2] = 0;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPkfieldAssassinEffectGreenBody()
{
    {
        o->Scale         = 1.0f;
        o->LifeTime      = 40 + (rand() % 30);
        o->Velocity      = 0.4f;  //b->Actions[MONSTER01_DIE].PlaySpeed
        o->CurrentAction = MONSTER01_DIE;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelAirForce()
{
    if (o->SubType == 0)
    {
        o->LifeTime       = 15;
        o->BlendMeshLight = 1.0f;
        o->Scale          = 0.6f;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime       = 20;
        o->BlendMeshLight = 1.0f;
        o->Scale          = 1.2f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapTwlight()
{
    {
        if (o->SubType == 0 || o->SubType == 1 || o->SubType == 2)
        {
            o->LifeTime = 80;
            o->Scale    = 8.f;
        }
        else if (o->SubType == 3)
        {
            o->LifeTime = 30;
            o->Alpha    = 0.0f;
            o->PKKey    = 0;
            VectorCopy(o->Light, o->EyeRight);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBattleGuard2()
{
    if (o->SubType == 0)
    {
        o->LifeTime   = 20;
        o->HiddenMesh = 3;
        o->Velocity   = 0.33f;
        SetAction(o, 2);

        Vector(0.f, 0.f, 0.f, o->Angle);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapCrater()
{
    if (o->SubType == 0)
    {
        o->LifeTime         = 60;
        o->StartPosition[0] = 4.5;
        o->StartPosition[1] = 4.5;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime         = 30;
        o->StartPosition[0] = 2.5;
        o->StartPosition[1] = 2.5;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime         = 40;
        o->StartPosition[0] = 3.0;
        o->StartPosition[1] = 3.0;
    }

    Vector(1.f, 1.f, 1.f, o->Light);
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapJointForce()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 20;
        Vector(0.f, -550.f, 0.f, o->Direction);
        Vector(-90.f, 0.f, Angle[2], o->Angle);
        Vector(0.f, 0.f, rand() % 360, o->HeadAngle);
        CreateJoint(BITMAP_JOINT_FORCE, o->Position, o->Position, o->Angle, 3, NULL, 80.f);
        VectorCopy(Position, o->StartPosition);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 20;
        Vector(0.f, -250.f, 0.f, o->Direction);
        Vector(-90.f, 0.f, Angle[2], o->Angle);
        Vector(0.f, 0.f, rand() % 360, o->HeadAngle);
        VectorCopy(Position, o->StartPosition);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectTrace()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 50;
            VectorCopy(o->Position, o->EyeLeft);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 17, o, o->Scale, -1, 0, 0, -1,
                        o->Light);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFeather()
{
    {
        switch (o->SubType)
        {
            case 0:
            case 1:
            case 2:
            case 3: {
                vec3_t vOriginPos;
                VectorCopy(o->Position, vOriginPos);

                o->Position[0] += ((float)(rand() % 20 - 10) * 4.f) * FPS_ANIMATION_FACTOR;
                o->Position[1] += ((float)(rand() % 20 - 10) * 4.f) * FPS_ANIMATION_FACTOR;
                o->Position[2] += ((float)(rand() % 20 - 10) * 4.f) * FPS_ANIMATION_FACTOR;

                VectorSubtract(vOriginPos, o->Position, o->Direction);
                VectorNormalize(o->Direction);
                int iAddDirection = ((float)(rand() % 10 - 5) * 0.08f);
                o->Direction[0] += (iAddDirection)*FPS_ANIMATION_FACTOR;
                o->Direction[1] += (iAddDirection)*FPS_ANIMATION_FACTOR;
                o->Direction[2] += (iAddDirection)*FPS_ANIMATION_FACTOR;

                o->Scale    = o->Scale + ((float)(rand() % 20 - 10) * (o->Scale * 0.03f));
                o->LifeTime = 30 + (rand() % 20 - 10);
                if (o->SubType == 2 || o->SubType == 3)
                    o->LifeTime = 100;
                o->Alpha = 0.6f + ((float)(rand() % 10) * 0.02f);

                o->Gravity = 0.1f;

                if (o->SubType == 2 || o->SubType == 3)
                    o->Gravity = 0.f;

                o->Angle[0] = (float)(rand() % 360);
                o->Angle[1] = (float)(rand() % 360);
                o->Angle[2] = (float)(rand() % 360);

                o->EyeRight[0] = (float)(rand() % 10 - 5);
                o->EyeRight[1] = (float)(rand() % 10 - 5);
                o->EyeRight[2] = (float)(rand() % 10 - 5);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFeatherForeign()
{
    {
        switch (o->SubType)
        {
            case 4: {
                vec3_t vOriginPos;
                VectorCopy(o->Position, vOriginPos);

                o->Position[0] += ((float)(rand() % 20 - 10) * 4.f) * FPS_ANIMATION_FACTOR;
                o->Position[1] += ((float)(rand() % 20 - 10) * 4.f) * FPS_ANIMATION_FACTOR;
                o->Position[2] += ((float)(rand() % 20 - 10) * 4.f) * FPS_ANIMATION_FACTOR;

                VectorSubtract(vOriginPos, o->Position, o->Direction);
                VectorNormalize(o->Direction);
                int iAddDirection = ((float)(rand() % 10 - 5) * 0.08f);
                o->Direction[0] += (iAddDirection)*FPS_ANIMATION_FACTOR;
                o->Direction[1] += (iAddDirection)*FPS_ANIMATION_FACTOR;
                o->Direction[2] += (iAddDirection)*FPS_ANIMATION_FACTOR;

                o->Scale    = o->Scale + ((float)(rand() % 20 - 10) * (o->Scale * 0.03f));
                o->LifeTime = 25;
                o->Alpha    = 0.3f;

                o->Gravity  = 0.1f;
                o->Angle[0] = (float)(rand() % 360);
                o->Angle[1] = (float)(rand() % 360);
                o->Angle[2] = (float)(rand() % 360);

                o->EyeRight[0] = (float)(rand() % 10 - 5);
                o->EyeRight[1] = (float)(rand() % 10 - 5);
                o->EyeRight[2] = (float)(rand() % 10 - 5);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSlotLock()
{
#ifdef PBG_ADD_CHARACTERSLOT
    {
        o->Scale *= 2.0f;
        o->Position[2] = 300.0f;
        float temptime = sinf(WorldTime * 0.0005f);
        Vector(0.0f, 0.0f, o->Angle[2] + temptime * 10, o->Angle);
        o->LifeTime = 1000;
    }
    return Outcome::Done;
#endif  //PBG_ADD_CHARACTERSLOT
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapRingOfGradation()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectUmbrellaDie()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 30;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectUmbrellaGold()
{
    {
        o->LifeTime = rand() % 10 + 50;
        o->Scale    = 2.0f + (rand() % 10 - 5) * 0.2f;

        o->Angle[0] = (float)(rand() % 360);
        o->Angle[1] = (float)(rand() % 360);
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 10 + 10);
        vec3_t p;
        Vector((float)(rand() % 10 - 5) * 0.1f, (float)(rand() % 60 - 30) * 0.1f, 0.0f, p);
        VectorScale(p, 1.2f, p);
        VectorRotate(p, Matrix, o->Direction);

        o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 100.f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectEgGuardiandefenderAttack2()
{
    {
        o->LifeTime = 20;
        o->Scale    = 0.9f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapShiny4()
{
    {
        o->LifeTime = 16;
        o->Scale    = Scale;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelPhoenixShot()
{
    {
        if (o->Live)
        {
        }
    }
    return Outcome::Done;
}
}

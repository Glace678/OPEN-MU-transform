// 职责：处理该视觉族的出生或固定步动作。
// 入口：EnergyRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "VariantTable.h"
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
void JointBirth::HandleJointEnergyWhenVPriorColor()
{
    switch (o->SubType)
    {
        case 0:
            Vector(0.4f, 0.3f, 0.2f, o->Light);
            break;
        case 1:
            Vector(0.1f, 0.1f, 0.5f, o->Light);
            break;
        case 2:
        case 3:
            Vector(0.5f, 0.1f, 1.f, o->Light);
            break;
        case 4:
            Vector(0.3f, 0.15f, 0.1f, o->Light);
            break;
        case 5:
            Vector(0.5f, 0.1f, 1.f, o->Light);
            break;
        case 6:
            Vector(0.4f, 0.3f, 0.2f, o->Light);
            break;
        case 8:
            Vector(1.f, 0.f, 0.5f, o->Light);
            break;
        case 10:
        case 11:
            Vector(1.f, 0.3f, 0.1f, o->Light);
            break;
        case 12:
        case 13:
            Vector(0.7f, 0.3f, 1.f, o->Light);
            break;
        case 14:
        case 15:
            Vector(1.0f, 0.1f, 0.1f, o->Light);
            break;
        case 16:
            Vector(0.4f, 0.2f, 0.4f, o->Light);
            break;
        case 17:
            Vector(0.8f, 0.2f, 1.0f, o->Light);
            break;
        case 18:
        case 19:
        case 20:
        case 21:
        case 26:
        case 27:
            Vector(0.8f, 0.5f, 1.0f, o->Light);
            break;
        case 42:
            Vector(0.0f, 0.0f, 0.0f, o->Light);
            break;
        case 43:
            Vector(2.5f, 0.0f, 0.0f, o->Light);
            break;
        case 46:
            Vector(0.1f, 0.25f, 0.1f, o->Light);
            break;
        case 47:
            Vector(0.9f, 0.f, 0.f, o->Light);
            break;
    }
}

void JointBirth::HandleJointEnergyVariant56()
{
    o->Velocity = 0.f;
    o->MaxTails = 8;
    o->LifeTime = 10;
    o->TexType  = BITMAP_JOINT_ENERGY;

    switch (o->SubType)
    {
        case 55:
            UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
            break;  //left
        case 56:
            UpdateJointTargetPosition(o, &OBJECT::EyeRight);
            break;  //rifht
    }
}

void JointBirth::HandleJointEnergyWhenSubTypeIs12OrSubTypeIs13OrSubTypeIs16OrSubTypeIs46()
{
    if (rand() % 2)
        o->MultiUse = 1;
    else
        o->MultiUse = -1;
    o->Velocity = 10.f;
    o->Angle[0] = (float)(rand() % 45);
    o->Angle[1] = (float)(rand() % 45);
}

void JointBirth::HandleJointEnergyVariant47()
{
    o->Velocity = 0.f;
    o->LifeTime = 12;
    if (o->Target != nullptr)
        VectorCopy(o->Target->EyeRight, o->Position);
}

void JointBirth::HandleJointEnergyVariant43()
{
    o->LifeTime = 100;
    o->MaxTails = 6;
    o->Velocity = 3.f;
    o->Scale    = Scale;
}

void JointBirth::HandleJointEnergyVariant57()
{
    o->Velocity = 0.f;
    o->MaxTails = iChaIndex;
    o->LifeTime = 10;
    o->TexType  = BITMAP_JOINT_ENERGY;
}

void JointBirth::HandleJointEnergyVariant42()
{
    o->LifeTime = 100;
    o->MaxTails = 6;
    o->Velocity = 3.f;
}

void JointBirth::HandleJointEnergyWhenSubTypeIs44()
{
    o->LifeTime = 45;
    o->MaxTails = 20;
}

void JointBirth::HandleJointEnergyWhenSubTypeIs3OrSubTypeIs11OrSubTypeIs15()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeRight);
}

void JointBirth::HandleJointEnergyWhenSubTypeIs18OrSubTypeIs28()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
}

void JointBirth::HandleJointEnergyWhenSubTypeIs19OrSubTypeIs29()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeRight);
}

void JointBirth::HandleJointEnergyWhenSubTypeIs20OrSubTypeIs30()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft2);
}

void JointBirth::HandleJointEnergyWhenSubTypeIs21OrSubTypeIs31()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeRight2);
}

void JointBirth::HandleJointEnergyWhenSubTypeIs26OrSubTypeIs32()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft3);
}

void JointBirth::HandleJointEnergyWhenSubTypeIs27OrSubTypeIs33()
{
    o->MaxTails = 8;
    UpdateJointTargetPosition(o, &OBJECT::EyeRight3);
}

Outcome JointBirth::JointEnergyBySubtype_0()
{
    o->LifeTime = 120;
    o->MaxTails = 8;
    o->Velocity = 3.f;
    if (o->SubType == 44)
    {
        HandleJointEnergyWhenSubTypeIs44();
    }
    if (o->SubType == 12 || o->SubType == 13 || o->SubType == 16 || o->SubType == 46)
    {
        HandleJointEnergyWhenSubTypeIs12OrSubTypeIs13OrSubTypeIs16OrSubTypeIs46();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_9()
{
    Vector(0.2f, 0.2f, 0.2f, o->Light);
    o->LifeTime = 120;
    o->MaxTails = 8;
    o->Velocity = 3.f;
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_17()
{
    o->Velocity = 0.f;
    o->LifeTime = 12;
    if (o->Target != nullptr)
        VectorCopy(o->Target->EyeLeft, o->Position);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_47()
{
    {
        HandleJointEnergyVariant47();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_2()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    if (o->SubType == 5)
        o->MaxTails = 10;
    else if (o->SubType == 10 || o->SubType == 11)
        o->MaxTails = 5;
    else if (o->SubType == 14 || o->SubType == 15)
        o->MaxTails = 15;
    else
        o->MaxTails = 20;
    if (o->SubType == 3 || o->SubType == 11 || o->SubType == 15)
    {
        HandleJointEnergyWhenSubTypeIs3OrSubTypeIs11OrSubTypeIs15();
    }
    else if (o->SubType == 18 || o->SubType == 28)
    {
        HandleJointEnergyWhenSubTypeIs18OrSubTypeIs28();
    }
    else if (o->SubType == 19 || o->SubType == 29)
    {
        HandleJointEnergyWhenSubTypeIs19OrSubTypeIs29();
    }
    else if (o->SubType == 20 || o->SubType == 30)
    {
        HandleJointEnergyWhenSubTypeIs20OrSubTypeIs30();
    }
    else if (o->SubType == 21 || o->SubType == 31)
    {
        HandleJointEnergyWhenSubTypeIs21OrSubTypeIs31();
    }
    else if (o->SubType == 26 || o->SubType == 32)
    {
        HandleJointEnergyWhenSubTypeIs26OrSubTypeIs32();
    }
    else if (o->SubType == 27 || o->SubType == 33)
    {
        HandleJointEnergyWhenSubTypeIs27OrSubTypeIs33();
    }
    else
    {
        UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
    }
    o->TexType = BITMAP_JOINT_ENERGY;
    if ((o->SubType >= 28 && o->SubType <= 33))
    {
        o->TexType = BITMAP_FLARE;
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_22()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    o->MaxTails = 10;
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_23()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    o->MaxTails = 10;
    UpdateJointTargetPosition(o, &OBJECT::EyeRight);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_24()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    o->MaxTails = 10;
    UpdateJointTargetPosition(o, &OBJECT::EyeLeft);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_25()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    o->MaxTails = 10;
    VectorCopy(o->Target->EyeRight, o->Position);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_40()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    if (o->SubType == 5)
        o->MaxTails = 10;
    VectorCopy(birthTargetPosition, o->Position);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_42()
{
    {
        HandleJointEnergyVariant42();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_43()
{
    {
        HandleJointEnergyVariant43();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_48()
{
    o->LifeTime = AttachedLifetime;
    o->MaxTails = 3;
    Vector(0.5f, 0.5f, 0.9f, o->Light);
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_54()
{
    o->Velocity = 0.f;
    o->LifeTime = AttachedLifetime;
    o->MaxTails = 30;
    o->TexType  = BITMAP_SPARK + 1;
    switch (o->PKKey)
    {
        case 0:
            VectorCopy(o->Target->EyeRight2, o->Position);
            break;
        case 1:
            VectorCopy(o->Target->EyeLeft2, o->Position);
            break;
        case 2:
            VectorCopy(o->Target->EyeRight3, o->Position);
            break;
        case 3:
            VectorCopy(o->Target->EyeLeft3, o->Position);
            break;
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_55()
{
    {
        HandleJointEnergyVariant56();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointEnergyBySubtype_57()
{
    {
        HandleJointEnergyVariant57();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointBirth::*)()> variantsJointEnergyBySubtype[] = {
    {0, &JointBirth::JointEnergyBySubtype_0},   {1, &JointBirth::JointEnergyBySubtype_0},
    {6, &JointBirth::JointEnergyBySubtype_0},   {7, &JointBirth::JointEnergyBySubtype_0},
    {12, &JointBirth::JointEnergyBySubtype_0},  {13, &JointBirth::JointEnergyBySubtype_0},
    {16, &JointBirth::JointEnergyBySubtype_0},  {44, &JointBirth::JointEnergyBySubtype_0},
    {45, &JointBirth::JointEnergyBySubtype_0},  {46, &JointBirth::JointEnergyBySubtype_0},
    {9, &JointBirth::JointEnergyBySubtype_9},   {17, &JointBirth::JointEnergyBySubtype_17},
    {47, &JointBirth::JointEnergyBySubtype_47}, {2, &JointBirth::JointEnergyBySubtype_2},
    {3, &JointBirth::JointEnergyBySubtype_2},   {4, &JointBirth::JointEnergyBySubtype_2},
    {5, &JointBirth::JointEnergyBySubtype_2},   {8, &JointBirth::JointEnergyBySubtype_2},
    {10, &JointBirth::JointEnergyBySubtype_2},  {11, &JointBirth::JointEnergyBySubtype_2},
    {14, &JointBirth::JointEnergyBySubtype_2},  {15, &JointBirth::JointEnergyBySubtype_2},
    {18, &JointBirth::JointEnergyBySubtype_2},  {19, &JointBirth::JointEnergyBySubtype_2},
    {20, &JointBirth::JointEnergyBySubtype_2},  {21, &JointBirth::JointEnergyBySubtype_2},
    {26, &JointBirth::JointEnergyBySubtype_2},  {27, &JointBirth::JointEnergyBySubtype_2},
    {28, &JointBirth::JointEnergyBySubtype_2},  {29, &JointBirth::JointEnergyBySubtype_2},
    {30, &JointBirth::JointEnergyBySubtype_2},  {31, &JointBirth::JointEnergyBySubtype_2},
    {32, &JointBirth::JointEnergyBySubtype_2},  {33, &JointBirth::JointEnergyBySubtype_2},
    {22, &JointBirth::JointEnergyBySubtype_22}, {23, &JointBirth::JointEnergyBySubtype_23},
    {24, &JointBirth::JointEnergyBySubtype_24}, {25, &JointBirth::JointEnergyBySubtype_25},
    {40, &JointBirth::JointEnergyBySubtype_40}, {41, &JointBirth::JointEnergyBySubtype_40},
    {42, &JointBirth::JointEnergyBySubtype_42}, {43, &JointBirth::JointEnergyBySubtype_43},
    {48, &JointBirth::JointEnergyBySubtype_48}, {49, &JointBirth::JointEnergyBySubtype_48},
    {50, &JointBirth::JointEnergyBySubtype_48}, {51, &JointBirth::JointEnergyBySubtype_48},
    {52, &JointBirth::JointEnergyBySubtype_48}, {53, &JointBirth::JointEnergyBySubtype_48},
    {54, &JointBirth::JointEnergyBySubtype_54}, {55, &JointBirth::JointEnergyBySubtype_55},
    {56, &JointBirth::JointEnergyBySubtype_55}, {57, &JointBirth::JointEnergyBySubtype_57},
};
}
Outcome JointBirth::OnBitmapJointEnergy()
{
    o->Scale = Scale;
    {
        static constexpr auto index   = SortVariants(variantsJointEnergyBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }

    if (!vPriorColor)
    {
        HandleJointEnergyWhenVPriorColor();
    }

    return Outcome::Done;

    //////////////////////////////////////////////////////////////////////////
    return Outcome::Done;
}
}

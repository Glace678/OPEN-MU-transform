// 职责：处理该视觉族的出生或固定步动作。
// 入口：SpiritRibbons。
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
void JointBirth::HandleJointSpiritVariant4()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->LifeTime   = 0;
    o->Scale      = Scale;
    o->MaxTails   = 10;
    Vector(0.f, 0.f, 0.f, o->Angle);
    Vector(0.3f, 0.3f, 1.f, o->Light);
    o->StartPosition[0] = (birthTargetPosition[0] - o->Position[0]) / o->MaxTails;
    o->StartPosition[1] = (birthTargetPosition[1] - o->Position[1]) / o->MaxTails;
    o->StartPosition[2] = (birthTargetPosition[2] - o->Position[2]) / o->MaxTails;
    VectorCopy(o->StartPosition, Position);

    AngleMatrix(o->Angle, Matrix);

    for (int i = 0; i < (o->MaxTails - 1); i++)
    {
        if (o->Target == NULL)
        {
            Position[0] = o->StartPosition[0];  // + rand()%4-2;
            Position[1] = o->StartPosition[1];  // + rand()%4-2;
        }
        else
        {
            Position[0] = o->StartPosition[0];  // + rand()%8-4;
            Position[1] = o->StartPosition[1];  // + rand()%8-4;
        }
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        CreateTail(o, Matrix);
        o->Position[0] -= Position[0];
        o->Position[0] += o->StartPosition[0];
        o->Position[1] -= Position[1];
        o->Position[1] += o->StartPosition[1];
    }
    VectorCopy(o->TargetPosition, o->Position);
}

void JointBirth::HandleJointSpiritVariant24()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->RenderFace = RENDER_FACE_TWO;
    o->Velocity   = 10.f;
    o->LifeTime   = 160;
    o->Scale      = Scale;
    o->MaxTails   = 40;
    Vector(0.0f, 0.0f, 0.0f, o->Light);

    o->Position[0] += (float)(rand() % 300 - 150);
    o->Position[1] += (float)(rand() % 300 - 150);

    float fRargleScale = o->Scale / 70.f;
    if (0.9f <= fRargleScale)
    {
        vec3_t vLight;
        Vector(0.0f, 0.0f, 0.1f, vLight);
        CreateEffect(MODEL_SUMMONER_SUMMON_LAGUL, o->Position, o->Angle, vLight, 1, (OBJECT*)o, -1, 0, 0, 0,
                     fRargleScale);
    }
}

void JointBirth::HandleJointSpiritVariant25()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->TexType    = BITMAP_SHINY;
    o->Velocity   = 9.f;
    o->LifeTime   = 26;
    o->Scale      = Scale;
    o->MaxTails   = 30;
    o->Skill      = SkillIndex;
    Vector(0.9f, 0.8f, 1.f, o->Light);
    Vector(-90.f, 0.f, 0.f, o->Angle);
    Vector(0.f, 0.f, 0.f, o->Direction);
    VectorCopy(o->Position, o->StartPosition);
}

void JointBirth::HandleJointSpiritOtherwiseTypeIsBITMAPJOINTSPIRIT2()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    Vector(1.0f, 0.5f, 0.1f, o->Light);
}

Outcome JointBirth::JointSpiritBySubtype_0()
{
    o->Weapon   = CharacterMachine->PacketSerial;
    o->Velocity = 70.f;
    o->LifeTime = 49;
    o->Scale    = Scale;
    o->MaxTails = 6;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_1()
{
    o->Velocity = 70.f;
    o->LifeTime = 49;
    o->Scale    = Scale;
    o->MaxTails = 6;
    PlayBuffer(SOUND_BRANDISH_SWORD03);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_2()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->RenderFace = RENDER_FACE_TWO;
    o->Velocity   = 50.f;
    o->LifeTime   = 20;
    o->Scale      = Scale;
    o->MaxTails   = 3;
    Vector(0.5f, 0.5f, 0.5f, o->Light);
    VectorCopy(o->Position, o->StartPosition);

    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_3()
{
    o->Velocity = 140.f;
    o->LifeTime = 49;
    o->Scale    = Scale;
    o->MaxTails = 10;
    if (o->Type == BITMAP_JOINT_SPIRIT2)
    {
        Vector(1.f, 1.f, 1.f, o->Light);
    }
    else
    {
        HandleJointSpiritOtherwiseTypeIsBITMAPJOINTSPIRIT2();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_4()
{
    {
        HandleJointSpiritVariant4();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_5()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Weapon     = CharacterMachine->PacketSerial;
    o->Velocity   = 30.f;
    o->LifeTime   = 49;
    o->Scale      = Scale;
    o->MaxTails   = 12;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_6()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->RenderFace = RENDER_FACE_TWO;
    o->Velocity   = 50.f;
    o->LifeTime   = 20;
    o->Scale      = Scale;
    o->MaxTails   = 5;
    o->PKKey      = rand() % 5;

    if (o->PKKey)
    {
        o->m_bCreateTails = false;
    }

    switch (o->Skill)
    {
        case 0:
            Vector(0.3f, 0.3f, 1.f, o->Light);
            break;
        case 1:
            o->Velocity = 10.f;
            Vector(0.5f, 0.5f, 0.5f, o->Light);
            break;
    }
    VectorCopy(o->Position, o->StartPosition);

    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_7()
{
    o->RenderFace = 0;
    o->Velocity   = 10.f;
    o->LifeTime   = 20;
    o->Scale      = Scale;
    o->MaxTails   = 5;
    switch (o->Skill)
    {
        case 0:
            Vector(0.3f, 0.3f, 1.f, o->Light);
            break;
        case 1:
            o->Velocity = 10.f;
            Vector(0.5f, 0.5f, 0.5f, o->Light);
            break;
    }
    VectorCopy(o->Position, o->StartPosition);

    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_8()
{
    o->LifeTime = 49;
    o->Scale    = Scale;
    o->MaxTails = 15;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_9()
{
    o->RenderFace = RENDER_FACE_TWO;
    o->Velocity   = 10.f;
    o->LifeTime   = 20;
    o->Scale      = Scale;
    o->MaxTails   = 15;
    Vector(1.f, 1.f, 1.f, o->Light);
    Vector(-90.f, 0.f, 0.f, o->Angle);
    Vector(0.f, 0.f, 0.f, o->Direction);
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_10()
{
    o->LifeTime = 20;
    o->Scale    = Scale;
    o->MaxTails = 6;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_11()
{
    o->Velocity = 0;  //30.f;
    o->LifeTime = 50;
    o->Scale    = Scale;
    o->MaxTails = 1;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_12()
{
    o->Velocity = 0;  //30.f;
    o->LifeTime = 30;
    o->Scale    = Scale;
    o->MaxTails = 1;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_13()
{
    if (o->Type == BITMAP_JOINT_SPIRIT)
    {
        o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    }
    o->Velocity = 40.f;
    o->LifeTime = 20;
    o->Scale    = Scale;
    o->MaxTails = 10;
    Vector(1.0f, 0.6f, 0.4f, o->Light);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_14()
{
    o->Velocity = 0;
    o->LifeTime = 10;
    o->Scale    = Scale;
    o->MaxTails = 1;
    o->Angle[0] = 20;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_15()
{
    o->Velocity = 0;
    o->LifeTime = 20;
    o->Scale    = Scale;
    o->MaxTails = 1;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_16()
{
    o->Velocity = 0;
    o->LifeTime = 50;
    o->Scale    = Scale;
    o->MaxTails = 1;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_17()
{
    o->Velocity = 0;
    o->LifeTime = 100;
    o->Scale    = Scale;
    o->MaxTails = 1;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_18()
{
    if (o->Type == BITMAP_JOINT_SPIRIT2)
    {
        o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    }
    o->Velocity = 50.f;
    o->LifeTime = 39;
    o->Scale    = Scale;
    o->MaxTails = 15;
    Vector(0.7f, 0.7f, 0.7f, o->Light);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_19()
{
    if (o->Type == BITMAP_JOINT_SPIRIT)
    {
        o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    }
    o->Velocity = 70.f;
    o->LifeTime = 49;
    o->Scale    = Scale;
    o->MaxTails = 9;
    Vector(0.1f, 0.5f, 0.2f, o->Light);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_20()
{
    if (o->Type == BITMAP_JOINT_SPIRIT2)
    {
        o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    }
    o->LifeTime = 49;
    o->Scale    = Scale;
    o->MaxTails = 15;
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_22()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->RenderFace = RENDER_FACE_TWO;
    o->Velocity   = 60.f;
    o->LifeTime   = 20;
    o->Scale      = Scale;
    o->MaxTails   = 0;
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_23()
{
    o->RenderFace = 0;
    o->Velocity   = 10.f;
    o->LifeTime   = 20;
    o->Scale      = Scale;
    o->MaxTails   = 0;
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_24()
{
    {
        HandleJointSpiritVariant24();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointSpiritBySubtype_25()
{
    {
        HandleJointSpiritVariant25();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointBirth::*)()> variantsJointSpiritBySubtype[] = {
    {0, &JointBirth::JointSpiritBySubtype_0},   {1, &JointBirth::JointSpiritBySubtype_1},
    {2, &JointBirth::JointSpiritBySubtype_2},   {21, &JointBirth::JointSpiritBySubtype_2},
    {3, &JointBirth::JointSpiritBySubtype_3},   {4, &JointBirth::JointSpiritBySubtype_4},
    {5, &JointBirth::JointSpiritBySubtype_5},   {6, &JointBirth::JointSpiritBySubtype_6},
    {7, &JointBirth::JointSpiritBySubtype_7},   {8, &JointBirth::JointSpiritBySubtype_8},
    {9, &JointBirth::JointSpiritBySubtype_9},   {10, &JointBirth::JointSpiritBySubtype_10},
    {11, &JointBirth::JointSpiritBySubtype_11}, {12, &JointBirth::JointSpiritBySubtype_12},
    {13, &JointBirth::JointSpiritBySubtype_13}, {14, &JointBirth::JointSpiritBySubtype_14},
    {15, &JointBirth::JointSpiritBySubtype_15}, {16, &JointBirth::JointSpiritBySubtype_16},
    {17, &JointBirth::JointSpiritBySubtype_17}, {18, &JointBirth::JointSpiritBySubtype_18},
    {19, &JointBirth::JointSpiritBySubtype_19}, {20, &JointBirth::JointSpiritBySubtype_20},
    {22, &JointBirth::JointSpiritBySubtype_22}, {23, &JointBirth::JointSpiritBySubtype_23},
    {24, &JointBirth::JointSpiritBySubtype_24}, {25, &JointBirth::JointSpiritBySubtype_25},
};
}
Outcome JointBirth::OnBitmapJointSpirit()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND_MINUS;
    {
        static constexpr auto index   = SortVariants(variantsJointSpiritBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}
}

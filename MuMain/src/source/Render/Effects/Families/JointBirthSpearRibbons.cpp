// 职责：处理该视觉族的出生或固定步动作。
// 入口：SpearRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/OwnerLease.h"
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
Outcome JointBirth::HandleSpearskillWhenTargetIsNullptrOrSubTypeIs15OrSubTypeIs17AndTarget()
{
    o->Live = false;
    return Outcome::Stop;

    return Outcome::Resume;
}

void JointBirth::HandleSpearskillWhenSubTypeIs5()
{
    Vector(1.f, 1.f, 0.8f, o->Light);
    o->TexType = BITMAP_FLARE + 1;
}

void JointBirth::HandleSpearskillWhenSubTypeIs6()
{
    Vector(1.f, 0.8f, 1.f, o->Light);
    o->TexType = BITMAP_FLARE + 1;
}

void JointBirth::HandleSpearskillWhenSubTypeIs7()
{
    Vector(0.8f, 1.0f, 1.0f, o->Light);
    o->TexType = BITMAP_FLARE + 1;
}

Outcome JointBirth::SpearskillBySubtype_0()
{
    Vector(1.f, 1.f, 1.f, o->Light);
    o->LifeTime = 999999;  //30 * 24;
    o->MaxTails = 30;
    o->TexType  = BITMAP_FLARE_BLUE;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_4()
{
    Vector(.4f, .8f, .2f, o->Light);
    o->LifeTime = 10000;  //30 * 24;
    o->MaxTails = 30;
    o->TexType  = BITMAP_FLARE_BLUE;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_10()
{
    Vector(1.f, 0.6f, 0.6f, o->Light);
    o->LifeTime = 10000;
    o->MaxTails = 30;
    o->TexType  = BITMAP_LUCKY_SEAL_EFFECT;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_1()
{
    Vector(.2f, .2f, .2f, o->Light);
    o->LifeTime = 999999;
    o->MaxTails = 30;
    o->TexType  = BITMAP_JOINT_SPIRIT;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_2()
{
    VectorCopy(birthTargetPosition, o->TargetPosition);
    Vector(1.0f, .3f, .3f, o->Light);
    o->LifeTime = 20;
    o->MaxTails = 5;
    o->TexType  = BITMAP_FLARE_FORCE;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_3()
{
    if (o->Target != NULL)
    {
        VectorCopy(o->Target->Light, o->Light);
    }
    else
    {
        Vector(0.5f, 0.f, 0.f, o->Light);
    }
    Vector(-90.f, 0.f, 0.f, o->Angle);
    Vector(0.f, (float)(rand() % 500), 0.f, o->Direction);
    o->Velocity = rand() % 5 + 5.f;
    o->LifeTime = 999999;
    o->MaxTails = 30;
    o->TexType  = BITMAP_JOINT_SPIRIT;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_5()
{
    o->RenderFace     = RENDER_FACE_ONE;
    o->LifeTime       = 60;
    o->MaxTails       = 30;
    o->Weapon         = 0;
    o->m_bCreateTails = false;

    if (o->SubType == 5)
    {
        HandleSpearskillWhenSubTypeIs5();
    }
    else if (o->SubType == 6)
    {
        HandleSpearskillWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        HandleSpearskillWhenSubTypeIs7();
    }
    Vector(0.f, 800.f, 0.f, o->Direction);
    VectorCopy(birthTargetPosition, o->StartPosition);

    AngleMatrix(o->Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAdd(o->StartPosition, Position, o->Position);

    o->NumTails = -1;
    CreateTail(o, Matrix);
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_8()
{
    o->RenderFace     = RENDER_FACE_ONE;
    o->LifeTime       = 40;
    o->MaxTails       = 30;
    o->m_bCreateTails = false;

    Vector(0.5f, 0.5f, 0.5f, o->Light);
    o->TexType = BITMAP_LIGHT;
    Vector(0.f, -40.f, 0.f, o->Direction);
    VectorCopy(birthTargetPosition, o->StartPosition);

    AngleMatrix(o->Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAdd(o->StartPosition, Position, o->Position);
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_14()
{
    o->LifeTime = 100;
    o->MaxTails = 30;
    o->TexType  = BITMAP_LIGHT;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_15()
{
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    o->LifeTime        = 100;
    o->MaxTails        = 20;
    o->TexType         = BITMAP_JOINT_SPIRIT;
    const auto* anchor = Render::Effects::LinkedJointTarget(o);
    if (!anchor)
    {
        o->Live = false;
        return Outcome::Stop;
    }
    VectorCopy(anchor->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_16()
{
    Vector(1.f, 1.f, 0.f, o->Light);
    o->LifeTime = 100;
    o->MaxTails = 30;
    o->TexType  = BITMAP_LIGHT;
    return Outcome::Resume;
}
Outcome JointBirth::SpearskillBySubtype_17()
{
    Vector(0.7f, 0.2f, 1.f, o->Light);
    o->LifeTime        = 100;
    o->MaxTails        = 20;
    o->TexType         = BITMAP_JOINT_SPIRIT;
    const auto* anchor = Render::Effects::LinkedJointTarget(o);
    if (!anchor)
    {
        o->Live = false;
        return Outcome::Stop;
    }
    VectorCopy(anchor->Position, o->StartPosition);
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointBirth::*)()> variantsSpearskillBySubtype[] = {
    {0, &JointBirth::SpearskillBySubtype_0},   {4, &JointBirth::SpearskillBySubtype_4},
    {9, &JointBirth::SpearskillBySubtype_4},   {10, &JointBirth::SpearskillBySubtype_10},
    {11, &JointBirth::SpearskillBySubtype_10}, {1, &JointBirth::SpearskillBySubtype_1},
    {2, &JointBirth::SpearskillBySubtype_2},   {3, &JointBirth::SpearskillBySubtype_3},
    {5, &JointBirth::SpearskillBySubtype_5},   {6, &JointBirth::SpearskillBySubtype_5},
    {7, &JointBirth::SpearskillBySubtype_5},   {8, &JointBirth::SpearskillBySubtype_8},
    {14, &JointBirth::SpearskillBySubtype_14}, {15, &JointBirth::SpearskillBySubtype_15},
    {16, &JointBirth::SpearskillBySubtype_16}, {17, &JointBirth::SpearskillBySubtype_17},
};
}
Outcome JointBirth::OnModelSpearskill()
{
    if (o->Target == nullptr || ((o->SubType == 15 || o->SubType == 17) && !Render::Effects::LinkedJointTarget(o)))
    {
        if (const auto result = HandleSpearskillWhenTargetIsNullptrOrSubTypeIs15OrSubTypeIs17AndTarget();
            result != Outcome::Resume)
            return result;
    }
    VectorCopy(o->Target->Position, o->TargetPosition);
    {
        static constexpr auto index   = SortVariants(variantsSpearskillBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    o->Scale = Scale;
    return Outcome::Done;
}
}

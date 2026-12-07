// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlareRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "RibbonVariants.h"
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
void JointBirth::HandleFlareOtherwiseSubTypeIs12()
{
    if (o->SubType == 6)
    {
        o->LifeTime = 20;
        o->MaxTails = 30;
        if (o->Type == BITMAP_FLARE_BLUE)
        {
            o->LifeTime = 15;
            o->MaxTails = 15;
        }
        Vector(1.f, 1.f, 1.f, o->Light);
    }
    else
    {
        o->LifeTime = 110;
        o->MaxTails = 200;

        VectorCopy(o->Target->Light, o->Light);
    }
    o->Direction[0] = (float)(rand() % 360);
    o->Direction[1] = -2.0f * (float)sinf(-o->Angle[2] * Q_PI / 180.0f);
    o->Direction[2] = -2.0f * (float)cosf(-o->Angle[2] * Q_PI / 180.0f);
}

void JointBirth::HandleFlareWhenSubTypeIs0OrSubTypeIs18()
{
    if (o->Type == BITMAP_FLARE && o->SubType == 18)
    {
        o->RenderType = RENDER_TYPE_ALPHA_BLEND_OTHER;
    }

    o->Scale        = Scale;
    o->Direction[2] = (rand() % 150) / 100.f;
    o->Direction[1] = (float)(rand() % 500 - 250);
    o->Velocity     = 40.f;

    if (o->Scale > 10.f)
    {
        o->LifeTime     = 50;
        o->Direction[2] = (rand() % 250 + 200) / 100.f;
    }

    VectorCopy(o->Target->Light, o->Light);
}

Outcome JointBirth::HandleFlareWhenSubTypeIs20()
{
    if (o->Target == NULL)
    {
        o->Live = false;
        return Outcome::Done;
    }
    o->LifeTime = 30;
    o->MaxTails = 10;
    o->Scale    = Scale;
    o->TexType  = BITMAP_FIRECRACKER;

    Vector(0.8f, 0.3f, 1.f, o->Light);

    BMD*   b = &Models[o->Target->Type];
    vec3_t p;
    Vector(0.0f, 0.0f, 0.0f, p);
    b->TransformPosition(o->Target->BoneTransform[33], p, o->Position, true);

    return Outcome::Resume;
}

void JointBirth::HandleFlareWhenSubTypeIs14OrSubTypeIs15()
{
    o->RenderType   = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->Scale        = Scale;
    o->TexType      = BITMAP_JOINT_SPIRIT;
    o->Direction[2] = (rand() % 150) / 100.f;
    o->Direction[1] = (float)(rand() % 500 - 250);
    o->Velocity     = 30.f;

    Vector(0.2f, 0.4f, 0.8f, o->Light);

    if (o->Scale > 10.f)
    {
        o->Direction[2] = (rand() % 250 + 150) / 100.f;
    }
    o->LifeTime = 20;

    o->Position[2] += rand() % 25;
}

void JointBirth::HandleFlareWhenSubTypeIs10()
{
    o->Scale        = Scale;
    o->Direction[2] = (rand() % 150) / 100.f;
    o->Direction[1] = (float)(rand() % 500 - 250);
    if (o->SubType == 25)
        o->Velocity = 140.f;
    else
        o->Velocity = 40.f;

    if (o->Scale > 10.f)
    {
        o->LifeTime     = 50;
        o->Direction[2] = (rand() % 250 + 200) / 100.f;
    }

    VectorCopy(o->Target->Light, o->Light);
}

void JointBirth::HandleFlareWhenSubTypeIs16()
{
    o->LifeTime       = 60;
    o->m_bCreateTails = false;
    Vector(0.1f, 0.1f, 0.1f, o->Light);
    VectorCopy(birthTargetPosition, o->TargetPosition);
    o->Scale = Scale;
    for (int j = 0; j < o->MaxTails; ++j)
    {
        o->Position[2] += 50.f;

        CreateTail(o, Matrix);
    }
}

void JointBirth::HandleFlareWhenSubTypeIs17()
{
    o->Position[0] += rand() % 500 - 500;
    o->Position[1] += rand() % 500 - 500;

    o->Direction[0] = 0.f;
    o->Direction[1] = 0.f;
    o->Direction[2] = 0.f;  //(float)(rand()%5+2);
    o->Velocity     = (rand() % 200 + 10) / 25.f;
    o->Scale        = Scale;
    o->LifeTime     = 20 + rand() % 10;

    Vector(0.f, 0.f, 1.f, o->Light);
}

void JointBirth::HandleFlareWhenSubTypeIs2OrSubTypeIs24OrSubTypeIs50OrSubTypeIs51()
{
    if (o->SubType == 24)
        o->TexType = BITMAP_FLARE_RED;
    else if (o->SubType == 50 || o->SubType == 51)
        o->TexType = BITMAP_FLARE_BLUE;
    o->Direction[2] = (float)(rand() % 20 + 35);
    o->Scale        = Scale;
    o->LifeTime     = 25 + rand() % 50;

    Vector(1.f, 1.f, 1.f, o->Light);
}

void JointBirth::HandleFlareWhenSubTypeIs12()
{
    o->LifeTime = 70;
    o->MaxTails = 50;

    Vector(0.1f, 0.1f, 1.f, o->Light);

    //o->Direction[1] = rand()%150/100.f;
    o->Direction[0] = (float)(rand() % 360);
    o->Direction[1] = -4.f * (float)sinf(-o->Angle[2] * Q_PI / 180.0f);
    o->Direction[2] = -4.f * (float)cosf(-o->Angle[2] * Q_PI / 180.0f);
}

void JointBirth::HandleFlareEachIBeforeMaxTails()
{
    VectorAdd(o->Position, o->StartPosition, o->Position);
    CreateTail(o, Matrix);
}

#ifdef GUILD_WAR_EVENT
Outcome JointBirth::ApplyFlare21()
{
    o->Direction[2] = (float)(rand() % 20 + 35);
    o->Scale        = Scale;
    o->LifeTime     = 40 + rand() % 10;
    o->Light[0]     = 0.7f;
    o->Light[1]     = 0.5f + (float)(rand() % 127) / 255.f;
    o->Light[2]     = 0.5f + (float)(rand() % 127) / 255.f;

    return Outcome::Resume;
}
#endif

#ifdef GUILD_WAR_EVENT
Outcome JointBirth::ApplyFlare22()
{
    VectorCopy(o->Target->Position, o->StartPosition);
    o->Direction[2] = (float)(rand() % 20 + 35);
    o->Scale        = Scale;
    o->LifeTime     = 40 + rand() % 10;
    o->Light[0]     = 0.5f + (float)(rand() % 127) / 255.f;
    o->Light[1]     = 0.2f + (float)(rand() % 204) / 255.f;
    o->Light[2]     = 0.2f + (float)(rand() % 204) / 255.f;

    return Outcome::Resume;
}
#endif

#ifdef GUILD_WAR_EVENT
Outcome JointBirth::ApplyFlare40()
{
    o->Scale    = Scale;
    o->LifeTime = 50;
    o->MaxTails = 50;
    Vector(1.f, 1.f, 1.f, o->Light);

    o->Direction[0] = -2.0f * (float)sinf(-o->Angle[2] * Q_PI / 180.0f);
    o->Direction[1] = -2.0f * (float)cosf(-o->Angle[2] * Q_PI / 180.0f);
    o->Direction[2] = 0.f;

    return Outcome::Resume;
}
#endif

Outcome JointBirth::ApplyFlare41()
{
    o->Scale    = Scale;
    o->LifeTime = 40;
    o->MaxTails = 50;
    float rbias = (float)(rand() % 300) / 1000;
    float gbias = (float)(rand() % 300) / 1000;
    Vector(1.f - rbias, 1.f - gbias, 1.f, o->Light);
    o->Direction[2] = (float)(rand() % 5 + 5);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare42()
{
    o->Direction[1] = -15.f;
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    VectorCopy(o->Position, o->StartPosition);
    o->Direction[1]   = -50.f;
    o->m_bCreateTails = false;
    o->Scale          = Scale;
    Vector(1.f, 1.f, 1.f, o->Light);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare19()
{
    o->Direction[2] = -(float)(rand() % 20 + 35);
    o->Scale        = Scale;
    o->LifeTime     = 25 + rand() % 50;

    Vector(1.f, 1.f, 1.f, o->Light);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare3()
{
    o->Velocity = 50.f;
    o->Scale    = Scale;
    o->LifeTime = 5;
    o->MaxTails = 10;

    float Matrix[3][4];
    Vector(0.f, 45.f, -90.f, o->Angle);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, 100, 0.f, p);
    VectorRotate(p, Matrix, Position);
    VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);

    CreateSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 8 + 8) * 0.3f, o->Light, NULL, (float)(rand() % 360));

    Vector(1.f, 1.f, 1.f, o->Light);
    o->Angle[0] *= -1.f;
    o->Angle[1] *= -1.f;
    o->Angle[2] *= -1.f;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare4Or6Or12()
{
    o->Scale = Scale;
    if (o->SubType == 12)
    {
        HandleFlareWhenSubTypeIs12();
    }
    else
    {
        HandleFlareOtherwiseSubTypeIs12();
    }

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare5()
{
    o->LifeTime     = 2;
    o->MaxTails     = 3;
    o->Direction[2] = -(float)(rand() % 3 + 40);

    Vector(1.f, 1.f, 1.f, o->Light);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare7()
{
    Vector(0.2f, 0.2f, 1.0f, o->Light);
    o->MultiUse     = rand() % 10;
    o->LifeTime     = 30 + o->MultiUse;
    o->MaxTails     = 15;
    o->Direction[0] = (float)(rand() % 3000);
    o->Scale        = 30.f;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare8()
{
    Vector(0.f, 0.f, 0.f, o->Angle);
    Vector(0.f, 0.f, 0.f, o->Direction);
    VectorCopy(o->Position, o->StartPosition);

    Vector(0.f, -50.f, 0.f, p);
    AngleMatrix(o->TargetPosition, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->StartPosition, Position, o->Position);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare9()
{
    o->LifeTime = 0;
    o->Scale    = Scale;
    o->MaxTails = 10;
    Vector(0.f, 0.f, 0.f, o->Angle);
    Vector(0.3f, 0.3f, 1.f, o->Light);
    o->StartPosition[0] = (birthTargetPosition[0] - o->Position[0]) / o->MaxTails;
    o->StartPosition[1] = (birthTargetPosition[1] - o->Position[1]) / o->MaxTails;
    o->StartPosition[2] = (birthTargetPosition[2] - o->Position[2]) / o->MaxTails;

    AngleMatrix(o->Angle, Matrix);

    for (int i = 0; i < o->MaxTails; i++)
    {
        HandleFlareEachIBeforeMaxTails();
    }

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare11()
{
    Vector(0.2f, 0.2f, 1.0f, o->Light);
    o->MultiUse     = 0;
    o->LifeTime     = 30;
    o->MaxTails     = 15;
    o->Direction[0] = (float)(rand() % 3000);
    o->Scale        = 30.f;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare25()
{
    Vector(0.9f, 0.4f, 0.6f, o->Light);
    o->MultiUse     = 0;
    o->LifeTime     = 30;
    o->MaxTails     = 15;
    o->Direction[0] = (float)(rand() % 3000);
    o->Scale        = 30.f;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare13()
{
    o->Direction[2] = (float)(rand() % 20 + 35);
    o->Scale        = Scale;
    o->LifeTime     = 25 + rand() % 50;

    Vector(0.5f, 0.5f, 0.5f, o->Light);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare23()
{
    o->LifeTime       = 20 + (4 - PKKey);
    o->Scale          = Scale;
    o->MaxTails       = 15;
    o->NumTails       = -1;
    o->Velocity       = 0.f;
    o->Direction[0]   = 1.f;
    o->Direction[1]   = 5.f;
    o->Direction[2]   = 1.f;
    o->m_bCreateTails = false;

    VectorCopy(o->Angle, o->HeadAngle);

    o->MultiUse = PKKey;
    switch ((int)o->MultiUse)
    {
        case 0:
            o->HeadAngle[2] += 90.f;
            o->Position[2] += 200.f;
            break;
        case 1:
            o->HeadAngle[2] += 90.f;
            o->Position[2] += 10.f;
            break;
        case 2:
            o->HeadAngle[2] -= 90.f;
            o->Position[2] += 200.f;
            break;
        case 3:
            o->HeadAngle[2] -= 90.f;
            o->Position[2] += 10.f;
            break;
        case 4:
            o->HeadAngle[2] += 180.f;
            o->Position[2] += 100.f;
            break;
        case 5:
            o->HeadAngle[0] = 90.f;
            o->Position[2] += 100.f;
            o->LifeTime   = 10;
            o->MaxTails   = 20;
            o->RenderFace = RENDER_FACE_TWO;
            break;
    }
    VectorCopy(o->Position, o->StartPosition);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare43()
{
    o->LifeTime       = 100;
    o->MaxTails       = 0;
    o->m_bCreateTails = false;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare44()
{
    o->Scale          = Scale;
    o->LifeTime       = 15;
    o->MaxTails       = 30;
    o->m_bCreateTails = true;
    o->Direction[2]   = (float)(rand() % 2 + 2);

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare45Or46()
{
    Vector(0.2f, 0.2f, 1.0f, o->Light);
    o->MultiUse     = rand() % 10;
    o->LifeTime     = 30 + o->MultiUse;
    o->MaxTails     = 15;
    o->Direction[0] = (float)(rand() % 3000);
    o->Scale        = 30.f;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlare47()
{
    Vector(0.7f, 0.7f, 1.0f, o->Light);
    o->MultiUse     = rand() % 10;
    o->LifeTime     = 30 + o->MultiUse;
    o->MaxTails     = 15;
    o->Direction[0] = (float)(rand() % 3000);
    o->Scale        = 30.f;

    return Outcome::Resume;
}

Outcome JointBirth::ApplyFlareOtherwise()
{
    o->m_bCreateTails = false;

    return Outcome::Resume;
}
namespace
{
constexpr RibbonVariant<JointBirth> rulesForFlare[] = {
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs0OrSubTypeIs18>(
        [](const JointBirth& frame) { return frame.o->SubType == 0 || frame.o->SubType == 18; }),
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs20>(
        [](const JointBirth& frame) { return frame.o->SubType == 20; }),
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs10>(
        [](const JointBirth& frame) { return frame.o->SubType == 10; }),
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs14OrSubTypeIs15>(
        [](const JointBirth& frame) { return frame.o->SubType == 14 || frame.o->SubType == 15; }),
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs16>(
        [](const JointBirth& frame) { return frame.o->SubType == 16; }),
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs17>(
        [](const JointBirth& frame) { return frame.o->SubType == 17; }),
    RibbonRule<JointBirth, &JointBirth::HandleFlareWhenSubTypeIs2OrSubTypeIs24OrSubTypeIs50OrSubTypeIs51>(
        [](const JointBirth& frame) {
            return frame.o->SubType == 2 || frame.o->SubType == 24 || frame.o->SubType == 50 || frame.o->SubType == 51;
        }),
#ifdef GUILD_WAR_EVENT
    RibbonRule<JointBirth, &JointBirth::ApplyFlare21>([](const JointBirth& frame) { return frame.o->SubType == 21; }),
#endif
#ifdef GUILD_WAR_EVENT
    RibbonRule<JointBirth, &JointBirth::ApplyFlare22>([](const JointBirth& frame) { return frame.o->SubType == 22; }),
#endif
#ifdef GUILD_WAR_EVENT
    RibbonRule<JointBirth, &JointBirth::ApplyFlare40>([](const JointBirth& frame) { return frame.o->SubType == 40; }),
#endif
    RibbonRule<JointBirth, &JointBirth::ApplyFlare41>([](const JointBirth& frame) { return frame.o->SubType == 41; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare42>([](const JointBirth& frame) { return frame.o->SubType == 42; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare19>([](const JointBirth& frame) { return frame.o->SubType == 19; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare3>([](const JointBirth& frame) { return frame.o->SubType == 3; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare4Or6Or12>([](const JointBirth& frame) {
        return frame.o->SubType == 4 || frame.o->SubType == 6 || frame.o->SubType == 12;
    }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare5>([](const JointBirth& frame) { return frame.o->SubType == 5; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare7>([](const JointBirth& frame) { return frame.o->SubType == 7; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare8>([](const JointBirth& frame) { return frame.o->SubType == 8; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare9>([](const JointBirth& frame) { return frame.o->SubType == 9; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare11>([](const JointBirth& frame) { return frame.o->SubType == 11; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare25>([](const JointBirth& frame) { return frame.o->SubType == 25; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare13>([](const JointBirth& frame) { return frame.o->SubType == 13; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare23>([](const JointBirth& frame) { return frame.o->SubType == 23; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare43>([](const JointBirth& frame) { return frame.o->SubType == 43; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare44>([](const JointBirth& frame) { return frame.o->SubType == 44; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare45Or46>(
        [](const JointBirth& frame) { return frame.o->SubType == 45 || frame.o->SubType == 46; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlare47>([](const JointBirth& frame) { return frame.o->SubType == 47; }),
    RibbonRule<JointBirth, &JointBirth::ApplyFlareOtherwise>([](const JointBirth& frame) { return true; }),
};
}
Outcome JointBirth::OnBitmapFlare()
{
    o->LifeTime = 100;
    o->MaxTails = 20;
    o->Scale    = 10.f;
    if (auto result = FirstRibbonRule(*this, rulesForFlare); result != Outcome::Resume)
        return result;
    VectorCopy(birthTargetPosition, o->TargetPosition);
    return Outcome::Done;
}

void JointBirth::HandleFlare1Variant4()
{
    o->RenderType = RENDER_TYPE_ALPHA_BLEND_MINUS;
    o->LifeTime   = 0;
    o->Scale      = Scale;
    o->MaxTails   = 10;

    Vector(0.f, 0.f, 0.f, o->Angle);
    Vector(1.f, 1.f, 1.f, o->Light);
    o->StartPosition[0] = (birthTargetPosition[0] - o->Position[0]) / o->MaxTails;
    o->StartPosition[1] = (birthTargetPosition[1] - o->Position[1]) / o->MaxTails;
    o->StartPosition[2] = (birthTargetPosition[2] - o->Position[2]) / o->MaxTails;

    AngleMatrix(o->Angle, Matrix);

    for (int i = 0; i < o->MaxTails; i++)
    {
        VectorAdd(o->Position, o->StartPosition, o->Position);
        CreateTail(o, Matrix);
    }
}

void JointBirth::HandleFlare1Variant18()
{
    if (vPriorColor)
    {
        VectorCopy(vPriorColor, o->Light);
    }
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Scale      = Scale;
    o->MaxTails   = 7;
    o->Velocity   = 70.f;
}

void JointBirth::HandleFlare1Variant19()
{
    Vector(0.5f, 0.5f, 1.0f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Scale      = Scale;
    o->MaxTails   = 14;
    o->Velocity   = 30.f;
    o->LifeTime   = 50;
}

void JointBirth::HandleFlare1Variant20()
{
    Vector(0.5f, 0.5f, 1.0f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Scale      = Scale;
    o->MaxTails   = 14;
    o->Velocity   = 30.f;
    o->LifeTime   = 50;
}

void JointBirth::HandleFlare1WhenSubTypeIs10OrSubTypeIs11()
{
    Vector(0.7f, 0.7f, 0.7f, o->Light);
    o->MaxTails = 10;
}

Outcome JointBirth::Flare1BySubtype_0()
{
    o->Velocity = 0.f;
    Vector(Scale * 1.5f, 0.f, 0.f, o->Direction);
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_1()
{
    o->Velocity = 90.f;
    Vector(Scale * 1.5f, 0.f, 0.f, o->Direction);
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_2()
{
    o->Velocity = 180.f;
    Vector(Scale * 1.5f, 0.f, 0.f, o->Direction);
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_3()
{
    o->Velocity = 240.f;
    Vector(Scale * 1.5f, 0.f, 0.f, o->Direction);
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_4()
{
    {
        HandleFlare1Variant4();
    }
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_5()
{
    Vector(1.f, 1.f, 1.f, o->Light);
    o->RenderType      = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->RenderFace      = RENDER_FACE_TWO;
    o->LifeTime        = 50;
    o->MaxTails        = 8;
    o->Velocity        = 3.f;
    o->byOnlyOneRender = 2;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_6()
{
    Vector(1.f, 1.f, 1.f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->Scale      = Scale;
    o->MaxTails   = 16;
    o->Velocity   = 5.f;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_7()
{
    Vector(1.f, 1.f, 1.f, o->Light);
    Vector(0.f, 0.f, 0.f, o->Direction);
    o->RenderType   = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->Scale        = Scale;
    o->MaxTails     = 16;
    o->Velocity     = 10.f;
    o->TexType      = BITMAP_FLARE;
    o->Direction[0] = 15.f;
    o->Position[0]  = birthTargetPosition[0] + (float)cos((float)(rand() % 360)) * 40;
    o->Position[1]  = birthTargetPosition[1] - (float)sin((float)(rand() % 360)) * 40;
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_8()
{
    switch (o->SubType)
    {
        case 8:
        case 9:
            o->RenderFace = RENDER_FACE_TWO;
        case 10:
        case 11:
            o->RenderType      = RENDER_TYPE_ALPHA_BLEND_OTHER;
            o->Scale           = Scale;
            o->MaxTails        = 20;
            o->LifeTime        = 100;
            o->Velocity        = 0.f;
            o->byOnlyOneRender = 1;
            o->MultiUse        = SkillIndex;

            if (o->SubType == 10 || o->SubType == 11)
            {
                HandleFlare1WhenSubTypeIs10OrSubTypeIs11();
            }
            else
            {
                Vector(1.f, 1.f, 1.f, o->Light);
            }
            Vector(0.f, 0.f, 0.f, o->Direction);

            if (!CopyJointTargetTransform(o))
                return Outcome::Stop;
            if (o->SubType == 8)
            {
                o->Position[2] = 300.f;
            }
            else if (o->SubType == 9)
            {
                o->Position[2] += o->MultiUse;
            }
            return Outcome::Resume;
    }
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_12()
{
    Vector(0.6f, 0.2f, 0.8f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->Scale      = Scale;
    o->MaxTails   = 16;
    o->Velocity   = 70.f;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_13()
{
    Vector(0.7f, 0.7f, 0.3f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->Scale      = Scale;
    o->MaxTails   = 16;
    o->Velocity   = 70.f;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_14()
{
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Scale      = Scale;
    o->MaxTails   = 16;
    o->Velocity   = 70.f;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_15()
{
    Vector(0.4f, 0.9f, 0.5f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Scale      = Scale;
    o->MaxTails   = 16;
    o->Velocity   = 70.f;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_16()
{
    o->RenderType      = RENDER_TYPE_ALPHA_BLEND_OTHER;
    o->RenderFace      = RENDER_FACE_TWO;
    o->LifeTime        = 35;
    o->MaxTails        = 8;
    o->Velocity        = 7.f;
    o->byOnlyOneRender = 2;
    Vector(1.f, 0.5f, 0.3f, o->Light);

    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_17()
{
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    o->RenderType = RENDER_TYPE_ALPHA_BLEND;
    o->Scale      = Scale;  //+50.f;
    o->MaxTails   = 16;
    o->Velocity   = 70.f;
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_18()
{
    {
        HandleFlare1Variant18();
    }
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_19()
{
    {
        HandleFlare1Variant19();
    }
    return Outcome::Resume;
}
Outcome JointBirth::Flare1BySubtype_20()
{
    {
        HandleFlare1Variant20();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointBirth::*)()> variantsFlare1BySubtype[] = {
    {0, &JointBirth::Flare1BySubtype_0},   {1, &JointBirth::Flare1BySubtype_1},   {2, &JointBirth::Flare1BySubtype_2},
    {3, &JointBirth::Flare1BySubtype_3},   {4, &JointBirth::Flare1BySubtype_4},   {5, &JointBirth::Flare1BySubtype_5},
    {6, &JointBirth::Flare1BySubtype_6},   {7, &JointBirth::Flare1BySubtype_7},   {8, &JointBirth::Flare1BySubtype_8},
    {9, &JointBirth::Flare1BySubtype_8},   {10, &JointBirth::Flare1BySubtype_8},  {11, &JointBirth::Flare1BySubtype_8},
    {12, &JointBirth::Flare1BySubtype_12}, {13, &JointBirth::Flare1BySubtype_13}, {14, &JointBirth::Flare1BySubtype_14},
    {15, &JointBirth::Flare1BySubtype_15}, {16, &JointBirth::Flare1BySubtype_16}, {17, &JointBirth::Flare1BySubtype_17},
    {18, &JointBirth::Flare1BySubtype_18}, {19, &JointBirth::Flare1BySubtype_19}, {20, &JointBirth::Flare1BySubtype_20},
};
}
Outcome JointBirth::OnBitmapFlare1()
{
    o->LifeTime = PKKey;
    o->PKKey    = 0;
    o->MaxTails = 50;
    switch (o->Skill)
    {
        case 0:
            o->Scale = 20.f;
            Vector(0.5f, 0.5f, 0.5f, o->Light);
            break;

        case 1:
            o->Scale = 40.f;
            Vector(1.f, 0.5f, 0.f, o->Light);
            break;
        case 3:
            o->Scale = 20.f;
            if (Target != nullptr)
                VectorCopy(Target->Light, o->Light);
            break;
    }
    {
        static constexpr auto index   = SortVariants(variantsFlare1BySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    VectorCopy(birthTargetPosition, o->TargetPosition);
    return Outcome::Done;
}
}

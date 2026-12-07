// 职责：处理该视觉族的出生或固定步动作。
// 入口：LightningRibbons。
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
Outcome JointBirth::OnModelFenrirSkillThunder()
{
    o->Scale        = Scale;
    o->MaxTails     = 50;
    o->Velocity     = 50.f;
    o->LifeTime     = 20;
    o->bTileMapping = true;

    if (o->SubType == 0)
    {
        o->TexType = BITMAP_JOINT_THUNDER;
        Vector(0.7f, 1.0f, 0.7f, o->Light);
    }
    else if (o->SubType == 1)
    {
        o->TexType = BITMAP_JOINT_THUNDER;
        Vector(1.0f, 0.6f, 0.6f, o->Light);
    }
    else if (o->SubType == 2)
    {
        o->TexType = BITMAP_JOINT_THUNDER;
        Vector(0.7f, 0.7f, 1.0f, o->Light);
    }
    else if (o->SubType == 3)
    {
        o->TexType = BITMAP_JOINT_THUNDER;
        Vector(0.9f, 0.9f, 0.3f, o->Light);
    }
    else if (o->SubType == 4)
    {
        o->TexType = BITMAP_FLASH;
        Vector(0.1f, 0.8f, 0.1f, o->Light);
    }
    else if (o->SubType == 5)
    {
        o->TexType = BITMAP_FLASH;
        Vector(1.0f, 0.3f, 0.2f, o->Light);
    }
    else if (o->SubType == 6)
    {
        o->TexType = BITMAP_FLASH;
        Vector(0.2f, 0.3f, 1.0f, o->Light);
    }
    else if (o->SubType == 7)
    {
        o->TexType = BITMAP_FLASH;
        Vector(0.8f, 0.8f, 0.1f, o->Light);
    }
    return Outcome::Done;
}

void JointBirth::HandleJointThunderVariant10()
{
    o->bTileMapping = TRUE;
    o->LifeTime     = 0;
    o->Scale        = Scale;
    o->MaxTails     = 10;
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
            Position[0] = o->StartPosition[0] + rand() % 8 - 4;
            Position[1] = o->StartPosition[1] + rand() % 8 - 4;
        }
        else
        {
            Position[0] = o->StartPosition[0] + rand() % 16 - 8;
            Position[1] = o->StartPosition[1] + rand() % 16 - 8;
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

void JointBirth::HandleJointThunderVariant14()
{
    o->LifeTime = 0;
    o->Scale    = Scale;
    o->MaxTails = 10;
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
            Position[0] = o->StartPosition[0];
            Position[1] = o->StartPosition[1];
        }
        else
        {
            Position[0] = o->StartPosition[0];
            Position[1] = o->StartPosition[1];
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

void JointBirth::HandleJointThunderVariant15()
{
    o->RenderFace   = 0;
    o->LifeTime     = 80;
    o->MaxTails     = 0;
    o->MultiUse     = 0;
    int targetCount = 0;

    for (int j = 0; j < MAX_CHARACTERS_CLIENT; j++)
    {
        CHARACTER* tc = &CharactersClient[j];
        OBJECT*    to = &tc->Object;

        float dx       = o->Position[0] - to->Position[0];
        float dy       = o->Position[1] - to->Position[1];
        float Distance = sqrtf(dx * dx + dy * dy);
        if (Distance <= 400 && to->Live && tc->Dead == 0 && to->Kind == KIND_MONSTER && to->Visible && to != Target)
        {
            o->TargetIndex[targetCount++] = j;
        }

        if (targetCount >= 5)
            break;
    }
    o->Weapon   = targetCount * 15;
    o->MultiUse = 0;

    VectorCopy(birthTargetPosition, o->StartPosition);
    o->StartPosition[2] += 150.f;
}

void JointBirth::HandleJointThunderVariant9()
{
    o->Velocity = 80.f + (float)(rand() % 20);
    o->LifeTime = 30;

    o->Light[0] = (rand() % 10) / 15.f + 0.1f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    VectorCopy(o->Position, o->StartPosition);
}

void JointBirth::HandleJointThunderVariant19()
{
    o->MaxTails = 30;
    o->LifeTime = 2;
    o->Velocity = o->Scale * 3.0f;
    VectorCopy(o->Position, o->StartPosition);
}

void JointBirth::HandleJointThunderVariant25()
{
    o->LifeTime = 20;
    o->MaxTails = 8;

    o->Velocity = 20.f + (float)(rand() % 10);
}

Outcome JointBirth::JointThunderBySubtype_0()
{
    o->LifeTime = 2;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_1()
{
    o->Velocity = 20.f + (float)(rand() % 10);
    o->LifeTime = rand() % 8 + 8;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_2()
{
    o->LifeTime = 2;
    Vector(1.f, 0.1f, 0.f, o->Light);
    Vector(0.f, -150.f, 0.f, BitePosition);  //42
    Models[MODEL_PLAYER].TransformPosition(o->Target->BoneTransform[33], BitePosition, o->TargetPosition, true);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_3()
{
    o->Velocity = SkillIndex;
    o->PKKey    = -1;
    o->LifeTime = PKKey;
    o->MaxTails = SkillIndex;
    Vector(0.5f, 0.5f, 1.f, o->Light);
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_4()
{
    o->Velocity = 60.f;
    o->LifeTime = 20;
    o->MaxTails = 10;
    Vector(0.f, 0.f, 0.f, o->Direction);
    Vector(0.5f, 0.5f, 1.f, o->Light);
    VectorCopy(birthTargetPosition, o->TargetPosition);
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_5()
{
    o->Velocity = -60.f;
    o->LifeTime = 20;
    o->MaxTails = 10;
    Vector(0.f, 0.f, 0.f, o->Direction);
    Vector(0.5f, 0.5f, 1.f, o->Light);
    VectorCopy(birthTargetPosition, o->TargetPosition);
    VectorCopy(o->Position, o->StartPosition);
    o->TargetPosition[2] += 600.f;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_6()
{
    o->LifeTime       = rand() % 20 + 6;
    o->m_bCreateTails = false;
    o->Velocity       = 15.f + (float)(rand() % 10);

    o->Light[0] = (rand() % 10) / 15.f + 0.1f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_7()
{
    o->bTileMapping = TRUE;
    o->Velocity     = 5.f;
    o->MaxTails     = 3;
    o->LifeTime     = 1;
    Vector(0.5f, 0.5f, 1.f, o->Light);
    VectorCopy(o->Position, o->StartPosition);

    MoveHumming(o->Position, o->Angle, o->TargetPosition, 360.f);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_8()
{
    o->Scale    = 5.f;
    o->Velocity = (float)(rand() % 10 + 6);
    o->LifeTime = rand() % 8 + 8;
    o->MaxTails = 2;
    Vector(1.f, 1.f, 1.f, o->Light);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_9()
{
    {
        HandleJointThunderVariant9();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_10()
{
    {
        HandleJointThunderVariant10();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_11()
{
    Vector(1.0f, 0.5f, 0.1f, o->Light);
    o->LifeTime = 2;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_12()
{
    Vector(1.0f, 0.1f, 0.1f, o->Light);
    o->LifeTime = 10;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_13()
{
    Vector(1.0f, 0.1f, 0.1f, o->Light);
    o->LifeTime = 2;
    o->SubType  = 11;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_14()
{
    {
        HandleJointThunderVariant14();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_15()
{
    {
        HandleJointThunderVariant15();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_16()
{
    o->Velocity = 20.f + (float)(rand() % 10);
    o->LifeTime = rand() % 2 + 2;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_17()
{
    o->Velocity = 20.f + (float)(rand() % 10);
    o->LifeTime = 10;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_18()
{
    o->Velocity = 80.f;
    o->MaxTails = 5;
    o->LifeTime = 10;
    o->Light[0] = o->Light[1] = o->Light[2] = 1.0f;
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_19()
{
    {
        HandleJointThunderVariant19();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_21()
{
    o->LifeTime = 2;
    Vector(1.f, 0.5f, 0.4f, o->Light);
    Vector(0.f, -150.f, 0.f, BitePosition);  //42
    Models[MODEL_PLAYER].TransformPosition(o->Target->BoneTransform[33], BitePosition, o->TargetPosition, true);
    return Outcome::Resume;
    // ChainLighting
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_22()
{
    o->LifeTime = 15;
    o->Scale    = Scale + (rand() % 50 + 50) * 0.1f;
    o->MaxTails = 30;
    o->Velocity = 20.f;
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_25()
{
    {
        HandleJointThunderVariant25();
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_26()
{
    o->Velocity = 20.f + (float)(rand() % 10);
    o->LifeTime = rand() % 8 + 8;

    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_27()
{
    {
        o->LifeTime = 2;
    }
    return Outcome::Resume;
}
Outcome JointBirth::JointThunderBySubtype_33()
{
    Vector(0.3f, 0.3f, 1.0f, o->Light);
    o->Velocity = 20.f + (float)(rand() % 10);
    o->LifeTime = rand() % 2 + 2;
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (JointBirth::*)()> variantsJointThunderBySubtype[] = {
    {0, &JointBirth::JointThunderBySubtype_0},   {20, &JointBirth::JointThunderBySubtype_0},
    {1, &JointBirth::JointThunderBySubtype_1},   {2, &JointBirth::JointThunderBySubtype_2},
    {3, &JointBirth::JointThunderBySubtype_3},   {4, &JointBirth::JointThunderBySubtype_4},
    {5, &JointBirth::JointThunderBySubtype_5},   {6, &JointBirth::JointThunderBySubtype_6},
    {7, &JointBirth::JointThunderBySubtype_7},   {8, &JointBirth::JointThunderBySubtype_8},
    {9, &JointBirth::JointThunderBySubtype_9},   {10, &JointBirth::JointThunderBySubtype_10},
    {11, &JointBirth::JointThunderBySubtype_11}, {12, &JointBirth::JointThunderBySubtype_12},
    {13, &JointBirth::JointThunderBySubtype_13}, {14, &JointBirth::JointThunderBySubtype_14},
    {15, &JointBirth::JointThunderBySubtype_15}, {16, &JointBirth::JointThunderBySubtype_16},
    {17, &JointBirth::JointThunderBySubtype_17}, {18, &JointBirth::JointThunderBySubtype_18},
    {19, &JointBirth::JointThunderBySubtype_19}, {21, &JointBirth::JointThunderBySubtype_21},
    {22, &JointBirth::JointThunderBySubtype_22}, {23, &JointBirth::JointThunderBySubtype_22},
    {24, &JointBirth::JointThunderBySubtype_22}, {25, &JointBirth::JointThunderBySubtype_25},
    {26, &JointBirth::JointThunderBySubtype_26}, {27, &JointBirth::JointThunderBySubtype_27},
    {28, &JointBirth::JointThunderBySubtype_27}, {33, &JointBirth::JointThunderBySubtype_33},
};
}
Outcome JointBirth::OnBitmapJointThunder()
{
    o->Scale    = Scale;
    o->MaxTails = 50;
    o->Velocity = 50.f;
    {
        static constexpr auto index   = SortVariants(variantsJointThunderBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

void JointBirth::HandleJointThunder1WhenSubTypeIs1OrSubTypeIs2OrSubTypeIs3OrSubTypeIs5OrSu()
{
    o->MaxTails = 50;
    o->LifeTime = 20;
    o->Position[0] += (float)(rand() % 10 - 5);
    o->Position[1] += rand() % 10 - 5;

    if (o->SubType == 7)
    {
        o->m_bCreateTails = false;
        o->Position[2] += 1050.0f;
    }
    else
    {
        o->Position[2] += 800.f;
    }
    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(birthTargetPosition, o->TargetPosition);

    if (o->SubType == 1)
    {
        o->m_bCreateTails = false;
    }
    VectorCopy(o->Position, o->StartPosition);

    if (o->SubType == 5)
    {
        Vector(1.f, 0.5f, 0.2f, o->Light);
    }
    else if (o->SubType == 6)
    {
        o->Velocity = 0.3f;
        Vector(1.0f, 1.0f, 1.0f, o->Light);
        o->Position[2] += 700.f;
    }
}

void JointBirth::HandleJointThunder1WhenSubTypeIs12()
{
    o->Velocity       = 80.f + (float)(rand() % 20);
    o->Light[2]       = (float)o->MaxTails;
    o->MaxTails       = 30;
    o->LifeTime       = 4;
    o->m_bCreateTails = false;
    VectorCopy(o->Position, o->StartPosition);

    vec3_t p1, p2;
    Vector(0.f, o->Scale / 1.0f, 0.f, p1);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, p2);

    Vector(p2[0] * o->Scale / 2.0f, p2[1] * o->Scale / 2.0f, p2[2] * o->Scale / 2.0f, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
    VectorCopy(o->Position, o->StartPosition);

    int iScale           = 1;
    iScale               = (int)(o->Scale / 4.0f);
    o->TargetPosition[0] = birthTargetPosition[0] + rand() % (iScale * 2) - iScale;
    o->TargetPosition[1] = birthTargetPosition[1] + rand() % (iScale * 2) - iScale;
    o->TargetPosition[2] = birthTargetPosition[2] + rand() % (iScale * 2) - iScale;
}

void JointBirth::HandleJointThunder1WhenSubTypeIs4()
{
    o->MaxTails         = 50;
    o->LifeTime         = 20;
    o->m_bCreateTails   = false;
    o->byOnlyOneRender  = 2;
    o->TargetIndex[0]   = (int)(o->MaxTails / 1.5f);
    o->TargetIndex[1]   = o->MaxTails - 1;
    o->StartPosition[0] = (float)(1.f / o->MaxTails);
    o->StartPosition[1] = (float)(1.f / (o->MaxTails - o->TargetIndex[0] - 1));
    Vector(0.f, 0.f, 0.f, o->Angle);
    Vector(1.f, 0.8f, 1.f, o->Light);
    VectorCopy(birthTargetPosition, o->TargetPosition);
    o->TargetPosition[2] += 100.f;
    o->Angle[2] = CreateAngle2D(o->Position, o->TargetPosition);
}

void JointBirth::HandleJointThunder1WhenSubTypeIs8()
{
    o->MaxTails       = 50;
    o->LifeTime       = 20;
    o->m_bCreateTails = false;

    o->Position[0] += (float)(rand() % 10 - 5);
    o->Position[1] += rand() % 10 - 5;
    o->Position[2] += 1100.0f;

    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(birthTargetPosition, o->TargetPosition);
    VectorCopy(o->Position, o->StartPosition);
}

Outcome JointBirth::OnBitmapJointThunder1()
{
    o->Scale   = Scale;
    o->TexType = BITMAP_JOINT_THUNDER;

    if (o->SubType == 0)
    {
        o->MaxTails = 50;

        o->Velocity = 80.f + (float)(rand() % 20);
        o->LifeTime = 20;

        o->Light[2] = (float)o->MaxTails;
        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 1 || o->SubType == 2 || o->SubType == 3 || o->SubType == 5 || o->SubType == 6 ||
             o->SubType == 7)
    {
        HandleJointThunder1WhenSubTypeIs1OrSubTypeIs2OrSubTypeIs3OrSubTypeIs5OrSu();
    }
    else if (o->SubType == 4)
    {
        HandleJointThunder1WhenSubTypeIs4();
    }
    else if (o->SubType == 8)
    {
        HandleJointThunder1WhenSubTypeIs8();
    }
    else if (o->SubType == 9)
    {
        o->MaxTails       = 50;
        o->LifeTime       = 20;
        o->m_bCreateTails = false;

        o->Position[0] -= 50.0f;

        Vector(0.f, 0.f, 0.f, o->Angle);
        VectorCopy(birthTargetPosition, o->TargetPosition);
        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 10)
    {
        o->MaxTails       = 50;
        o->LifeTime       = 20;
        o->m_bCreateTails = false;

        o->Position[1] -= 350.0f;

        Vector(0.f, 0.f, 0.f, o->Angle);
        VectorCopy(birthTargetPosition, o->TargetPosition);
        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 11)
    {
        o->Velocity = 80.f + (float)(rand() % 20);
        o->Light[2] += 0.2f;
        o->LifeTime = 5;
        o->MaxTails = 30;
        VectorCopy(o->Position, o->StartPosition);
        VectorCopy(birthTargetPosition, o->TargetPosition);
    }
    else if (o->SubType == 12)
    {
        HandleJointThunder1WhenSubTypeIs12();
    }
    return Outcome::Done;
}
}

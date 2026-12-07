// 职责：处理该视觉族的出生或固定步动作。
// 入口：LightningRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "RibbonVariants.h"
#include "VariantTable.h"
#include "Render/Effects/VisualChance.h"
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
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
void JointMotion::HandleFenrirSkillThunderWhenScaleIs50F()
{
    CreateParticleFpsChecked(BITMAP_ENERGY, o->Position, o->Angle, o->Light);
    vec3_t Position;
    if (Render::Effects::VisualChance(8))
    {
        Vector((float)(rand() % 64 - 32), (float)(rand() % 64 - 32), (float)(rand() % 64 - 32), Position);
        VectorAdd(Position, o->TargetPosition, Position);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light);
    }
}

Outcome JointMotion::OnModelFenrirSkillThunder()
{
    for (int j = 0; j < o->MaxTails; j++)
    {
        if (o->Target)
        {
            VectorCopy(o->Target->Position, o->TargetPosition);
            o->TargetPosition[2] += 80.f;
        }

        Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 50.f);

        const float safeScale = o->Scale != 0.f ? o->Scale : 1.f;
        o->Direction[0]       = (float)(rand() % 1024 - 512) / safeScale;
        o->Direction[2]       = (float)(rand() % 1024 - 512) / safeScale;

        vec3_t Angle;
        VectorAdd(o->Angle, o->Direction, Angle);
        float Matrix[3][4];
        AngleMatrix(Angle, Matrix);
        CreateTail(o, Matrix);

        if (Distance < o->Velocity * 1.5f)
        {
            if (o->Scale == 50.f)
            {
                HandleFenrirSkillThunderWhenScaleIs50F();
            }
            break;
        }

        if (o->Scale >= 50.f)
        {
            Luminosity = (float)(rand() % 4 + 4) * 0.04f;
            Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity * 0.4f, Light);
            TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        }

        Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, Position);
        VectorRotate(Position, Matrix, p);
        VectorAddScaled(o->Position, p, o->Position, FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

void JointMotion::HandleJointThunderWhenSubTypeIs15AndIntLifeTime2Is0()
{
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, o->Position, o->StartPosition, o->Angle, 0, NULL, 50.f);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, o->Position, o->StartPosition, o->Angle, 0, NULL, 10.f);
    CreateParticleFpsChecked(BITMAP_ENERGY, o->Position, o->Angle, Light);

    vec3_t Angle;
    VectorCopy(o->StartPosition, Position);
    Position[2] += (100.f) * FPS_ANIMATION_FACTOR;

    for (int i = 0; i < o->MultiUse; ++i)
    {
        if ((i % 15) == 0)
        {
            int slot = i / 15;
            if (slot < 0 || slot >= 5)
                break;
            int charIdx = o->TargetIndex[slot];
            if (charIdx < 0 || charIdx >= MAX_CHARACTERS_CLIENT)
                continue;
            CHARACTER* tc = &CharactersClient[charIdx];
            OBJECT*    to = &tc->Object;

            if (to->Live && tc->Dead == 0 && to->Kind == KIND_MONSTER && to->Visible)
            {
                VectorCopy(to->Position, o->TargetPosition);
                VectorCopy(o->Angle, Angle);
                o->TargetPosition[2] += 100.f;
                Angle[2] = CreateAngle2D(o->Position, o->TargetPosition);

                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->TargetPosition, Angle, 0, NULL, 50.f);
                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, o->TargetPosition, Angle, 0, NULL, 10.f);

                VectorCopy(o->TargetPosition, Position);
            }
        }
    }

    if (o->MultiUse < o->Weapon)
    {
        if (((int)o->LifeTime % 2) == 0)
            o->MultiUse += FPS_ANIMATION_FACTOR;
    }
}

void JointMotion::HandleJointThunderWhenScaleIs50F()
{
    CreateParticleFpsChecked(BITMAP_ENERGY, o->Position, o->Angle, o->Light);
    vec3_t Position;
    if (Render::Effects::VisualChance(8))
    {
        Vector((float)(rand() % 64 - 32), (float)(rand() % 64 - 32), (float)(rand() % 64 - 32), Position);
        VectorAdd(Position, o->TargetPosition, Position);
        CreateParticle(BITMAP_SMOKE, o->Position, o->Angle, o->Light);
    }
    if (o->SubType == 0 || o->SubType == 27)
    {
        if ((int)JointTimeMs() % 1000 < 500 && Render::Effects::VisualChance(16))
        {
            Vector((float)(rand() % 100 - 50), (float)(rand() % 100 - 50), (float)(rand() % 120 - 60), Position);
            VectorAdd(Position, o->TargetPosition, Position);
            CreateJoint(BITMAP_JOINT_THUNDER, Position, o->TargetPosition, o->Angle, 28, o->Target,
                        6.0f + (float)(rand() % 8), -1, 0, 0, 0, o->Light);
        }
    }
}

void JointMotion::HandleJointThunderWhenSubTypeIs0OrSubTypeIs11OrSubTypeIs2OrSubTypeIs18Or()
{
    Luminosity = (float)(rand() % 4 + 4) * 0.04f;

    if (o->SubType == 0 || o->SubType == 11 || o->SubType == 18 || o->SubType == 27)
    {
        Vector(Luminosity * 0.1f, Luminosity * 0.1f, Luminosity * 0.5f, Light);
    }
    else
    {
        Vector(Luminosity * 0.4f, Luminosity * 0.1f, Luminosity * 0.1f, Light);
    }

    if (o->SubType == 27)
        VectorCopy(o->Light, Light);

    TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
}

void JointMotion::HandleJointThunderVariant25()
{
    if (o->Target)
    {
        VectorCopy(o->Target->Position, o->TargetPosition);
        o->TargetPosition[2] += 80.f;
    }

    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 40.f);
}

void JointMotion::HandleJointThunderWhenSubTypeIs4()
{
    VectorCopy(o->TargetPosition, Position);
    Position[2] += (30.f) * FPS_ANIMATION_FACTOR;
    TrackJointSprite(BITMAP_SHINY + 1, Position, (float)(rand() % 8 + 8) * 0.2f, o->Light, NULL, (float)(rand() % 360));
}

void JointMotion::HandleJointThunderWhenSubTypeIs19()
{
    o->Direction[0] = (float)(rand() % 1024 - 512) / o->Scale;
    o->Direction[1] = (float)(rand() % 1024 - 512) / o->Scale;
    o->Direction[2] = (float)(rand() % 1024 - 512) / o->Scale;
}

void JointMotion::HandleJointThunderWhenTarget()
{
    VectorCopy(o->Target->Position, o->TargetPosition);
    o->TargetPosition[2] += 80.f;
}

void JointMotion::HandleJointThunderWhenSubTypeIs1OrSubTypeIs28()
{
    o->Direction[0] = (float)(rand() % 256 - 128);
    o->Direction[2] = (float)(rand() % 256 - 128);
}

void JointMotion::HandleJointThunderWhenSubTypeIs6()
{
    o->Direction[0] = (float)(rand() % 100 + 20);
    o->Direction[2] = (float)(rand() % 100 + 20);
}

void JointMotion::HandleJointThunderWhenSubTypeIs7()
{
    o->Direction[0] = (float)(rand() % 100 + 20);
    o->Direction[2] = (float)(rand() % 100 + 20);
}

void JointMotion::HandleJointThunderWhenSubTypeIs11()
{
    o->Direction[0] = (float)(rand() % 1024 - 512) * 0.7f / o->Scale;
    o->Direction[2] = (float)(rand() % 1024 - 512) * 0.7f / o->Scale;
}

void JointMotion::HandleJointThunderWhenSubTypeIs18()
{
    o->Direction[0] = (float)(rand() % 64 - 32);
    o->Direction[2] = (float)(rand() % 64 - 32);
}

void JointMotion::HandleJointThunderOtherwiseSubTypeIs19()
{
    o->Direction[0] = (float)(rand() % 1024 - 512) / o->Scale;
    o->Direction[2] = (float)(rand() % 1024 - 512) / o->Scale;
}

void JointMotion::HandleJointThunderWhenSubTypeIs24(auto& pSourceObj, auto& vPos)
{
    VectorCopy(pSourceObj->Position, vPos);
    vPos[2] += (80.0f) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleJointThunderWhenSubTypeIs3()
{
    if (Distance > 150)
    {
        o->LifeTime = 0;
    }
}

void JointMotion::HandleJointThunderWhenScaleAtLeast50FAndSubTypeNot4AndSubTypeNot7()
{
    if (o->SubType == 0 || o->SubType == 11 || o->SubType == 2 || o->SubType == 18 || o->SubType == 27)
    {
        HandleJointThunderWhenSubTypeIs0OrSubTypeIs11OrSubTypeIs2OrSubTypeIs18Or();
    }
}

Outcome JointMotion::JointThunderBySubtype_0(auto& j)
{
    if (o->Target)
    {
        HandleJointThunderWhenTarget();
    }

    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 50.f);

    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_3(auto& j)
{
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 50.f);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_4(auto& j)
{
    Position[0] = o->TargetPosition[0];
    Position[1] = o->TargetPosition[1];
    Position[2] = o->TargetPosition[2] - 300.f;

    Distance = MoveHumming(o->Position, o->Angle, Position, -10);  //-25.f);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_5(auto& j)
{
    Position[0] = o->TargetPosition[0];
    Position[1] = o->TargetPosition[1];
    Position[2] = o->TargetPosition[2] + 600.f;

    Distance = MoveHumming(Position, o->Angle, o->Position, -10);  //-25.f);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_6(auto& j)
{
    if (o->Target == nullptr)
        return Outcome::Resume;
    VectorCopy(o->Target->Position, o->TargetPosition);
    o->TargetPosition[0] += ((2050.f + rand() % 200)) * FPS_ANIMATION_FACTOR;
    o->TargetPosition[1] += ((2050.f + rand() % 200)) * FPS_ANIMATION_FACTOR;
    o->TargetPosition[2] -= (10000.f) * FPS_ANIMATION_FACTOR;

    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition,
                           (float)(rand() % 100 + 50));  //-25.f);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_7(auto& j)
{
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, (float)(rand() % 100 + 50));
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_9(auto& j)
{
    Distance = MoveHumming(o->Position, o->Angle, Position, (float)(rand() % 80 + 60.f));
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_12(auto& j)
{
    {
        if (o->Target == nullptr || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS)
            return Outcome::Resume;
        BMD*   b = &Models[o->Target->Type];
        vec3_t Pos1;
        Vector(0.0f, -100.0f, 0.0f, Pos1);
        b->TransformPosition(g_fBoneSave[3], Pos1, o->Position, true);
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_18(auto& j)
{
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 110.f);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_19(auto& j)
{
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 25.f + o->Scale);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_20(auto& j)
{
    o->TargetPosition[2] += 100.f;
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 100.f);
    return Outcome::Resume;
    // ChainLighting
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_22(auto& j)
{
    if (!o->Target)
    {
        o->Live = false;
        return Outcome::Stop;
    }
    if (j == 0)
    {
        OBJECT* pSourceObj = o->Target;
        if (pSourceObj->Type < 0 || pSourceObj->Type >= MAX_MODELS)
            return Outcome::Resume;
        int targetIdx = FindCharacterIndex(o->m_sTargetIndex);
        if (targetIdx < 0 || targetIdx >= MAX_CHARACTERS_CLIENT)
            return Outcome::Resume;
        CHARACTER* pTargetChar = &CharactersClient[targetIdx];
        if (!pTargetChar->Object.Live || pTargetChar->Dead || !std::isfinite(o->Scale) || o->Scale == 0.f)
            return Outcome::Resume;
        OBJECT* pTargetObj = &pTargetChar->Object;
        vec3_t  vRelativePos, vPos, vAngle;
        BMD*    pModel = &Models[pSourceObj->Type];
        Vector(0.f, 0.f, 0.f, vRelativePos);
        if (o->SubType == 22)
        {
            if (pSourceObj->BoneTransform == nullptr || pModel->NumBones <= 37)
                return Outcome::Resume;
            pModel->TransformPosition(pSourceObj->BoneTransform[37], vRelativePos, vPos, true);
        }
        else if (o->SubType == 23)
        {
            if (pSourceObj->BoneTransform == nullptr || pModel->NumBones <= 28)
                return Outcome::Resume;
            pModel->TransformPosition(pSourceObj->BoneTransform[28], vRelativePos, vPos, true);
        }
        else if (o->SubType == 24)
        {
            HandleJointThunderWhenSubTypeIs24(pSourceObj, vPos);
        }

        o->Direction[0] = (float)(rand() % 1024 - 512 / o->Scale);
        o->Direction[2] = (float)(rand() % 1024 - 512 / o->Scale);
        VectorAdd(o->Angle, o->Direction, vAngle);
        float fMatrix[3][4];
        AngleMatrix(vAngle, fMatrix);
        CreateTail(o, fMatrix);

        VectorCopy(vPos, o->Position);
        VectorCopy(pTargetObj->Position, o->TargetPosition);

        o->TargetPosition[2] += 80.f;
    }
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, o->Velocity);
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_25(auto& j)
{
    {
        HandleJointThunderVariant25();
    }
    return Outcome::Resume;
}
Outcome JointMotion::JointThunderBySubtype_Default(auto& j)
{
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 25.f);
    return Outcome::Resume;
}
namespace
{
template <class T0>
constexpr std::pair<int, Outcome (JointMotion::*)(T0&)> variantsJointThunderBySubtype[] = {
    {0, &JointMotion::JointThunderBySubtype_0<T0>},   {1, &JointMotion::JointThunderBySubtype_0<T0>},
    {2, &JointMotion::JointThunderBySubtype_0<T0>},   {16, &JointMotion::JointThunderBySubtype_0<T0>},
    {21, &JointMotion::JointThunderBySubtype_0<T0>},  {27, &JointMotion::JointThunderBySubtype_0<T0>},
    {28, &JointMotion::JointThunderBySubtype_0<T0>},  {33, &JointMotion::JointThunderBySubtype_0<T0>},
    {3, &JointMotion::JointThunderBySubtype_3<T0>},   {4, &JointMotion::JointThunderBySubtype_4<T0>},
    {5, &JointMotion::JointThunderBySubtype_5<T0>},   {6, &JointMotion::JointThunderBySubtype_6<T0>},
    {7, &JointMotion::JointThunderBySubtype_7<T0>},   {9, &JointMotion::JointThunderBySubtype_9<T0>},
    {12, &JointMotion::JointThunderBySubtype_12<T0>}, {18, &JointMotion::JointThunderBySubtype_18<T0>},
    {19, &JointMotion::JointThunderBySubtype_19<T0>}, {20, &JointMotion::JointThunderBySubtype_20<T0>},
    {22, &JointMotion::JointThunderBySubtype_22<T0>}, {23, &JointMotion::JointThunderBySubtype_22<T0>},
    {24, &JointMotion::JointThunderBySubtype_22<T0>}, {25, &JointMotion::JointThunderBySubtype_25<T0>},
};
}
void JointMotion::SelectThunderTailDirection()
{
    if (o->SubType == 1 || o->SubType == 28)
    {
        HandleJointThunderWhenSubTypeIs1OrSubTypeIs28();
    }
    else if (o->SubType == 4)
    {
        o->Direction[0] = (float)(rand() % 64 - 32);
    }
    else if (o->SubType == 5)
    {
        o->Direction[0] = (float)(rand() % 32 - 16);
    }
    else if (o->SubType == 6)
    {
        HandleJointThunderWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        HandleJointThunderWhenSubTypeIs7();
    }
    else if (o->SubType == 11)
    {
        HandleJointThunderWhenSubTypeIs11();
    }
    else if (o->SubType == 18)
    {
        HandleJointThunderWhenSubTypeIs18();
    }
    else if (o->SubType == 19)
    {
        HandleJointThunderWhenSubTypeIs19();
    }
    else
    {
        HandleJointThunderOtherwiseSubTypeIs19();
    }
}

void JointMotion::PlaceThunderHead()
{
    switch (o->SubType)
    {
        case 4:
        case 5:
            VectorCopy(o->TargetPosition, o->Position);
            if (o->SubType == 4)
            {
                HandleJointThunderWhenSubTypeIs4();
            }
            break;

        case 9:
            Position[0] = o->TargetPosition[0] + rand() % 200 - 100;
            Position[1] = o->TargetPosition[1] + rand() % 200 - 100;
            Position[2] = o->TargetPosition[2];
        case 6:
        case 7:
        case 18:
        case 19:
            VectorCopy(o->StartPosition, o->Position);
            break;
    }
}

Outcome JointMotion::OnBitmapJointThunder()
{
    if ((o->SubType == 6 && o->LifeTime > 4) || o->SubType == 8)
        return Outcome::Done;

    PlaceThunderHead();
    for (int j = 0; j < o->MaxTails; j++)
    {
        if (o->SubType == 15)
            break;

        {
            static constexpr auto index =
                SortVariants(variantsJointThunderBySubtype<std::remove_reference_t<decltype(j)>>);
            const auto handler = PickVariant(index, o->SubType);
            const auto action  = handler ? (this->*handler)(j) : JointThunderBySubtype_Default(j);
            if (action != Outcome::Resume)
                return action;
        }

        SelectThunderTailDirection();

        vec3_t Angle;
        VectorAddScaled(o->Angle, o->Direction, Angle, FPS_ANIMATION_FACTOR);
        float Matrix[3][4];
        AngleMatrix(Angle, Matrix);
        CreateTail(o, Matrix);

        if (o->SubType == 3)
        {
            HandleJointThunderWhenSubTypeIs3();
        }
        else if (Distance < o->Velocity * 1.5f &&
                 (o->SubType != 6 && o->SubType != 9 && o->SubType != 7 && o->SubType != 18 && o->SubType != 19))
        {
            if (o->Scale == 50.f)
            {
                HandleJointThunderWhenScaleIs50F();
            }
            break;
        }

        if (o->Scale >= 50.f && o->SubType != 4 && o->SubType != 7)
        {
            HandleJointThunderWhenScaleAtLeast50FAndSubTypeNot4AndSubTypeNot7();
        }

        Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, Position);
        VectorRotate(Position, Matrix, p);
        VectorAddScaled(o->Position, p, o->Position, FPS_ANIMATION_FACTOR);
    }
    if (o->SubType == 7 || o->SubType == 18)
    {
        VectorCopy(o->TargetPosition, o->Position);
    }

    else if (o->SubType == 15 && ((int)o->LifeTime % 2) == 0)
    {
        HandleJointThunderWhenSubTypeIs15AndIntLifeTime2Is0();
    }
    return Outcome::Done;
}

void JointMotion::HandleJointThunder1WhenSubTypeIs1OrSubTypeIs2OrSubTypeIs3OrSubTypeIs5OrSu()
{
    VectorCopy(o->StartPosition, o->Position);
    AngleMatrix(o->Angle, Matrix);
    for (int i = 0; i < o->MaxTails - 5; ++i)
    {
        if (o->SubType == 6)
        {
            o->Position[0] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
            o->Position[1] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
            o->Position[2] -= (13.f) * FPS_ANIMATION_FACTOR;
        }
        else
        {
            o->Position[0] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
            o->Position[1] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;

            if (o->SubType == 7)
            {
                o->Position[2] -= (20.0f) * FPS_ANIMATION_FACTOR;
            }
            else
            {
                o->Position[2] -= (16.f) * FPS_ANIMATION_FACTOR;
            }
        }
        CreateTail(o, Matrix);
    }
    VectorSubtract(o->TargetPosition, o->Position, Position);
    VectorScale(Position, 0.2f, Position);

    for (int i = o->MaxTails - 5; i < o->MaxTails - 1; ++i)
    {
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        o->Position[0] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);

    if (o->LifeTime < 4)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }

    if (o->SubType == 2)
    {
        Vector(o->Light[0] * 0.5f, o->Light[1] * 0.6f, o->Light[2], Light);

        TrackJointSprite(BITMAP_SHINY + 1, o->TargetPosition, 1.5f, Light, NULL, (float)((rand() % 360)));
        TrackJointSprite(BITMAP_SHINY + 1, o->TargetPosition, 1.5f, Light, NULL, (float)((rand() % 360)));
        CreateParticleFpsChecked(BITMAP_TRUE_BLUE, o->TargetPosition, o->Angle, Light);
    }
    else if (o->SubType == 3)
    {
        Vector(o->Light[0] * 0.5f, o->Light[1] * 0.6f, o->Light[2], Light);

        CreateEffect(MODEL_ICE, o->TargetPosition, o->Angle, Light);
    }
    else if (o->SubType == 6)
    {
        o->TargetPosition[2] = RequestTerrainHeight(o->TargetPosition[0], o->TargetPosition[1]) + 30.f;
        CreateParticleFpsChecked(BITMAP_TRUE_BLUE, o->TargetPosition, o->Angle, Light, 0, 2.0f);
    }
}

void JointMotion::HandleJointThunder1WhenTargetNotNULL()
{
    VectorCopy(o->Target->Position, o->Position);
    AngleMatrix(o->Angle, Matrix);

    VectorSubtract(o->TargetPosition, o->Position, Position);
    VectorScale(Position, o->StartPosition[0], Position);

    for (int i = 0; i < o->TargetIndex[0]; ++i)
    {
        CreateTail(o, Matrix);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        o->Position[0] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
    }

    float width = o->TargetIndex[1] / 2.f;

    VectorSubtract(o->TargetPosition, o->Position, Position);
    VectorScale(Position, o->StartPosition[1], Position);

    for (int i = o->TargetIndex[0]; i < o->TargetIndex[1]; ++i)
    {
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        CreateTail(o, Matrix);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);

    TrackJointSprite(BITMAP_SHINY + 1, o->TargetPosition, 1.5f, o->Light, NULL, (float)((rand() % 360)));
    TrackJointSprite(BITMAP_SHINY + 1, o->TargetPosition, 1.5f, o->Light, NULL, (float)((rand() % 360)));
    if (o->LifeTime < 8)
    {
        VectorScale(o->Light, powf(1.f / 1.4f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleJointThunder1WhenLifeTimeAfter15()
{
    Position[0] = o->TargetPosition[0] + rand() % 200 - 100;
    Position[1] = o->TargetPosition[1] + rand() % 100 - 50;
    Position[2] = o->TargetPosition[2];

    VectorCopy(o->StartPosition, o->Position);

    for (int j = 0; j < o->MaxTails; j++)
    {
        Distance = MoveHumming(o->Position, o->Angle, Position, (float)(rand() % 80 + 60.f));

        const float safeScale = o->Scale != 0.f ? o->Scale : 1.f;
        o->Direction[0]       = (float)(rand() % 1400 - 700) / safeScale;
        o->Direction[2]       = (float)(rand() % 1400 - 700) / safeScale;

        vec3_t Angle;
        VectorAdd(o->Angle, o->Direction, Angle);
        float Matrix[3][4];
        AngleMatrix(Angle, Matrix);
        CreateTail(o, Matrix);

        Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
        vec3_t vTempPos;
        VectorCopy(p, vTempPos);
        VectorRotate(vTempPos, Matrix, p);
        VectorAddScaled(o->Position, p, o->Position, FPS_ANIMATION_FACTOR);
    }
}

void JointMotion::HandleJointThunder1WhenSubTypeIs8()
{
    VectorCopy(o->StartPosition, o->Position);
    AngleMatrix(o->Angle, Matrix);
    for (int i = 0; i < o->MaxTails - 5; ++i)
    {
        o->Position[0] += (rand() % 10 - 5) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 10 - 5) * FPS_ANIMATION_FACTOR;
        o->Position[2] -= (20.0f) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorSubtract(o->TargetPosition, o->Position, Position);
    VectorScale(Position, 0.2f, Position);

    for (int i = o->MaxTails - 5; i < o->MaxTails - 1; ++i)
    {
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        o->Position[0] += (rand() % 10 - 5) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 10 - 5) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);

    if (o->LifeTime < 4)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleJointThunder1WhenSubTypeIs11()
{
    vec3_t p1, p2;
    VectorCopy(o->StartPosition, o->Position);
    Vector(0.f, o->Scale / 1.3f, 0.f, p1);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, p2);

    for (int i = 0; i < o->MaxTails - 5; i++)
    {
        VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
        CreateTail(o, Matrix);
        VectorCopy(o->Position, o->TargetPosition);
    }
    VectorCopy(o->StartPosition, o->Position);

    for (int i = 0; i < o->MaxTails - 5; i++)
    {
        VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);
        int iScale = std::max<int>(1, (int)(o->Scale / 8.0f));
        o->Position[0] += (rand() % (iScale * 2) - iScale) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % (iScale * 2) - iScale) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (rand() % (iScale * 2) - iScale) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);
}

void JointMotion::HandleJointThunder1WhenSubTypeIs9()
{
    VectorCopy(o->StartPosition, o->Position);
    AngleMatrix(o->Angle, Matrix);
    for (int i = 0; i < o->MaxTails - 5; ++i)
    {
        o->Position[0] += (21.0f) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorSubtract(o->TargetPosition, o->Position, Position);
    VectorScale(Position, 0.2f, Position);

    for (int i = o->MaxTails - 5; i < o->MaxTails - 1; ++i)
    {
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        o->Position[1] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);

    if (o->LifeTime < 4)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleJointThunder1WhenSubTypeIs10()
{
    VectorCopy(o->StartPosition, o->Position);
    AngleMatrix(o->Angle, Matrix);
    for (int i = 0; i < o->MaxTails - 5; ++i)
    {
        o->Position[1] += (20.0f) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorSubtract(o->TargetPosition, o->Position, Position);
    VectorScale(Position, 0.2f, Position);

    for (int i = o->MaxTails - 5; i < o->MaxTails - 1; ++i)
    {
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
        o->Position[0] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (rand() % 20 - 10) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);

    if (o->LifeTime < 4)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleJointThunder1WhenSubTypeIs12()
{
    VectorCopy(o->StartPosition, o->Position);
    AngleMatrix(o->Angle, Matrix);
    for (int i = 0; i < o->MaxTails - 1; ++i)
    {
        int iScale = std::max<int>(1, (int)(o->Scale / 5.0f));
        o->Position[0] += (rand() % (iScale * 2) - iScale) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % (iScale * 2) - iScale) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (rand() % (iScale * 2) - iScale) * FPS_ANIMATION_FACTOR;
        CreateTail(o, Matrix);
        VectorSubtract(o->TargetPosition, o->Position, Position);
        VectorScale(Position, 0.08f, Position);
        VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
    }
    VectorCopy(o->TargetPosition, o->Position);
    CreateTail(o, Matrix);
}

Outcome JointMotion::ApplyJointThunder10()
{
    if (o->LifeTime > 15)
    {
        HandleJointThunder1WhenLifeTimeAfter15();
    }
    else
    {
        o->Light[2] -= (10.12f) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyJointThunder14()
{
    if (o->Target != NULL)
    {
        HandleJointThunder1WhenTargetNotNULL();
    }
    else
    {
        o->Live = false;
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyJointThunder10Or2Or3Or4Or5Or6Or8Or9Or10()
{
    if (o->LifeTime <= 10)
    {
        o->m_bCreateTails = false;
    }
    else
    {
        o->m_bCreateTails = true;
    }

    return Outcome::Resume;
}
namespace
{
constexpr RibbonVariant<JointMotion> rulesForJointThunder1[] = {
    RibbonRule<JointMotion, &JointMotion::ApplyJointThunder10>(
        [](const JointMotion& frame) { return frame.o->SubType == 0; }),
    RibbonRule<JointMotion, &JointMotion::HandleJointThunder1WhenSubTypeIs1OrSubTypeIs2OrSubTypeIs3OrSubTypeIs5OrSu>(
        [](const JointMotion& frame) {
            return frame.o->SubType == 1 || frame.o->SubType == 2 || frame.o->SubType == 3 || frame.o->SubType == 5 ||
                   frame.o->SubType == 6 || frame.o->SubType == 7;
        }),
    RibbonRule<JointMotion, &JointMotion::ApplyJointThunder14>(
        [](const JointMotion& frame) { return frame.o->SubType == 4; }),
    RibbonRule<JointMotion, &JointMotion::HandleJointThunder1WhenSubTypeIs8>(
        [](const JointMotion& frame) { return frame.o->SubType == 8; }),
    RibbonRule<JointMotion, &JointMotion::HandleJointThunder1WhenSubTypeIs9>(
        [](const JointMotion& frame) { return frame.o->SubType == 9; }),
    RibbonRule<JointMotion, &JointMotion::HandleJointThunder1WhenSubTypeIs10>(
        [](const JointMotion& frame) { return frame.o->SubType == 10; }),
    RibbonRule<JointMotion, &JointMotion::HandleJointThunder1WhenSubTypeIs11>(
        [](const JointMotion& frame) { return frame.o->SubType == 11; }),
    RibbonRule<JointMotion, &JointMotion::HandleJointThunder1WhenSubTypeIs12>(
        [](const JointMotion& frame) { return frame.o->SubType == 12; }),
    RibbonRule<JointMotion, &JointMotion::ApplyJointThunder10Or2Or3Or4Or5Or6Or8Or9Or10>([](const JointMotion& frame) {
        return frame.o->SubType == 0 || frame.o->SubType == 2 || frame.o->SubType == 3 || frame.o->SubType == 4 ||
               frame.o->SubType == 5 || frame.o->SubType == 6 || frame.o->SubType == 8 || frame.o->SubType == 9 ||
               frame.o->SubType == 10;
    }),
};
}
Outcome JointMotion::OnBitmapJointThunder1()
{
    if (auto result = FirstRibbonRule(*this, rulesForJointThunder1); result != Outcome::Resume)
        return result;
    return Outcome::Done;
}
}

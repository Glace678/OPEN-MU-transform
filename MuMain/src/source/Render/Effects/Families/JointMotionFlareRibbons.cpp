// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlareRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "RibbonVariants.h"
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
void JointMotion::HandleFlareWhenLifeTimeBefore20()
{
    o->Velocity = 200.f;
    if (o->LifeTime < 8.f)
    {
        o->Velocity = 0.f;
        AngleMatrix(o->HeadAngle, Matrix);
        CreateTail(o, Matrix);
    }
    else
    {
        for (float i = 0; i < o->Direction[2]; ++i)
        {
            o->Direction[1] += (1.5f) * FPS_ANIMATION_FACTOR;
            switch ((int)o->MultiUse)
            {
                case 0:
                    o->HeadAngle[0] += 3.f * FPS_ANIMATION_FACTOR;
                    o->HeadAngle[2] -= o->Direction[1] * FPS_ANIMATION_FACTOR;
                    break;
                case 1:
                    o->HeadAngle[0] -= 3.f * FPS_ANIMATION_FACTOR;
                    o->HeadAngle[2] -= o->Direction[1] * FPS_ANIMATION_FACTOR;
                    break;
                case 2:
                    o->HeadAngle[0] += 3.f * FPS_ANIMATION_FACTOR;
                    o->HeadAngle[2] += o->Direction[1] * FPS_ANIMATION_FACTOR;
                    break;
                case 3:
                    o->HeadAngle[0] -= 3.f * FPS_ANIMATION_FACTOR;
                    o->HeadAngle[2] += o->Direction[1] * FPS_ANIMATION_FACTOR;
                    break;
                case 4:
                    o->HeadAngle[2] -= o->Direction[1] * FPS_ANIMATION_FACTOR;
                    break;
                case 5:
                    o->HeadAngle[0] -= o->Direction[1] * FPS_ANIMATION_FACTOR;
                    break;
            }
            if (o->Direction[1] > 15.f)
            {
                o->Direction[1] = 15.f;
            }

            AngleMatrix(o->HeadAngle, Matrix);
            Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, p);
            VectorRotate(p, Matrix, Position);
            VectorAdd(o->StartPosition, Position, o->Position);

            CreateTail(o, Matrix);

            if (o->NumTails >= o->MaxTails - 1)
            {
                o->Velocity = 0.f;
                break;
            }
        }
        o->Direction[2] += (4.f) * FPS_ANIMATION_FACTOR;
    }
}

void JointMotion::HandleFlareWhenSubTypeIs0OrSubTypeIs10OrSubTypeIs18()
{
    float count;
    if (o->PKKey != -1 && o->PKKey != 0)
    {
        count = (o->Direction[1] + o->LifeTime) / (float)(o->PKKey);
    }
    else if (o->SubType == 18)
    {
        count = (o->Direction[1] + (o->LifeTime * 2)) * 0.1f;
        if (o->Skill == 1)
        {
            count = -count;
        }
    }
    else
    {
        count = (o->Direction[1] + o->LifeTime) * 0.1f;
    }
    o->Position[0] = o->TargetPosition[0] + cosf(count) * o->Velocity;
    o->Position[1] = o->TargetPosition[1] - sinf(count) * o->Velocity;

    if (o->SubType == 0)
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    else if (o->SubType == 10)
        o->Position[2] -= (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    else if (o->SubType == 18)
    {
        o->Position[2] += ((o->Direction[2] * 1.1f)) * FPS_ANIMATION_FACTOR;
        o->Velocity += FPS_ANIMATION_FACTOR * 0.1f;
        o->Scale += (0.2f) * FPS_ANIMATION_FACTOR;
    }
}

void JointMotion::HandleFlareWhenTargetNotNULL()
{
    float count;

    count = o->Direction[1] * 0.1f;
    if (o->SubType == 15)
    {
        count = -count;
    }
    o->Position[0] = o->TargetPosition[0] + cosf(count) * o->Velocity;
    o->Position[1] = o->TargetPosition[1] - sinf(count) * o->Velocity;
    o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 20)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
    }
    o->Scale += (1) * FPS_ANIMATION_FACTOR;
    o->Direction[1] += (4) * FPS_ANIMATION_FACTOR;
    o->Direction[2] += ((rand() % 200 + 200) / 100.f) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleFlareWhenSubTypeIs2OrSubTypeIs24OrSubTypeIs50OrSubTypeIs51()
{
    if (o->SubType == 51)
    {
        o->Direction[2] += (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    }
    if (o->LifeTime <= 25 || o->SubType == 50)
    {
        o->Direction[2] += (5.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    }
}

void JointMotion::HandleFlareWhenLifeTimeAtMost20()
{
    o->Direction[2] += (1.0f) * FPS_ANIMATION_FACTOR;
    o->Position[0] = o->TargetPosition[0];
    o->Position[1] = o->TargetPosition[1];
    o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    VectorScale(o->Light, powf(1.f / 1.05f, FPS_ANIMATION_FACTOR), o->Light);

    TrackJointSprite(BITMAP_PIN_LIGHT, o->Position, 1.5f, o->Light, NULL);
    TrackJointSprite(BITMAP_PIN_LIGHT, o->Position, 0.5f, o->Light, NULL);

    if (o->Position[2] >= 400.f)
    {
        o->Live = false;
    }
}

Outcome JointMotion::HandleFlareWhenSubTypeIs20()
{
    if (o->Target == NULL || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS ||
        o->Target->BoneTransform == nullptr || Models[o->Target->Type].NumBones <= 33)
    {
        o->Live = false;
        return Outcome::Done;
    }

    BMD*   b = &Models[o->Target->Type];
    vec3_t p;
    Vector(0.0f, 0.0f, 0.0f, p);
    b->TransformPosition(o->Target->BoneTransform[33], p, o->Position, true);

    return Outcome::Resume;
}

void JointMotion::HandleFlareWhenTargetAfterLive()
{
    o->LifeTime = 100.f;  //무한

    if (Render::Effects::VisualChance(3))
    {
        VectorCopy(o->Target->Position, o->Position);
        o->Position[2] += (30.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += ((rand() % 60 - 30)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((rand() % 60 - 30)) * FPS_ANIMATION_FACTOR;
        CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 44, o->Target, o->Scale, 0, 0, 0, 0, o->Light);
    }
}

void JointMotion::HandleFlareOtherwiseTargetNotNullptrAndTargetAfterCurrentActionAtLeast()
{
    o->Direction[0] += (sinf(rand() % 360 * 0.1f) * 4.f) * FPS_ANIMATION_FACTOR;
    o->Direction[1] += (cosf(rand() % 360 * 0.1f) * 4.f) * FPS_ANIMATION_FACTOR;
    o->Direction[2] += (o->Velocity) * FPS_ANIMATION_FACTOR;
    o->Position[0] = o->TargetPosition[0] + o->Direction[0];
    o->Position[1] = o->TargetPosition[1] + o->Direction[1];
    o->Position[2] = o->TargetPosition[2] + o->Direction[2];
}

void JointMotion::HandleFlareWhenLifeTimeAtMost25()
{
    o->Direction[2] += (5.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] = o->TargetPosition[0];
    o->Position[1] = o->TargetPosition[1];
    o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
}

void JointMotion::HandleFlareWhenSubTypeIs6(auto& count, auto& vPos)
{
    if (o->Type == BITMAP_FLARE_BLUE)
    {
        count = (o->Direction[0] + (o->LifeTime * 0.8f));
    }
    else
    {
        count = (o->Direction[0] + (o->LifeTime * 0.5f));
    }
    vPos[0] = -cosf(count) * ((float)std::max<int>(o->LifeTime, 1) * 2.f);
    vPos[1] = sinf(count) * ((float)std::max<int>(o->LifeTime, 1) * 2.f);
}

void JointMotion::HandleFlareWhenSubTypeIs45AndLifeTimeAtMost1()
{
    CreateEffectFpsChecked(MODEL_CHANGE_UP_EFF, o->Target->Position, o->Target->Angle, o->Target->Light, 1, o->Target);
    CreateEffectFpsChecked(MODEL_CHANGE_UP_CYLINDER, o->Target->Position, o->Target->Angle, o->Target->Light, 1,
                           o->Target);
}

void JointMotion::HandleFlareWhenIntAngle245Is0AndTBiasAtMost50()
{
    vec3_t Angle;
    Vector(0.f, 0.f, 0.f, Angle);
    CreateJointFpsChecked(BITMAP_FLARE, o->Position, o->Position, Angle, 41, NULL, o->Scale);
}

Outcome JointMotion::HandleFlareWhenTargetIsNullptr()
{
    o->Live     = 0;
    o->LifeTime = -1;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome JointMotion::HandleFlareWhenTargetAfterLiveIsFalse()
{
    o->Live     = 0;
    o->LifeTime = -1;
    return Outcome::Done;

    return Outcome::Resume;
}

void JointMotion::HandleFlareWhenSubTypeIs11(auto& Light)
{
    Vector(0.3f, 0.3f, 0.5f, Light);
    if (o->Skill == 1)
    {
        VectorCopy(o->Position, o->Target->Position);
        CheckClientArrow(o->Target);
    }
}

void JointMotion::HandleFlareWhenSubTypeIs25(auto& Light)
{
    Vector(0.9f, 0.4f, 0.6f, Light);
    if (o->Skill == 1)
    {
        VectorCopy(o->Position, o->Target->Position);
        CheckClientArrow(o->Target);
    }
}

void JointMotion::HandleFlareWhenSubTypeNot47(auto& Light)
{
    TrackJointSprite(BITMAP_SHINY + 1, o->Position, (float)(rand() % 2 + 8) * 0.10f, Light, o->Target,
                     (float)(rand() % 360));
    TrackJointSprite(BITMAP_LIGHT, o->Position, (float)(rand() % 2 + 8) * 0.18f, Light, o->Target,
                     (float)(rand() % 360));
    TrackJointSprite(BITMAP_LIGHT, o->Position, (float)(rand() % 2 + 8) * 0.18f, Light, o->Target,
                     (float)(rand() % 360));
}

void JointMotion::HandleFlareWhenLifeTimeBefore40()
{
    o->Light[0] = 0.25f;
    o->Light[1] = 0.25f;
    o->Light[2] = 0.25f;
}

void JointMotion::HandleFlareOtherwiseLifeTimeBefore40()
{
    o->Light[0] *= powf(1.04f, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.04f, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.04f, FPS_ANIMATION_FACTOR);
}

void JointMotion::HandleFlareWhenTargetAfterCurrentActionAtLeastPLAYERWALKMALEAndTa()
{
    o->SubType        = 1;
    o->m_bCreateTails = false;
    o->LifeTime       = std::min<int>(10, o->LifeTime);
}

Outcome JointMotion::HandleFlareOtherwiseTargetAfterLive()
{
    DeleteJoint(BITMAP_FLARE, o->Target, 42);
    return Outcome::Done;

    return Outcome::Resume;
}

void JointMotion::HandleFlareEachIBeforeMaxTails()
{
    VectorAdd(o->Position, o->StartPosition, o->Position);
    CreateTail(o, Matrix);
}

Outcome JointMotion::HandleFlareWhenTargetIsNullptrOrTargetAfterLiveIsFalse()
{
    o->Live = false;
    return Outcome::Done;

    return Outcome::Resume;
}

void JointMotion::HandleFlareWhenSubTypeNot11And1IsIntLifeTimeAndSubTypeNot45AndSub()
{
    vec3_t Angle = {0.0f, 0.0f, 0.0f};
    vec3_t Light = {1.f, 1.f, 1.f};
    CreateParticleFpsChecked(BITMAP_EXPLOTION, o->Position, Angle, Light, 1, 0.6f);
}

void JointMotion::HandleFlareEachIBeforeMAXTAILS(auto& i, auto& lMax, auto& radious, auto& vPos)
{
    float theta = i * Q_PI / 6;
    float rCos  = radious * cosf(theta);
    float rSin  = radious * sinf(theta);
    vPos[0]     = rCos * cosf((90.f - o->Angle[2]) * Q_PI / 180.f);
    vPos[1]     = rCos * sinf((90.f - o->Angle[2]) * Q_PI / 180.f);
    vPos[2]     = rSin;
    o->TargetPosition[0] += (o->Direction[0] * (lMax - o->LifeTime)) * FPS_ANIMATION_FACTOR;
    o->TargetPosition[1] += (o->Direction[1] * (lMax - o->LifeTime)) * FPS_ANIMATION_FACTOR;
    VectorAdd(o->TargetPosition, vPos, o->Position);
    AngleMatrix(o->Angle, Matrix);
    CreateTail(o, Matrix);
}

void JointMotion::HandleFlareEachKBefore3(auto& fLastTarget, auto& fPos, auto& iFrame, auto& k)
{
    if (o->SubType == 11 || o->SubType == 25)
        fLastTarget = (100.f - fPos) * (o->Target->StartPosition[k] +
                                        25.f * cosf((float)(iIndex * 51231 + k * 3711 + iFrame / 10) * 0.01f));
    else
        fLastTarget = (100.f - fPos) *
                      (o->Target->Position[k] + 25.f * cosf((float)(iIndex * 51231 + k * 3711 + iFrame / 10) * 0.01f));

    o->Position[k] = (fPos * o->Position[k] + fLastTarget) * 0.01f;
}

void JointMotion::HandleFlareWhenSubTypeIs12(auto& count, auto& vPos)
{
    count   = (o->Direction[0] + o->LifeTime) * 0.1f;
    vPos[0] = -cosf(count) * (40.0f * .65f);
    vPos[1] = sinf(count) * (40.0f * .65f) - (float)(90 - o->LifeTime) * 0.3f;
}

void JointMotion::HandleFlareOtherwiseSubTypeIs12(auto& count, auto& vPos)
{
    count   = (o->Direction[0] + o->LifeTime) * 0.1f;
    vPos[0] = -cosf(count) * ((float)std::max<int>(o->LifeTime + 40, 10) * .65f);
    vPos[1] = sinf(count) * ((float)std::max<int>(o->LifeTime + 40, 10) * .65f);
}

void JointMotion::HandleFlareWhenSubTypeIs0OrSubTypeIs10OrSubTypeIs18AndScaleBefore()
{
    if (((o->Target->CurrentAction >= PLAYER_WALK_MALE && o->Target->CurrentAction <= PLAYER_RUN_RIDE_WEAPON) ||
         (o->Target->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 &&
          o->Target->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5) ||
         (o->Target->CurrentAction == PLAYER_RAGE_UNI_RUN ||
          o->Target->CurrentAction == PLAYER_RAGE_UNI_RUN_ONE_RIGHT)))
    {
        HandleFlareWhenTargetAfterCurrentActionAtLeastPLAYERWALKMALEAndTa();
    }
}

Outcome JointMotion::HandleFlareWhenSubTypeIs11OrSubTypeIs25()
{
    if (o->Target->Live == false)
    {
        if (const auto result = HandleFlareWhenTargetAfterLiveIsFalse(); result != Outcome::Resume)
            return result;
    }

    return Outcome::Resume;
}

void JointMotion::HandleFlareWhenSubTypeIs14OrSubTypeIs15()
{
    if (o->Target != NULL)
    {
        HandleFlareWhenTargetNotNULL();
    }
}

void JointMotion::HandleFlareOtherwiseTargetIsNullptrOrTargetAfterLiveIsFalse()
{
    if (o->LifeTime <= 20)
    {
        HandleFlareWhenLifeTimeAtMost20();
    }
}

void JointMotion::HandleFlareWhenSubTypeNot5AndSubTypeNot7AndSubTypeNot11OrSubTypeI()
{
    if (o->LifeTime < 10)
    {
        VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleFlareOtherwiseSubTypeIs11OrSubTypeIs25(auto& fLife, auto& fPos)
{
    if (fLife < 10.f)
    {  // 끝
        fPos = fLife * 7.0f;
    }
    else
    {
        fPos = fLife * 1.0f + 60.f;
    }
}

void JointMotion::HandleFlareEachJAtLeast0(auto& j)
{
    for (int k = 0; k < 4; k++)
        VectorSubtract(At(o, j)[k], Position, At(o, j)[k]);
}

#ifdef GUILD_WAR_EVENT
Outcome JointMotion::ApplyFlare21()
{
    if (o->LifeTime <= 25)
    {
        HandleFlareWhenLifeTimeAtMost25();
    }

    return Outcome::Resume;
}
#endif

#ifdef GUILD_WAR_EVENT
Outcome JointMotion::ApplyFlare22()
{
    if (o->LifeTime <= 25)
    {
        o->Direction[2] += (5.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Resume;
}
#endif

Outcome JointMotion::ApplyFlare41()
{
    if (o->LifeTime <= 20)
    {
        o->Direction[2] += (1.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
        VectorScale(o->Light, powf(1.f / 1.1f, FPS_ANIMATION_FACTOR), o->Light);
    }
    TrackJointLight(o->Position[0], o->Position[1], o->Light, 1, PrimaryTerrainLight);

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare42()
{
    if (o->Target == nullptr)
    {
        o->Live = false;
        return Outcome::Done;
    }
    o->Angle[2] += (15.f) * FPS_ANIMATION_FACTOR;

    if (o->Target->Live)
        o->LifeTime = 100.f;
    else
    {
        if (const auto result = HandleFlareOtherwiseTargetAfterLive(); result != Outcome::Resume)
            return result;
    }

    AngleMatrix(o->Angle, Matrix);
    VectorRotate(o->Direction, Matrix, Position);
    VectorAdd(o->StartPosition, Position, o->Position);

    int tBias = rand() % 100;
    if (((int)o->Angle[2] % 45 == 0) && tBias <= 50)
    {
        HandleFlareWhenIntAngle245Is0AndTBiasAtMost50();
    }
    TrackJointLight(o->TargetPosition[0], o->TargetPosition[1], o->Light, 2, PrimaryTerrainLight);

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare19()
{
    if (o->LifeTime <= 25)
    {
        o->Direction[2] -= (5.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare40()
{
    const float lMax    = BirthLifetime(o);
    int         radious = 50.f;
    vec3_t      vPos;
    vec3_t      backPos;
    o->m_bCreateTails = false;
    o->NumTails       = -1;

    VectorCopy(o->Position, backPos);
    for (int i = 0; i < MAX_TAILS; ++i)
    {
        HandleFlareEachIBeforeMAXTAILS(i, lMax, radious, vPos);
    }
    VectorCopy(backPos, o->Position);
    o->Position[0] += (o->Direction[0] * 12) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Direction[1] * 12) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->TargetPosition);

    o->Scale *= powf(1.1f, FPS_ANIMATION_FACTOR);
    o->Light[0] = 0.5f + (float)(rand() % 64) / 255;
    o->Light[1] = 0.5f + (float)(rand() % 64) / 255;
    o->Light[2] = 0.5f + (float)(rand() % 128) / 255;

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare4Or6Or12()
{
    float  count;
    vec3_t vPos;
    if (o->SubType == 6)
    {
        HandleFlareWhenSubTypeIs6(count, vPos);
    }
    else if (o->SubType == 12)
    {
        HandleFlareWhenSubTypeIs12(count, vPos);
    }
    else
    {
        HandleFlareOtherwiseSubTypeIs12(count, vPos);
    }
    vPos[2] = 0.0f;
    o->TargetPosition[0] += (o->Direction[1]) * FPS_ANIMATION_FACTOR;
    o->TargetPosition[1] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    o->Position[0] = vPos[0] * sinf((90.0f - o->Angle[2]) * Q_PI / 180.0f) + o->TargetPosition[0];
    o->Position[1] = vPos[0] * cosf((90.0f - o->Angle[2]) * Q_PI / 180.0f) + o->TargetPosition[1];
    o->Position[2] = vPos[1] + o->TargetPosition[2];

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare5()
{
    o->Direction[2] -= (60.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] = o->TargetPosition[0];
    o->Position[1] = o->TargetPosition[1];
    o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    o->Scale = rand() % 4 + 6.f;

    return Outcome::Resume;
}

static void FlareOrbitDirection(int subtype, int iFrame, vec3_t vDir)
{
    vec3_t vDirTemp;
    //float fSpeed[3] = { 0.097f, 0.1213f, 0.2313f};
    float fSpeed[3] = {0.048f, 0.0613f, 0.1113f};
    if (subtype == 11)
    {
        fSpeed[0] *= 1.5f;
        fSpeed[1] *= 1.5f;
        fSpeed[2] *= 1.5f;
    }
    vDirTemp[0] = sinf((float)(iFrame + 55555) * fSpeed[0]) * cosf((float)iFrame * fSpeed[1]);
    vDirTemp[1] = sinf((float)(iFrame + 55555) * fSpeed[0]) * sinf((float)iFrame * fSpeed[1]);
    vDirTemp[2] = cosf((float)(iFrame + 55555) * fSpeed[0]);

    float fSinAdd = sinf((float)(iFrame + 11111) * fSpeed[2]);
    float fCosAdd = cosf((float)(iFrame + 11111) * fSpeed[2]);
    vDir[2]       = vDirTemp[0];
    vDir[1]       = fSinAdd * vDirTemp[1] + fCosAdd * vDirTemp[2];
    vDir[0]       = fCosAdd * vDirTemp[1] - fSinAdd * vDirTemp[2];
}

void JointMotion::EmitOrbitFlares()
{
    vec3_t Light = {.5f, .5f, 1.0f};

    if (o->SubType == 11)
    {
        HandleFlareWhenSubTypeIs11(Light);
    }
    if (o->SubType == 25)
    {
        HandleFlareWhenSubTypeIs25(Light);
    }
    if (o->SubType == 45 && o->LifeTime <= 1)
    {
        HandleFlareWhenSubTypeIs45AndLifeTimeAtMost1();
    }
    {
        if (o->SubType != 47)
        {
            HandleFlareWhenSubTypeNot47(Light);
        }
    }

    if (o->SubType != 11 && 1 == (int)o->LifeTime && o->SubType != 45 && o->SubType != 46 && o->SubType != 47)
    {
        HandleFlareWhenSubTypeNot11And1IsIntLifeTimeAndSubTypeNot45AndSub();
    }
}

Outcome JointMotion::ApplyFlare7Or11Or25Or45Or46Or47()
{
    if (o->Target == nullptr)
    {
        if (const auto result = HandleFlareWhenTargetIsNullptr(); result != Outcome::Resume)
            return result;
    }
    if (o->SubType == 11 || o->SubType == 25)
    {
        if (const auto result = HandleFlareWhenSubTypeIs11OrSubTypeIs25(); result != Outcome::Resume)
            return result;
    }

    int iFrame = static_cast<int>(JointTimeMs() / 40.f);

    iFrame = ((iIndex % 2) ? iFrame : -iFrame) + iIndex * 53731;

    vec3_t vDir{};
    FlareOrbitDirection(o->SubType, iFrame, vDir);
    float fLife = (float)o->LifeTime * 40.f / 30.f;
    float fPos;

    if (o->SubType == 11 || o->SubType == 25)
    {
        if (fLife < 20.f)
        {
            fPos = fLife * 4.f;
        }
        else
        {
            fPos = fLife * 1.0f + 60.f;
        }
    }
    else
    {
        HandleFlareOtherwiseSubTypeIs11OrSubTypeIs25(fLife, fPos);
    }
    fPos = fPos / (float)(30 + o->MultiUse) * 30.f;
    if ((int)o->LifeTime == 30)
    {
        PlayBuffer(SOUND_METEORITE01);
    }

    float fCircle;
    if (o->SubType == 11 || o->SubType == 25)
    {
        fCircle = std::min<float>(std::max<float>(0.f, fLife - 10) * 5.f, 150.f);
    }
    else
    {
        fCircle = std::min<float>(std::max<float>(0.f, 40.f - fLife) * 15.f, 150.f);
    }
    o->Position[0] = o->TargetPosition[0] + vDir[0] * fCircle;
    o->Position[1] = o->TargetPosition[1] + vDir[1] * fCircle;
    o->Position[2] = o->TargetPosition[2] + vDir[2] * fCircle;

    float fLastTarget;
    for (int k = 0; k < 3; ++k)
    {
        HandleFlareEachKBefore3(fLastTarget, fPos, iFrame, k);
    }
    if (o->SubType != 11 && o->SubType != 25)
    {
        o->Position[2] += 100.0f;
    }

    EmitOrbitFlares();
    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare8()
{
    Vector(0.f, -50.f, 0.f, p);
    AngleMatrix(o->TargetPosition, Matrix);
    VectorRotate(p, Matrix, Position);
    VectorAdd(o->StartPosition, Position, o->Position);
    AngleMatrix(o->Angle, Matrix);

    o->TargetPosition[2] += 10.f;

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare9()
{
    AngleMatrix(o->Angle, Matrix);

    for (int i = 0; i < o->MaxTails; i++)
    {
        HandleFlareEachIBeforeMaxTails();
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare13()
{
    if (o->LifeTime <= 25)
    {
        o->Direction[2] += (1.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare17()
{
    if (o->Target != nullptr &&
        ((o->Target->CurrentAction >= PLAYER_WALK_MALE /*&& o->Target->CurrentAction<=PLAYER_RUN_RIDE_WEAPON*/) ||
         (o->Target->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 &&
          o->Target->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5) &&
             (o->Target->CurrentAction != PLAYER_RAGE_UNI_STOP_ONE_RIGHT)))
    {
        o->LifeTime -= 10 * FPS_ANIMATION_FACTOR;
    }
    else
    {
        HandleFlareOtherwiseTargetNotNullptrAndTargetAfterCurrentActionAtLeast();
    }

    if (o->LifeTime < 12)
    {
        VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare16WithTarget()
{
    VectorSubtract(o->TargetPosition, o->Target->Position, Position);
    VectorCopy(o->Target->Position, o->TargetPosition);

    for (int j = o->NumTails; j >= 0; --j)
    {
        HandleFlareEachJAtLeast0(j);
    }

    if (o->LifeTime < 20)
    {
        VectorScale(o->Light, powf(1.f / 1.1f, FPS_ANIMATION_FACTOR), o->Light);
    }
    else if (o->LifeTime < 40)
    {
        HandleFlareWhenLifeTimeBefore40();
    }
    else
    {
        HandleFlareOtherwiseLifeTimeBefore40();
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare23()
{
    if (o->LifeTime < 20)
    {
        HandleFlareWhenLifeTimeBefore20();
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare43()
{
    if (o->Target == nullptr)
    {
        o->Live = false;
        return Outcome::Done;
    }
    if (o->Target->Live)
    {
        HandleFlareWhenTargetAfterLive();
    }
    else
    {
        DeleteJoint(BITMAP_FLARE, o->Target, 43);
        return Outcome::Done;
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare44()
{
    if (o->Target == nullptr || o->Target->Live == false)
    {
        if (const auto result = HandleFlareWhenTargetIsNullptrOrTargetAfterLiveIsFalse(); result != Outcome::Resume)
            return result;
    }
    else
    {
        HandleFlareOtherwiseTargetIsNullptrOrTargetAfterLiveIsFalse();
    }

    return Outcome::Resume;
}
namespace
{
constexpr RibbonVariant<JointMotion> rulesForFlare[] = {
    RibbonRule<JointMotion, &JointMotion::HandleFlareWhenSubTypeIs0OrSubTypeIs10OrSubTypeIs18>(
        [](const JointMotion& frame) {
            return frame.o->SubType == 0 || frame.o->SubType == 10 || frame.o->SubType == 18;
        }),
    RibbonRule<JointMotion, &JointMotion::HandleFlareWhenSubTypeIs20>(
        [](const JointMotion& frame) { return frame.o->SubType == 20; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlareWhenSubTypeIs14OrSubTypeIs15>(
        [](const JointMotion& frame) { return frame.o->SubType == 14 || frame.o->SubType == 15; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlareWhenSubTypeIs2OrSubTypeIs24OrSubTypeIs50OrSubTypeIs51>(
        [](const JointMotion& frame) {
            return frame.o->SubType == 2 || frame.o->SubType == 24 || frame.o->SubType == 50 || frame.o->SubType == 51;
        }),
#ifdef GUILD_WAR_EVENT
    RibbonRule<JointMotion, &JointMotion::ApplyFlare21>(
        [](const JointMotion& frame) { return frame.o->SubType == 21; }),
#endif
#ifdef GUILD_WAR_EVENT
    RibbonRule<JointMotion, &JointMotion::ApplyFlare22>(
        [](const JointMotion& frame) { return frame.o->SubType == 22; }),
#endif
    RibbonRule<JointMotion, &JointMotion::ApplyFlare41>(
        [](const JointMotion& frame) { return frame.o->SubType == 41; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare42>(
        [](const JointMotion& frame) { return frame.o->SubType == 42; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare19>(
        [](const JointMotion& frame) { return frame.o->SubType == 19; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare40>(
        [](const JointMotion& frame) { return frame.o->SubType == 40; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare4Or6Or12>([](const JointMotion& frame) {
        return frame.o->SubType == 4 || frame.o->SubType == 6 || frame.o->SubType == 12;
    }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare5>([](const JointMotion& frame) { return frame.o->SubType == 5; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare7Or11Or25Or45Or46Or47>([](const JointMotion& frame) {
        return frame.o->SubType == 7 || frame.o->SubType == 11 || frame.o->SubType == 25 || frame.o->SubType == 45 ||
               frame.o->SubType == 46 || frame.o->SubType == 47;
    }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare8>([](const JointMotion& frame) { return frame.o->SubType == 8; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare9>([](const JointMotion& frame) { return frame.o->SubType == 9; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare13>(
        [](const JointMotion& frame) { return frame.o->SubType == 13; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare17>(
        [](const JointMotion& frame) { return frame.o->SubType == 17; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare16WithTarget>(
        [](const JointMotion& frame) { return frame.o->SubType == 16 && frame.o->Target != NULL; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare23>(
        [](const JointMotion& frame) { return frame.o->SubType == 23; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare43>(
        [](const JointMotion& frame) { return frame.o->SubType == 43; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare44>(
        [](const JointMotion& frame) { return frame.o->SubType == 44; }),
};
}
Outcome JointMotion::OnBitmapFlare()
{
    if (auto result = FirstRibbonRule(*this, rulesForFlare); result != Outcome::Resume)
        return result;

    if (o->SubType != 5 && o->SubType != 7 && o->SubType != 11 ||
        (o->SubType == 14 || o->SubType == 15 || o->SubType == 16))
    {
        HandleFlareWhenSubTypeNot5AndSubTypeNot7AndSubTypeNot11OrSubTypeI();
    }

    if ((o->SubType == 0 || o->SubType == 10 || o->SubType == 18) && o->Scale < 40.f && o->Target != nullptr)
    {
        HandleFlareWhenSubTypeIs0OrSubTypeIs10OrSubTypeIs18AndScaleBefore();
    }
    return Outcome::Done;
}

void JointMotion::HandleFlare1OtherwiseSubTypeIs19OrSubTypeIs20()
{
    vec3_t pos;
    float  Mat[3][4];
    if (o->Target != nullptr && o->Target->Live)
    {
        vec3_t Angle;
        VectorSubtract(o->Target->Position, o->Target->StartPosition, pos);
        VectorCopy(o->Target->StartPosition, o->TargetPosition);
        VectorCopy(o->Target->HeadAngle, Angle);
        AngleMatrix(o->Angle, Mat);

        pos[0] /= 3.f;
        pos[1] /= 3.f;
        pos[2] /= 3.f;
        Angle[1] += (o->Velocity - 90) * FPS_ANIMATION_FACTOR;

        for (int j = 0; j < 3; j++)
        {
            Angle[1] += (30.f) * FPS_ANIMATION_FACTOR;
            VectorAdd(o->TargetPosition, pos, o->TargetPosition);

            vec3_t position;
            AngleMatrix(Angle, Matrix);
            VectorRotate(o->Direction, Matrix, position);
            VectorAdd(o->TargetPosition, position, o->Position);

            if ((int)o->NumTails < (o->MaxTails - 1) || o->Skill != 0)
                CreateTail(o, Mat);
        }

        if (o->LifeTime < 15)
        {
            VectorScale(o->Light, powf(1.f / 1.5f, FPS_ANIMATION_FACTOR), o->Light);
        }
    }
    else
    {
        o->LifeTime = -1;
        VectorCopy(o->TargetPosition, o->Position);
        o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    }
}

void JointMotion::HandleFlare1WhenTargetNotNULL()
{
    if (o->Target->Live == false)
    {
        o->Live = false;
    }
    if (o->SubType == 17 && o->Live == true)
    {
        Vector(1.0f, 1.0f, 0.2f, o->Light);
    }
    if (o->SubType == 14 && o->Live == true)
    {
        TrackJointSprite(BITMAP_SPARK + 1, o->Position, 5.0f, o->Light, NULL);

        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 34, 1.0f);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 35, 1.0f);

        Vector(0.7f, 0.3f, 0.3f, o->Light);
        CreateParticleFpsChecked(BITMAP_SPARK + 1, o->Position, o->Angle, o->Light, 10, 4.0f);
        Vector(1.0f, 1.0f, 0.2f, o->Light);
    }
    else if (o->SubType == 15 && o->Live == true)
    {
        CreateParticleFpsChecked(BITMAP_SHINY, o->Position, o->Angle, o->Light, 3, 0.5f);
        CreateParticleFpsChecked(BITMAP_SHINY, o->Position, o->Angle, o->Light, 3, 0.5f);
    }

    if (o->LifeTime < 15)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }

    if (o->SubType != 18)
    {
        Luminosity = (float)(rand() % 4 + 8) * 0.03f;
        Vector(Luminosity * 0.4f, Luminosity, Luminosity * 0.8f, Light);
        TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
}

void JointMotion::HandleFlare1WhenSubTypeIs16()
{
    if (o->LifeTime >= 25)
    {
        o->Angle[2] -= (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (2.5f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
        if (o->Velocity >= 30.f)
            o->Velocity = 30.f;

        float fOldAngle = o->Angle[2];
        VectorCopy(o->Target != nullptr ? o->Target->Position : o->TargetPosition, Position);

        Distance = MoveHumming(o->Position, o->Angle, Position, o->Velocity);

        if (Distance <= 70.0f && fabs(fOldAngle - o->Angle[2]) > 20.0f)
        {
            if (o->Velocity >= 20.f)
                o->Velocity -= FPS_ANIMATION_FACTOR * 10.f;
        }

        if (o->LifeTime < 10)
        {
            o->Light[0] *= powf(1.0f / 1.2f, FPS_ANIMATION_FACTOR);
            o->Light[1] = o->Light[0];
            o->Light[2] = o->Light[0];
        }
    }
    Luminosity = 1.f;
    Vector(Luminosity * 1.0f, Luminosity * 1.0f, Luminosity * 1.0f, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
}

void JointMotion::HandleFlare1WhenSubTypeIs5()
{
    if (o->LifeTime >= 25)
    {
        o->Angle[2] -= (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (2.5f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
        if (o->Velocity >= 30.f)
            o->Velocity = 30.f;

        float fOldAngle = o->Angle[2];
        VectorCopy(o->TargetPosition, Position);
        Distance = MoveHumming(o->Position, o->Angle, Position, o->Velocity);

        if (Distance <= 70.0f && fabs(fOldAngle - o->Angle[2]) > 20.0f)
        {
            if (o->Velocity >= 20.f)
                o->Velocity -= FPS_ANIMATION_FACTOR * 5.f;
        }

        if (o->LifeTime < 10)
        {
            o->Light[0] *= powf(1.0f / 1.2f, FPS_ANIMATION_FACTOR);
            o->Light[1] = o->Light[0];
            o->Light[2] = o->Light[0];
        }
    }
    Luminosity = (float)(rand() % 4 + 8) * 0.03f;
    Vector(Luminosity * 0.4f, Luminosity * 0.8f, Luminosity * 0.4f, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
}

Outcome JointMotion::HandleFlare1WhenSubTypeIs8OrSubTypeIs9()
{
    if (o->Target == NULL)
    {
        o->Live = false;
        return Outcome::Done;
    }
    o->Live = o->Target->Live;
    VectorCopy(o->Target->Position, o->Position);

    if (o->SubType == 8)
    {
        o->Position[2] = 300.f;
    }
    else if (o->SubType == 9)
    {
        o->Position[2] += (o->MultiUse) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Resume;
}

void JointMotion::HandleFlare1WhenSubTypeIs7()
{
    o->Position[0] = o->StartPosition[0] + sinf(o->LifeTime / 2.5f) * o->Direction[0];
    o->Position[1] = o->StartPosition[1];
    o->Position[2] += o->Velocity * FPS_ANIMATION_FACTOR;
    o->Velocity -= FPS_ANIMATION_FACTOR * 0.1f;
    o->Direction[0] -= 0.1f * FPS_ANIMATION_FACTOR;

    if (o->LifeTime < 15)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }
}

void JointMotion::HandleFlare1WhenSubTypeIs6()
{
    if (o->Target != NULL)
    {
        if (o->LifeTime >= 30)
        {
            o->Angle[2] -= (10.f) * FPS_ANIMATION_FACTOR;
            o->Position[2] += (2.5f) * FPS_ANIMATION_FACTOR;
        }

        o->Velocity += FPS_ANIMATION_FACTOR * 5.f;
        if (o->Velocity >= 30.f)
            o->Velocity = 30.f;

        float fOldAngle = o->Angle[2];
        VectorCopy(o->Target->Position, Position);
        Position[2] += (150.f) * FPS_ANIMATION_FACTOR;
        Distance = MoveHumming(o->Position, o->Angle, Position, o->Velocity);

        //박종훈테스트

        //박종훈테스트
        if (Distance <= 70.0f && fabs(fOldAngle - o->Angle[2]) > 20.0f)
        {
            if (o->Velocity >= 20.f)
                o->Velocity -= FPS_ANIMATION_FACTOR * 10.f;
        }

        if (o->LifeTime < 15)
        {
            o->Light[0] *= powf(1.0f / 1.2f, FPS_ANIMATION_FACTOR);
            o->Light[1] = o->Light[0];
            o->Light[2] = o->Light[0];
        }
        Luminosity = (float)(rand() % 4 + 8) * 0.03f;
        Vector(Luminosity * 0.4f, Luminosity, Luminosity * 0.8f, Light);
        TrackJointLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
    else
    {
        o->Live = false;
    }
}

Outcome JointMotion::ApplyFlare112Or13Or14Or17Or15Or18()
{
    if (o->Target != NULL)
    {
        HandleFlare1WhenTargetNotNULL();
    }
    else
    {
        o->Live = false;
    }

    return Outcome::Resume;
}

Outcome JointMotion::ApplyFlare119Or20()
{
    MoveAttachedJointTrail(o, o->SubType == 19);

    return Outcome::Resume;
}
namespace
{
constexpr RibbonVariant<JointMotion> rulesForFlare1[] = {
    RibbonRule<JointMotion, &JointMotion::HandleFlare1WhenSubTypeIs5>(
        [](const JointMotion& frame) { return frame.o->SubType == 5; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlare1WhenSubTypeIs16>(
        [](const JointMotion& frame) { return frame.o->SubType == 16; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlare1WhenSubTypeIs6>(
        [](const JointMotion& frame) { return frame.o->SubType == 6; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlare1WhenSubTypeIs7>(
        [](const JointMotion& frame) { return frame.o->SubType == 7; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlare1WhenSubTypeIs8OrSubTypeIs9>(
        [](const JointMotion& frame) { return frame.o->SubType == 8 || frame.o->SubType == 9; }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare112Or13Or14Or17Or15Or18>([](const JointMotion& frame) {
        return frame.o->SubType == 12 || frame.o->SubType == 13 || frame.o->SubType == 14 || frame.o->SubType == 17 ||
               frame.o->SubType == 15 || frame.o->SubType == 18;
    }),
    RibbonRule<JointMotion, &JointMotion::ApplyFlare119Or20>(
        [](const JointMotion& frame) { return frame.o->SubType == 19 || frame.o->SubType == 20; }),
    RibbonRule<JointMotion, &JointMotion::HandleFlare1OtherwiseSubTypeIs19OrSubTypeIs20>(
        [](const JointMotion& frame) { return true; }),
};
}
Outcome JointMotion::OnBitmapFlare1()
{
    if (auto result = FirstRibbonRule(*this, rulesForFlare1); result != Outcome::Resume)
        return result;
    return Outcome::Done;
}
}

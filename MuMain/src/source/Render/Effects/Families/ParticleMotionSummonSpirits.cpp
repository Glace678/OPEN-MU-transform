// 职责：处理该视觉族的出生或固定步动作。
// 入口：SummonSpirits。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/HandAttachment.h"
#include "Render/Effects/BillboardStream.h"
#include "Render/Models/BoneManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "World/MapInfra/MapManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Render/Shaders/PassthroughShader.h"
#include "Render/Effects/ParticleDrawOrder.h"
#include "Render/Core/RenderConfig.h"
#include "Scenes/MainScene.h"
#include "ParticleMotion.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
Outcome ParticleMotion::OnBitmapSummonSahamuttExplosion()
{
    o->Frame = (16 - o->LifeTime);
    return Outcome::Done;
}

void ParticleMotion::HandleFireCursedlichWhenSubTypeIs8()
{
    if (o->LifeTime < 5)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
        o->Live = false;
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);

    o->Scale += (rand() % 3 + 8) * 0.01f * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 3)
    {
        o->Scale += (10 - o->LifeTime) * 0.02f * FPS_ANIMATION_FACTOR;
    }

    AngleMatrix(o->Angle, Matrix);
    vec3_t vMoveDir, vMoveVec;
    Vector(0.0f, -1.0f, 0.0f, vMoveDir);
    VectorRotate(vMoveDir, Matrix, vMoveVec);
    VectorScale(vMoveVec, 8.0f, vMoveVec);
    VectorAdd(o->Position, vMoveVec, o->Position);

    VectorSubtract(o->Position, o->StartPosition, o->Position);
    if (o->Target != nullptr)
    {
        VectorCopy(o->Target->Position, o->StartPosition);
        VectorAdd(o->Position, o->Target->Position, o->Position);
    }
    else
    {
        VectorAdd(o->Position, o->StartPosition, o->Position);
    }

    o->Rotation += (5.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireCursedlichWhenSubTypeIs4OrSubTypeIs9()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
        o->Live = false;
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    if (o->Scale > 0)
    {
        o->Scale -= (rand() % 3 + 6) * 0.01f * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 9)
    {
        o->Rotation = 0.0f;
        o->Position[2] += o->Gravity * 1.2f * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleFireCursedlichWhenSubTypeIs6()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
        o->Live = false;
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    if (o->Scale > 0)
    {
        o->Scale -= (rand() % 3 + 6) * 0.01f * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Live = false;
    }
    o->Position[0] += (o->Velocity[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Velocity[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireCursedlichWhenSubTypeIs5()
{
    if (o->LifeTime < 15)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
        o->Live = false;
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    if (o->Scale > 0)
    {
        o->Scale -= (rand() % 2 + 5) * 0.01f * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireCursedlichWhenSubTypeIs7()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 2 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
        o->Live = false;
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    if (o->Scale > 0)
    {
        o->Scale -= (rand() % 3 + 3) * 0.01f * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += 3.0f * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::OnBitmapFireCursedlich()
{
    if (o->SubType == 0)
    {
        o->Scale -= (rand() % 20 + 10) * 0.001f * FPS_ANIMATION_FACTOR;
        Luminosity -= 0.05f * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->Scale -= (rand() % 5 + 15) * 0.0016f * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;

        if (o->Scale < 0 || !o->Target->Live)
            o->Live = false;
        VectorSubtract(o->Position, o->StartPosition, o->Position);
        VectorCopy(o->Target->Position, o->StartPosition);
        VectorAdd(o->Position, o->StartPosition, o->Position);
    }
    else if (o->SubType == 2)
    {
        o->Scale -= (rand() % 20 + 10) * 0.004f * FPS_ANIMATION_FACTOR;
        Luminosity -= 0.05f * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * 25.f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 3)
    {
        o->Scale -= 0.03f * FPS_ANIMATION_FACTOR;  //(rand()%20+10)*0.001f;
        Luminosity -= 0.05f * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;

        if (o->Scale < 0)
            o->Live = false;

        if (o->Target->Live)
        {
            VectorSubtract(o->Position, o->StartPosition, o->Position);
            VectorCopy(o->Target->Position, o->StartPosition);
            VectorAdd(o->Position, o->StartPosition, o->Position);
        }
    }
    else if (o->SubType == 4 || o->SubType == 9)
    {
        HandleFireCursedlichWhenSubTypeIs4OrSubTypeIs9();
    }
    else if (o->SubType == 5)
    {
        HandleFireCursedlichWhenSubTypeIs5();
    }
    else if (o->SubType == 6)
    {
        HandleFireCursedlichWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        HandleFireCursedlichWhenSubTypeIs7();
    }
    else if (o->SubType == 8)
    {
        HandleFireCursedlichWhenSubTypeIs8();
    }
    return Outcome::Done;
}
}

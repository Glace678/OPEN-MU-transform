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
#include "ParticleBirth.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
void ParticleBirth::HandleFireCursedlichWhenSubTypeIs6()
{
    o->LifeTime = rand() % 5 + 24;
    o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 24 + 100) * 0.1f;
    VectorCopy(o->Angle, o->Velocity);
    float fRand = (float)(rand() % 50) * 0.03f;
    Vector(2.5f + fRand, -5.0f - fRand, 0.f, o->Velocity);
    o->Alpha = 0;
    VectorCopy(Light, o->TurningForce);
    Vector(0, 0, 0, o->Light);
}

void ParticleBirth::HandleFireCursedlichWhenSubTypeIs1()
{
    o->Position[0] += ((rand() % 10 - 5) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((rand() % 10 - 5) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((rand() % 10 - 5) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->LifeTime = (rand() % 28 + 4);
    Vector(0.f, 0.f, 0.f, o->Velocity);
    o->Scale    = (float)(rand() % 5 + 50) * 0.016f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (rand() % 5 + 10) * 0.01f;
    VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);
}

void ParticleBirth::HandleFireCursedlichWhenSubTypeIs8()
{
    o->LifeTime = 8;
    o->Scale    = (float)(rand() % 42 + 12) * 0.01f * Scale;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 14 + 44) * 0.1f;
    o->Alpha    = 0;
    VectorCopy(Light, o->TurningForce);
    Vector(0, 0, 0, o->Light);
    VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);
}

Outcome ParticleBirth::OnBitmapFireCursedlich()
{
    if (o->SubType == 0)
    {
        o->LifeTime = (rand() % 12 + 8);
        Vector(0.f, 0.f, 0.f, o->Velocity);
        o->Scale    = (float)(rand() % 30 + 20) * 0.01f;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (rand() % 15 + 15) * 0.01f;
    }
    else if (o->SubType == 1)
    {
        HandleFireCursedlichWhenSubTypeIs1();
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = (rand() % 12 + 8);
        Vector(0.f, 0.f, 0.f, o->Velocity);
        o->Scale    = (float)(rand() % 30 + 20) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (rand() % 15 + 15) * 0.01f;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = (rand() % 12 + 16);
        Vector(0.f, 0.f, 0.f, o->Velocity);
        o->Scale    = (float)(rand() % 30 + 20) * 0.02f;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (rand() % 15 + 15) * 0.02f;
        VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);
    }
    else if (o->SubType == 4 || o->SubType == 9)
    {
        o->LifeTime = rand() % 5 + 12;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 64) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = rand() % 5 + 24;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 74) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 6)
    {
        HandleFireCursedlichWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = rand() % 5 + 12;
        o->Scale    = (float)(rand() % 72 + 52) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 14 + 44) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 8)
    {
        HandleFireCursedlichWhenSubTypeIs8();
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSummonSahamuttExplosion()
{
    o->LifeTime = 16;
    o->Scale    = Scale;
    return Outcome::Done;
}
}

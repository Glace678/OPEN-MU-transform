// 职责：处理该视觉族的出生或固定步动作。
// 入口：EnergyBursts。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "VariantTable.h"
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
Outcome ParticleMotion::OnBitmapFlareBlue()
{
    if (o->SubType == 0)
    {
        o->Scale = 0.2f;  //sin( WorldTime*0.001f )*0.2f+0.35f;

        o->Velocity[2] += (0.4f) * FPS_ANIMATION_FACTOR;
        o->Velocity[2] = std::min<float>(8.f * FPS_ANIMATION_FACTOR, o->Velocity[2]);

        if (o->LifeTime < 5)
        {
            const float decay = powf(0.98f, FPS_ANIMATION_FACTOR);
            o->Light[0] *= decay;
            o->Light[1] *= decay;
            o->Light[2] *= decay;
        }
    }
    else if (o->SubType == 1)
    {
        o->Light[0] *= powf(0.99f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Scale += 1.5f * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapFlare1()
{
    if (o->SubType == 0)
    {
        float count    = (o->Velocity[0] + o->LifeTime) * 0.05f;
        o->Position[0] = o->StartPosition[0] + sinf(count) * (105.f + o->Scale * -250);
        o->Position[1] = o->StartPosition[1] - cosf(count) * (105.f + o->Scale * -250);
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

        o->Scale -= 0.0008f * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleFlareWhenSubTypeIs12()
{
    float count = (o->Velocity[0] + o->LifeTime) * 0.1f;

    {
        o->Position[0] = o->StartPosition[0] + sinf(count) * 110.f;
        o->Position[1] = o->StartPosition[1] - cosf(count) * 110.f;
    }
    o->Position[2] += ((o->Gravity + 0.1f)) * FPS_ANIMATION_FACTOR;

    o->Scale -= 0.002f * FPS_ANIMATION_FACTOR;
    if (o->LifeTime <= 35)
    {
        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    }
}

void ParticleMotion::HandleFlareWhenSubTypeIs4()
{
    float count    = (o->Velocity[0] + o->LifeTime) * 0.1f;
    o->Position[0] = o->StartPosition[0] + sinf(count) * 40.f;
    o->Position[1] = o->StartPosition[1] - cosf(count) * 40.f;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= 0.004f * FPS_ANIMATION_FACTOR;

    if (o->LifeTime <= 30)
    {
        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    }
}

void ParticleMotion::HandleFlareWhenSubTypeIs11()
{
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Scale += 1.5f * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::OnBitmapFlare()
{

    if (o->SubType == 0 || o->SubType == 3 || o->SubType == 6 || o->SubType == 10)
    {
        float count = (o->Velocity[0] + o->LifeTime) * 0.1f;
        if (o->SubType == 10)
        {
            o->Position[0] = o->StartPosition[0];
            o->Position[1] = o->StartPosition[1];
        }
        else
        {
            o->Position[0] = o->StartPosition[0] + sinf(count) * 40.f;
            o->Position[1] = o->StartPosition[1] - cosf(count) * 40.f;
        }
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

        o->Scale -= 0.002f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2)
    {
        o->Position[0] = o->StartPosition[0];
        o->Position[1] = o->StartPosition[1];
        o->Position[2] += o->Gravity * ((60 - o->LifeTime) / 10) * FPS_ANIMATION_FACTOR;
        o->Scale -= 0.002f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        float count    = (o->Velocity[0] + o->LifeTime) * 0.1f;
        o->Position[0] = o->StartPosition[0] + sinf(count) * 40.f;
        o->Position[1] = o->StartPosition[1] - cosf(count) * 40.f;
        o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
        o->Scale -= 0.002f * FPS_ANIMATION_FACTOR;

        o->StartPosition[0] += (2.5f) * FPS_ANIMATION_FACTOR;
    }

    if (o->SubType == 4)
    {
        HandleFlareWhenSubTypeIs4();
    }
    else if (o->LifeTime <= 20)
    {
        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 11)
    {
        HandleFlareWhenSubTypeIs11();
    }
    else if (o->SubType == 12)
    {
        HandleFlareWhenSubTypeIs12();
    }
    if (o->SubType == 0 && o->Target != nullptr)
    {
        if ((o->Target->CurrentAction >= PLAYER_WALK_MALE && o->Target->CurrentAction <= PLAYER_RUN_RIDE_WEAPON) ||
            (o->Target->CurrentAction >= PLAYER_ATTACK_SKILL_SWORD1 &&
             o->Target->CurrentAction <= PLAYER_ATTACK_SKILL_SWORD5) ||
            (o->Target->CurrentAction == PLAYER_RAGE_UNI_RUN ||
             o->Target->CurrentAction == PLAYER_RAGE_UNI_RUN_ONE_RIGHT))
        {
            o->SubType  = 1;
            o->LifeTime = std::min<int>(20, o->LifeTime);
            Vector(0.f, 0.f, 0.f, o->Velocity);
            VectorCopy(o->Position, o->StartPosition);
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapFlareRed()
{
    o->Scale = sinf(o->LifeTime * 10.f * (Q_PI / 180.f)) * 3.f;
    HandPosition(o);
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSpark()
{
    Luminosity = (float)(o->LifeTime) / 16.f;
    if (o->LifeTime < 0)
    {
        o->Live = false;
    }
    if (o->SubType == 11)
    {
        Vector(Luminosity, Luminosity * 0.3f, Luminosity * 0.3f, o->Light);
    }
    else if (o->SubType != 8)
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    if (o->SubType == 5)
    {
        o->Gravity -= (0.3f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 6)
    {
        o->Gravity -= (0.3f) * FPS_ANIMATION_FACTOR;
        Vector(0.9f, 0.9f, 0.9f, o->Light);
    }
    else if (o->SubType == 8 || o->SubType == 10)
    {
        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    }
    if (o->SubType == 7)
        o->Gravity -= (0.6f) * FPS_ANIMATION_FACTOR;
    else if (o->SubType == 9)
        o->Gravity -= (0.4f) * FPS_ANIMATION_FACTOR;
    else
        o->Gravity -= (2.f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.6f;
        o->LifeTime -= 4 * FPS_ANIMATION_FACTOR;
    }
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    if (o->SubType == 5 || o->SubType == 6)
    {
        vec3_t p;
        VectorSubtract(o->StartPosition, o->Target->Position, p);
        VectorCopy(o->Target->Position, o->StartPosition);
        VectorSubtract(o->Position, p, o->Position);
    }
    return Outcome::Done;
}

void ParticleMotion::HandleSpark1Variant18()
{
    float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);

    if (Height + 2.0f >= o->Position[2])
        o->Frame = 88;

    if (o->Frame == 77)
    {
        o->Gravity *= powf(1.03f, FPS_ANIMATION_FACTOR);
        o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    }
    else if (o->Frame == 88)
    {
        o->Gravity *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        if (o->Gravity <= 0.1f)
        {
            o->Gravity = 0.1f;
            o->Frame   = 99;
        }
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    }
    else if (o->Frame == 99)
    {
        o->Gravity *= powf(1.2f, FPS_ANIMATION_FACTOR);
        o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    }

    o->Alpha -= FPS_ANIMATION_FACTOR * 0.007f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant28()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    o->Scale *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.03f)
        o->Live = false;

    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 3.f)
    {
        o->Position[2] = Height + 3.f;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleSpark1Variant29()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    o->Scale *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.03f)
        o->Live = false;

    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 3.f)
    {
        o->Position[2] = Height + 3.f;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleSpark1Variant20()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->Live = false;

    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 3.f)
    {
        o->Position[2] = Height + 3.f;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleSpark1Variant22()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->Live = false;

    o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height + 3.f)
    {
        o->Position[2] = Height + 3.f;
        o->Gravity     = -o->Gravity * 0.3f;
        o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleSpark1Variant24()
{
    if (o->LifeTime < 10 && o->Rotation == 0)
    {
        VectorScale(o->Velocity, -1, o->Velocity);
        o->Rotation = 1;
    }

    if (o->LifeTime <= 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.05f;
        o->Light[0] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
    }

    o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;
}

void ParticleMotion::HandleSpark1Variant30()
{
    if (o->LifeTime <= 45)
    {
        o->Velocity[0] += (sinf(Q_PI / 180.0f * float(rand() % 360))) * FPS_ANIMATION_FACTOR;
        o->Velocity[1] += (cosf(Q_PI / 180.0f * float(rand() % 360))) * FPS_ANIMATION_FACTOR;
    }

    o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);

    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;

    o->LifeTime -= 1 * FPS_ANIMATION_FACTOR;
    if (o->LifeTime <= 0)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant17()
{
    if (o->Position[2] >= o->StartPosition[2] + 350.0f)
    {
        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    }

    if (o->Light[0] <= 0.05f)
        o->Live = false;

    o->Position[0] += (sinf(WorldTime * o->Rotation) * o->Gravity * 0.3f) * FPS_ANIMATION_FACTOR;
    //o->Position[1] += (sinf(WorldTime*o->Rotation)*o->Gravity*0.3f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSpark1Variant25()
{
    if ((int)o->LifeTime == 19)
    {
        o->Velocity[0] -= (1.f) * FPS_ANIMATION_FACTOR;
        o->Velocity[1] -= (1.f) * FPS_ANIMATION_FACTOR;
        o->Velocity[2] -= (1.f) * FPS_ANIMATION_FACTOR;
    }

    o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Scale = sinf(o->LifeTime * (Q_PI / 40.f));
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant23()
{
    if (o->LifeTime < 10 && o->Rotation == 0)
    {
        VectorScale(o->Velocity, -1, o->Velocity);
        o->Rotation = 1;
    }
    o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.0001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant31()
{
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Gravity -= (2.f) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Gravity     = -o->Gravity * 0.6f;
        o->LifeTime -= 4 * FPS_ANIMATION_FACTOR;
    }
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleSpark1Variant26()
{
    if (o->LifeTime <= 0)
        o->Live = false;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

    o->Scale -= FPS_ANIMATION_FACTOR * 0.05f;
    VectorAddScaled(o->StartPosition, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    VectorCopy(o->Position, o->StartPosition);
}

void ParticleMotion::HandleSpark1Variant19()
{
    if (o->LifeTime <= 0)
        o->Live = false;

    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleSpark1Variant6()
{
    if (o->LifeTime <= 0)
        o->Live = false;
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Position[1] -= (1.f) * FPS_ANIMATION_FACTOR;
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
    float fLight = (float)(rand() % 10) / 100.0f + 0.7f;
    Vector(o->Light[0], fLight, o->Light[2], o->Light);
}

void ParticleMotion::HandleSpark1Variant7()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    float fLight = (float)(rand() % 50) / 100.0f + 0.2f;
    Vector(0.0f, fLight, 0.0f, o->Light);
}

void ParticleMotion::HandleSpark1Variant9()
{
    o->Velocity[0] -= (1.2f) * FPS_ANIMATION_FACTOR;
    o->Velocity[2] -= (1.0f) * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.08f;
    if (o->LifeTime <= 0)
        o->Live = false;
    if (o->Scale < 0.2f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant10()
{
    o->Light[0] *= powf(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Scale -= FPS_ANIMATION_FACTOR * 0.03f;
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant11()
{
    o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Scale -= FPS_ANIMATION_FACTOR * 0.04f;
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant14()
{
    o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant12()
{
    float fLight = rand() % 2;
    Vector(fLight - 0.6f, fLight - 0.6f, fLight - 0.8f, o->Light);
    o->Scale -= FPS_ANIMATION_FACTOR * 0.04f;
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant15()
{
    o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->Alpha <= 0.0f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant27()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    o->Scale *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleSpark1Variant8()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.5f;
    if (o->Scale < 0.2f)
        o->Live = false;
}

void ParticleMotion::HandleSpark1Variant21()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
}

Outcome ParticleMotion::Spark1BySubtype_0()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.5f;
    if (o->Scale < 0.2f)
        o->Live = false;
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_1()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 2.f;
    if (o->Scale < 0.2f)
        o->Live = false;
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_2()
{
    if (o->LifeTime <= 0)
        o->Live = false;
    if (o->LifeTime > 5 && o->Target->Live == 0)
        o->LifeTime = 5;

    o->Light[0] = o->LifeTime / 5.f;
    o->Light[1] = o->LifeTime / 5.f;
    o->Light[2] = o->LifeTime / 5.f;

    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    VectorAddScaled(o->StartPosition, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_3()
{
    o->Scale *= powf(0.8f, FPS_ANIMATION_FACTOR);
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_4()
{
    if (o->LifeTime <= 0)
        o->Live = false;
    if (o->LifeTime > 5 && o->Target->Live == 0)
        o->LifeTime = 5;

    o->Light[0] = o->LifeTime / 5.f;
    o->Light[1] = o->LifeTime / 5.f;
    o->Light[2] = o->LifeTime / 5.f;

    o->Scale += FPS_ANIMATION_FACTOR * 0.08f;

    VectorAddScaled(o->StartPosition, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    VectorCopy(o->Position, o->StartPosition);

    vec3_t p;
    VectorSubtract(o->Target->Position, o->Target->StartPosition, p);
    VectorAddScaled(o->Position, p, o->Position, FPS_ANIMATION_FACTOR);
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_5()
{
    o->Scale *= powf(0.9f, FPS_ANIMATION_FACTOR);
    o->Light[0] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_6()
{
    {
        HandleSpark1Variant6();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_7()
{
    {
        HandleSpark1Variant7();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_8()
{
    {
        HandleSpark1Variant8();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_9()
{
    {
        HandleSpark1Variant9();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_10()
{
    {
        HandleSpark1Variant10();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_13()
{
    {
        HandleSpark1Variant11();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_12()
{
    {
        HandleSpark1Variant12();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_14()
{
    {
        HandleSpark1Variant14();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_15()
{
    {
        HandleSpark1Variant15();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_16()
{
    {
        HandleSpark1Variant18();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_17()
{
    {
        HandleSpark1Variant17();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_19()
{
    {
        HandleSpark1Variant19();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_20()
{
    {
        HandleSpark1Variant20();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_21()
{
    {
        HandleSpark1Variant21();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_22()
{
    {
        HandleSpark1Variant22();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_23()
{
    {
        HandleSpark1Variant23();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_24()
{
    {
        HandleSpark1Variant24();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_25()
{
    {
        HandleSpark1Variant25();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_26()
{
    {
        HandleSpark1Variant26();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_27()
{
    {
        HandleSpark1Variant27();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_28()
{
    {
        HandleSpark1Variant28();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_29()
{
    {
        HandleSpark1Variant29();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_30()
{
    {
        HandleSpark1Variant30();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::Spark1BySubtype_31()
{
    {
        HandleSpark1Variant31();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleMotion::*)()> variantsSpark1BySubtype[] = {
    {0, &ParticleMotion::Spark1BySubtype_0},   {1, &ParticleMotion::Spark1BySubtype_1},
    {2, &ParticleMotion::Spark1BySubtype_2},   {3, &ParticleMotion::Spark1BySubtype_3},
    {4, &ParticleMotion::Spark1BySubtype_4},   {5, &ParticleMotion::Spark1BySubtype_5},
    {6, &ParticleMotion::Spark1BySubtype_6},   {7, &ParticleMotion::Spark1BySubtype_7},
    {8, &ParticleMotion::Spark1BySubtype_8},   {9, &ParticleMotion::Spark1BySubtype_9},
    {10, &ParticleMotion::Spark1BySubtype_10}, {13, &ParticleMotion::Spark1BySubtype_13},
    {11, &ParticleMotion::Spark1BySubtype_13}, {12, &ParticleMotion::Spark1BySubtype_12},
    {14, &ParticleMotion::Spark1BySubtype_14}, {15, &ParticleMotion::Spark1BySubtype_15},
    {16, &ParticleMotion::Spark1BySubtype_16}, {18, &ParticleMotion::Spark1BySubtype_16},
    {17, &ParticleMotion::Spark1BySubtype_17}, {19, &ParticleMotion::Spark1BySubtype_19},
    {20, &ParticleMotion::Spark1BySubtype_20}, {21, &ParticleMotion::Spark1BySubtype_21},
    {22, &ParticleMotion::Spark1BySubtype_22}, {23, &ParticleMotion::Spark1BySubtype_23},
    {24, &ParticleMotion::Spark1BySubtype_24}, {25, &ParticleMotion::Spark1BySubtype_25},
    {26, &ParticleMotion::Spark1BySubtype_26}, {27, &ParticleMotion::Spark1BySubtype_27},
    {28, &ParticleMotion::Spark1BySubtype_28}, {29, &ParticleMotion::Spark1BySubtype_29},
    {30, &ParticleMotion::Spark1BySubtype_30}, {31, &ParticleMotion::Spark1BySubtype_31},
};
}
Outcome ParticleMotion::OnBitmapSpark1()
{
    {
        static constexpr auto index   = SortVariants(variantsSpark1BySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSpark2()
{
    {
        if (o->SubType == 0)
        {
            o->Frame = (16 - o->LifeTime) / 4;
        }
        else if (o->SubType == 1)
        {
            // LifeTime is a float aged by FPS_ANIMATION_FACTOR. A raw level-trigger
            // `(int)LifeTime % 3 == 0` stays OPEN for every frame an integer persists
            // (~1 frame at 25fps but ~2-6 at 60/144fps), multiplying the trailing
            // bombs with refresh rate. Fire once per downward crossing into a
            // multiple-of-3 integer instead (decrement is <=1 ref-frame, so no
            // multiple is ever skipped), giving a constant ~4 bombs over the life.
            const int iLifeNow  = (int)o->LifeTime;
            const int iLifePrev = (int)(o->LifeTime + FPS_ANIMATION_FACTOR);
            if (iLifeNow != iLifePrev && (iLifeNow % 3) == 0)
            {
                vec3_t vPos;
                VectorCopy(o->Position, vPos);
                vPos[0] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
                vPos[1] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
                vPos[2] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
                CreateBomb(vPos, true);
            }
        }
        else if ((o->SubType == 2 || o->SubType == 3) && o->Target != NULL)
        {
            o->Frame = (16 - o->LifeTime) / 4;

            // 플레이어 모델
            BMD*   pModel = &Models[o->Target->Type];
            vec3_t vPos;

            switch (o->SubType)
            {
                case 2:
                    // 플레이어 왼손
                    pModel->TransformByObjectBone(vPos, o->Target, 37);
                    break;
                case 3:
                    // 플레이어 오른손
                    pModel->TransformByObjectBone(vPos, o->Target, 28);
                    break;
            }

            VectorCopy(vPos, o->Position);
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSwordForce()
{
    o->Gravity += (0.01f) * FPS_ANIMATION_FACTOR;
    o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 10.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSwordEffectMono()
{
    {
        if (o->SubType == 1)
        {
            o->Scale *= powf(0.8f, FPS_ANIMATION_FACTOR);
        }
        else if (o->SubType == 0)
        {
            o->Scale *= powf(1.2f, FPS_ANIMATION_FACTOR);
        }
        if (o->Scale > 6.0f)
        {
            o->SubType = 1;
            return Outcome::Done;
        }
        else if (o->SubType == 1)
        {
            if (o->Scale < 1)
            {
                o->Live = false;
                return Outcome::Done;
            }
        }

        VectorScale(o->Light, 0.94f, o->Light);
    }
    return Outcome::Done;
}
}

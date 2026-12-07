// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlameAndWater。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "VariantTable.h"
#include "Render/Effects/VisualChance.h"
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
Outcome ParticleMotion::OnBitmapSpotWater()
{
    o->Frame = (32 - o->LifeTime) / 4;
    return Outcome::Done;
}

void ParticleMotion::HandleSmokeVariant49()
{
    if (o->LifeTime < 100)
    {
        o->Light[0] *= powf(0.97f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(0.97f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Light[0] *= powf(1.03f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.03f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.03f, FPS_ANIMATION_FACTOR);
    }

    if (o->Light[0] <= 0.01f)
        o->LifeTime = 0;

    VectorScale(o->Velocity, powf(0.001f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += (rand() % 15 + 4) * (0.001f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->Scale * 6.0f) * FPS_ANIMATION_FACTOR;
    o->Rotation += ((rand() % 10 + 10) * 0.1f * o->Angle[0]) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeVariant64()
{
    Luminosity = (float)(o->LifeTime) / 24.f;
    Vector(Luminosity * 0.1f, Luminosity * 0.7f, Luminosity * 0.4f, o->Light);

    MovePosition(o->Position, o->Angle, o->Velocity);

    o->Rotation += 0.05f * FPS_ANIMATION_FACTOR;  //(rand()%100)/100.f) ;

    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->Gravity * sinf(WorldTime) * 0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

    o->Scale += (float)(rand() % 15 + 15) * 0.01f * FPS_ANIMATION_FACTOR;

    if (16 > o->LifeTime)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
    }
}

void ParticleMotion::HandleSmokeVariant44()
{
    if (o->LifeTime >= 30)
    {
        o->Light[0] *= powf(1.07f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.07f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.07f, FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Light[0] *= powf(1.0f / (1.07f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.07f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.07f), FPS_ANIMATION_FACTOR);
    }
    o->Scale += FPS_ANIMATION_FACTOR * 0.02f;
    o->Position[2] += (0.8f) * FPS_ANIMATION_FACTOR;
    o->Rotation += (o->Gravity / 50.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeVariant66()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->LifeTime = 0;

    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->TurningForce[0] * (o->Scale + o->Gravity) * 1.0f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->TurningForce[1] * (o->Scale + o->Gravity) * 1.0f) * FPS_ANIMATION_FACTOR;
    o->Scale += o->Scale * FPS_ANIMATION_FACTOR / 100.0f;
}

void ParticleMotion::HandleSmokeVariant67()
{
    o->Alpha -= FPS_ANIMATION_FACTOR * 0.01f;

    if (o->Alpha < 0.1f)
    {
        o->Live = false;
    }
    o->Light[0] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);

    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Rotation += (0.01f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeVariant68()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity * 0.4f, o->Light);
    o->Velocity[0] += ((0.03f * o->Velocity[0])) * FPS_ANIMATION_FACTOR;
    o->Velocity[1] += ((0.03f * o->Velocity[1])) * FPS_ANIMATION_FACTOR;
    o->Velocity[2] += ((0.03f * o->Velocity[2])) * FPS_ANIMATION_FACTOR;

    MovePosition(o->Position, o->Angle, o->Velocity);

    if (30 > o->LifeTime)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.02f;
    }
}

void ParticleMotion::HandleSmokeVariant46()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->LifeTime = 0;

    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Scale + o->Gravity) * 1.5f) * FPS_ANIMATION_FACTOR;
    o->Scale += o->Scale * FPS_ANIMATION_FACTOR / 100.0f;
}

void ParticleMotion::HandleSmokeVariant54()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->LifeTime = 0;

    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((o->Scale + o->Gravity) * 1.5f) * FPS_ANIMATION_FACTOR;
    o->Scale += o->Scale * FPS_ANIMATION_FACTOR / 100.0f;
}

void ParticleMotion::HandleSmokeVariant47()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

    if (o->Light[0] <= 0.05f)
        o->LifeTime = 0;

    o->Scale += 1.0f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeWhenLifeTimeAfter5()
{
    o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * 20.f * FPS_ANIMATION_FACTOR;

    VectorScale(o->Velocity, powf(1.05f, FPS_ANIMATION_FACTOR), o->Velocity);
    Luminosity = (float)(o->LifeTime) / 24.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
}

void ParticleMotion::HandleSmokeVariant55()
{
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;

    o->Light[0] *= powf(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleSmokeVariant41()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 0.5f, Luminosity * 1.f, Luminosity * 0.8f, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeVariant60()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity * 0.4f, o->Light);
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->Gravity * sinf(WorldTime) * 0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
}

void ParticleMotion::HandleSmokeVariant52()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.06f;
    o->Light[0] *= powf(1.0f / (1.07f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.07f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.07f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleSmokeVariant62()
{
    Luminosity = (float)(o->LifeTime) / 50.f;

    Vector(Luminosity * 0.9f, Luminosity * 0.9f, Luminosity * 0.9f, o->Light);
    VectorScale(o->Velocity, powf(0.001f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
}

void ParticleMotion::HandleSmokeVariant63()
{
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.5f;
    o->Velocity[1] += (1.5f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeVariant65()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity * 0.4f, o->Light);
    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->Gravity * sinf(WorldTime) * 0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeWhenLifeTimeBefore23()
{
    o->Gravity += (0.1f * o->Scale) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Scale -= 0.08f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleSmokeVariant40()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 1.0f, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
}

void ParticleMotion::HandleSmokeVariant43()
{
    o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.08f;
}

void ParticleMotion::HandleSmokeVariant61()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
}

void ParticleMotion::HandleSmokeVariant45()
{
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleSmokeWhenLifeTimeBefore5()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.1f;
}

void ParticleMotion::HandleSmokeOtherwiseLifeTimeAfter5()
{
    Vector(o->Light[0] / 2.0f, o->Light[1] / 2.0f, o->Light[2] / 2.0f, o->Light);
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

Outcome ParticleMotion::SmokeBySubtype_0()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Gravity += 0.2f * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_36()
{
    if (o->LifeTime < 23)
    {
        HandleSmokeWhenLifeTimeBefore23();
    }
    else if (o->Target != nullptr)
    {
        VectorAdd(o->Target->Position, o->StartPosition, o->Position);
    }
    else
    {
        o->Live = false;
    }
    o->Rotation += (0.01f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_37()
{
    o->Position[2] -= (o->TurningForce[2] * 0.8f) * FPS_ANIMATION_FACTOR;
    o->Position[1] -= (o->TurningForce[1] * 0.8f) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.08f;
    o->Rotation += (0.01f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_38()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    o->Light[0] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_33()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity, o->Light);
    VectorScale(o->Velocity, powf(0.001f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += (0.01f * 2) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->Scale) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_32()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity * 0.8f, Luminosity * 0.8f, Luminosity, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_23()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity * 0.1f, Luminosity, Luminosity * 0.6f, o->Light);
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_3()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity * 0.8f, Luminosity * 0.8f, Luminosity, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_11()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * o->TurningForce[0], Luminosity * o->TurningForce[1], Luminosity * o->TurningForce[2], o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Position[2] -= (1.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_17()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Luminosity = (Luminosity > 1.0f ? 1.0f - Luminosity : Luminosity);
    Vector(Luminosity * o->TurningForce[0], Luminosity * o->TurningForce[1], Luminosity * o->TurningForce[2], o->Light);
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_15()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.5f, o->Light);
    o->Gravity += ((rand() % 20) / 500.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((rand() % 100 - 20) / 100.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((rand() % 100 - 20) / 100.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += (rand() % 10) * FPS_ANIMATION_FACTOR / 1000.f;
    o->Rotation = o->Scale;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_1()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 0.5f, Luminosity * 1.f, Luminosity * 0.8f, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_2()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] -= (o->Gravity * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_16()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] -= (o->Gravity * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_12()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_13()
{
    Luminosity = (float)(o->LifeTime) / 20.f;
    Vector(Luminosity * 1.f, Luminosity * 0.5f, Luminosity * 0.1f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_18()
{
    Luminosity = (float)(o->LifeTime) / 20.f;
    Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_4()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity * 120.f / 255.f, Luminosity * 100.7f / 255.f, Luminosity * 80.f / 255.f, o->Light);
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_5()
{
    Luminosity = (float)(o->LifeTime) / 10.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] -= (o->Gravity * (0.2f * (rand() % 2 + 1))) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_6()
{
    Luminosity     = 0.6f;
    o->LifeTime    = 10;
    o->Position[2] = o->Rotation + sinf((WorldTime + o->Gravity) / 5000.0f) * 20.0f;
    o->Scale       = sinf(((int)(o->Gravity + WorldTime) % 1800 * 0.1f * (Q_PI / 180.f))) * 0.5f + 1.8f;

    Vector(Luminosity * 0.6f, Luminosity * 0.5f, Luminosity * 0.4f, o->Light);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_7()
{
    Luminosity = 1.0f;

    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    o->Gravity += (1.0f) * FPS_ANIMATION_FACTOR;
    o->Velocity[1] -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 5)
    {
        HandleSmokeWhenLifeTimeBefore5();
    }
    Vector(Luminosity * 0.725f, Luminosity * 0.572f, Luminosity * 0.333f, o->Light);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_8()
{
    o->Gravity += (0.02f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime > 5)
    {
        HandleSmokeWhenLifeTimeAfter5();
    }
    else
    {
        HandleSmokeOtherwiseLifeTimeAfter5();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_9()
{
    Luminosity = (float)(o->LifeTime) / 10.f;
    Vector(Luminosity * 250.f / 255.f, Luminosity * 156.7f / 255.f, 0.f, o->Light);
    o->Gravity += (0.5f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_10()
{
    Luminosity = (float)(o->LifeTime) / 16.f;
    Vector(Luminosity * 1.f, Luminosity * 0.1f, Luminosity * 0.1f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_19()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity * 0.5f, Luminosity * 0.5f, Luminosity * 0.5f, o->Light);
    o->Gravity += ((rand() % 20) / 500.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((rand() % 100 - 20) / 100.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((rand() % 100 - 20) / 100.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += (rand() % 10) * FPS_ANIMATION_FACTOR / 1000.f;
    o->Rotation = o->Scale;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_20()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Gravity += ((rand() % 20) / 500.f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((rand() % 100 - 20) / 100.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((rand() % 100 - 20) / 100.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += (rand() % 10) * FPS_ANIMATION_FACTOR / 1000.f;
    o->Rotation = o->Scale;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_21()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] -= (o->Gravity * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_22()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 0.9f, Luminosity * 0.5f, Luminosity * 0.5f, o->Light);
    o->Gravity -= (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->Gravity * sinf(WorldTime) * 0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_24()
{
    Luminosity = (float)(o->LifeTime) / 32.f;
    Vector(Luminosity * 0.2f, Luminosity * 0.5f, Luminosity * 0.35f, o->Light);
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_25()
{
    Luminosity = (float)(o->LifeTime) / 20.f;
    Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_35()
{
    o->Light[0] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.06f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_34()
{
    o->Light[0] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.06f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_26()
{
    Luminosity = (float)(o->LifeTime) / 20.f;
    Vector(o->Light[0] * Luminosity * 1.f, o->Light[1] * Luminosity * 1.f, o->Light[2] * Luminosity * 1.f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.15f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_27()
{
    Vector(o->Light[0] * 0.92f, o->Light[1] * 0.92f, o->Light[2] * 0.92f, o->Light);
    o->Scale -= FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_28()
{
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    if (o->LifeTime >= 9)
        o->Scale -= FPS_ANIMATION_FACTOR * 0.4f;
    else
        o->Scale *= powf(1.2f, FPS_ANIMATION_FACTOR);
    Vector(o->Light[0] * 0.92f, o->Light[1] * 0.92f, o->Light[2] * 0.92f, o->Light);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_29()
{
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    if (o->LifeTime >= 9)
        o->Scale -= FPS_ANIMATION_FACTOR * 0.4f;
    else
        o->Scale *= powf(1.2f, FPS_ANIMATION_FACTOR);
    Vector(1.0f, 1.0f, 1.0f, o->Light);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_30()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.15f;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    Vector(1.0f, 3.0f, 1.0f, o->Light);
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_31()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.05f;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    if (o->Scale <= 0.0f && o->Light[2] <= 0.0f)
        o->Live = false;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_40()
{
    {
        HandleSmokeVariant40();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_41()
{
    {
        HandleSmokeVariant41();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_42()
{
    Luminosity = (float)(o->LifeTime) / 8.f;
    Vector(Luminosity * 127.f / 255.f, Luminosity * 255.f / 255.f, Luminosity * 200.f / 255.f, o->Light);
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_43()
{
    {
        HandleSmokeVariant43();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_44()
{
    {
        HandleSmokeVariant44();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_45()
{
    {
        HandleSmokeVariant45();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_46()
{
    {
        HandleSmokeVariant46();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_47()
{
    {
        HandleSmokeVariant47();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_59()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity * 0.9f, Luminosity * 0.9f, Luminosity * 0.9f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_48()
{
    Luminosity = (float)(o->LifeTime) / 40.f;
    Vector(Luminosity * 0.4f, Luminosity * 0.4f, Luminosity * 0.4f, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_49()
{
    {
        HandleSmokeVariant49();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_50()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
    }
    else if (o->Alpha < 0.5f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 3 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 0.5f;
    }
    if (o->Alpha < 0.1f)
    {
        o->Live = false;
    }
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.02f;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_51()
{
    Luminosity = (float)(o->LifeTime) / 20.f;
    VectorScale(o->TurningForce, Luminosity, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_52()
{
    {
        HandleSmokeVariant52();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_53()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_54()
{
    {
        HandleSmokeVariant54();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_55()
{
    {
        HandleSmokeVariant55();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_56()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * 0.5f, Luminosity * 0.1f, Luminosity * 0.8f, o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_57()
{
    Luminosity = (float)(o->LifeTime) / 32.f;
    Vector(Luminosity * 0.5f, Luminosity * 0.1f, Luminosity * 0.8f, o->Light);
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_58()
{
    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * o->StartPosition[0], Luminosity * o->StartPosition[1], Luminosity * o->StartPosition[2],
           o->Light);
    VectorScale(o->Velocity, powf(0.4f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_60()
{
    {
        HandleSmokeVariant60();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_61()
{
    {
        HandleSmokeVariant61();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_62()
{
    {
        HandleSmokeVariant62();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_63()
{
    {
        HandleSmokeVariant63();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_64()
{
    {
        HandleSmokeVariant64();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_65()
{
    {
        HandleSmokeVariant65();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_66()
{
    {
        HandleSmokeVariant66();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_67()
{
    {
        HandleSmokeVariant67();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_68()
{
    {
        HandleSmokeVariant68();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::SmokeBySubtype_69()
{
#ifdef ASG_ADD_MAP_KARUTAN

    Luminosity = (float)(o->LifeTime) / 50.f;
    Vector(Luminosity * o->Angle[0], Luminosity * o->Angle[1], Luminosity * o->Angle[2], o->Light);
    o->Gravity -= (0.04f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->Gravity * sinf(WorldTime) * 0.05f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
    return Outcome::Resume;
#endif  // ASG_ADD_MAP_KARUTAN
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleMotion::*)()> variantsSmokeBySubtype[] = {
    {0, &ParticleMotion::SmokeBySubtype_0},   {36, &ParticleMotion::SmokeBySubtype_36},
    {37, &ParticleMotion::SmokeBySubtype_37}, {38, &ParticleMotion::SmokeBySubtype_38},
    {33, &ParticleMotion::SmokeBySubtype_33}, {32, &ParticleMotion::SmokeBySubtype_32},
    {23, &ParticleMotion::SmokeBySubtype_23}, {3, &ParticleMotion::SmokeBySubtype_3},
    {11, &ParticleMotion::SmokeBySubtype_11}, {14, &ParticleMotion::SmokeBySubtype_11},
    {17, &ParticleMotion::SmokeBySubtype_17}, {15, &ParticleMotion::SmokeBySubtype_15},
    {1, &ParticleMotion::SmokeBySubtype_1},   {2, &ParticleMotion::SmokeBySubtype_2},
    {16, &ParticleMotion::SmokeBySubtype_16}, {12, &ParticleMotion::SmokeBySubtype_12},
    {13, &ParticleMotion::SmokeBySubtype_13}, {18, &ParticleMotion::SmokeBySubtype_18},
    {4, &ParticleMotion::SmokeBySubtype_4},   {5, &ParticleMotion::SmokeBySubtype_5},
    {6, &ParticleMotion::SmokeBySubtype_6},   {7, &ParticleMotion::SmokeBySubtype_7},
    {8, &ParticleMotion::SmokeBySubtype_8},   {9, &ParticleMotion::SmokeBySubtype_9},
    {10, &ParticleMotion::SmokeBySubtype_10}, {19, &ParticleMotion::SmokeBySubtype_19},
    {20, &ParticleMotion::SmokeBySubtype_20}, {21, &ParticleMotion::SmokeBySubtype_21},
    {22, &ParticleMotion::SmokeBySubtype_22}, {24, &ParticleMotion::SmokeBySubtype_24},
    {25, &ParticleMotion::SmokeBySubtype_25}, {35, &ParticleMotion::SmokeBySubtype_35},
    {34, &ParticleMotion::SmokeBySubtype_34}, {26, &ParticleMotion::SmokeBySubtype_26},
    {27, &ParticleMotion::SmokeBySubtype_27}, {28, &ParticleMotion::SmokeBySubtype_28},
    {29, &ParticleMotion::SmokeBySubtype_29}, {30, &ParticleMotion::SmokeBySubtype_30},
    {31, &ParticleMotion::SmokeBySubtype_31}, {40, &ParticleMotion::SmokeBySubtype_40},
    {41, &ParticleMotion::SmokeBySubtype_41}, {42, &ParticleMotion::SmokeBySubtype_42},
    {43, &ParticleMotion::SmokeBySubtype_43}, {44, &ParticleMotion::SmokeBySubtype_44},
    {45, &ParticleMotion::SmokeBySubtype_45}, {46, &ParticleMotion::SmokeBySubtype_46},
    {47, &ParticleMotion::SmokeBySubtype_47}, {59, &ParticleMotion::SmokeBySubtype_59},
    {48, &ParticleMotion::SmokeBySubtype_48}, {49, &ParticleMotion::SmokeBySubtype_49},
    {50, &ParticleMotion::SmokeBySubtype_50}, {51, &ParticleMotion::SmokeBySubtype_51},
    {52, &ParticleMotion::SmokeBySubtype_52}, {53, &ParticleMotion::SmokeBySubtype_53},
    {54, &ParticleMotion::SmokeBySubtype_54}, {55, &ParticleMotion::SmokeBySubtype_55},
    {56, &ParticleMotion::SmokeBySubtype_56}, {57, &ParticleMotion::SmokeBySubtype_57},
    {58, &ParticleMotion::SmokeBySubtype_58}, {60, &ParticleMotion::SmokeBySubtype_60},
    {61, &ParticleMotion::SmokeBySubtype_61}, {62, &ParticleMotion::SmokeBySubtype_62},
    {63, &ParticleMotion::SmokeBySubtype_63}, {64, &ParticleMotion::SmokeBySubtype_64},
    {65, &ParticleMotion::SmokeBySubtype_65}, {66, &ParticleMotion::SmokeBySubtype_66},
    {67, &ParticleMotion::SmokeBySubtype_67}, {68, &ParticleMotion::SmokeBySubtype_68},
#ifdef ASG_ADD_MAP_KARUTAN
    {69, &ParticleMotion::SmokeBySubtype_69},
#endif
};
}
Outcome ParticleMotion::OnBitmapSmoke()
{
    {
        static constexpr auto index   = SortVariants(variantsSmokeBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSmoke2()
{
    Luminosity = 1.f;
    if (o->LifeTime < 10)
        Luminosity -= (float)(10 - o->LifeTime) * 0.1f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(o->StartPosition, Matrix, Position);
    VectorCopy(o->Target->Position, TargetPosition);
    VectorAdd(TargetPosition, Position, o->Position);
    o->Angle[1] += (5.f) * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.01f;
    return Outcome::Done;
}

Outcome ParticleMotion::Smoke3BySubtype_0()
{
    if (o->TurningForce[0] > 0.1f)
        o->TurningForce[0] -= (0.015f) * FPS_ANIMATION_FACTOR;
    if (o->TurningForce[1] > 0.1f)
        o->TurningForce[0] -= (0.005f) * FPS_ANIMATION_FACTOR;
    //o->TurningForce[1] -= (0.001f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 55.f;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    o->Rotation += (o->Angle[0]) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::Smoke3BySubtype_1()
{
    Luminosity = (float)(o->LifeTime) / 55.f;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    o->Rotation += (o->Angle[0]) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::Smoke3BySubtype_2()
{
    if (o->TurningForce[1] > 0.1f)
        o->TurningForce[1] -= (0.005f) * FPS_ANIMATION_FACTOR;
    if (o->TurningForce[2] > 0.1f)
        o->TurningForce[2] -= (0.015f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 55.f;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    o->Gravity += (0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    o->Rotation += (o->Angle[0]) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::Smoke3BySubtype_3()
{
    if (o->Light[0] <= 0.05f)
        o->Live = false;
    o->Light[0] *= powf(1.0f / (1.012f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.012f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.012f), FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
    o->Rotation += (o->Gravity / 2.0f) * FPS_ANIMATION_FACTOR;

    if (o->Gravity <= 0.0f)
        o->Gravity = -o->Gravity;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::Smoke3BySubtype_4()
{
    if (o->Light[0] <= 0.05f)
        o->Live = false;
    o->Light[0] *= powf(1.0f / (1.012f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.012f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.012f), FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
    o->Rotation += (o->Gravity / 2.0f) * FPS_ANIMATION_FACTOR;

    if (o->Gravity <= 0.0f)
        o->Gravity = -o->Gravity;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleMotion::*)()> variantsSmoke3BySubtype[] = {
    {0, &ParticleMotion::Smoke3BySubtype_0}, {1, &ParticleMotion::Smoke3BySubtype_1},
    {2, &ParticleMotion::Smoke3BySubtype_2}, {3, &ParticleMotion::Smoke3BySubtype_3},
    {4, &ParticleMotion::Smoke3BySubtype_4},
};
}
Outcome ParticleMotion::OnBitmapSmoke3()
{
    {
        static constexpr auto index   = SortVariants(variantsSmoke3BySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleSmokeline1WhenSubTypeIs1()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }
    else if (o->Alpha < 1.0f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 5 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 1.0f;
    }

    if (o->Alpha < 0.1f)
    {
        o->Live = false;
    }
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    if (o->Scale > 0)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 10 + 10) * 0.001f;  //0.07f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    VectorSubtract(o->Position, o->StartPosition, o->Position);
    VectorCopy(o->Target->Position, o->StartPosition);
    VectorAdd(o->Position, o->StartPosition, o->Position);
}

void ParticleMotion::HandleSmokeline1WhenSubTypeIs0OrSubTypeIs5()
{
    if (o->LifeTime < 10)
    {
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
    }
    else if (o->Alpha < 0.7f)
    {
        o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 5 + 2) * 0.1f;
    }
    else
    {
        o->Alpha = 0.7f;
    }

    if (o->Alpha < 0.1f)
    {
        o->Live = false;
    }
    Luminosity = o->Alpha;
    Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity, o->Light);
    o->Scale += (rand() % 3 + 6) * 0.01f * FPS_ANIMATION_FACTOR;  //0.07f;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    if (o->SubType == 5)
    {
        VectorSubtract(o->Position, o->StartPosition, o->Position);
        VectorCopy(o->Target->Position, o->StartPosition);
        VectorAdd(o->Position, o->StartPosition, o->Position);
    }
}

Outcome ParticleMotion::OnBitmapSmokeline1()
{
    if (o->SubType == 0 || o->SubType == 5)
    {
        HandleSmokeline1WhenSubTypeIs0OrSubTypeIs5();
    }
    else if (o->SubType == 1)
    {
        HandleSmokeline1WhenSubTypeIs1();
    }
    else if ((o->SubType == 2) || (o->SubType == 3))
    {
        if (o->LifeTime < 10)
        {
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.1f;
        }
        else if (o->Alpha < 0.7f)
        {
            o->Alpha += FPS_ANIMATION_FACTOR * (rand() % 5 + 2) * 0.1f;
        }
        else
        {
            o->Alpha = 0.7f;
        }

        if (o->Alpha < 0.1f)
        {
            o->Live = false;
        }
        Luminosity = o->Alpha;
        Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity,
               o->Light);
        o->Scale += (rand() % 3 + 6) * 0.01f * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 4)
    {
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Rotation += (0.8f) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.01f;

        o->Alpha -= FPS_ANIMATION_FACTOR * 0.01f;

        if (o->Alpha < 0.1f)
        {
            o->Live = false;
        }
        o->Light[0] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(o->Alpha, FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapSmoke1()
{
    Luminosity = (float)(o->LifeTime) / 32.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Scale += FPS_ANIMATION_FACTOR * 0.08f;
    //o->Angle[0] += (4.f) * FPS_ANIMATION_FACTOR;
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    VectorScale(o->Velocity, powf(0.9f, FPS_ANIMATION_FACTOR), o->Velocity);

    if (o->SubType == 6)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.05f;
        o->Position[2] += (4.0f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType != 5)
    {
        o->Position[2] =
            RequestTerrainHeight(o->Position[0], o->Position[1]) + Bitmaps[o->Type].Height * o->Scale * 0.5f;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleGhostCloud1WhenSubTypeIs0()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);

    vec3_t vTemp;
    VectorSubtract(o->Position, o->StartPosition, vTemp);
    float fTemp = VectorLength(vTemp);

    float fSin = sinf(WorldTime * 0.001f);
    if (fSin > 0.f)
        o->Rotation += (0.2f + (rand() % 4 * 0.1f)) * FPS_ANIMATION_FACTOR;
    else
        o->Rotation -= (0.2f + (rand() % 4 * 0.1f)) * FPS_ANIMATION_FACTOR;

    if (fTemp <= 20.f)
    {
        for (int i = 0; i < 3; ++i)
        {
            o->Light[i] = o->TurningForce[i] * 0.1f * (500 - o->LifeTime);
            if (o->Light[i] > o->TurningForce[i])
            {
                o->Light[i] = o->TurningForce[i];
            }
        }
    }
    else
    {
        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    }

    if (fTemp > 500.0f)
    {
        o->Live = false;
    }
}

Outcome ParticleMotion::OnBitmapGhostCloud1()
{
    {
        if (o->SubType == 0)
        {
            HandleGhostCloud1WhenSubTypeIs0();
        }
    }
    return Outcome::Done;
}

void ParticleMotion::HandleCloudWhenSubTypeIs15()
{
    if (o->LifeTime <= 10)
    {
        o->Live = false;
    }

    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);

    vec3_t vTemp;
    VectorSubtract(o->Position, o->StartPosition, vTemp);
    float fTemp = VectorLength(vTemp);

    o->Rotation += (0.5f + rand() % 2) * FPS_ANIMATION_FACTOR;

    if (fTemp <= 50.f)
    {
        for (int i = 0; i < 3; ++i)
        {
            o->Light[i] = o->TurningForce[i] * 0.1f * (500 - o->LifeTime);
            if (o->Light[i] > o->TurningForce[i])
            {
                o->Light[i] = o->TurningForce[i];
            }
        }
    }
    else
    {
        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

        if (o->Light[0] < 0.001f)
            o->Live = false;
    }

    if (fTemp > 500.0f)
    {
        o->Live = false;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs17()
{
    if (o->LifeTime <= 10)
    {
        o->Live = false;
    }
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);

    vec3_t vTemp;
    VectorSubtract(o->Position, o->StartPosition, vTemp);
    float fTemp = VectorLength(vTemp);

    o->Rotation += (0.08f + rand() % 2 * 0.15f) * FPS_ANIMATION_FACTOR;

    if (o->LifeTime >= 400.f)
    {
        for (int i = 0; i < 3; ++i)
        {
            o->Light[i] = o->TurningForce[i] * 0.02f * (500 - o->LifeTime);
            if (o->Light[i] > o->TurningForce[i])
            {
                o->Light[i] = o->TurningForce[i];
            }
        }
    }
    else
    {
        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

        if (o->Light[0] < 0.015f)
            o->Live = false;
    }

    if (fTemp > 500.0f)
    {
        o->Live = false;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs16()
{
    if (o->LifeTime <= 10)
    {
        o->Live = false;
    }

    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);

    vec3_t vTemp;
    VectorSubtract(o->Position, o->StartPosition, vTemp);
    float fTemp = VectorLength(vTemp);

    o->Rotation += (0.5f + rand() % 2) * FPS_ANIMATION_FACTOR;

    if (fTemp <= 50.0f)
    {
        o->Light[0] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[1] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[2] += (0.01f) * FPS_ANIMATION_FACTOR;
        if (o->Light[0] >= 0.2f)
            Vector(0.2f, 0.2f, 0.2f, o->Light);
    }
    else
    {
        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);

        if (o->Light[0] < 0.001f)
            o->Live = false;
    }

    if (fTemp >= 100.f)
    {
        o->Live = false;
    }
}

Outcome ParticleMotion::HandleCloudWhenSubTypeIs18()
{
    if (o->Target == nullptr)
    {
        o->Live = false;
        return Outcome::Done;
    }
    Luminosity = 1.0f;
    if (o->LifeTime > 90)
    {
        o->Light[0] += (0.002f) * FPS_ANIMATION_FACTOR;
        o->Light[1] += (0.002f) * FPS_ANIMATION_FACTOR;
        o->Light[2] += (0.0017f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->LifeTime < 30)
    {
        o->Light[0] -= (0.004f) * FPS_ANIMATION_FACTOR;
        o->Light[1] -= (0.004f) * FPS_ANIMATION_FACTOR;
        o->Light[2] -= (0.0033f) * FPS_ANIMATION_FACTOR;
    }
    if (o->Scale > 0)
        o->Scale -= FPS_ANIMATION_FACTOR * 0.001f;
    if (o->TurningForce[1] > 0)
        o->TurningForce[1] -= (0.5f) * FPS_ANIMATION_FACTOR;
    o->Position[0] = o->Target->Position[0] + o->StartPosition[0] +
                     cosf((WorldTime + o->Rotation) * o->TurningForce[0]) * o->TurningForce[1];
    o->Position[1] = o->Target->Position[1] + o->StartPosition[1] +
                     sinf((WorldTime + o->Rotation) * o->TurningForce[0]) * o->TurningForce[1];
    o->Position[2] += ((rand() % 10) / 10.0f) * FPS_ANIMATION_FACTOR;

    if (o->LifeTime <= 0)
    {
        o->Target->HiddenMesh = 0;
        o->Live               = false;
    }

    return Outcome::Resume;
}

void ParticleMotion::HandleCloudWhenSubTypeIs19()
{
    Luminosity = 1.0f;
    if (o->LifeTime > 30)
    {
        o->Light[0] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[1] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[2] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
    }
    else
    {
        o->Light[0] -= (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[1] -= (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[2] -= (0.01f) * FPS_ANIMATION_FACTOR;
    }
    //o->Position[0] -= (4.0f+(rand()%100)*0.1f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (8.0f + (rand() % 200) * 0.1f) * FPS_ANIMATION_FACTOR;
    //o->Position[2] = o->StartPosition[2] + sinf((WorldTime+o->Gravity)/5000.0f)*20.0f;

    if (o->LifeTime <= 0)
    {
        if (o->Target != nullptr)
        {
            o->Target->HiddenMesh = 0;
        }
        o->Live = false;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs23()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else if (o->LifeTime > 40)
    {
        if (o->Alpha < 1.0f)
            o->Alpha += FPS_ANIMATION_FACTOR * 0.2f;
        //o->Position[2] += (0.5f) * FPS_ANIMATION_FACTOR;

        o->Scale += FPS_ANIMATION_FACTOR * 0.003f;
    }
    else
    {
        o->Velocity[0] *= powf(0.7f, FPS_ANIMATION_FACTOR);
        o->Velocity[1] *= powf(0.7f, FPS_ANIMATION_FACTOR);

        if (o->Alpha > 0.0f)
            o->Alpha -= FPS_ANIMATION_FACTOR * (rand() % 10 * 0.01f);
        else
            o->Live = false;
        o->Position[2] += (0.2f) * FPS_ANIMATION_FACTOR;

        //o->Scale += FPS_ANIMATION_FACTOR * 0.0005f;
    }
    o->Rotation += (o->TurningForce[0] * 5.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudWhenSubTypeIs10()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->TurningForce[0] = 1.5f;

    vec3_t vTemp;
    VectorSubtract(o->Position, o->StartPosition, vTemp);
    float fTemp = VectorLength(vTemp);

    if (fTemp <= 300.0f)
    {
        o->Light[0] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[1] += (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[2] += (0.01f) * FPS_ANIMATION_FACTOR;
        if (o->Light[0] >= 0.15f)
            Vector(0.15f, 0.15f, 0.15f, o->Light);
    }
    else if (fTemp > 300.0f && fTemp <= 500.0f)
    {
        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Live = false;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs22()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else if (o->LifeTime > 40)
    {
        if (o->Alpha < 1.0f)
            o->Alpha += FPS_ANIMATION_FACTOR * 0.1f;
        o->Position[2] += (0.5f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (o->Alpha > 0.0f)
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.025f;
        else
            o->Live = false;
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }

    o->Scale += FPS_ANIMATION_FACTOR * 0.001f;
}

Outcome ParticleMotion::HandleCloudOtherwiseSubTypeIs23()
{
    if (o->Target == nullptr)
    {
        o->Live = false;
        return Outcome::Done;
    }
    Luminosity = 0.6f;
    if (o->Target->Visible == true)
    {
        o->LifeTime = 50;
    }
    if (o->LifeTime <= 0)
    {
        o->Target->HiddenMesh = 0;
        o->Live               = false;
    }

    o->Position[2] = o->StartPosition[2] + sinf((WorldTime + o->Gravity) / 5000.0f) * 20.0f;

    return Outcome::Resume;
}

void ParticleMotion::HandleCloudWhenSubTypeIs11()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->TurningForce[0] = 1.5f;

    vec3_t vTemp;
    VectorSubtract(o->Position, o->StartPosition, vTemp);
    float fTemp = VectorLength(vTemp);

    o->Rotation += (0.5f + rand() % 2) * FPS_ANIMATION_FACTOR;

    if (fTemp > 500.0f)
    {
        o->Live = false;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs6()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Velocity[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[2] += (0.6f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((float)(rand() % 4 - 2)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 4 - 2)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 4 - 2) * 0.8f) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Light[0] = (float)(o->LifeTime) / 50.f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    o->Rotation += (1.f + rand() % 2) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudWhenSubTypeIs14()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Velocity[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[2] += (0.6f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((float)(rand() % 4 - 2)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 4 - 2)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 4 - 2) * 0.8f) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Light[0] = (float)(o->LifeTime) / 50.f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    o->Rotation += (1.f + rand() % 2) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudWhenLifeTimeAfter150()
{
    if (o->Alpha < 1.0f)
        o->Alpha += FPS_ANIMATION_FACTOR * 0.04;
    o->Position[2] += (1.f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudOtherwiseLifeTimeAfter150()
{
    if (o->Alpha > 0.1f)
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.025f;
    o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudWhenLifeTimeAfter50()
{
    if (o->Alpha < 1.0f)
        o->Alpha += FPS_ANIMATION_FACTOR * 0.04;
    o->Position[2] += (2.f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudOtherwiseLifeTimeAfter50()
{
    if (o->Alpha > 0.1f)
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.005f;
    o->Position[2] -= (1.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleCloudWhenSubTypeIs9()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else if (o->LifeTime > 150)
    {
        if (o->Alpha < 1.0f)
            o->Alpha += FPS_ANIMATION_FACTOR * 0.04;
        o->Position[2] += (1.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (o->Alpha > 0.1f)
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.025f;
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs20()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else if (o->LifeTime > 150)
    {
        if (o->Alpha < 1.0f)
            o->Alpha += FPS_ANIMATION_FACTOR * 0.04;
        o->Position[2] += (1.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (o->Alpha > 0.1f)
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.025f;
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs8()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else if (o->LifeTime > 150)
    {
        HandleCloudWhenLifeTimeAfter150();
    }
    else
    {
        HandleCloudOtherwiseLifeTimeAfter150();
    }
}

void ParticleMotion::HandleCloudWhenSubTypeIs21()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else if (o->LifeTime > 50)
    {
        HandleCloudWhenLifeTimeAfter50();
    }
    else
    {
        HandleCloudOtherwiseLifeTimeAfter50();
    }
}

void ParticleMotion::UpdateCloudLuminosity()
{
    switch (o->SubType)
    {
        case 1:
        case 4:
            o->Rotation = (WorldTime * 0.02f * o->TurningForce[0]) + o->StartPosition[1];
            break;

        case 2:
        case 5:
            o->Rotation = (WorldTime * (-0.02f) * o->TurningForce[0]) + o->StartPosition[1];
            break;
    }
}

Outcome ParticleMotion::OnBitmapCloud()
{
    if (o->SubType == 6)
    {
        HandleCloudWhenSubTypeIs6();
    }
    else if (o->SubType == 8)
    {
        HandleCloudWhenSubTypeIs8();
    }
    else if (o->SubType == 9)
    {
        HandleCloudWhenSubTypeIs9();
    }
    else if (o->SubType == 10)
    {
        HandleCloudWhenSubTypeIs10();
    }
    else if (o->SubType == 11)
    {
        HandleCloudWhenSubTypeIs11();
    }
    else if (o->SubType == 13)
    {
        o->Rotation += (o->Gravity * 1.5f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 14)
    {
        HandleCloudWhenSubTypeIs14();
    }
    else if (o->SubType == 15)
    {
        HandleCloudWhenSubTypeIs15();
    }
    else if (o->SubType == 16)
    {
        HandleCloudWhenSubTypeIs16();
    }
    else if (o->SubType == 17)
    {
        HandleCloudWhenSubTypeIs17();
    }
    else if (o->SubType == 18)
    {
        if (const auto result = HandleCloudWhenSubTypeIs18(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 19)
    {
        HandleCloudWhenSubTypeIs19();
    }
    else if (o->SubType == 20)
    {
        HandleCloudWhenSubTypeIs20();
    }
    else if (o->SubType == 21)
    {
        HandleCloudWhenSubTypeIs21();
    }
    else if (o->SubType == 22)
    {
        HandleCloudWhenSubTypeIs22();
    }
    else if (o->SubType == 23)
    {
        HandleCloudWhenSubTypeIs23();
    }
    else
    {
        if (const auto result = HandleCloudOtherwiseSubTypeIs23(); result != Outcome::Resume)
            return result;
    }
    UpdateCloudLuminosity();
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapAdvSmoke()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Velocity[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Light[0] = (float)(o->LifeTime) / 10.f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    if (o->SubType == 0)
    {
        o->Velocity[2] += (0.3f) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.07f;
    }
    else if (o->SubType == 2)
    {
        o->Velocity[2] += (0.3f) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.07f;
    }
    else if (o->SubType == 3)
    {
        o->Velocity[1] += (0.1f) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.2f;
    }

    else
    {
        o->Velocity[2] += (0.3f) * FPS_ANIMATION_FACTOR;
        o->Scale += FPS_ANIMATION_FACTOR * 0.09f;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapAdvSmoke1()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Velocity[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[2] += (0.6f) * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((float)(rand() % 4 - 2)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 4 - 2)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 4 - 2) * 0.8f) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    if (o->SubType == 2)
    {
        o->Light[0] = (float)(o->LifeTime) / 25.f * 2 - 1.f;
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    else
    {
        o->Light[0] = (float)(o->LifeTime) / 25.f;
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    o->Rotation += (1.f + rand() % 2) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapWaterfall1()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
    if (o->LifeTime < 5)
    {
        o->Light[0] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
    }
    else if (o->LifeTime > 20)
    {
        o->Light[0] *= powf(1.1f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.1f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.1f, FPS_ANIMATION_FACTOR);
    }
    o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 1)
    {
        if (o->Light[0] > 0.5f)
        {
            Vector(0.5f, 0.5f, 0.5f, o->Light);
        }
        o->Rotation++;
        o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
        o->Velocity[2] -= (0.4f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleWaterfall5WhenSubTypeIs7()
{
    o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
    o->Rotation += (1) * FPS_ANIMATION_FACTOR;
    o->Position[0] += (o->Velocity[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Velocity[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->Velocity[2]) * FPS_ANIMATION_FACTOR;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
}

Outcome ParticleMotion::OnBitmapWaterfall5()
{
    if (o->SubType == 0)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
        o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
        o->Position[0] += (rand() % 10 - 5.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 10 - 5.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2)
    {
        if (o->Scale < 1.0f)
            o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
        o->Position[0] += (rand() % 10 - 5.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 10 - 5.f) * FPS_ANIMATION_FACTOR;
        o->Velocity[2] -= (1.0f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 3)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
        o->Rotation += (4.f) * FPS_ANIMATION_FACTOR;
        o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 4)
    {
        o->Position[0] += ((float)(cos(o->Angle[2]) * 20.0f)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(sin(o->Angle[2]) * 20.0f)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Rotation += (1) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
        o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 7)
    {
        HandleWaterfall5WhenSubTypeIs7();
    }
    else if (o->SubType == 8)
    {
        o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
        o->Velocity[2] -= (0.6f) * FPS_ANIMATION_FACTOR;

        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        return Outcome::Done;
    }
    else if (o->SubType == 9)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
        o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;
    }

    if (o->LifeTime < 8)
    {
        o->Light[0] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
    }
    else if (o->LifeTime > 20)
    {
        o->Light[0] *= powf(1.1f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.1f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.1f, FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapWaterfall2()
{
    if (o->SubType == 5)
    {
        o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
        o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;

        o->Position[0] += (o->Velocity[0]) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->Velocity[1]) * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR + o->Velocity[2];

        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        return Outcome::Done;
    }

    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    o->Velocity[0] = (rand() % 20 - 10) * 0.1f;
    o->Velocity[1] = (rand() % 20 - 10) * 0.1f;
    o->Velocity[2] += (0.1f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime < 10)
    {
        o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    }

    if (o->SubType == 1)
    {
        o->Light[0] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    }
    if (o->SubType == 3)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.038f;
        o->Velocity[2] -= (0.02f) * FPS_ANIMATION_FACTOR;
        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    }
    if (o->SubType == 4)
    {
        o->Rotation -= (1.1f) * FPS_ANIMATION_FACTOR;
    }
    if (o->SubType == 6)
    {
        o->Gravity += ((rand() % 5 + 1.5f * (o->LifeTime / 5.0f))) * FPS_ANIMATION_FACTOR;

        o->Velocity[0] += (1) * FPS_ANIMATION_FACTOR;

        o->Velocity[0] -= (100 * (20.0f / o->LifeTime)) * FPS_ANIMATION_FACTOR;
        o->Rotation += (50.f) * FPS_ANIMATION_FACTOR;
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(o->Velocity, Matrix, TargetPosition);
        VectorAdd(o->StartPosition, TargetPosition, o->Position);
        o->Scale += (1.0 / o->LifeTime) * 2.0f * FPS_ANIMATION_FACTOR;

        o->Light[0] *= powf(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(0.77f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(0.77f, FPS_ANIMATION_FACTOR);

        VectorCopy(o->StartPosition, o->Position);
        o->StartPosition[2] = o->StartPosition[2] + rand() % 5 + 10.0f;
        o->Position[2]      = o->StartPosition[2] + o->Gravity;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs6()
{
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Gravity += (0.05f) * FPS_ANIMATION_FACTOR;

    o->Alpha -= FPS_ANIMATION_FACTOR * 0.01f;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs15()
{
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Scale -= FPS_ANIMATION_FACTOR * 0.05f;
    //o->Velocity[2] -= (0.05f) * FPS_ANIMATION_FACTOR;

    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs2()
{
    o->Position[0] += ((float)(cos(o->Angle[2]) * 20.0f)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(sin(o->Angle[2]) * 20.0f)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (1) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs10()
{
    o->Position[0] += (o->Velocity[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Velocity[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs12()
{
    o->Rotation += (((int)WorldTime % 360) * 0.01f) * FPS_ANIMATION_FACTOR;
    o->Scale *= powf(0.92f, FPS_ANIMATION_FACTOR);
    o->Light[0] *= powf(0.92f, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(0.92f, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(0.92f, FPS_ANIMATION_FACTOR);
    o->Alpha *= powf(0.8f, FPS_ANIMATION_FACTOR);

    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs13()
{
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.001f;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs3()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.005f;
    o->Velocity[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs5()
{
    o->Position[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    o->Gravity -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs8()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Velocity[2] -= (0.6f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs11()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Scale += FPS_ANIMATION_FACTOR * 0.01f;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleMotion::HandleWaterfall3WhenSubTypeIs7()
{
    o->Velocity[2] += (0.01f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(0.97f, FPS_ANIMATION_FACTOR);
    return Outcome::Done;

    return Outcome::Resume;
}

void ParticleMotion::HandleWaterfall3WhenSubTypeIs14()
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.05f;
    o->Velocity[2] -= (0.6f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleWaterfall3WhenLifeTimeBefore8()
{
    o->Light[0] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.2f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleWaterfall3WhenLifeTimeAfter20()
{
    o->Light[0] *= powf(1.1f, FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.1f, FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.1f, FPS_ANIMATION_FACTOR);
}

static void FadeFallingWater(PARTICLE* o)
{
    o->Scale += FPS_ANIMATION_FACTOR * 0.005f;
    o->Velocity[2] -= (2.5f) * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
}

Outcome ParticleMotion::DriftWaterfallSheet()
{
    if (o->SubType == 2)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs2(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 3)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs3(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 5)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs5(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 6)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs6(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 7)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs7(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 8)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs8(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 10)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs10(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 11)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs11(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 12)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs12(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 13)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs13(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 14)
    {
        HandleWaterfall3WhenSubTypeIs14();
    }
    else if (o->SubType == 15)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs15(); result != Outcome::Resume)
            return result;
    }
#ifdef ASG_ADD_MAP_KARUTAN
    else if (o->SubType == 16)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.005f;
        o->Velocity[2] -= (0.1f) * FPS_ANIMATION_FACTOR;
        if (o->LifeTime < 8)
        {
            HandleWaterfall3WhenLifeTimeBefore8();
        }
        else if (o->LifeTime > 20)
        {
            HandleWaterfall3WhenLifeTimeAfter20();
        }
        return Outcome::Done;
    }
#endif  // ASG_ADD_MAP_KARUTAN
    return Outcome::Resume;
}

Outcome ParticleMotion::OnBitmapWaterfall3()
{
    if (const auto outcome = DriftWaterfallSheet(); outcome != Outcome::Resume)
        return outcome;
    FadeFallingWater(o);
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapRaklionClouds()
{
    {
        const float FORCESCALAR        = 13.0f;
        const float SCALEFACTOR        = 0.065f;
        const float LIGHTDIVIDEDFACTOR = 1.6f;
        const float EPSILON_           = 0.01f;

        vec3_t vForceVec_, vForceVec;
        float  fForceScalar;
        fForceScalar = FORCESCALAR;

        float MatRotation[3][4];
        vForceVec_[0] = 0.0f;
        vForceVec_[1] = -1.0f;
        vForceVec_[2] = 0.0f;

        AngleMatrix(o->Angle, MatRotation);
        VectorRotate(vForceVec_, MatRotation, vForceVec);
        vForceVec[0] = vForceVec[0] * fForceScalar;
        vForceVec[1] = vForceVec[1] * fForceScalar;
        vForceVec[2] = vForceVec[2] * fForceScalar;

        // Drift, growth and brightness fade must advance on the 25fps reference
        // clock, otherwise the boss cloud balloons and evaporates ~2.4x/~5.8x too
        // fast at 60/144fps (its death is driven by the per-frame light decay).
        VectorAddScaled(o->Position, vForceVec, o->Position, FPS_ANIMATION_FACTOR);
        o->Scale                         = o->Scale + SCALEFACTOR * FPS_ANIMATION_FACTOR;
        const float fCloudLightRetention = powf(1.0f / LIGHTDIVIDEDFACTOR, FPS_ANIMATION_FACTOR);
        o->Light[0]                      = o->Light[0] * fCloudLightRetention;
        o->Light[1]                      = o->Light[1] * fCloudLightRetention;
        o->Light[2]                      = o->Light[2] * fCloudLightRetention;

        if (o->Light[0] + o->Light[1] + o->Light[2] <= EPSILON_)
        {
            o->Live = false;
        }

        if (Render::Effects::VisualChance(10))
        {
            const float BASERANGE_SHINYSTAR = 70.0f * o->Scale;
            float       fRand1, fRand2, fRand3;
            vec3_t      v3Pos_ShinyStar, v3OffsetPos_ShinyStar;

            fRand1 = (float)((rand() % 2000) - 1000) * 0.001f;
            fRand2 = (float)((rand() % 2000) - 1000) * 0.001f;
            fRand3 = (float)((rand() % 2000) - 1000) * 0.001f;

            v3OffsetPos_ShinyStar[0] = BASERANGE_SHINYSTAR * fRand1;
            v3OffsetPos_ShinyStar[1] = BASERANGE_SHINYSTAR * fRand2;
            v3OffsetPos_ShinyStar[2] = BASERANGE_SHINYSTAR * fRand3;

            VectorAdd(o->Position, v3OffsetPos_ShinyStar, v3Pos_ShinyStar);
            CreateParticle(BITMAP_SHINY + 6, v3Pos_ShinyStar, o->Angle, o->Light, 0, 0.5f);
        }
    }
    return Outcome::Done;
}
}

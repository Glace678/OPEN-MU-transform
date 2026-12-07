// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlameAndWater。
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
void ParticleMotion::HandleFireVariant14()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Rotation += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    if (o->Light[2] <= 0.05f || o->Scale <= 0.0f)
        o->Live = false;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant15()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    o->Light[0] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    if (o->Light[2] <= 0.05f || o->Scale <= 0.0f)
        o->Live = false;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant11()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    if (o->LifeTime > 12)
    {
        o->Frame = (24 - o->LifeTime) / 3;
    }
    o->Scale += FPS_ANIMATION_FACTOR * 0.04f;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant12()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Rotation += ((float)(rand() % 10 + 10.f)) * FPS_ANIMATION_FACTOR;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant13()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Rotation += ((float)(rand() % 10 + 10.f)) * FPS_ANIMATION_FACTOR;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant18()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
    VectorScale(o->Velocity, powf(0.98f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
    VectorScale(o->Light, powf(0.95f, FPS_ANIMATION_FACTOR), o->Light);
}

void ParticleMotion::HandleFireVariant6()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    o->Rotation += (5) * FPS_ANIMATION_FACTOR;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant7()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Frame   = (15 - o->LifeTime) / 6;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant8()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Rotation += (5) * FPS_ANIMATION_FACTOR;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariantFallback()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
    VectorScale(o->Velocity, powf(0.98f, FPS_ANIMATION_FACTOR), o->Velocity);
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant0()
{
    o->Gravity += 0.004f * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant10()
{
    o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Frame = (23 - o->LifeTime) / 6;
    o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireVariant16()
{
    o->Frame = (3 - o->LifeTime);
    o->Light[0] *= powf(1.0f / (1.7f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.7f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.7f), FPS_ANIMATION_FACTOR);
    o->Scale *= powf(1.1f, FPS_ANIMATION_FACTOR);
}

Outcome ParticleMotion::FireBySubtype_0()
{
    {
        HandleFireVariant0();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_17()
{
    {
        HandleFireVariant6();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_7()
{
    {
        HandleFireVariant7();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_8()
{
    {
        HandleFireVariant8();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_9()
{
    {
        if (o->Target == nullptr)
        {
            o->Live = false;
            return Outcome::Resume;
        }
        o->Gravity += (0.004f) * FPS_ANIMATION_FACTOR;
        Luminosity     = (float)(o->LifeTime) / 24.f;
        o->Position[0] = o->Target->Position[0] + o->StartPosition[0];
        o->Position[1] = o->Target->Position[1] + o->StartPosition[1];
        o->Position[2] = o->Target->Position[2] + o->StartPosition[2];
        o->Gravity += (((rand() % 60) + 60) / 100) * FPS_ANIMATION_FACTOR;
        o->Scale -= o->Gravity * FPS_ANIMATION_FACTOR / 90.f;
        o->Frame = (23 - o->LifeTime) / 6;
        o->Position[2] += o->Gravity * 10.f * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_11()
{
    {
        HandleFireVariant11();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_10()
{
    {
        HandleFireVariant10();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_12()
{
    {
        HandleFireVariant12();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_13()
{
    {
        HandleFireVariant13();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_14()
{
    {
        HandleFireVariant14();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_15()
{
    {
        HandleFireVariant15();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_16()
{
    {
        HandleFireVariant16();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_18()
{
    {
        HandleFireVariant18();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FireBySubtype_Default()
{
    {
        HandleFireVariantFallback();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleMotion::*)()> variantsFireBySubtype[] = {
    {0, &ParticleMotion::FireBySubtype_0},   {17, &ParticleMotion::FireBySubtype_17},
    {5, &ParticleMotion::FireBySubtype_17},  {6, &ParticleMotion::FireBySubtype_17},
    {7, &ParticleMotion::FireBySubtype_7},   {8, &ParticleMotion::FireBySubtype_8},
    {9, &ParticleMotion::FireBySubtype_9},   {11, &ParticleMotion::FireBySubtype_11},
    {10, &ParticleMotion::FireBySubtype_10}, {12, &ParticleMotion::FireBySubtype_12},
    {13, &ParticleMotion::FireBySubtype_13}, {14, &ParticleMotion::FireBySubtype_14},
    {15, &ParticleMotion::FireBySubtype_15}, {16, &ParticleMotion::FireBySubtype_16},
    {18, &ParticleMotion::FireBySubtype_18},
};
}
Outcome ParticleMotion::OnBitmapFire()
{
    {
        static constexpr auto index   = SortVariants(variantsFireBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : FireBySubtype_Default();
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleFire1WhenSubTypeIs4()
{

    float count    = (o->Velocity[0] + o->LifeTime) * 0.1f;
    o->Position[0] = o->StartPosition[0] + sinf(count) * 120.f;
    o->Position[1] = o->StartPosition[1] - cosf(count) * 120.f;
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= 0.002f * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::OnBitmapFire1()
{
    if (o->SubType == 1)
    {
        //					o->Gravity += 0.02f;
        //					o->Scale += o->Gravity;
        VectorScale(o->Velocity, powf(1.05f, FPS_ANIMATION_FACTOR), o->Velocity);
        o->Position[2] += o->Gravity * 20.f * FPS_ANIMATION_FACTOR;
        Luminosity = (float)(o->LifeTime) * 0.2f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    }
    else if (o->SubType == 2)
    {
        //					o->Gravity += 0.02f;
        //					o->Scale += o->Gravity;

        //					o->Position[2] += (o->Gravity*20.f) * FPS_ANIMATION_FACTOR;
        Luminosity = (float)(o->LifeTime) * 0.2f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    }
    else if (o->SubType == 3)
    {
        o->Gravity += (0.02f) * FPS_ANIMATION_FACTOR;
        o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
        VectorScale(o->Velocity, powf(1.05f, FPS_ANIMATION_FACTOR), o->Velocity);
        o->Position[2] += o->Gravity * 20.f * FPS_ANIMATION_FACTOR;
        Luminosity = (float)(o->LifeTime) * 0.2f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    }
    else if (o->SubType == 4)
    {
        HandleFire1WhenSubTypeIs4();
    }
    else if (o->SubType == 5)
    {

        o->Position[0] += ((float)(cos(o->Angle[2]) * 20.0f)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(sin(o->Angle[2]) * 20.0f)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Rotation += (1) * FPS_ANIMATION_FACTOR;
        //o->Scale += FPS_ANIMATION_FACTOR * 0.003f;
    }
    else if (o->SubType == 6)
    {
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Rotation += (4) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 7)
    {
        VectorScale(o->Velocity, powf(1.05f, FPS_ANIMATION_FACTOR), o->Velocity);
        Luminosity = (float)(o->LifeTime) * 0.2f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    }
    else if (o->SubType == 8 || o->SubType == 9)
    {
        o->Scale += FPS_ANIMATION_FACTOR * 0.13f;
        o->Rotation += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Light[0] *= powf(1.0f / (1.13f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.13f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.13f), FPS_ANIMATION_FACTOR);
    }
    else if (o->SubType == 0)
    {
        o->Gravity += (0.02f) * FPS_ANIMATION_FACTOR;
        o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
        VectorScale(o->Velocity, powf(1.05f, FPS_ANIMATION_FACTOR), o->Velocity);
        o->Position[2] += o->Gravity * 20.f * FPS_ANIMATION_FACTOR;
        Luminosity = (float)(o->LifeTime) * 0.2f;
        Vector(Luminosity, Luminosity, Luminosity, o->Light);
    }
    return Outcome::Done;
}

void ParticleMotion::HandleFlameVariant8()
{
    if (o->StartPosition[0] < o->Position[0])
        o->Rotation += (2.0f) * FPS_ANIMATION_FACTOR;
    else
        o->Rotation -= (2.0f) * FPS_ANIMATION_FACTOR;

    o->Position[2] += (o->Gravity / 2.f) * FPS_ANIMATION_FACTOR;
    o->Scale -= o->Gravity * FPS_ANIMATION_FACTOR / 95.f;
    if (o->Scale <= 0.0f)
        o->Live = false;

    o->Light[0] *= powf(1.0f / (1.007f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.007f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.007f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleFlameVariant7()
{
    if (o->StartPosition[0] < o->Position[0])
        o->Rotation += (2.0f) * FPS_ANIMATION_FACTOR;
    else
        o->Rotation -= (2.0f) * FPS_ANIMATION_FACTOR;

    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Scale -= o->Gravity * FPS_ANIMATION_FACTOR / 95.f;
    if (o->Scale <= 0.0f)
        o->Live = false;

    o->Light[0] *= powf(1.0f / (1.007f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.007f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.007f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleFlameVariant9()
{
    if (o->StartPosition[0] < o->Position[0])
        o->Rotation += (0.5f) * FPS_ANIMATION_FACTOR;
    else
        o->Rotation -= (0.5f) * FPS_ANIMATION_FACTOR;

    o->Position[2] += o->Gravity * 1.2f * FPS_ANIMATION_FACTOR;
    o->Scale -= o->Gravity * FPS_ANIMATION_FACTOR / 98.f;
    if (o->Scale <= 0.0f)
        o->Live = false;

    o->Light[0] *= powf(1.0f / (1.008f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.008f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.008f), FPS_ANIMATION_FACTOR);
}

void ParticleMotion::HandleFlameWhenLifeTimeBefore10()
{
    //                        o->Light[0] *= powf(1.0f / ((15-o->LifeTime)), FPS_ANIMATION_FACTOR);
    //                        o->Light[1] *= powf(1.0f / ((15-o->LifeTime)), FPS_ANIMATION_FACTOR);
    //                        o->Light[2] *= powf(1.0f / ((15-o->LifeTime)), FPS_ANIMATION_FACTOR);
}

Outcome ParticleMotion::HandleFlameWhenLifeTimeAtMost0()
{
    o->Live = false;
    return Outcome::Done;

    return Outcome::Resume;
}

void ParticleMotion::HandleFlameWhenIntLifeTimeIs10()
{
    o->Velocity[1] += (32 * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Scale -= 0.15f * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::FlameBySubtype_1()
{
    if ((int)o->LifeTime == 10)
    {
        HandleFlameWhenIntLifeTimeIs10();
    }
    o->Rotation = (float)(rand() % 360);
    o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[1] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_5()
{
    if ((int)o->LifeTime == 10)
    {
        o->Velocity[1] += (32 * 0.2f) * FPS_ANIMATION_FACTOR;
        o->Scale *= powf(0.8f, FPS_ANIMATION_FACTOR);
    }
    o->Rotation = (float)(rand() % 360);
    o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[1] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_2()
{
    if (o->LifeTime < 10)
    {
        HandleFlameWhenLifeTimeBefore10();
    }
    o->Rotation = (float)(rand() % 360);
    o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[1] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_3()
{
    o->Rotation = (float)(rand() % 360);
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_4()
{
    if (o->Target == nullptr)
    {
        o->Live = false;
        return Outcome::Resume;
    }
    o->Position[0] += (o->Target->Position[0] - o->StartPosition[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->Target->Position[1] - o->StartPosition[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += o->Target->Position[2] - o->StartPosition[2] + o->Gravity * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Target->Position, o->StartPosition);
    o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)(rand() % 360);
    o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[1] -= (0.05f) * FPS_ANIMATION_FACTOR;
    o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_8()
{
    {
        HandleFlameVariant8();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_7()
{
    {
        HandleFlameVariant7();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_9()
{
    {
        HandleFlameVariant9();
    }
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_10()
{
    VectorAddScaled(o->Position, o->Velocity, o->Position, FPS_ANIMATION_FACTOR);
    o->Velocity[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Light[0] = (float)(o->LifeTime) / 10.f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    o->Velocity[2] += (0.3f) * FPS_ANIMATION_FACTOR;
    o->Scale += FPS_ANIMATION_FACTOR * 0.07f;
    return Outcome::Resume;
}
Outcome ParticleMotion::FlameBySubtype_11()
{
    o->Light[0] *= powf(1.0f / (1.008f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= powf(1.0f / (1.008f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= powf(1.0f / (1.008f), FPS_ANIMATION_FACTOR);
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleMotion::*)()> variantsFlameBySubtype[] = {
    {1, &ParticleMotion::FlameBySubtype_1},   {5, &ParticleMotion::FlameBySubtype_5},
    {2, &ParticleMotion::FlameBySubtype_2},   {3, &ParticleMotion::FlameBySubtype_3},
    {4, &ParticleMotion::FlameBySubtype_4},   {8, &ParticleMotion::FlameBySubtype_8},
    {7, &ParticleMotion::FlameBySubtype_7},   {9, &ParticleMotion::FlameBySubtype_9},
    {10, &ParticleMotion::FlameBySubtype_10}, {11, &ParticleMotion::FlameBySubtype_11},
};
}
Outcome ParticleMotion::OnBitmapFlame()
{
    if (o->LifeTime <= 0)
    {
        if (const auto result = HandleFlameWhenLifeTimeAtMost0(); result != Outcome::Resume)
            return result;
    }

    {
        static constexpr auto index   = SortVariants(variantsFlameBySubtype);
        const auto            handler = PickVariant(index, o->SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapFireRed()
{
    if (o->LifeTime <= 0)
        o->Live = false;
    return Outcome::Done;
}

void ParticleMotion::HandleFireHik1WhenSubTypeIs4()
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
    VectorCopy(o->Target->Position, o->StartPosition);
    VectorAdd(o->Position, o->Target->Position, o->Position);

    o->Rotation += (5.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireHik1WhenSubTypeIs0OrSubTypeIs6()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 5) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 6)
    {
        o->Rotation = 0.0f;
        o->Position[2] += o->Gravity * 1.2f * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleFireHik1WhenSubTypeIs2()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 7) * 0.01f;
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

void ParticleMotion::HandleFireHik1WhenSubTypeIs1()
{
    if (o->LifeTime < 20)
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 2 + 4) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireHik1WhenSubTypeIs10()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 5) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireHik1WhenSubTypeIs3()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 2) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::OnBitmapFireHik1()
{
    if (o->SubType == 0 || o->SubType == 6)
    {
        HandleFireHik1WhenSubTypeIs0OrSubTypeIs6();
    }
    else if (o->SubType == 1)
    {
        HandleFireHik1WhenSubTypeIs1();
    }
    else if (o->SubType == 2)
    {
        HandleFireHik1WhenSubTypeIs2();
    }
    else if (o->SubType == 10)
    {
        HandleFireHik1WhenSubTypeIs10();
    }
    else if (o->SubType == 3)
    {
        HandleFireHik1WhenSubTypeIs3();
    }
    else if (o->SubType == 4)
    {
        HandleFireHik1WhenSubTypeIs4();
    }
    else if (o->SubType == 5)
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
        Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity,
               o->Light);
        if (o->Scale > 0)
        {
            o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 5) * 0.01f;
        }
        else
        {
            o->Live = false;
        }
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

void ParticleMotion::HandleFireHik3WhenSubTypeIs5()
{
    if (o->LifeTime < 4)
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
    VectorCopy(o->Target->Position, o->StartPosition);
    VectorAdd(o->Position, o->Target->Position, o->Position);

    o->Rotation += (5.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireHik3WhenSubTypeIs0OrSubTypeIs6()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 7) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 6)
    {
        o->Rotation = 0.0f;
        o->Position[2] += o->Gravity * 1.2f * FPS_ANIMATION_FACTOR;
    }
}

void ParticleMotion::HandleFireHik3WhenSubTypeIs2()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 7) * 0.01f;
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

void ParticleMotion::HandleFireHik3WhenSubTypeIs1()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 2 + 6) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleMotion::HandleFireHik3WhenSubTypeIs3()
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
        o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 3 + 7) * 0.01f;
    }
    else
    {
        o->Live = false;
    }
    o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
    o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
}

Outcome ParticleMotion::OnBitmapFireHik3()
{
    if (o->SubType == 0 || o->SubType == 6)
    {
        HandleFireHik3WhenSubTypeIs0OrSubTypeIs6();
    }
    else if (o->SubType == 1)
    {
        HandleFireHik3WhenSubTypeIs1();
    }
    else if (o->SubType == 2)
    {
        HandleFireHik3WhenSubTypeIs2();
    }
    else if (o->SubType == 3)
    {
        HandleFireHik3WhenSubTypeIs3();
    }
    else if (o->SubType == 4)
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
        Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity, o->TurningForce[2] * Luminosity,
               o->Light);
        if (o->Scale > 0)
        {
            o->Scale -= FPS_ANIMATION_FACTOR * (rand() % 4 + 5) * 0.01f;
        }
        else
        {
            o->Live = false;
        }
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;  //*((float)o->LifeTime/39.0f)));
        o->Rotation += (3.0f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        HandleFireHik3WhenSubTypeIs5();
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapTorchFire()
{
    if (o->LifeTime <= 0)
    {
        o->Live = false;
    }
    else
    {
        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;

        if (o->Position[2] >= 500.f)
        {
            o->Live = false;
        }
        if (o->LifeTime >= 20.f)
        {
            o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;
            if (o->Scale <= 0.02f)
            {
                o->Live = false;
            }
        }
    }
    return Outcome::Done;
}

void ParticleMotion::HandleTrueFireWhenSubTypeAtLeast3AndSubTypeBefore5AndTargetNotNULL()
{
    std::wstring name;
    switch (o->SubType)
    {
        case 3:
            name = L"Monster82_LHand";
            break;
        case 4:
            name = L"Monster82_RHand";
            break;
    }
    if (BoneManager::GetBonePosition(o->Target, name, TargetPosition))
    {
        vec3_t Direction;
        VectorSubtract(o->Position, TargetPosition, Direction);

        float length = VectorLength(Direction);
        o->Scale -= FPS_ANIMATION_FACTOR * (length * 0.003f);
        o->Light[0] -= ((length * 0.08f)) * FPS_ANIMATION_FACTOR;
        o->Light[1] -= ((length * 0.08f)) * FPS_ANIMATION_FACTOR;
        o->Light[2] -= ((length * 0.08f)) * FPS_ANIMATION_FACTOR;
    }
}

Outcome ParticleMotion::OnBitmapTrueFire()
{
    if ((o->SubType == 1 || o->SubType == 2) && o->Target != NULL)
    {
        if (o->Target->CurrentAction == 1)
            o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
    }

    if (o->SubType >= 3 && o->SubType < 5 && o->Target != NULL)
    {
        HandleTrueFireWhenSubTypeAtLeast3AndSubTypeBefore5AndTargetNotNULL();
    }

    if (o->SubType == 8)
    {
        vec3_t vPos, vRelativePos;
        if (o->Target != nullptr && o->Target->Type >= 0 && o->Target->Type < MAX_MODELS &&
            o->Target->BoneTransform != nullptr)
        {
            BMD* pModel = &Models[o->Target->Type];
            if (pModel->NumBones > 20)
            {
                VectorCopy(o->Target->Position, pModel->BodyOrigin);
                Vector(6.f, 6.f, 0.f, vRelativePos);
                pModel->TransformPosition(o->Target->BoneTransform[20], vRelativePos, vPos, true);
                o->Position[0] = vPos[0];
                o->Position[1] = vPos[1];
            }
        }
    }

    if (o->SubType == 7)
    {
        o->Scale -= FPS_ANIMATION_FACTOR * 0.1f;
        o->Position[2] += (2.0f) * FPS_ANIMATION_FACTOR;
    }
    else
        o->Scale -= FPS_ANIMATION_FACTOR * 0.02f;

    if (o->Scale < 0)
        o->Scale = 0.f;

    o->Velocity[0] *= powf(0.95f, FPS_ANIMATION_FACTOR);
    o->Velocity[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);

    if (o->Type == 6)
        o->Position[2] += (2.0f) * FPS_ANIMATION_FACTOR;
    else
        o->Position[2] += (1.f) * FPS_ANIMATION_FACTOR;

    o->Light[0] = (float)(o->LifeTime) / 25.f;
    o->Light[1] = o->Light[0];
    o->Light[2] = o->Light[0];
    return Outcome::Done;
}
}

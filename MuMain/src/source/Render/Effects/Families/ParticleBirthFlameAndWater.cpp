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
#include "ParticleBirth.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
void ParticleBirth::HandleFireVariant5()
{
    if (o->SubType == 17)
        o->LifeTime = 10;
    else
        o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
    o->Scale    = Scale * (float)(rand() % 64 + 128) * 0.01f;
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant9()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
    int range           = rand() % 60 - 30;
    o->StartPosition[0] = (float)range;
    o->StartPosition[1] = (float)range;
    o->StartPosition[2] = 190.f - abs(range) * 1.5f;
    o->Rotation         = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant14()
{
    o->LifeTime = 24;
    o->Scale    = 1.5f;
    o->TexType  = BITMAP_CLUD64;
    Vector(0.f, 0.0f, 0.f, o->Velocity);

    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant7()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
    Vector(0.f, -(float)(rand() % 32 - 16) * 0.1f, 0.f, o->Velocity);
    o->Scale    = (float)(rand() % 64 + 128) * 0.008f + Scale;
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant15()
{
    o->LifeTime = 10;
    o->Scale    = (float)(rand() % 64 + 128) * 0.01f;
    o->TexType  = BITMAP_CLUD64;
    Vector(0.f, 0.0f, 0.f, o->Velocity);
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant18()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 32 - 16) * 0.1f, 0.f, o->Velocity);
    o->Rotation = (float)(rand() % 360);
    o->TexType  = BITMAP_GROUND_SMOKE;
    Vector(1.0f, 1.0f, 1.0f, o->Light);
}

void ParticleBirth::HandleFireVariant0()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
    o->Scale    = (float)(rand() % 64 + 128) * 0.01f;
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant1()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
    o->Scale    = (float)(rand() % 4 + 10) * 0.01f;
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant11()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 32 - 16) * 0.1f, 0.f, o->Velocity);
    o->Scale    = (float)(rand() % 64 + 128) * 0.008f + Scale;
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleFireVariant12()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
    o->Rotation = (float)(rand() % 360);
    o->Scale    = Scale * (float)(rand() % 16 + 150) * 0.012f;
}

Outcome ParticleBirth::FireBySubtype_0()
{
    {
        HandleFireVariant0();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_1()
{
    {
        HandleFireVariant1();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_17()
{
    {
        HandleFireVariant5();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_7()
{
    {
        HandleFireVariant7();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_9()
{
    {
        HandleFireVariant9();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_10()
{
    {
        o->LifeTime = 24;
        Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
        o->Rotation = (float)(rand() % 360);
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_11()
{
    {
        HandleFireVariant11();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_12()
{
    {
        HandleFireVariant12();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_13()
{
    {
        o->LifeTime = 20;
        Vector(0.f, 0.f, (float)(rand() % 128 + 128) * 0.15f, o->Velocity);
        o->Rotation = (float)(rand() % 360);
        o->Scale    = (float)(rand() % 16 + 150) * 0.012f;
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_14()
{
    {
        HandleFireVariant14();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_15()
{
    {
        HandleFireVariant15();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_16()
{
    {
        o->LifeTime = 4;
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_18()
{
    {
        HandleFireVariant18();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::FireBySubtype_Default()
{
    {
        o->LifeTime = 24;
        Vector(0.f, -(float)(rand() % 32 - 16) * 0.1f, 0.f, o->Velocity);
        o->Rotation = (float)(rand() % 360);
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleBirth::*)()> variantsFireBySubtype[] = {
    {0, &ParticleBirth::FireBySubtype_0},   {1, &ParticleBirth::FireBySubtype_1},
    {17, &ParticleBirth::FireBySubtype_17}, {5, &ParticleBirth::FireBySubtype_17},
    {7, &ParticleBirth::FireBySubtype_7},   {9, &ParticleBirth::FireBySubtype_9},
    {10, &ParticleBirth::FireBySubtype_10}, {11, &ParticleBirth::FireBySubtype_11},
    {12, &ParticleBirth::FireBySubtype_12}, {13, &ParticleBirth::FireBySubtype_13},
    {14, &ParticleBirth::FireBySubtype_14}, {15, &ParticleBirth::FireBySubtype_15},
    {16, &ParticleBirth::FireBySubtype_16}, {18, &ParticleBirth::FireBySubtype_18},
};
}
Outcome ParticleBirth::OnBitmapFire()
{
    {
        {
            static constexpr auto index   = SortVariants(variantsFireBySubtype);
            const auto            handler = PickVariant(index, o->SubType);
            const auto            action  = handler ? (this->*handler)() : FireBySubtype_Default();
            if (action != Outcome::Resume)
                return action;
        }
    }
    return Outcome::Done;
}

void ParticleBirth::HandleFire1WhenSubTypeIs4()
{
    o->LifeTime    = 100;
    o->Gravity     = ((rand() % 100) / 100.f) * 4.f + 1.f;
    o->Velocity[0] = (float)(rand() % 300 - 150);
    o->Scale       = Scale + (float)(rand() % 6) * 0.15f;
    o->Rotation    = (float)(rand() % 360);

    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->StartPosition);
}

Outcome ParticleBirth::OnBitmapFire1()
{
    if (o->SubType == 1)
    {
        o->LifeTime = 3;
        Vector(0.f, -(float)(rand() % 8 + 32) * 0.3f, 0.f, o->Velocity);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 5;
        Vector(0.f, -(float)(rand() % 8 + 32) * 0.1f, 0.f, o->Velocity);
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 7;
        Vector(0.f, -(float)(rand() % 8 + 32) * 0.1f, 0.f, o->Velocity);
    }
    else if (o->SubType == 4)
    {
        HandleFire1WhenSubTypeIs4();
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 6;
        o->Gravity  = ((rand() % 100) / 100.f) * 4.f + o->Angle[0] * 1.2f;  //45.f;
        o->Scale    = Scale + (float)(rand() % 6) * 0.20f;
        o->Rotation = (float)(rand() % 360);

        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = 6;
        o->Gravity  = ((rand() % 100) / 100.f) * 4.f + 5.f;
        o->Scale    = Scale + (float)(rand() % 6) * 0.10f;
        o->Rotation = (float)(rand() % 360);

        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = 10;
    }
    else if (o->SubType == 8)
    {
        o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
        o->LifeTime = 32;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 5 + 5) / 5.0f;
    }
    else if (o->SubType == 9)
    {
        o->TexType  = BITMAP_LIGHT + 2;
        o->LifeTime = 32;

        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 5 + 5) / 10.0f;
    }
    else if (o->SubType == 0)
    {
        o->LifeTime = 12;
        Vector(0.f, -(float)(rand() % 8 + 32) * 0.3f, 0.f, o->Velocity);
        o->Scale = 0.8f;
    }
    o->Rotation = (float)(rand() % 360);
    return Outcome::Done;
}

void ParticleBirth::HandleFlameVariant2()
{
    float Luminosity;

    o->LifeTime = 10;
    o->Scale += (float)(rand() % 32 + 32) * 0.01f * FPS_ANIMATION_FACTOR;

    float inter = Light[0] * (rand() % 80) / 100.0f;
    Vector(0.f, inter, 0.f, o->Velocity);
    MovePosition(o->Position, o->Angle, o->Velocity);

    inter = (Light[0] - inter) / 15.0f;
    Vector(0.f, inter, 0.f, o->Velocity);

    //  색.
    Luminosity = (float)sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    Vector(Luminosity, Luminosity * 0.5f, Luminosity * 0.5f, o->Light);
}

void ParticleBirth::HandleFlameVariant9()
{
    o->LifeTime = 40;
    o->Scale += -(float)(rand() % 20) / 100.0f * FPS_ANIMATION_FACTOR;
    o->Rotation         = (float)(rand() % 360) - 180.0f;
    o->StartPosition[0] = o->Position[0];
    o->Position[0] += (((float)(rand() % 2) / 2.0f - 0.0f) * o->Scale) * FPS_ANIMATION_FACTOR;
    o->Gravity  = ((float)(rand() % 100) / 100.0f + 1.8f) * o->Scale + 2.0f;
    float fTemp = 0.0f;
    if (rand() % 10 >= 3)
    {
        fTemp = ((float)(rand() % 20) / 10.0f - 1.0f) * o->Scale;
    }
    Vector(0.0f, fTemp * 2.0f, 0.0f, o->Velocity);
    o->Position[1] += (o->Position[0] - o->StartPosition[0]) * FPS_ANIMATION_FACTOR;
}

void ParticleBirth::HandleFlameVariant7()
{
    o->LifeTime         = 33;
    o->Scale            = -(float)(rand() % 20) / 100.0f + o->Scale;
    o->Rotation         = (float)(rand() % 360) - 180.0f;
    o->StartPosition[0] = o->Position[0];
    o->Position[0] += (((float)(rand() % 2) / 2.0f - 0.0f) * o->Scale) * FPS_ANIMATION_FACTOR;
    o->Gravity  = ((float)(rand() % 100) / 100.0f + 1.8f) * o->Scale;
    float fTemp = 0.0f;
    if (rand() % 10 >= 3)
        fTemp = ((float)(rand() % 20) / 10.0f - 1.0f) * o->Scale;
    Vector(0.0f, fTemp, 0.0f, o->Velocity);
    o->Position[1] += (o->Position[0] - o->StartPosition[0]) * FPS_ANIMATION_FACTOR;
}

void ParticleBirth::HandleFlameVariant4()
{
    float Luminosity;

    o->LifeTime = 5;
    o->Scale += (float)(rand() % 32 + 32) * 0.01f * FPS_ANIMATION_FACTOR;
    o->Gravity = 10.f;
    VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);

    Luminosity = (float)sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    Vector(Luminosity, Luminosity * 0.5f, Luminosity * 0.5f, o->Light);
}

void ParticleBirth::HandleFlameVariant3()
{
    float Luminosity;

    o->LifeTime = 10;
    o->Scale += (float)(rand() % 32 + 32) * 0.01f * FPS_ANIMATION_FACTOR;
    Vector(0.f, 0.f, 0.f, o->Velocity);

    Luminosity = (float)sinf(WorldTime * 0.002f) * 0.3f + 0.7f;
    Vector(Luminosity, Luminosity * 0.5f, Luminosity * 0.5f, o->Light);
}

Outcome ParticleBirth::OnBitmapFlame()
{
    switch (o->SubType)
    {
        case 0:
            o->LifeTime = 20;
            Vector(0.f, 0.f, (float)(rand() % 128 + 128) * 0.15f, o->Velocity);
            o->Scale = Scale * (float)(rand() % 64 + 64) * 0.01f;
            break;
        case 6:
            o->LifeTime = 10;
            Vector(0.f, 0.f, (float)(rand() % 128 + 256) * 0.12f, o->Velocity);
            o->Scale = Scale * (float)(rand() % 64 + 64) * 0.01f;
            break;
        case 8:
        case 7: {
            HandleFlameVariant7();
        }
        break;
        case 1:
            o->LifeTime = 15;
            o->Scale += (float)(rand() % 32 + 32) * 0.01f * FPS_ANIMATION_FACTOR;
            Vector(0.f, (float)(rand() % 4 + 4) * 0.15f, 0.f, o->Velocity);
            break;
        case 5:
            o->LifeTime = 4;
            Vector(0.f, (float)(rand() % 4 + 4) * 0.15f, 0.f, o->Velocity);
            break;
        case 2: {
            HandleFlameVariant2();
        }
        break;

        case 3: {
            HandleFlameVariant3();
        }
        break;
        case 4: {
            HandleFlameVariant4();
        }
        break;
        case 9: {
            HandleFlameVariant9();
        }
        break;
        case 10:
            o->LifeTime    = 20 + rand() % 5;
            o->Rotation    = 0.f;
            o->Scale       = Scale * 0.5f + (float)(rand() % 10) * 0.02f;
            o->Velocity[0] = (float)(rand() % 10 + 5) * 0.4f;
            o->Velocity[1] = (float)(rand() % 10 - 5) * 0.4f;
            o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
            break;
        case 11:
            o->LifeTime = 20;
            o->Rotation = (float)(rand() % 360);
            o->TexType  = BITMAP_FIRE_HIK2_MONO;
            Vector(0.f, 0.f, (float)(rand() % 128 + 128) * 0.15f, o->Velocity);
            o->Scale = Scale * (float)(rand() % 64 + 64) * 0.01f;
            break;
        case 12:
            o->LifeTime = 10;
            Vector(0.f, 0.f, (float)(rand() % 128 + 128) * 0.15f, o->Velocity);
            o->Scale = Scale * (float)(rand() % 64 + 64) * 0.01f;
            break;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFireRed()
{
    o->LifeTime = 20;
    Vector(0.f, 0.f, (float)(rand() % 100 + 100) * 0.15f, o->Velocity);
    o->Scale = Scale * (float)(rand() % 64 + 64) * 0.01f;
    return Outcome::Done;
}

void ParticleBirth::HandleSmokeVariant68()
{
    o->LifeTime = 45;
    o->Scale *= (float)(rand() % 64 + 64) * 0.005f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 10 + 18) * 0.1f;
    o->Alpha    = 1.0f;

    vec3_t v3BasisDir, v3Dir;
    float  matAngle[3][4];
    memset(matAngle, 0, sizeof(float) * 3 * 4);
    Vector(0.0f, 0.0f, 1.0f, v3BasisDir);
    AngleMatrix(o->Angle, matAngle);
    VectorRotate(v3BasisDir, matAngle, v3Dir);

    o->Velocity[0] = v3Dir[0] * 0.6f;
    o->Velocity[1] = v3Dir[1] * 0.6f;
    o->Velocity[2] = v3Dir[2] * 0.6f;
}

void ParticleBirth::HandleSmokeVariant64()
{
    o->LifeTime = 30;
    o->Scale *= 0.3f;

    o->Velocity[0] = 0.0f;
    o->Velocity[1] = 10.0f;
    o->Velocity[2] = 0.0f;

    const float ANG_REVISION = 20.0f;
    float       fAng;
    fAng = (float)((rand() % (int)ANG_REVISION) + 10);

    o->Angle[0] = o->Angle[0] + fAng;
}

void ParticleBirth::HandleSmokeVariant52()
{
    o->LifeTime = 40;
    o->Scale    = Scale + (float)(rand() % 10 + 10) * 0.05f;
    o->Rotation = (float)(rand() % 360);

    vec3_t vAngle, vPos, vPos2;
    Vector(0.f, 10.f, 0.f, vPos);
    float fAngle = o->Angle[2] + (float)(rand() % 100 - 50) + 150;
    Vector(0.f, 0.f, fAngle, vAngle);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(vPos, Matrix, vPos2);
    VectorCopy(vPos2, o->Velocity);
}

void ParticleBirth::HandleSmokeVariant41()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 32 + 80) * 0.01f;
    o->Position[0] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 64 + 32)) * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
    o->Gravity = (float)(rand() % 100 - 50) * 0.1f;
}

void ParticleBirth::HandleSmokeVariant62()
{
    o->LifeTime = 50;

    o->Scale = o->Scale;
    o->Position[0] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8), 0.f, o->Velocity);
}

void ParticleBirth::HandleSmokeVariant40()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 32 + 80) * 0.01f;
    o->Position[0] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 64 + 32)) * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
}

void ParticleBirth::HandleSmokeVariant44()
{
    o->LifeTime = 60;
    o->Scale += (float)(rand() % 10) / 2.0f * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((float)(rand() % 500) - 250.0f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 700) - 350.0f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 100) + 150.0f) * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 50) - 25.0f;
    Vector(0.1f, 0.2f, 0.3f, o->Light);
}

void ParticleBirth::HandleSmokeVariant49()
{
    o->TexType  = BITMAP_CLOUD;
    o->LifeTime = rand() % 50 + 100;
    o->Rotation = (float)(rand() % 360);
    o->Scale    = Scale * 0.4f;
    if (Render::Effects::VisualChance(2))
        o->Angle[0] = 1.0f;
    else
        o->Angle[0] = -1.0f;
}

void ParticleBirth::HandleSmokeVariant66()
{

    o->LifeTime = (int)(o->Scale * 30.0f);
    o->Scale += (float)(rand() % 50) * 0.01f * FPS_ANIMATION_FACTOR;
    o->Rotation        = (float)(rand() % 360);
    o->Gravity         = (float)(rand() % 30 + 50) * 0.01f;
    int iAngle         = rand() % 360;
    o->TurningForce[0] = sinf(iAngle / Q_PI * 180);
    o->TurningForce[1] = cosf(iAngle / Q_PI * 180);
}

void ParticleBirth::HandleSmokeVariant45()
{
    o->TexType  = BITMAP_LIGHT + 2;
    o->LifeTime = 15;
    o->Scale += (float)(rand() % 10) / 20.0f * FPS_ANIMATION_FACTOR;
    o->Position[0] += ((float)(rand() % 40) - 20.0f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 40) - 20.0f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 40) - 20.0f) * FPS_ANIMATION_FACTOR;
}

void ParticleBirth::HandleSmokeVariant33()
{
    o->LifeTime = rand() % 150;
    o->Scale    = Scale + 0.1f;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8), 0.f, o->Velocity);
}

void ParticleBirth::HandleSmokeVariant32()
{
    o->LifeTime = 10;
    o->Scale    = (float)(rand() % 32 + 80) * 0.01f;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
}

void ParticleBirth::HandleSmokeVariant43()
{
    o->TexType  = BITMAP_CLUD64;
    o->LifeTime = 40;
    o->Rotation = (float)(rand() % 360);
    o->Angle[0] = 90.0f;
    Vector(rand() % 20 / 10.0f - 1.0f, 2.0f, 15.0f, o->Velocity);
}

void ParticleBirth::HandleSmokeVariant46()
{

    o->LifeTime = 60 + (int)(o->Scale * 10.0f);
    o->Scale += (float)(rand() % 50) * 0.01f * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 30 + 50) * 0.05f;
}

void ParticleBirth::HandleSmokeVariant54()
{

    o->LifeTime = (int)(o->Scale * 8.0f);
    o->Scale += (float)(rand() % 50) * 0.01f * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 30 + 50) * 0.05f;
}

void ParticleBirth::HandleSmokeVariant60()
{
    Vector(0.4f, 0.4f, 0.4f, o->Light);
    o->LifeTime = 60;
    o->Scale *= (float)(rand() % 64 + 64) * 0.005f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
}

void ParticleBirth::HandleSmokeVariant63()
{
    o->TexType  = BITMAP_CLUD64;
    o->LifeTime = 10;
    o->Rotation = (float)(rand() % 360);
    o->Angle[0] = 90.0f;
    Vector(0.0f, 30.0f, 15.0f, o->Velocity);
}

void ParticleBirth::HandleSmokeWhenSubTypeIs37()
{
    VectorCopy(o->Light, o->TurningForce);
    o->Position[2] -= (15.0f * o->TurningForce[2]) * FPS_ANIMATION_FACTOR;
    o->Position[1] -= (15.0f * o->TurningForce[1]) * FPS_ANIMATION_FACTOR;
    Vector(1.0f, 1.0f, 1.0f, o->Light);
}

void ParticleBirth::HandleSmokeVariant47()
{
    o->TexType  = BITMAP_MAGIC + 1;
    o->LifeTime = 5;
    o->Scale += (float)(rand() % 50) * 0.01f * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)(rand() % 360);
}

void ParticleBirth::HandleSmokeVariant55()
{
    o->LifeTime = 30;
    o->Scale    = Scale + (float)(rand() % 32 + 48) * 0.01f * Scale;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
}

void ParticleBirth::HandleSmokeVariant65()
{
    o->LifeTime = 45;
    o->Scale *= (float)(rand() % 64 + 64) * 0.005f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 10 + 18) * 0.1f;
}

void ParticleBirth::HandleSmokeVariant67()
{
    o->LifeTime = 45;
    o->Alpha    = 1.0f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
}

Outcome ParticleBirth::SmokeBySubtype_0()
{
    //

    o->LifeTime = 16;
    if (o->Type == MODEL_SLAUGHTERER)
        o->Scale = (float)(rand() % 3 + 28) * 0.01f;
    else
        o->Scale = (float)(rand() % 32 + 48) * 0.01f;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_42()
{
    o->LifeTime = 16;
    o->Scale    = (float)(rand() % 32 + 48) * 0.006f;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_17()
{
    VectorCopy(o->Light, o->TurningForce);
    o->LifeTime = 12;
    o->Scale    = Scale * (float)(rand() % 32 + 8) * 0.01f;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_36()
{
    if (o->SubType == 37)
    {
        HandleSmokeWhenSubTypeIs37();
    }
    else
        Vector(1.0f, 0.3f, 0.0f, o->Light);
    o->LifeTime = 25;
    o->Rotation = (float)(rand() % 360);
    o->Angle[0] = (float)(rand() % 360);
    Vector((float)(rand() % 50 - 25), (float)(rand() % 50 - 25), -(float)(rand() % 50), o->StartPosition);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_38()
{
    o->TexType  = BITMAP_WATERFALL_2;
    o->LifeTime = 35;
    o->Rotation = (float)(rand() % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_34()
{
    Vector(1.0f, 0.2f, 0.2f, o->Light);
    o->LifeTime = 30;
    o->Rotation = (float)(rand() % 360);
    if (SubType == 35)
    {
        Vector(0.0f, -5.0f, 0.0f, o->Velocity);
    }
    else
    {
        Vector(0.0f, 0.0f, 0.0f, o->Velocity);
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_33()
{
    {
        HandleSmokeVariant33();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_32()
{
    {
        HandleSmokeVariant32();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_10()
{
    o->LifeTime = 16;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_12()
{
    o->LifeTime = 20;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_13()
{
    o->LifeTime = 20;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_18()
{
    o->LifeTime = 20;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_3()
{
    o->LifeTime = 10;
    o->Scale    = (float)(rand() % 32 + 80) * 0.01f;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_11()
{
    o->LifeTime = 50;
    o->Position[0] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 64 + 32)) * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    o->Rotation = (float)(rand() % 360);
    VectorCopy(o->Light, o->TurningForce);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_15()
{
    o->LifeTime = 80;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_53()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 32 + 80) * 0.01f;
    o->Position[0] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 64 + 32)) * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_2()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_16()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_5()
{
    o->LifeTime = 20;
    o->Scale    = (float)(rand() % 64 + 98) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_6()
{
    o->LifeTime = 30;
    o->Gravity  = (float)(rand() % 1000);
    o->Scale    = (float)(rand() % 20 + 180) * 0.01f;
    o->Position[0] += ((float)(rand() % 200 - 100) * Scale) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 200 - 100) * Scale) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 + 20)) * FPS_ANIMATION_FACTOR;
    o->Rotation = o->Position[2];
    Vector(0.f, 0.f, 0.f, o->Velocity);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_7()
{
    o->LifeTime = 30;
    Vector(0.f, (float)(rand() % 4 + 6) * o->Scale, 0.f, o->Velocity);

    o->Gravity = (float)(rand() % 200 / 200.0f);
    o->Scale *= (float)(rand() % 20 + 120) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_8()
{
    o->LifeTime = 24;
    Vector(0.f, -(float)(rand() % 8 + 32) * 0.3f, 0.f, o->Velocity);
    o->Scale *= 0.8f;
    o->Rotation = (float)(rand() % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_19()
{
    VectorCopy(o->Light, o->TurningForce);
    o->LifeTime = 40;
    o->Scale    = Scale * (float)(rand() % 32 + 8) * 0.01f;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_20()
{
    o->LifeTime = 40;
    o->Scale    = Scale * (float)(rand() % 32 + 8) * 0.01f;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_21()
{
    o->LifeTime = 80;
    o->Scale *= (float)(rand() % 64 + 64) * 0.005f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_22()
{
    o->LifeTime = 60;
    o->Scale *= (float)(rand() % 64 + 64) * 0.005f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_24()
{
    o->LifeTime = 32;
    o->Scale    = Scale + (float)(rand() % 32 + 48) * 0.01f * Scale;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_25()
{
    o->LifeTime = 25;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_26()
{
    o->LifeTime = 25;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_27()
{
    o->LifeTime = 30;
    o->Rotation = (float)(rand() % 360);
    o->TexType  = BITMAP_CHROME3;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_28()
{
    o->LifeTime    = 12;
    o->Scale       = 2.3f;
    o->Rotation    = (float)(rand() % 360);
    o->Gravity     = 33.0f;
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 15;
    o->TexType     = BITMAP_POUNDING_BALL;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_29()
{
    o->LifeTime    = 12;
    o->Scale       = 2.3f;
    o->Rotation    = (float)(rand() % 360);
    o->Gravity     = 33.0f;
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 15;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_30()
{
    o->LifeTime    = 4;
    o->Scale       = 1.8f;
    o->Gravity     = 15.0f;
    o->Rotation    = (float)(rand() % 360);
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + 15;
    o->Position[0] += ((float)sinf(WorldTime) * 5.0f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)sinf(WorldTime) * 5.0f) * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_31()
{
    o->LifeTime = 15;
    o->Scale    = Scale;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_40()
{
    {
        HandleSmokeVariant40();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_41()
{
    {
        HandleSmokeVariant41();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_43()
{
    {
        HandleSmokeVariant43();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_44()
{
    {
        HandleSmokeVariant44();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_45()
{
    {
        HandleSmokeVariant45();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_46()
{
    {
        HandleSmokeVariant46();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_47()
{
    {
        HandleSmokeVariant47();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_59()
{
    o->LifeTime = 40;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_49()
{
    {
        HandleSmokeVariant49();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_50()
{
    o->LifeTime = 20;
    o->Scale    = (float)(rand() % 32 + 32) * 0.01f * Scale;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 16 + 16) * 0.1f;
    o->Alpha    = 0;
    VectorCopy(Light, o->TurningForce);
    Vector(0, 0, 0, o->Light);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_51()
{
    o->LifeTime = 25;
    o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
    VectorCopy(Light, o->TurningForce);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_52()
{
    {
        HandleSmokeVariant52();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_54()
{
    {
        HandleSmokeVariant54();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_55()
{
    {
        HandleSmokeVariant55();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_58()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 32 + 80) * 0.01f;
    o->Position[0] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 64 - 32)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 64 + 32)) * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 90 - 45);
    o->Angle[2] = (float)(rand() % 360);
    Vector(0.f, -(float)(rand() % 8 + 40), 0.f, o->Velocity);
    VectorCopy(o->Light, o->StartPosition);
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_60()
{
    {
        HandleSmokeVariant60();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_62()
{
    {
        HandleSmokeVariant62();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_63()
{
    {
        HandleSmokeVariant63();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_64()
{
    {
        HandleSmokeVariant64();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_65()
{
    {
        HandleSmokeVariant65();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_66()
{
    {
        HandleSmokeVariant66();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_67()
{
    {
        HandleSmokeVariant67();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_68()
{
    {
        HandleSmokeVariant68();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::SmokeBySubtype_69()
{
#ifdef ASG_ADD_MAP_KARUTAN

    o->LifeTime = 60;
    o->Scale *= (float)(rand() % 64 + 64) * 0.005f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 16 + 30) * 0.1f;
    VectorCopy(Light, o->Angle);
    return Outcome::Resume;
#endif  // ASG_ADD_MAP_KARUTAN
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleBirth::*)()> variantsSmokeBySubtype[] = {
    {0, &ParticleBirth::SmokeBySubtype_0},   {61, &ParticleBirth::SmokeBySubtype_0},
    {4, &ParticleBirth::SmokeBySubtype_0},   {9, &ParticleBirth::SmokeBySubtype_0},
    {23, &ParticleBirth::SmokeBySubtype_0},  {42, &ParticleBirth::SmokeBySubtype_42},
    {17, &ParticleBirth::SmokeBySubtype_17}, {36, &ParticleBirth::SmokeBySubtype_36},
    {37, &ParticleBirth::SmokeBySubtype_36}, {38, &ParticleBirth::SmokeBySubtype_38},
    {34, &ParticleBirth::SmokeBySubtype_34}, {35, &ParticleBirth::SmokeBySubtype_34},
    {33, &ParticleBirth::SmokeBySubtype_33}, {32, &ParticleBirth::SmokeBySubtype_32},
    {10, &ParticleBirth::SmokeBySubtype_10}, {12, &ParticleBirth::SmokeBySubtype_12},
    {13, &ParticleBirth::SmokeBySubtype_13}, {18, &ParticleBirth::SmokeBySubtype_18},
    {3, &ParticleBirth::SmokeBySubtype_3},   {11, &ParticleBirth::SmokeBySubtype_11},
    {14, &ParticleBirth::SmokeBySubtype_11}, {15, &ParticleBirth::SmokeBySubtype_15},
    {53, &ParticleBirth::SmokeBySubtype_53}, {56, &ParticleBirth::SmokeBySubtype_53},
    {1, &ParticleBirth::SmokeBySubtype_53},  {2, &ParticleBirth::SmokeBySubtype_2},
    {16, &ParticleBirth::SmokeBySubtype_16}, {5, &ParticleBirth::SmokeBySubtype_5},
    {6, &ParticleBirth::SmokeBySubtype_6},   {7, &ParticleBirth::SmokeBySubtype_7},
    {8, &ParticleBirth::SmokeBySubtype_8},   {19, &ParticleBirth::SmokeBySubtype_19},
    {20, &ParticleBirth::SmokeBySubtype_20}, {21, &ParticleBirth::SmokeBySubtype_21},
    {22, &ParticleBirth::SmokeBySubtype_22}, {24, &ParticleBirth::SmokeBySubtype_24},
    {57, &ParticleBirth::SmokeBySubtype_24}, {25, &ParticleBirth::SmokeBySubtype_25},
    {26, &ParticleBirth::SmokeBySubtype_26}, {27, &ParticleBirth::SmokeBySubtype_27},
    {28, &ParticleBirth::SmokeBySubtype_28}, {29, &ParticleBirth::SmokeBySubtype_29},
    {30, &ParticleBirth::SmokeBySubtype_30}, {31, &ParticleBirth::SmokeBySubtype_31},
    {40, &ParticleBirth::SmokeBySubtype_40}, {41, &ParticleBirth::SmokeBySubtype_41},
    {43, &ParticleBirth::SmokeBySubtype_43}, {44, &ParticleBirth::SmokeBySubtype_44},
    {45, &ParticleBirth::SmokeBySubtype_45}, {46, &ParticleBirth::SmokeBySubtype_46},
    {47, &ParticleBirth::SmokeBySubtype_47}, {59, &ParticleBirth::SmokeBySubtype_59},
    {48, &ParticleBirth::SmokeBySubtype_59}, {49, &ParticleBirth::SmokeBySubtype_49},
    {50, &ParticleBirth::SmokeBySubtype_50}, {51, &ParticleBirth::SmokeBySubtype_51},
    {52, &ParticleBirth::SmokeBySubtype_52}, {54, &ParticleBirth::SmokeBySubtype_54},
    {55, &ParticleBirth::SmokeBySubtype_55}, {58, &ParticleBirth::SmokeBySubtype_58},
    {60, &ParticleBirth::SmokeBySubtype_60}, {62, &ParticleBirth::SmokeBySubtype_62},
    {63, &ParticleBirth::SmokeBySubtype_63}, {64, &ParticleBirth::SmokeBySubtype_64},
    {65, &ParticleBirth::SmokeBySubtype_65}, {66, &ParticleBirth::SmokeBySubtype_66},
    {67, &ParticleBirth::SmokeBySubtype_67}, {68, &ParticleBirth::SmokeBySubtype_68},
#ifdef ASG_ADD_MAP_KARUTAN
    {69, &ParticleBirth::SmokeBySubtype_69},
#endif
};
}
Outcome ParticleBirth::OnBitmapSmoke()
{
    {
        static constexpr auto index   = SortVariants(variantsSmokeBySubtype);
        const auto            handler = PickVariant(index, SubType);
        const auto            action  = handler ? (this->*handler)() : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSmoke1()
{
    o->LifeTime = 32;
    o->Position[0] += ((float)(rand() % 16 - 8)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 16 - 8)) * FPS_ANIMATION_FACTOR;

    if (o->Type == BITMAP_SMOKE + 4)
    {
        o->Scale = (float)(rand() % 32 + 32) * 0.01f;
        o->Scale *= Scale;
    }
    else
    {
        o->Scale = (float)(rand() % 32 + 32) * 0.01f * Scale;
    }

    if (SubType == 0)
    {
        AngleMatrix(Angle, Matrix);
        Vector(0.f, 3.f, 0.f, p);
    }
    else
    {
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        Vector(0.f, 15.f, 0.f, p);
    }
    VectorRotate(p, Matrix, o->Velocity);
    o->Angle[0] = (float)(rand() % 360);

    if (SubType == 1)
    {
        o->LifeTime = 40;
        Vector(0.f, 0.0f, 0.0f, o->Velocity);
        o->Position[2] += ((float)(rand() % 16 - 8)) * FPS_ANIMATION_FACTOR;
    }
    else if (SubType == 6)
    {
        o->LifeTime = 40;
        Vector(0.f, 0.0f, 0.0f, o->Velocity);
        o->Position[2] += ((float)(rand() % 16 - 8)) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSmoke2()
{
    o->LifeTime = 50;
    o->Scale    = (float)(rand() % 32 + 64) * 0.01f;
    Vector(0.f, 0.f, (float)(rand() % 360), o->Angle);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 64), (float)(rand() % 16 + 16), p);
    VectorRotate(p, Matrix, o->StartPosition);
    Vector(0.f, 0.f, 0.f, o->Angle);

    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSmoke3()
{
    switch (SubType)
    {
        case 0:
            VectorCopy(o->Light, o->TurningForce);
            o->LifeTime = 55;

            o->Angle[0] = -2 + (float)(rand() % 4);
            o->Rotation = (float)((int)WorldTime % 360);
            break;
        case 1:
            VectorCopy(o->Light, o->TurningForce);
            o->LifeTime = 30;

            o->Angle[0] = -2 + (float)(rand() % 4);
            o->Rotation = (float)((int)WorldTime % 360);
            break;
        case 2:
            VectorCopy(o->Light, o->TurningForce);
            o->LifeTime = 55;

            o->Angle[0] = -2 + (float)(rand() % 4);
            o->Rotation = (float)((int)WorldTime % 360);
            break;
        case 3:
            o->TexType  = BITMAP_CLUD64;
            o->LifeTime = 60;
            o->Scale *= (float)(rand() % 64 + 64) * 0.02f;
            o->Rotation = (float)(rand() % 360);
            o->Position[0] += ((float)(rand() % 250 - 125)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 250 - 125)) * FPS_ANIMATION_FACTOR;
            o->Position[2] -= ((float)(rand() % 45)) * FPS_ANIMATION_FACTOR;
            o->Gravity = (float)(rand() % 100 - 50) * 0.1f;
            Vector(1.0f, 1.0f, 1.0f, o->Light);
            break;
        case 4:
            o->TexType  = BITMAP_WATERFALL_3;
            o->LifeTime = 30;
            o->Scale *= (float)(rand() % 64 + 64) * 0.02f;
            o->Rotation = (float)(rand() % 360);
            o->Position[0] += ((float)(rand() % 250 - 125)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 250 - 125)) * FPS_ANIMATION_FACTOR;
            o->Position[2] -= ((float)(rand() % 45)) * FPS_ANIMATION_FACTOR;
            o->Gravity = (float)(rand() % 100 - 50) * 0.1f;
            Vector(1.0f, 1.0f, 1.0f, o->Light);
            break;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSmokeline1()
{
    if (o->SubType == 0 || o->SubType == 5)
    {
        if (gMapManager.WorldActive == WD_63PK_FIELD)
        {
            o->LifeTime = 25;
        }
        else
        {
            o->LifeTime = 35;
        }
        o->Scale    = (float)(rand() % 96 + 96) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 16 + 12) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
        if (o->SubType == 5)
        {
            VectorCopy(o->Target->Position, o->StartPosition);
        }
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 25;
        o->Scale    = (float)(rand() % 50 + 55) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 4 + 35) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
        VectorCopy(o->Target->Position, o->StartPosition);
    }
    else if ((o->SubType == 2) || (o->SubType == 3))
    {
        o->LifeTime = 45;
        o->Scale    = (float)(rand() % 96 + 96) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 16 + 12) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 4)
    {
        o->Position[0] += ((float)(rand() % 20 - 10) * 2.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 20 - 10) * 2.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((float)(rand() % 20 - 10) * 2.f) * FPS_ANIMATION_FACTOR;

        o->Scale    = o->Scale + ((float)(rand() % 20 - 10) * (o->Scale * 0.03f));
        o->LifeTime = 45;
        o->Alpha    = 1.0f;

        o->Gravity  = 0.2f;
        o->Rotation = (float)(rand() % 360);
    }
    return Outcome::Done;
}

void ParticleBirth::HandleFireHik1WhenSubTypeIs2()
{
    o->LifeTime = rand() % 5 + 27;
    o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (float)(rand() % 24 + 100) * 0.1f;
    float fRand = (float)(rand() % 50) * 0.03f;
    Vector(2.5f + fRand, -7.0f - fRand, 0.f, o->Velocity);
    o->Alpha = 0;
    VectorCopy(Light, o->TurningForce);
    Vector(0, 0, 0, o->Light);
}

Outcome ParticleBirth::OnBitmapFireHik1()
{
    if (o->SubType == 0 || o->SubType == 6)
    {
        o->LifeTime = rand() % 5 + 27;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 64) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = rand() % 5 + 54;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 74) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 2)
    {
        HandleFireHik1WhenSubTypeIs2();
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = rand() % 5 + 27;
        o->Scale    = (float)(rand() % 72 + 52) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 14 + 44) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 8;  //rand()%5+5;
        o->Scale    = (float)(rand() % 42 + 12) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 14 + 44) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
        VectorCopy(o->Target->Position, o->StartPosition);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = rand() % 5 + 27;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 64) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    if (o->SubType == 10)
    {
        o->LifeTime = rand() % 5 + 47;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 64) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFireHik3()
{
    if (o->SubType == 0 || o->SubType == 6)
    {
        o->LifeTime = rand() % 5 + 17;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 64) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = rand() % 5 + 34;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 74) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = rand() % 5 + 17;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 24 + 100) * 0.1f;
        float fRand = (float)(rand() % 50) * 0.03f;
        Vector(2.5f + fRand, -5.0f - fRand, 0.f, o->Velocity);
        o->Alpha = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = rand() % 5 + 17;
        o->Scale    = (float)(rand() % 72 + 52) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 14 + 44) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = rand() % 5 + 34;
        o->Scale    = (float)(rand() % 72 + 72) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 10 + 40) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 8;  //rand()%5+5;
        o->Scale    = (float)(rand() % 42 + 12) * 0.01f * Scale;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 14 + 44) * 0.1f;
        o->Alpha    = 0;
        VectorCopy(Light, o->TurningForce);
        Vector(0, 0, 0, o->Light);
        VectorCopy(o->Target->Position, o->StartPosition);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSpotWater()
{
    o->LifeTime = 32;
    o->Scale    = (float)((rand() % 170 + 1) * 0.01f);
    return Outcome::Done;
}

void ParticleBirth::HandleCloudWhenSubTypeIs15()
{
    o->LifeTime = 500;

    o->Position[0] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->StartPosition);

    o->Rotation = rand() % 360;

    o->Scale = (float)(rand() % 15 + 15) / 30.0f + Scale;

    float fTemp    = (float)(rand() % 10 + 5) * 0.08f;
    o->Velocity[0] = fTemp;
    o->Velocity[1] = fTemp;
    o->Velocity[2] = 0.0f;

    VectorCopy(o->Light, o->TurningForce);
    o->Light[0] = 0.f;
    o->Light[1] = 0.f;
    o->Light[2] = 0.f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs17()
{
    o->TexType  = BITMAP_EVENT_CLOUD;
    o->LifeTime = 500;

    o->Position[0] += ((float)(rand() % 900 - 450)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 900 - 450)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 + 50)) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->StartPosition);

    o->Rotation = rand() % 360;
    o->Scale    = (float)(rand() % 20 + 20) / 80.0f + Scale / 3.f;

    float fTemp    = (float)(rand() % 10 + 5) * 0.006f;
    o->Velocity[0] = fTemp;
    o->Velocity[1] = fTemp;
    o->Velocity[2] = 0.0f;

    VectorCopy(o->Light, o->TurningForce);
    o->Light[0] = 0.f;
    o->Light[1] = 0.f;
    o->Light[2] = 0.f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs18()
{
    o->TexType = BITMAP_CHROME + 2;

    o->LifeTime = 160;
    o->Light[0] = 0.f;
    o->Light[1] = 0.f;
    o->Light[2] = 0.f;
    o->Gravity  = (float)(rand() % 1000);

    VectorCopy(Position, o->Position);
    o->Position[2] += ((float)(rand() % 80)) * FPS_ANIMATION_FACTOR;
    o->Rotation = rand() % 360;

    o->StartPosition[0] = (rand() % 200 - 10) / 10.0f;
    o->StartPosition[1] = (rand() % 200 - 10) / 10.0f;

    o->Scale           = (float)(rand() % 70 + 5) * 0.02f;
    o->TurningForce[0] = float(rand() % 40 + 10) / 10000.f;
    o->TurningForce[1] = rand() % 120 + 80;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs19()
{
    o->TexType = BITMAP_CHROME + 2;

    o->LifeTime = 60;
    o->Light[0] = 0.f;
    o->Light[1] = 0.f;
    o->Light[2] = 0.f;
    o->Gravity  = (float)(rand() % 1000);

    o->Position[0] += ((float)(rand() % 500 - 250) * FPS_ANIMATION_FACTOR);  //*Scale)
    o->Position[1] += ((float)(rand() % 500 - 250) * FPS_ANIMATION_FACTOR);  //*Scale)
    o->Position[2] += ((float)(rand() % 20 + 20)) * FPS_ANIMATION_FACTOR;
    o->Rotation = rand() % 360;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (float)(rand() % 90 + 220) * 0.02f;
    o->TurningForce[0] = Scale + rand() % 20 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs23()
{
    o->LifeTime = 80;
    o->Gravity  = (float)(rand() % 1000);
    o->Alpha    = 0.1f;

    o->Position[0] += ((float)(rand() % 6 - 3)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 6 - 3)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 6 - 3)) * FPS_ANIMATION_FACTOR;

    o->Scale = 0;  //(((float)(rand()%20+20)*0.001f) * o->Scale);
    Vector(0.f, 0.f, 0.f, o->TurningForce);
    o->TurningForce[0] = (Render::Effects::VisualChance(2) ? 1.0f : -1.0f);

    float  fAngle = o->Angle[2] + 90 + (rand() % 40) - 20;
    vec3_t vAngle, vDirection;
    Vector(0.f, 0.f, fAngle, vAngle);
    AngleMatrix(vAngle, Matrix);
    Vector(0.f, (rand() % 10) * 0.2f + 1.0f, 0.f, vDirection);
    VectorRotate(vDirection, Matrix, o->Velocity);
    o->Velocity[2] = 0;
}

void ParticleBirth::HandleCloudWhenSubTypeIs22()
{
    o->LifeTime = 80;
    o->Gravity  = (float)(rand() % 1000);
    o->Alpha    = 0.1f;

    o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 - 20)) * FPS_ANIMATION_FACTOR;

    o->Scale = (((float)(rand() % 20 + 50) * 0.003f) * o->Scale);
    Vector(0.f, 0.f, 0.f, o->TurningForce);

    float  fAngle = o->Angle[2] + rand() % 360;
    vec3_t vAngle, vDirection;
    Vector(0.f, 0.f, fAngle, vAngle);
    AngleMatrix(vAngle, Matrix);
    Vector(0.f, (rand() % 10) * 0.1f + 0.2f, 0.f, vDirection);
    VectorRotate(vDirection, Matrix, o->Velocity);
    o->Velocity[2] = 0;
}

void ParticleBirth::HandleCloudWhenSubTypeIs16()
{
    Vector(0.0f, 0.0f, 0.0f, o->Light);

    o->LifeTime = 500;

    o->Position[0] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->StartPosition);

    o->Rotation = rand() % 360;

    o->Scale = (float)(rand() % 15 + 10) / 15.0f + Scale;

    float fTemp    = (float)(rand() % 10 + 5) * 0.05f;
    o->Velocity[0] = fTemp;
    o->Velocity[1] = fTemp;
    o->Velocity[2] = 0.0f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs8()
{
    o->LifeTime = 300;
    o->Gravity  = (float)(rand() % 1000);
    o->Alpha    = 0.1f;

    o->Position[0] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 - 20)) * FPS_ANIMATION_FACTOR;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (float)(rand() % 20 + 180) * 0.01f;
    o->TurningForce[0] = Scale + rand() % 30 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs9()
{
    o->LifeTime = 300;
    o->Gravity  = (float)(rand() % 1000);
    o->Alpha    = 0.1f;

    o->Position[0] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 - 20)) * FPS_ANIMATION_FACTOR;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (((float)(rand() % 20 + 180) * 0.01f) * o->Scale);
    o->TurningForce[0] = rand() % 10 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs20()
{
    o->LifeTime = 300;
    o->Gravity  = (float)(rand() % 1000);
    o->Alpha    = 0.1f;

    o->Position[0] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 - 20)) * FPS_ANIMATION_FACTOR;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (((float)(rand() % 20 + 180) * 0.01f) * o->Scale);
    o->TurningForce[0] = rand() % 10 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs21()
{
    o->LifeTime = 100;
    o->Gravity  = (float)(rand() % 1000);
    o->Alpha    = 0.6f;

    o->Position[0] += ((float)(rand() % 200 - 100)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 200 - 100)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 - 20)) * FPS_ANIMATION_FACTOR;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (((float)(rand() % 20 + 180) * 0.01f) * o->Scale);
    o->TurningForce[0] = rand() % 10 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs12()
{
    o->LifeTime = 30;
    o->Gravity  = (float)(rand() % 1000);

    o->Position[0] += ((float)(rand() % 500 - 250) * FPS_ANIMATION_FACTOR);  //*Scale);
    o->Position[1] += ((float)(rand() % 500 - 250) * FPS_ANIMATION_FACTOR);  //*Scale);
    o->Position[2] += ((float)(rand() % 20 + 20)) * FPS_ANIMATION_FACTOR;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (float)(rand() % 20 + 180) * 0.01f;
    o->TurningForce[0] = Scale + rand() % 30 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudOtherwiseSubTypeIs23()
{
    o->LifeTime = 30;
    o->Gravity  = (float)(rand() % 1000);

    o->Position[0] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;  //*Scale)
    o->Position[1] += ((float)(rand() % 500 - 250)) * FPS_ANIMATION_FACTOR;  //*Scale)
    o->Position[2] += ((float)(rand() % 20 + 20)) * FPS_ANIMATION_FACTOR;

    o->StartPosition[1] = (rand() % 100) / 100.f;
    o->StartPosition[2] = o->Position[2];

    o->Scale           = (float)(rand() % 20 + 180) * 0.01f;
    o->TurningForce[0] = Scale + rand() % 30 / 100.f;
    Vector(0.f, 0.f, 0.f, o->Velocity);
}

void ParticleBirth::HandleCloudWhenSubTypeIs10()
{
    Vector(0.0f, 0.0f, 0.0f, o->Light);
    o->LifeTime = 500;
    o->Position[0] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->StartPosition);
    o->Scale       = (float)(rand() % 15 + 10) / 15.0f + Scale;
    float fTemp    = (float)(rand() % 10 + 5) * 0.12f;
    o->Velocity[0] = fTemp;
    o->Velocity[1] = fTemp;
    o->Velocity[2] = 0.0f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs11()
{
    o->LifeTime = 500;
    o->Position[0] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Position, o->StartPosition);
    o->Scale       = (float)(rand() % 15 + 15) / 30.0f + Scale;
    float fTemp    = (float)(rand() % 10 + 5) * 0.12f;
    o->Velocity[0] = fTemp;
    o->Velocity[1] = fTemp;
    o->Velocity[2] = 0.0f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs14()
{
    Vector(0.f, 0.f, 0.f, Light);
    o->LifeTime    = 25 + rand() % 5;
    o->Rotation    = float(rand() % 360);
    o->Scale       = Scale * 0.2f;
    o->Velocity[0] = (float)(rand() % 10 + 5) * 0.4f;
    o->Velocity[1] = 0.f;
    o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs6()
{
    o->LifeTime    = 25 + rand() % 5;
    o->Rotation    = (float)(rand() % 360);
    o->Scale       = 0.2f;
    o->Velocity[0] = (float)(rand() % 10 + 5) * 0.4f;
    o->Velocity[1] = 0.f;
    o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
}

void ParticleBirth::HandleCloudWhenSubTypeIs13()
{
    o->LifeTime = 30;
    o->Rotation = rand() % 360;
    o->Gravity  = (float)(rand() % 50 - 25) / 10.0f;
}

Outcome ParticleBirth::OnBitmapCloud()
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
    else if (o->SubType == 12)
    {
        HandleCloudWhenSubTypeIs12();
    }
    else if (o->SubType == 13)
    {
        HandleCloudWhenSubTypeIs13();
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
        HandleCloudWhenSubTypeIs18();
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
        HandleCloudOtherwiseSubTypeIs23();
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapTorchFire()
{
    {
        o->LifeTime = rand() % 5 + 60;
        o->Scale    = (float)(rand() % 30 + 30) * 0.02f + Scale / 3.f;

        o->Position[0] += ((float)(rand() % 4 - 2) * 0.25f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 4 - 2) * 0.25f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((float)(rand() % 10 - 5)) * FPS_ANIMATION_FACTOR;

        o->Gravity = (float)(rand() % 2 + 10) * 0.5f;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapGhostCloud1()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 500;
            o->Position[0] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;

            o->Position[1] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((float)(rand() % 400 - 200)) * FPS_ANIMATION_FACTOR;
            VectorCopy(o->Position, o->StartPosition);
            o->Scale       = (float)(rand() % 15 + 15) / 30.0f + Scale;
            float fTemp    = (float)(rand() % 10 + 5) * 0.08f;
            o->Velocity[0] = fTemp;
            o->Velocity[1] = fTemp;
            o->Velocity[2] = 0.0f;

            VectorCopy(o->Light, o->TurningForce);
            o->Light[0] = 0.f;
            o->Light[1] = 0.f;
            o->Light[2] = 0.f;
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapAdvSmoke()
{
    o->LifeTime = 20 + rand() % 5;
    o->Rotation = 0.f;
    if (o->SubType == 0)
    {
        o->Scale       = 0.5f + (float)(rand() % 10) * 0.02f;
        o->Velocity[0] = (float)(rand() % 10 + 5) * 0.4f;
        o->Velocity[1] = (float)(rand() % 10 - 5) * 0.4f;
        o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
    }
    else if (o->SubType == 2)
    {
        o->Scale       = Scale * 0.5f + (float)(rand() % 10) * 0.02f;
        o->Velocity[0] = (float)(rand() % 10 + 5) * 0.4f;
        o->Velocity[1] = (float)(rand() % 10 - 5) * 0.4f;
        o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
    }
    else if (o->SubType == 3)
    {
        o->Scale       = Scale * 0.5f + (float)(rand() % 10) * 0.02f;
        o->Alpha       = 0.5f;
        o->Velocity[0] = 0;
        o->Velocity[1] = (float)(rand() % 10 - 5) * 0.4f;
        o->Velocity[2] = 0;
    }
    else
    {
        o->Scale       = 1.f + (float)(rand() % 10) * 0.1f;
        o->Velocity[0] = (float)(rand() % 10 + 5) * 0.2f;
        o->Velocity[1] = (float)(rand() % 10 - 5) * 0.2f;
        o->Velocity[2] = (float)(rand() % 10 + 5) * 0.1f;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapAdvSmoke1()
{
    o->LifeTime = 25 + rand() % 5;
    o->Rotation = (float)(rand() % 360);
    o->Scale    = 0.5f;
    if (o->SubType == 1)
    {
        o->Scale *= Scale;
    }
    o->Velocity[0] = (float)(rand() % 10 + 5) * 0.4f;
    o->Velocity[1] = 0.f;
    o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapTrueFire()
{
    if (o->SubType == 7)
    {
        o->Scale    = Scale + (float)(rand() % 30) / 100.f;
        o->LifeTime = 15;
        o->Position[0] += ((float)(rand() % 10) / 10.f - 0.5f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 10) / 10.f - 0.5f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((float)(rand() % 10) / 10.f - 0.5f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
        o->LifeTime = 20;
    else if (o->SubType == 6)
        o->LifeTime = 32;
    else if (o->SubType == 8)
    {
        o->LifeTime = 15;
    }
    else if (o->SubType == 9)
    {
        o->LifeTime = 20;
    }
    else
    {
        o->LifeTime = 24;
    }

    if (o->SubType == 8 || o->SubType == 9)
    {
        o->Velocity[0] = (float)(rand() % 4 - 2) * 0.4f;
        o->Velocity[1] = 0.f;
        o->Velocity[2] = (float)(rand() % 4 + 2) * 0.2f;
    }
    else
    {
        o->Velocity[0] = (float)(rand() % 10 - 5) * 0.4f;
        o->Velocity[1] = 0.f;
        o->Velocity[2] = (float)(rand() % 10 + 5) * 0.2f;
    }

    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Done;
}

}

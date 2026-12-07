// 职责：处理该视觉族的出生或固定步动作。
// 入口：EnergyBursts。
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
Outcome ParticleBirth::OnBitmapFlareBlue()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 30 + rand() % 10;
        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(0.f, 0.f, (rand() % 100) / 50.f, o->Velocity);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime    = 26 + (rand() % 2);
        o->Gravity     = 0;
        o->Velocity[0] = 0;
        o->Scale       = Scale + (float)(rand() % 6) * 0.1f;
        o->Rotation    = (float)(rand() % 360);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFlare1()
{
    if (o->SubType == 0)
    {
        o->LifeTime    = 110 + rand() % 10;
        o->Gravity     = ((rand() % 100) / 100.f) * 2.f + 1.f;
        o->Velocity[0] = (float)(rand() % 100 - 50);
        o->Scale       = Scale + (float)(rand() % 2) * 0.01f;
        o->Rotation    = (float)(rand() % 360);

        Vector(0.f, 0.f, 0.f, o->Angle);

        VectorCopy(o->Position, o->StartPosition);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFlare()
{
    o->LifeTime = 60;

    if (o->SubType == 0 || o->SubType == 3 || o->SubType == 6 || o->SubType == 10)
    {
        o->Gravity = ((rand() % 100) / 100.f) * 4.f + 1.f;
    }
    else if (o->SubType == 2)
    {
        o->Gravity = ((rand() % 100) / 100.f) * 5.f + 5.f;
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 40;
        o->Gravity  = ((rand() % 100) / 100.f) * 5.f + 1.f;
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 40;
        o->Gravity  = ((rand() % 100) / 100.f) * 5.f + 1.f;
    }
    o->Velocity[0] = (float)(rand() % 300 - 150);
    o->Scale       = Scale + (float)(rand() % 6) * 0.01f;
    o->Rotation    = (float)(rand() % 360);

    Vector(0.f, 0.f, 0.f, o->Angle);

    VectorCopy(o->Position, o->StartPosition);
    if (o->SubType == 10)
    {
        float count         = (o->Velocity[0] + o->LifeTime) * 0.1f;
        o->StartPosition[0] = o->StartPosition[0] + sinf(count) * 40.f;
        o->StartPosition[1] = o->StartPosition[1] - cosf(count) * 40.f;
    }
    else if (o->SubType == 11)
    {
        o->LifeTime    = 26 + (rand() % 2);
        o->Gravity     = 0;
        o->Velocity[0] = 0;
        o->Scale       = Scale + (float)(rand() % 6) * 0.1f;
        o->Rotation    = (float)(rand() % 360);
    }
    else if (o->SubType == 12)
    {
        o->LifeTime = 80;
        o->Gravity  = ((rand() % 100) / 100.f) * 4.f + 1.f;
        Vector(0.2f, 0.6f, 1.f, o->Light);
    }
    return Outcome::Done;
}

void ParticleBirth::HandleSparkWhenSubTypeIs0OrSubTypeIs2OrSubTypeIs3OrSubTypeIs4OrSu()
{
    o->LifeTime = rand() % 16 + 24;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = (float)(rand() % 16 + 6);
    Vector(0.f, (float)(rand() % 20 + 20) * 0.1f, 0.f, p);

    if (o->SubType == 2)
    {
        o->Scale *= 2.f;
        VectorScale(p, 3.f, p);
    }
    else if (o->SubType == 4)
    {
        o->Scale *= 3.f;
        VectorScale(p, 10.f, p);
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = rand() % 4 + 4;
        o->Scale    = Scale;
        o->Gravity  = 0.0f;
        o->TexType  = BITMAP_SPARK + 1;
        Vector(0.f, (float)(rand() % 20 + 20) * 0.2f, 0.f, p);
    }
    else if (o->SubType == 11)
    {
        Vector(1.0f, 0.3f, 0.3f, o->Light);
    }
    else if (o->SubType == 13)
    {
        o->Scale *= 1.6f;
        VectorScale(p, 1.5f, p);
        o->TexType = BITMAP_SPARK + 1;
    }

    VectorRotate(p, Matrix, o->Velocity);
}

Outcome ParticleBirth::OnBitmapSpark()
{
    o->Scale = (float)(rand() % 4 + 4) * 0.1f;
    if (o->SubType == 0 || o->SubType == 2 || o->SubType == 3 || o->SubType == 4 || o->SubType == 6 ||
        o->SubType == 11 || o->SubType == 13)
    {
        HandleSparkWhenSubTypeIs0OrSubTypeIs2OrSubTypeIs3OrSubTypeIs4OrSu();
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = rand() % 12 + 12;
    }
    else if (o->SubType == 8 || o->SubType == 10)
    {
        if (o->SubType == 10)
        {
            o->TexType = BITMAP_CLUD64;
        }
        else
            o->TexType = BITMAP_SPARK + 1;

        o->LifeTime = rand() % 16 + 24;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 16 + 6);
        Vector(0.f, (float)(rand() % 60 - 30) * 0.1f, 0.f, p);
        o->Scale *= 1.5f;
        VectorScale(p, 3.f, p);
        VectorRotate(p, Matrix, o->Velocity);
    }
    else if (o->SubType == 9)
    {
        o->Scale    = Scale * 1.2f + (float)(rand() % 4 + 4) * 0.1f;
        o->LifeTime = rand() % 16 + 50;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 2);
        Vector(0.f, (float)(rand() % 10 + 10) * 0.05f, 0.f, p);
        VectorRotate(p, Matrix, o->Velocity);
    }
    else if (o->SubType == 12)
    {
        o->Scale    = Scale + (float)(rand() % 4 + 4) * 0.1f;
        o->LifeTime = rand() % 16 + 24;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 16 + 6);
        Vector(0.f, (float)(rand() % 20 + 20) * 0.1f, 0.f, p);
        VectorRotate(p, Matrix, o->Velocity);
    }
    else
    {
        if (o->SubType == 5)
        {
            VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);
            o->Scale    = Scale;
            o->LifeTime = rand() % 4 + 12;
            o->Gravity  = 0;
            o->TexType  = BITMAP_SPARK + 1;
        }
        else
        {
            o->LifeTime = rand() % 8 + 8;
        }

        if (o->SubType == 7)
        {
            o->Scale += Scale * FPS_ANIMATION_FACTOR;
        }
    }
    return Outcome::Done;
}

void ParticleBirth::HandleSpark1Variant18()
{
    o->Alpha    = 1.0f;
    o->LifeTime = 100;
    if (o->SubType == 18)
    {
        o->LifeTime = 80;
    }
    o->Frame = 77;
    o->Scale = -(float)(rand() % 3) / 3.0f + Scale + 0.01f;

    o->Velocity[0] = (float)(rand() % 50) / 10.0f - 2.5f;
    o->Velocity[1] = (float)(rand() % 4) / 10.0f - 0.2f;
    if (o->SubType == 18)
    {
        o->Velocity[1] = (float)(rand() % 50) / 10.0f - 2.5f;
    }
    o->Velocity[2] = (float)(rand() % 50) / 10.0f - 2.5f;

    vec3_t p1, p2;
    Vector(o->Velocity[0] * 10.0f, o->Velocity[1] * 10.0f, o->Velocity[2] * 10.0f + 100.0f, p1);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

    o->Gravity = 3.5f;
}

void ParticleBirth::HandleSpark1Variant22()
{
    vec3_t vSpeed;
    vSpeed[0] = -8.0f + (float)(rand() % 16);
    vSpeed[1] = -8.0f + (float)(rand() % 16);
    vSpeed[2] = -8.0f + (float)(rand() % 16);

    VectorNormalize(vSpeed);
    VectorScale(vSpeed, 14.0f, vSpeed);
    VectorCopy(vSpeed, o->Velocity);

    o->Scale    = (float)(rand() % 20) / 20.0f + 1.0f;
    o->LifeTime = rand() % 10 + 20;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = 20.0f;  //(float)(rand()%10+15);
    Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
    VectorScale(p, 2.5f, p);
    VectorRotate(p, Matrix, o->Velocity);
}

void ParticleBirth::HandleSpark1Variant21()
{
    vec3_t vSpeed;
    vSpeed[0] = -8.0f + (float)(rand() % 16);
    vSpeed[1] = -8.0f + (float)(rand() % 16);
    vSpeed[2] = -8.0f + (float)(rand() % 16);

    VectorNormalize(vSpeed);
    VectorScale(vSpeed, 12.0f, vSpeed);
    VectorCopy(vSpeed, o->Velocity);

    o->LifeTime = rand() % 10 + 20;
    o->Scale    = (float)(rand() % 20) / 20.0f + 1.0f;
}

void ParticleBirth::HandleSpark1Variant27()
{
    vec3_t vSpeed;
    vSpeed[0] = -8.0f + (float)(rand() % 16);
    vSpeed[1] = -8.0f + (float)(rand() % 16);
    vSpeed[2] = -8.0f + (float)(rand() % 16);

    VectorNormalize(vSpeed);
    VectorScale(vSpeed, 12.0f, vSpeed);
    VectorCopy(vSpeed, o->Velocity);

    o->LifeTime = rand() % 10 + 10;
    o->Scale    = (float)(rand() % 20) / 20.0f + 1.0f;
}

void ParticleBirth::HandleSpark1Variant31()
{
    o->Scale    = (float)(rand() % 4 + 4) * 0.1f;
    o->LifeTime = rand() % 16 + 24;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = (float)(rand() % 16 + 6);
    Vector(0.f, (float)(rand() % 20 + 20) * 0.1f, 0.f, p);

    VectorScale(p, 3.f, p);

    VectorRotate(p, Matrix, o->Velocity);
}

void ParticleBirth::HandleSpark1Variant30()
{
    o->LifeTime = rand() % 5 + 50;

    o->Scale = (float)(rand() % 10) / 10.0f + 0.2f;

    o->Velocity[0] = -2.0f + (float)(rand() % 5);
    o->Velocity[1] = -2.0f + (float)(rand() % 5);
    o->Velocity[2] = -2.0f + (float)(rand() % 5);

    o->Gravity = 0.5f;
}

void ParticleBirth::HandleSpark1Variant20()
{
    o->Scale    = Scale + (rand() % 10) * 0.02f;
    o->LifeTime = rand() % 10 + 60;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = (float)(rand() % 10 + 15);
    Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
    VectorScale(p, 2.5f, p);
    VectorRotate(p, Matrix, o->Velocity);
}

void ParticleBirth::HandleSpark1Variant28()
{
    o->Scale    = (float)(rand() % 20) / 20.0f + 1.0f;
    o->LifeTime = rand() % 10 + 20;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = 20.0f;
    Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
    VectorScale(p, 2.5f, p);
    VectorRotate(p, Matrix, o->Velocity);
}

void ParticleBirth::HandleSpark1Variant29()
{
    o->Scale    = (float)(rand() % 20) / 20.0f + 0.5f;
    o->LifeTime = rand() % 10 + 10;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = -20.0f;
    Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
    VectorScale(p, 2.5f, p);
    VectorRotate(p, Matrix, o->Velocity);
}

void ParticleBirth::HandleSpark1Variant9()
{
    o->LifeTime = 30;
    Vector(0.0f, (float)(rand() % 360), 0.0f, o->Angle);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.0f, 0.0f, (float)(rand() % 10) + 160.0f, p);
    VectorRotate(p, Matrix, o->Velocity);
    VectorAdd(o->Velocity, o->Position, o->Position);
    Vector(12.0f, 0.0f, -2.0f, o->Velocity);
}

void ParticleBirth::HandleSpark1WhenRandFpsCheck2()
{
    o->Alpha       = 1.0f;
    o->Velocity[0] = -4.0f + (float)(rand() % 4);
    o->Velocity[1] = (float)(rand() % 4);
    o->Velocity[2] = (float)(rand() % 4);
    o->LifeTime    = 30;
    o->Scale       = (float)(rand() % 5) / 10.0f + 0.4f;
}

void ParticleBirth::HandleSpark1Variant17()
{
    o->LifeTime = 200;
    o->Scale += (float)(rand() % 3) * 0.1f * FPS_ANIMATION_FACTOR;
    o->Gravity  = (float)(rand() % 5) * 0.3f + 2.0f;
    o->Rotation = (float)(rand() % 20) * 0.0001f + 0.002f;
    o->Alpha    = (float)(rand() % 10) * 0.1f + 0.5f;
    VectorCopy(o->Position, o->StartPosition);
}

void ParticleBirth::HandleSpark1Variant19()
{
    o->LifeTime    = 50;
    o->Gravity     = 1.0f + (float)(rand() % 20) * 0.1;
    o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) - 5.f;
    o->Scale       = (float)(rand() % 10) * 0.08f + 0.8f;
    VectorCopy(Light, o->Light);
}

void ParticleBirth::HandleSpark1WhenTargetNotNullptr()
{
    o->Velocity[0] = (o->Target->Position[0] - o->Position[0]) / 10.f;
    o->Velocity[1] = (o->Target->Position[1] - o->Position[1]) / 10.f;
    o->Velocity[2] = (o->Target->Position[2] - o->Position[2]) / 10.f;
}

void ParticleBirth::HandleSpark1WhenRandFpsCheck50()
{
    o->LifeTime = 50;
    o->Gravity  = 1.0f + (float)(rand() % 20) / 5.f;
    o->Scale    = (float)(rand() % 5) / 10.0f + 1.0f;
}

void ParticleBirth::HandleSpark1WhenRandFpsCheck3()
{
    o->Alpha       = 1.0f;
    o->LifeTime    = 35;
    o->Velocity[2] = -((float)(rand() % 5) + 5) * 0.5f;
}

Outcome ParticleBirth::Spark1BySubtype_1()
{
    Vector((float)(rand() % 360), (float)(rand() % 360), (float)(rand() % 360), o->Angle);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, -50.f, 0.f, p);
    VectorRotate(p, Matrix, o->Velocity);
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_2()
{
    o->LifeTime = 15;
    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->StartPosition);
    if (o->Target != nullptr)
    {
        HandleSpark1WhenTargetNotNullptr();
    }
    else
    {
        o->Live = false;
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_3()
{
    o->LifeTime = 5;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_4()
{
    o->LifeTime = 10;
    o->Alpha    = 0.1f;
    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->StartPosition);
    if (o->Target != nullptr)
    {
        o->Velocity[0] = (o->Target->Position[0] - o->Position[0]) / 6.f;
        o->Velocity[1] = (o->Target->Position[1] - o->Position[1]) / 6.f;
        o->Velocity[2] = (o->Target->Position[2] - o->Position[2]) / 6.f;
    }
    else
    {
        o->Live = false;
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_5()
{
    o->LifeTime = 10;
    Vector(0.f, 0.f, Angle[2], o->Angle);
    AngleMatrix(o->Angle, Matrix);
    Vector(-(rand() % 2 + 2.f), 0.f, 0.f, p);
    VectorRotate(p, Matrix, o->Velocity);
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_6()
{
    if (Render::Effects::VisualChance(50))
    {
        HandleSpark1WhenRandFpsCheck50();
    }
    else
        o->LifeTime = 0;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_7()
{
    o->Alpha = 1.0f;
    o->Position[0] += (-30.0f + (float)(rand() % 60)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (-30.0f + (float)(rand() % 60)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (-30.0f + (float)(rand() % 60)) * FPS_ANIMATION_FACTOR;
    o->LifeTime = 30;
    o->Gravity  = 1.3f;
    o->Scale    = (float)(rand() % 5) / 10.0f + 1.0f;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_8()
{
    o->LifeTime = 10;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_9()
{
    {
        HandleSpark1Variant9();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_10()
{
    o->Alpha       = 1.0f;
    o->Velocity[0] = -4.0f + (float)(rand() % 8);
    o->Velocity[1] = 0.0f;
    o->Velocity[2] = -4.0f + (float)(rand() % 8);
    o->LifeTime    = 20;
    o->Scale       = (float)(rand() % 5) / 10.0f + 1.0f;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_13()
{
    o->Alpha       = 1.0f;
    o->Velocity[0] = -4.0f + (float)(rand() % 8);
    o->Velocity[1] = (float)(rand() % 4);
    o->Velocity[2] = (float)(rand() % 4);
    o->LifeTime    = 30;
    o->Scale       = (float)(rand() % 5) / 10.0f + 1.0f;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_12()
{
    o->TexType = BITMAP_SHINY;
    o->Alpha   = 1.0f;

    vec3_t p1, p2;
    Vector(0.f, -100.f, 0.f, p1);
    AngleMatrix(o->Angle, Matrix);
    VectorRotate(p1, Matrix, p2);
    VectorAddScaled(o->Position, p2, o->Position, FPS_ANIMATION_FACTOR);

    o->Position[0] += (-8.0f + (float)(rand() % 16)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (-8.0f + (float)(rand() % 16)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (150.0f) * FPS_ANIMATION_FACTOR;

    o->Velocity[0] = -1.0f + (float)(rand() % 20) / 10.f;
    o->Velocity[1] = -1.0f + (float)(rand() % 20) / 10.f;
    o->Velocity[2] = -(float)(rand() % 3) - 3.0f;
    o->LifeTime    = 40;
    o->Scale += -(float)(rand() % 15) / 10.0f * FPS_ANIMATION_FACTOR;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_14()
{
    if (Render::Effects::VisualChance(2))
    {
        HandleSpark1WhenRandFpsCheck2();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_15()
{
    if (Render::Effects::VisualChance(3))
    {
        HandleSpark1WhenRandFpsCheck3();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_16()
{
    {
        HandleSpark1Variant18();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_17()
{
    {
        HandleSpark1Variant17();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_19()
{
    {
        HandleSpark1Variant19();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_20()
{
    {
        HandleSpark1Variant20();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_21()
{
    {
        HandleSpark1Variant21();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_22()
{
    {
        HandleSpark1Variant22();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_23()
{
    o->Alpha       = 1.0f;
    o->Velocity[0] = (float)(-1 + rand() % 3) * 1.5f;
    o->Velocity[1] = (float)(-1 + rand() % 3) * 1.5f;
    o->Velocity[2] = (float)(-1 + rand() % 3) * 1.5f;
    o->LifeTime    = 20;
    o->Rotation    = 0;
    o->Scale       = (float)(rand() % 5) / 10.0f + 0.8f;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_24()
{
    o->Alpha       = 1.0f;
    o->Velocity[0] = (float)(-1 + rand() % 3) * 2.0f;
    o->Velocity[1] = (float)(-1 + rand() % 3) * 2.0f;
    o->Velocity[2] = (float)(-1 + rand() % 3) * 2.0f;
    o->LifeTime    = 16;
    o->Rotation    = 0;
    o->Scale       = (float)(rand() % 5) / 10.0f + 0.4f;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_25()
{
    o->Alpha       = 1.0f;
    o->Velocity[0] = -2.0f + (float)(rand() % 6);
    o->Velocity[1] = (float)(rand() % 4);
    o->Velocity[2] = (float)(rand() % 4);
    o->LifeTime    = 20;
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_26()
{
    o->LifeTime = 20;
    Vector(0.f, 0.f, 0.f, o->Angle);
    VectorCopy(o->Position, o->StartPosition);
    if (o->Target != nullptr)
    {
        o->Velocity[0] = (o->Target->Position[0] - o->Position[0]) / 20.f;
        o->Velocity[1] = (o->Target->Position[1] - o->Position[1]) / 20.f;
        o->Velocity[2] = (o->Target->Position[2] - o->Position[2]) / 20.f;
    }
    else
    {
        o->Live = false;
    }

    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_27()
{
    {
        HandleSpark1Variant27();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_28()
{
    {
        HandleSpark1Variant28();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_29()
{
    {
        HandleSpark1Variant29();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_30()
{
    {
        HandleSpark1Variant30();
    }
    return Outcome::Resume;
}
Outcome ParticleBirth::Spark1BySubtype_31()
{
    {
        HandleSpark1Variant31();
    }
    return Outcome::Resume;
}
namespace
{
constexpr std::pair<int, Outcome (ParticleBirth::*)()> variantsSpark1BySubtype[] = {
    {1, &ParticleBirth::Spark1BySubtype_1},   {2, &ParticleBirth::Spark1BySubtype_2},
    {3, &ParticleBirth::Spark1BySubtype_3},   {4, &ParticleBirth::Spark1BySubtype_4},
    {5, &ParticleBirth::Spark1BySubtype_5},   {6, &ParticleBirth::Spark1BySubtype_6},
    {7, &ParticleBirth::Spark1BySubtype_7},   {8, &ParticleBirth::Spark1BySubtype_8},
    {9, &ParticleBirth::Spark1BySubtype_9},   {10, &ParticleBirth::Spark1BySubtype_10},
    {13, &ParticleBirth::Spark1BySubtype_13}, {11, &ParticleBirth::Spark1BySubtype_13},
    {12, &ParticleBirth::Spark1BySubtype_12}, {14, &ParticleBirth::Spark1BySubtype_14},
    {15, &ParticleBirth::Spark1BySubtype_15}, {16, &ParticleBirth::Spark1BySubtype_16},
    {18, &ParticleBirth::Spark1BySubtype_16}, {17, &ParticleBirth::Spark1BySubtype_17},
    {19, &ParticleBirth::Spark1BySubtype_19}, {20, &ParticleBirth::Spark1BySubtype_20},
    {21, &ParticleBirth::Spark1BySubtype_21}, {22, &ParticleBirth::Spark1BySubtype_22},
    {23, &ParticleBirth::Spark1BySubtype_23}, {24, &ParticleBirth::Spark1BySubtype_24},
    {25, &ParticleBirth::Spark1BySubtype_25}, {26, &ParticleBirth::Spark1BySubtype_26},
    {27, &ParticleBirth::Spark1BySubtype_27}, {28, &ParticleBirth::Spark1BySubtype_28},
    {29, &ParticleBirth::Spark1BySubtype_29}, {30, &ParticleBirth::Spark1BySubtype_30},
    {31, &ParticleBirth::Spark1BySubtype_31},
};
}
Outcome ParticleBirth::OnBitmapSpark1()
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

Outcome ParticleBirth::OnBitmapSpark2()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 16;
        o->Scale    = Scale + (float)(rand() % 10 - 5) * 0.03f;
        o->Position[0] += ((float)(rand() % 10 - 5)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 10 - 5)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((float)(rand() % 10 - 5)) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 12;
    }
    else if (o->SubType == 2 || o->SubType == 3)
    {
        o->Scale    = 0.4f;
        o->LifeTime = 16;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFlareRed()
{
    o->LifeTime = 18;
    HandPosition(o);
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSwordForce()
{
    o->LifeTime = 10;
    o->Gravity  = 0.1f;
    o->Rotation = o->Angle[2] + 135.f;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSwordEffectMono()
{
    {
        o->LifeTime = 20;
        o->Scale    = Scale;
    }
    return Outcome::Done;
}
}

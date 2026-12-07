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
Outcome ParticleBirth::OnBitmapWaterfall1()
{
    o->LifeTime    = 30;
    o->Rotation    = (float)(rand() % 360);
    o->Velocity[2] = (float)(-(rand() % 5 + 7));

    Vector(0.2f, 0.2f, 0.2f, o->Light);

    if (o->SubType == 0)
    {
        o->Scale = 1.6f;
    }
    else if (o->SubType == 1)
    {
        o->Scale   = (float)(rand() % 20 + 80) * 0.01f;
        o->TexType = BITMAP_CLOUD + 2;
    }
    else if (o->SubType == 2)
    {
        o->Scale = 1.6f + Scale;
    }
    return Outcome::Done;
}

void ParticleBirth::HandleWaterfall5WhenSubTypeIs7()
{
    o->TexType     = Render::Effects::VisualChance(2) ? BITMAP_WATERFALL_4 : BITMAP_WATERFALL_5;
    o->LifeTime    = 30;
    o->Rotation    = (float)(rand() % 360);
    o->Scale       = (float)(rand() % 50) * 0.05f + Scale;
    o->Velocity[0] = -(rand() % 2 + 1);
    o->Velocity[1] = -(rand() % 2 + 3);
    o->Velocity[2] = (rand() % 3 + 3);
}

void ParticleBirth::HandleWaterfall5WhenSubTypeIs0()
{
    o->LifeTime    = 30;
    o->Rotation    = (float)(rand() % 360);
    o->Scale       = 1.6f;
    o->Velocity[2] = (float)(-(rand() % 5 + 7));

    Vector(0.2f, 0.2f, 0.2f, o->Light);
}

void ParticleBirth::HandleWaterfall5WhenSubTypeIs4()
{
    o->LifeTime = 6;
    o->Gravity  = ((rand() % 100) / 100.f) * 4.f + o->Angle[0] * 1.2f;
    o->Scale    = Scale + (float)(rand() % 6) * 0.20f;
    o->Rotation = (float)(rand() % 360);

    VectorCopy(o->Position, o->StartPosition);
}

Outcome ParticleBirth::OnBitmapWaterfall5()
{
    if (o->SubType == 0)
    {
        HandleWaterfall5WhenSubTypeIs0();
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 20;
        o->Rotation = (float)(rand() % 360);
        o->Scale    = 1.f;
        o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 20;
        o->Rotation = (float)(rand() % 360);
        o->Scale    = 0.5f;
        o->Position[2] += (50.f) * FPS_ANIMATION_FACTOR;
        o->Velocity[2] = (float)((rand() % 5 + 10));
    }
    else if (o->SubType == 3)
    {
        o->LifeTime    = 20;
        o->Rotation    = (float)(rand() % 360);
        o->Scale       = 1.6f;
        o->Velocity[2] = (float)(-(rand() % 5 + 7));
    }
    else if (o->SubType == 4)
    {
        HandleWaterfall5WhenSubTypeIs4();
    }
    else if (o->SubType == 5)
    {
        o->LifeTime    = 30;
        o->Rotation    = (float)(rand() % 360);
        o->Scale       = 1.6f * Scale;
        o->Velocity[2] = (float)(-(rand() % 5 + 10));

        Vector(0.2f, 0.2f, 0.2f, o->Light);
    }
    else if (o->SubType == 6)
    {
        o->LifeTime    = 30;
        o->Rotation    = (float)(rand() % 360);
        o->Scale       = Scale + 0.6f;
        o->Velocity[2] = -(rand() % 5 + 12);

        Vector(0.2f, 0.2f, 0.2f, o->Light);
    }
    else if (o->SubType == 7)
    {
        HandleWaterfall5WhenSubTypeIs7();
    }
    else if (o->SubType == 8)
    {
        o->LifeTime    = 30;
        o->Velocity[2] = rand() % 3 + 1;
        o->Scale += (rand() % 5 + 5) * 0.05f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 9)
    {
        o->LifeTime    = 30;
        o->Rotation    = (float)(rand() % 360);
        o->Scale       = 0.6f + Scale;
        o->Velocity[2] = (float)(-(rand() % 5 + 7));

        Vector(0.2f, 0.2f, 0.2f, o->Light);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::HandleWaterfall2WhenSubTypeIs5()
{
    o->LifeTime    = 40;
    o->Rotation    = (float)(rand() % 360);
    o->Gravity     = (rand() % 2 + 2);
    o->Scale       = (rand() % 6 + 6) * 0.1f + Scale;
    o->Velocity[0] = -(rand() % 2 + 2);
    o->Velocity[1] = -(rand() % 2 + 2);
    o->Velocity[2] = (rand() % 2 + 1);
    o->Position[0] += (rand() % 60 - 30.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 60 - 30.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (rand() % 10) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::OnBitmapWaterfall2()
{
    o->LifeTime = 30;
    o->Rotation = (float)(rand() % 360);

    if (o->SubType == 2)
    {
        o->LifeTime = 40;
        o->Scale    = (rand() % 6 + 6) * 0.1f + Scale;
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = rand() % 50 + 20;
        o->Gravity  = (float)(rand() % 20 + 10);
        o->Scale *= 0.2f;
        VectorCopy(o->Position, o->StartPosition);
    }
    else
        o->Scale = (rand() % 6 + 6) * 0.1f;

    o->Velocity[2] = (float)(-(rand() % 3 + 3));

    if (SceneFlag == CHARACTER_SCENE)
    {
        Vector(0.25f, 0.25f, 0.25f, o->Light);
    }
    else
    {
        Vector(0.4f, 0.4f, 0.4f, o->Light);
    }

    o->Position[0] += (rand() % 20 - 10.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 20 - 10.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;

    if (o->SubType == 1)
    {
        Vector(0.0f, 0.4f, 0.4f, o->Light);
        o->LifeTime    = 50;
        o->Velocity[2] = (float)(-(rand() % 3 + 3));
    }
    if (o->SubType == 3)
    {
        o->TexType = BITMAP_LIGHT + 2;
        VectorCopy(Light, o->Light);
        o->LifeTime    = 12;
        o->Rotation    = (float)(rand() % 360);
        o->Scale       = (rand() % 3 + 3) * 0.18f;
        o->Velocity[2] = 2.0f;

        o->Position[0] += (rand() % 20 - 10.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 20 - 10.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    }
    if (o->SubType == 4)
    {
        o->LifeTime = 70;
        o->Scale    = (rand() % 6 + 6) * 0.1f + Scale;
    }
    if (o->SubType == 5)
    {
        if (const auto result = HandleWaterfall2WhenSubTypeIs5(); result != Outcome::Resume)
            return result;
    }
    if (o->SubType == 11)
    {
        o->LifeTime    = 30;
        o->Velocity[2] = rand() % 5 + 5;
        o->Scale       = (rand() % 10 + 10) * 0.05f * Scale;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs11()
{
    o->LifeTime = 20;
    o->Scale    = Scale + (rand() % 10 - 5) * 0.05f;
    o->Rotation = (float)(rand() % 360);

    vec3_t vAngle, vPos, vPos2;
    Vector(0.f, 5.f, 0.f, vPos);
    float fAngle = o->Angle[2] + (float)(rand() % 90 - 45) + 150;
    Vector(0.f, 0.f, fAngle, vAngle);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(vPos, Matrix, vPos2);
    VectorCopy(vPos2, o->Velocity);

    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs12()
{
    o->Rotation          = (float)(rand() % 360);
    o->LifeTime          = (rand() % 2 - 1) + 5;
    float fIntervalScale = Scale * 0.3f;
    o->Scale += ((float((rand() % 20) - 10) / 2.0f) * ((fIntervalScale / 2.f)) * FPS_ANIMATION_FACTOR);
    o->Position[0] += ((float)(rand() % 20) - 10.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20) - 10.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20) - 10.f) * FPS_ANIMATION_FACTOR;

    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs5OrSubTypeIs6()
{
    o->LifeTime = 20;
    o->Gravity  = ((rand() % 100) / 100.f) * 2.f;
    o->Scale    = (rand() % 10 + 10) * 0.02f + Scale;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (50.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs15()
{
    o->LifeTime = 20;
    o->Gravity  = ((rand() % 100) / 100.f) * 2.f;
    o->Scale    = (rand() % 10 + 10) * 0.02f + Scale;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (50.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs2()
{
    o->LifeTime = 6;
    o->Gravity  = ((rand() % 100) / 100.f) * 4.f + o->Angle[0] * 1.2f;
    o->Scale    = Scale + (float)(rand() % 6) * 0.10f;
    o->Rotation = (float)(rand() % 360);

    VectorCopy(o->Position, o->StartPosition);
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs3()
{
    o->LifeTime    = 60;
    o->Velocity[2] = -1.0f;
    o->Scale *= (rand() % 10 + 15) * 0.02f;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (rand() % 25 - 10.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs7()
{
    o->LifeTime    = 60;
    o->Velocity[2] = (rand() % 4) * 0.1f + 0.8f;
    o->Scale *= (rand() % 10 + 15) * 0.02f;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += (rand() % 18 - 9.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (rand() % 18 - 9.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;

    return Outcome::Resume;
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs10()
{
    o->LifeTime    = 20;
    o->Gravity     = ((rand() % 200) / 100.f) + 2.f;
    o->Scale       = (rand() % 10 + 10) * 0.02f + Scale;
    o->Rotation    = (float)(rand() % 360);
    o->Velocity[0] = -(rand() % 2 + 1);
    o->Velocity[1] = -(rand() % 2 + 2);
}

Outcome ParticleBirth::HandleWaterfall3WhenSubTypeIs13()
{
    o->LifeTime = 30;
    o->Scale    = Scale;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = 2.5f + (float)(rand() % 10) * 0.1f;
    return Outcome::Done;

    return Outcome::Resume;
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs4()
{
    o->LifeTime    = 20;
    o->Velocity[2] = rand() % 5 + 2;
    o->Scale       = (rand() % 10 + 10) * 0.02f + Scale;
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs8()
{
    o->LifeTime    = 30;
    o->Velocity[2] = rand() % 5 + 5;
    o->Scale       = (rand() % 10 + 10) * 0.05f;
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs9()
{
    o->LifeTime    = 30;
    o->Velocity[2] = rand() % 5 + 2;
    o->Scale       = (rand() % 5 + 5) * 0.05f + Scale;
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs14()
{
    o->LifeTime    = 30;
    o->Velocity[2] = rand() % 5 + 5;
    o->Scale       = (rand() % 10 + 10) * 0.05f * Scale;
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs0()
{
    o->LifeTime    = 20;
    o->Velocity[2] = (float)(rand() % 5 + 2);
}

void ParticleBirth::HandleWaterfall3WhenSubTypeIs1()
{
    o->LifeTime    = 10;
    o->Velocity[2] = (float)(rand() % 2 + 2);
}

Outcome ParticleBirth::SetWaterfallSprayProfile()
{
    if (o->SubType == 4)
    {
        HandleWaterfall3WhenSubTypeIs4();
    }
    else if (o->SubType == 5 || o->SubType == 6)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs5OrSubTypeIs6(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 7)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs7(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 8)
    {
        HandleWaterfall3WhenSubTypeIs8();
    }
    else if (o->SubType == 9)
    {
        HandleWaterfall3WhenSubTypeIs9();
    }
    else if (o->SubType == 10)
    {
        HandleWaterfall3WhenSubTypeIs10();
    }
    else if (o->SubType == 11)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs11(); result != Outcome::Resume)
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
    return Outcome::Resume;
}

Outcome ParticleBirth::OnBitmapWaterfall3()
{
    if (o->SubType == 0)
    {
        HandleWaterfall3WhenSubTypeIs0();
    }
    else if (o->SubType == 1)
    {
        HandleWaterfall3WhenSubTypeIs1();
    }
    else if (o->SubType == 2)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs2(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 3)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs3(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 12)
    {
        if (const auto result = HandleWaterfall3WhenSubTypeIs12(); result != Outcome::Resume)
            return result;
    }
#ifdef ASG_ADD_MAP_KARUTAN
    else if (o->SubType == 16)
    {
        o->LifeTime    = 30;
        o->Rotation    = (float)(rand() % 360);
        o->Scale       = 0.6f + Scale;
        o->Velocity[2] = (float)(rand() % 3 + 5);
        return Outcome::Done;
    }
#endif  // ASG_ADD_KARURAN

    o->Rotation = (float)(rand() % 360);
    o->Scale    = (rand() % 10 + 10) * 0.02f;

    if (const auto outcome = SetWaterfallSprayProfile(); outcome != Outcome::Resume)
        return outcome;
    o->Position[0] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 40 - 20.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (rand() % 20 - 10.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapRaklionClouds()
{
    {
        o->Alpha    = 1.f;
        o->LifeTime = 32;
        o->Rotation = (float)(rand() % 360);
    }
    return Outcome::Done;
}
}

// 职责：处理该视觉族的出生或固定步动作。
// 入口：Environment。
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
Outcome ParticleBirth::OnBitmapEffect()
{
    if (o->SubType == 1)
    {
        o->TexType = BITMAP_EXT_LOG_IN + 2;
        o->Scale   = (float)(rand() % 10 + 20) * 0.01f;
        o->Gravity = (float)(rand() % 10 + 20) * 0.05f;
    }
    else if (o->SubType == 2)
    {
        o->Gravity = 0.0f;
        o->Scale   = (float)(rand() % 5 + 12) * 0.1f;
    }
    else if (o->SubType == 3)
    {
        o->TexType = BITMAP_CLUD64;
        o->Scale   = (float)(rand() % 5 + 10) * 0.01f;
        o->Gravity = (float)(rand() % 10 + 20) * 0.05f;
    }
    else if (o->SubType == 0)
    {
        o->Gravity = 0.0f;
        o->Scale   = (float)(rand() % 5 + 20) * 0.1f;
    }
    o->LifeTime = 20 + rand() % 3;
    if (o->SubType == 2)
    {
        o->LifeTime = 40 + rand() % 3;
    }
    o->Position[0] += ((float)(rand() % 50 - 25));
    o->Position[1] += ((float)(rand() % 50 - 25));
    o->Position[2] += ((float)(rand() % 200 - 100) + 250.0f);

    if (o->SubType == 4)
    {
        o->Gravity     = 0.0f;
        o->Scale       = (float)(rand() % 5 + 20) * 0.1f * 1.3f;
        o->Position[0] = Position[0] + (float)(rand() % 80 - 40) * 1.3f;
        o->Scale       = (float)(rand() % 5 + 20) * 0.1f;

        o->Position[0] = Position[0] + (float)(rand() % 80 - 40);
        o->Position[2] -= (100.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        o->TexType = BITMAP_EXT_LOG_IN + 2;
        o->Scale   = (float)(rand() % 10 + 20) * 0.01f * 1.3f;
        o->Gravity = (float)(rand() % 10 + 20) * 0.05f * 1.3f;
        o->Position[2] -= (100.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 6)
    {
        o->Gravity = (float)(rand() % 20 + 80) * 0.1f;
        o->Scale   = (float)(rand() % 5 + 20) * 0.1f;
        o->Position[2] -= (200.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 7)
    {
        o->TexType = BITMAP_EXT_LOG_IN + 2;
        o->Scale   = (float)(rand() % 10 + 20) * 0.01f;
        o->Gravity = (float)(rand() % 20 + 80) * 0.1f;

        o->Position[2] -= (100.f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFlower01()
{
    o->LifeTime = 15 + rand() % 10;
    o->Scale    = (float)(rand() % 8 + 4) * 0.03f;
    Vector(1.f, 1.f, 1.f, o->Light);
    o->Velocity[0] = (float)(rand() % 32 - 16) * 0.1f;
    o->Velocity[1] = (float)(rand() % 32 - 16) * 0.1f;
    o->Velocity[2] = (float)(rand() % 32 - 32) * 0.1f;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapBubble()
{
    switch (o->SubType)
    {
        case 0:
        case 1:
            o->LifeTime = 30 + rand() % 10;
            o->Scale    = (float)(rand() % 6 + 4) * 0.03f;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
        case 2:
            o->LifeTime = 30 + rand() % 10;
            o->Scale    = (float)(rand() % 6 + 4) * 0.03f;
            Vector(1.f, 1.f, 1.f, o->Light);
            PlayBuffer(SOUND_DEATH_BUBBLE);
            break;
        case 3:
            o->LifeTime = 30 + rand() % 10;
            o->Scale    = (float)(rand() % 6 + 4) * 0.03f + Scale;
            o->Gravity  = (float)(rand() % 6 + 4) * 0.03f;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
        case 4:
            o->LifeTime = 30 + rand() % 10;
            o->Scale    = (float)(rand() % 6 + 4) * 0.03f;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
        case 5:
            o->LifeTime = 30 + rand() % 10;
            o->Scale    = (float)(rand() % 6 + 4) * 0.04f;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapLeafTotemgolem()
{
    o->LifeTime = rand() % 10 + 40;
    Vector(0.f, 0.f, 0.f, o->Velocity);
    o->Scale       = (float)(rand() % 20 + 10) * 0.04f;
    o->Rotation    = (float)(rand() % 360);
    o->Gravity     = (rand() % 40 + 30) * -0.05f;
    o->Velocity[0] = rand() % 10 - 5;
    o->Velocity[1] = rand() % 10 - 5;
    o->Velocity[2] = rand() % 5 + 10;
    o->Alpha       = 1.0f;
    return Outcome::Done;
}

Outcome ParticleBirth::HandleLight2WhenSubTypeIs5()
{
    o->TexType = BITMAP_ADV_SMOKE;
    if (o->Target == nullptr || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS ||
        o->Target->BoneTransform == nullptr)
    {
        o->Live = false;
        return Outcome::Done;
    }

    BMD* pModel    = &Models[o->Target->Type];
    int  iNumBones = pModel->NumBones;
    if (iNumBones <= 0)
    {
        o->Live = false;
        return Outcome::Done;
    }

    vec3_t vRelative, p1;
    Vector(0.0f, 0.0f, 0.0f, vRelative);
    pModel->TransformPosition(o->Target->BoneTransform[rand() % iNumBones], vRelative, o->Position, false);
    VectorScale(o->Position, pModel->BodyScale, o->Position);
    VectorAdd(o->Position, o->Target->Position, o->Position);

    o->Velocity[0] = 0;
    o->Velocity[1] = 0;
    o->Velocity[2] = 0;

    o->LifeTime = 21;
    o->Scale    = (float)(rand() % 4 + 8) * 0.01f * FPS_ANIMATION_FACTOR;
    o->Gravity  = (float)(rand() % 1 + 4) * 0.1f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.f, (float)(rand() % 2 + 60) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->TurningForce);

    o->TurningForce[2] += (4.0f) * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)((int)WorldTime % 360);
    o->Alpha    = 1.0f;

    return Outcome::Resume;
}

void ParticleBirth::HandleLight2WhenSubTypeIs6()
{
    o->LifeTime = 21;
    o->Scale    = Scale + (float)(rand() % 4 + 8) * 0.01f;
    o->Gravity  = (float)(rand() % 1 + 1) * 0.1f;

    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    vec3_t p1;
    Vector(0.f, (float)(rand() % 2 + 60) * 0.1f, 0.f, p1);
    VectorRotate(p1, Matrix, o->TurningForce);

    o->TurningForce[2] += (2.0f) * FPS_ANIMATION_FACTOR;
    o->Rotation = (float)((int)WorldTime % 360);
    o->Alpha    = 1.0f;

    o->Velocity[0] = 0;
    o->Velocity[1] = 0;
    o->Velocity[2] = 0;
}

Outcome ParticleBirth::OnBitmapLight2()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 16;
        o->Scale += (float)(rand() % 32 + 48) * 0.01f * FPS_ANIMATION_FACTOR;
        o->Angle[0] = (float)(rand() % 360);
        o->Rotation = (float)((int)WorldTime % 360);
    }
    else if (o->SubType == 1)
    {
        o->TexType  = BITMAP_SMOKE;
        o->LifeTime = 20;
        o->Scale += (float)(rand() % 10 + 10) * 0.01f * FPS_ANIMATION_FACTOR;
        o->Angle[0] = (float)(rand() % 360);
        o->Rotation = (float)((int)WorldTime % 360);
        o->Gravity  = (float)(rand() % 10 + 40) * 0.04f;
        o->Position[1] += (10.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 10;
        o->Scale -= (float)(rand() % 40 + 48) * 0.008f * FPS_ANIMATION_FACTOR;
        o->Angle[0] = (float)(rand() % 360);
        o->Rotation = (float)((int)WorldTime % 360);
        o->Gravity  = 0.0f;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 20;
        o->Scale += (float)(rand() % 32 + 48) * 0.008f * FPS_ANIMATION_FACTOR;
        o->Angle[0] = (float)(rand() % 360);
        o->Rotation = (float)((int)WorldTime % 360);
        VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 16;
        o->Scale += (float)(rand() % 32 + 48) * 0.01f * FPS_ANIMATION_FACTOR;
        o->Angle[0] = (float)(rand() % 360);
        o->Rotation = (float)((int)WorldTime % 360);
    }
    else if (o->SubType == 5)
    {
        if (const auto result = HandleLight2WhenSubTypeIs5(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 6)
    {
        HandleLight2WhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = 18;
        o->Scale    = Scale + (float)(rand() % 4 + 8) * 0.01f;
        o->Gravity  = (float)(rand() % 1 + 1) * 0.1f;

        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        vec3_t p1;
        Vector(0.f, (float)(rand() % 2 + 60) * 0.1f, 0.f, p1);
        VectorRotate(p1, Matrix, o->TurningForce);

        o->TurningForce[2] += (2.0f) * FPS_ANIMATION_FACTOR;
        o->Rotation = (float)((int)WorldTime % 360);
        o->Alpha    = 1.0f;

        o->Velocity[0] = 0;
        o->Velocity[1] = 0;
        o->Velocity[2] = 0;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapBlueBlur()
{
    switch (SubType)
    {
        case 0:
            o->LifeTime = 30;
            o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
            o->Rotation = (float)(rand() % 360);
            o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
            break;
        case 1:
            o->LifeTime = 30;
            o->Scale    = (float)(rand() % 64 + 64) * 0.01f;
            o->Rotation = (float)(rand() % 360);
            o->Gravity  = (float)(rand() % 32 + 60) * 0.1f;
            o->Position[2] -= (45.00f) * FPS_ANIMATION_FACTOR;
            o->TexType = BITMAP_POUNDING_BALL;
            break;
    }
    return Outcome::Done;
}

void ParticleBirth::HandleClud64WhenSubTypeIs9()
{
    if (rand() % 2 != 0)
        o->TexType = BITMAP_SMOKE;
    o->LifeTime          = 40;
    o->Alpha             = 0.5f;
    float fIntervalScale = Scale * 0.1f;
    o->Scale += ((float((rand() % 20) - 10) / 2.0f) * ((fIntervalScale / 2.f))) * FPS_ANIMATION_FACTOR;
    o->Rotation    = (float)(rand() % 360);
    o->Velocity[0] = (float)(rand() % 20 - 10) * 0.03f;
    o->Velocity[1] = (float)(rand() % 20 - 10) * 0.03f;
    o->Velocity[2] = -((1.2f) + ((float)(rand() % 20 - 10) * 0.025f));
    o->Gravity     = 2.f + ((float)(rand() % 20 - 10) * 0.05f);
}

void ParticleBirth::HandleClud64WhenSubTypeIs0OrSubTypeIs2()
{
    if (rand() % 4 != 0)
        o->TexType = BITMAP_SMOKE;

    o->LifeTime = 40;
    o->Scale    = (float)(rand() % 20 + 250) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (20.f) * FPS_ANIMATION_FACTOR;
    o->Gravity = (float)(rand() % 10 + 5) * 0.1f;
}

void ParticleBirth::HandleClud64WhenSubTypeIs11()
{
    if (rand() % 4 != 0)
        o->TexType = BITMAP_SMOKE;

    o->LifeTime = 30;
    o->Scale    = Scale;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Gravity = -1.5f;
}

void ParticleBirth::HandleClud64WhenSubTypeIs3()
{
    if (rand() % 2 != 0)
        o->TexType = BITMAP_SMOKE;
    o->LifeTime = 50;
    o->Scale    = Scale + (float)(rand() % 10 + 10) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (20.f) * FPS_ANIMATION_FACTOR;
    o->Gravity = (float)(rand() % 10 + 5) * 0.1f;
}

void ParticleBirth::HandleClud64WhenSubTypeIs4()
{
    if (rand() % 2 != 0)
        o->TexType = BITMAP_SMOKE;
    o->LifeTime = 4;
    o->Scale    = Scale + (float)(rand() % 10 + 10) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (20.f) * FPS_ANIMATION_FACTOR;
    o->Gravity = (float)(rand() % 10 + 5) * 0.1f;
}

void ParticleBirth::HandleClud64WhenSubTypeIs5()
{
    if (rand() % 2 != 0)
        o->TexType = BITMAP_SMOKE;
    o->LifeTime = 50;
    o->Scale    = Scale + (float)(rand() % 10 + 10) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    o->Position[0] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 20 - 10)) * FPS_ANIMATION_FACTOR;
    o->Position[2] -= (20.f) * FPS_ANIMATION_FACTOR;
    o->Gravity = (float)(rand() % 10 + 5) * 0.1f;
}

void ParticleBirth::HandleClud64WhenSubTypeIs10()
{
    o->Position[0] += ((rand() % 10 - 5) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((rand() % 10 - 5) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((rand() % 10 - 5) * 0.2f) * FPS_ANIMATION_FACTOR;
    o->LifeTime = (rand() % 28 + 4);
    Vector(0.f, 0.f, 0.f, o->Velocity);
    o->Scale    = (float)(rand() % 5 + 70) * 0.016f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = (rand() % 5 + 10) * 0.01f;
    VectorCopy(o->Target->Position, o->StartPosition);
}

Outcome ParticleBirth::OnBitmapClud64()
{
    {
        if (o->SubType == 0 || o->SubType == 2)
        {
            HandleClud64WhenSubTypeIs0OrSubTypeIs2();
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 12;
            o->Scale += (float)(rand() % 30) * 0.01f * FPS_ANIMATION_FACTOR;
            o->Rotation = (float)(rand() % 360);
            o->Position[2] += (30.0f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 3)
        {
            HandleClud64WhenSubTypeIs3();
        }
        else if (o->SubType == 4)
        {
            HandleClud64WhenSubTypeIs4();
        }
        else if (o->SubType == 5)
        {
            HandleClud64WhenSubTypeIs5();
        }
        else if (o->SubType == 6)  // ◎
        {
            o->LifeTime = 25;
            o->Scale    = (float)(rand() % 8 + 50) * 0.01f * Scale;
            o->Rotation = (float)(rand() % 360);
            o->Gravity  = (float)(rand() % 10 + 35) * 0.1f;
            o->Alpha    = 0;
            VectorCopy(Light, o->TurningForce);
            Vector(0, 0, 0, o->Light);
            VectorCopy(o->Target != nullptr ? o->Target->Position : o->Position, o->StartPosition);
        }
        else if (o->SubType == 7)
        {
            o->LifeTime    = 40;
            o->Velocity[0] = (float)(rand() % 20 - 10) * 0.1f;
            o->Velocity[1] = (float)(rand() % 20 - 10) * 0.1f;
            //o->Velocity[2] = (float)(rand()%20-10)*0.2f;
            o->Position[2] += (80.0f) * FPS_ANIMATION_FACTOR;
            o->Gravity = 0;
            o->Alpha   = 0.5f;
        }
        else if (o->SubType == 8)
        {
            o->LifeTime    = 20;
            o->Velocity[0] = (float)(rand() % 20 - 10) * 0.1f;
            o->Velocity[1] = (float)(rand() % 20 - 10) * 0.1f;
            //o->Velocity[2] = (float)(rand()%20-10)*0.2f;
            o->Position[2] += (80.0f) * FPS_ANIMATION_FACTOR;
            o->Gravity = 0;
            o->Alpha   = 0.5f;
        }
        else if (o->SubType == 9)
        {
            HandleClud64WhenSubTypeIs9();
        }
        else if (o->SubType == 10)  // BITMAP_FIRE_CURSEDLICH o->SubType == 1과 비슷.
        {
            HandleClud64WhenSubTypeIs10();
        }
        else if (o->SubType == 11)
        {
            HandleClud64WhenSubTypeIs11();
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapLight3()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = rand() % 10 + 140;
            o->Gravity  = rand() % 10 + 5.0f;
            o->Scale    = (rand() % 20 + 20.f) / 100.f * Scale;
            o->Position[0] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            o->Scale            = 0.1f;
            o->StartPosition[0] = o->Scale;
            o->LifeTime         = rand() % 10 + 20;
            o->Position[0] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;

            o->Gravity = 1.0f;

            o->Angle[0] = (float)(rand() % 360);
            o->Angle[1] = (float)(rand() % 360);
            o->Angle[2] = (float)(rand() % 360);
            AngleMatrix(o->Angle, Matrix);
            Vector(0.5f, 0.5f, 0.5f, p);
            VectorScale(p, 0.8f, p);
            VectorRotate(p, Matrix, o->Velocity);

            o->Rotation = rand() % 20 - 10;
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapLight1()
{
    o->LifeTime = 20 + rand() % 8;
    if (o->SubType == 1)
    {
        o->LifeTime = 5;
        o->Angle[0] = -2 + (float)(rand() % 4);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 19;
        o->Position[1] += (-30.0f + (float)(rand() % 60)) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 7;
        o->TexType  = BITMAP_SHINY + 1;
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 4;
        o->Rotation = -360.0f + (float)(rand() % 180);
        o->TexType  = BITMAP_SHINY + 1;
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 3;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapExplotionMono()
{
    o->LifeTime = 20;
    o->Scale    = Scale;
    if (o->SubType == 2)
    {
        o->LifeTime = 30;
    }

    {
        if (o->SubType == 10)
        {
            PlayBuffer(SOUND_MOONRABBIT_EXPLOSION);
        }
        else
        {
            if (SceneFlag != LOG_IN_SCENE)
                PlayBuffer(SOUND_EXPLOTION01);
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapExplotion1()
{
    o->LifeTime = 12;
    o->Scale    = Scale;
    PlayBuffer(SOUND_EXPLOTION01);
    return Outcome::Done;
}

void ParticleBirth::HandleShinyWhenSubTypeIs7()
{
    o->Scale            = 0.1f;  //(float)(rand()%5)/6.0f+0.5f;
    o->StartPosition[0] = o->Scale;
    o->LifeTime         = rand() % 10 + 20;
    o->Position[0] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
    o->Position[1] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
    o->Position[2] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;

    o->Gravity = 1.0f;

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(0.5f, 0.5f, 0.5f, p);
    VectorScale(p, 0.8f, p);
    VectorRotate(p, Matrix, o->Velocity);

    o->Rotation = rand() % 20 - 10;
}

void ParticleBirth::HandleShinyWhenSubTypeIs6()
{
    o->Scale            = (float)(rand() % 5) / 10.0f + 0.5f;
    o->StartPosition[0] = o->Scale;
    o->LifeTime         = rand() % 10 + 60;
    o->Gravity          = 20.0f;

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(1, 1, 1, p);
    VectorScale(p, 8.0f, p);
    VectorRotate(p, Matrix, o->Velocity);

    o->Rotation = rand() % 20 - 10;
}

void ParticleBirth::HandleShinyWhenSubTypeIs9()
{
    o->Scale            = (float)(rand() % 5) / 10.0f + 0.5f;
    o->StartPosition[0] = o->Scale;
    o->LifeTime         = rand() % 10 + 60;
    o->Gravity          = 20.0f;

    o->Angle[0] = (float)(rand() % 360);
    o->Angle[1] = (float)(rand() % 360);
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    Vector(1, 1, 1, p);
    VectorScale(p, 8.0f, p);
    VectorRotate(p, Matrix, o->Velocity);

    o->Rotation = rand() % 20 - 10;
}

Outcome ParticleBirth::OnBitmapShiny()
{
    o->LifeTime = 18;
    o->Angle[0] = 45.f;
    if (o->SubType == 2)
    {
        o->LifeTime = 25;
        o->Rotation = (float)(rand() % 360);

        o->Velocity[0] = -0.1f;
        o->Velocity[1] = -0.5f;
        o->Velocity[2] = -1.f;
    }
    else if (o->SubType == 3)
    {
        o->Alpha       = 1.0f;
        o->Velocity[0] = -4.0f + (float)(rand() % 8);
        o->Velocity[1] = (float)(rand() % 4);
        o->Velocity[2] = (float)(rand() % 4);
        o->LifeTime    = 30;
        o->Scale       = (float)(rand() % 10) / 20.0f + 0.5f;
    }
    else if (o->SubType == 4)
    {
        o->Scale    = Scale + (rand() % 10) * 0.02f;
        o->LifeTime = rand() % 10 + 15;
        o->Angle[2] = (float)(rand() % 360);
        AngleMatrix(o->Angle, Matrix);
        o->Gravity = (float)(rand() % 10 + 10);
        Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
        VectorScale(p, 2.0f, p);
        VectorRotate(p, Matrix, o->Velocity);
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = rand() % 10 + 10;
        o->Scale += (rand() % 10) * 0.02f * FPS_ANIMATION_FACTOR;
        o->Position[0] += ((float)(rand() % 10 - 5)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 10 - 5)) * FPS_ANIMATION_FACTOR;
        o->Gravity = -(float)(rand() % 10) * 0.3f;
    }
    else if (o->SubType == 6)
    {
        HandleShinyWhenSubTypeIs6();
    }
    else if (o->SubType == 7)
    {
        HandleShinyWhenSubTypeIs7();
    }
    else if (o->SubType == 8)
    {
        o->Scale            = (float)(rand() % 5) / 10.0f + 0.5f;
        o->StartPosition[0] = o->Scale;
        o->LifeTime         = rand() % 10 + 40;
        o->Gravity          = 20.0f;
        Vector(0, 0, 1.0f, o->Velocity);

        o->Rotation = rand() % 20 - 10;
    }
    else if (o->SubType == 9)
    {
        HandleShinyWhenSubTypeIs9();
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapShiny1()
{
    if (o->SubType == 5)
    {
        o->LifeTime = 14;

        o->Rotation = (float)(rand() % 360);
        o->Gravity  = 0.0f;
        Vector(0.f, 0.f, 0.f, o->Velocity);
    }
    else
    {
        o->LifeTime = 36;
        o->Angle[0] = 45.f;
        if (o->SubType != 99)
        {
            HandPosition(o);
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapShiny2()
{
    o->LifeTime = 18;
    HandPosition(o);
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapShiny4()
{
    o->LifeTime = 20;
    if (o->SubType == 1)
    {
        o->LifeTime = 15;
        o->Gravity  = 0.f;
        o->Rotation = (float)(rand() % 360);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 8;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapShiny6()
{
    if (o->SubType == 0)
    {
        o->Alpha = 1.0f;
        o->Position[0] += (-5.0f + (float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (-5.0f + (float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (-5.0f + (float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
        o->LifeTime = 30;
        o->Gravity  = 1.3f;
        o->Scale += (float)(rand() % 3) / 10.0f * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        o->Alpha    = 1.0f;
        o->LifeTime = rand() % 3 + 10;
        o->Scale    = 0.3f;

        o->Position[0] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((float)(rand() % 50 - 25)) * FPS_ANIMATION_FACTOR;
        o->Rotation = rand() % 20 - 10;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapPinLight()
{
    o->Alpha = 1.0f;

    {
        o->Position[0] += (-5.0f + (float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (-5.0f + (float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (-5.0f + (float)(rand() % 10)) * FPS_ANIMATION_FACTOR;
    }
    o->LifeTime = 30;
    o->Gravity  = 10.0f;
    o->Scale += (float)((rand() % 5) / 10.0f) * FPS_ANIMATION_FACTOR;
    if (o->SubType == 2)
    {
        o->Gravity = -5.0f;
    }
    else if (o->SubType == 3)
    {
        o->Gravity  = -5.0f;
        o->TexType  = BITMAP_SHINY + 6;
        o->Rotation = rand() % 360;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapSnowEffect1()
{
    o->Scale    = Scale + (rand() % 10) * 0.02f;
    o->LifeTime = rand() % 10 + 30;
    o->Angle[2] = (float)(rand() % 360);
    AngleMatrix(o->Angle, Matrix);
    o->Gravity = (float)(rand() % 10 + 20);
    Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
    VectorScale(p, 1.5f, p);
    VectorRotate(p, Matrix, o->Velocity);
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapDsEffect()
{
    o->Scale    = Scale + (rand() % 10) * 0.02f;
    o->LifeTime = 100;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapBlood()
{
    o->LifeTime = 12;
    o->Scale    = (float)(rand() % 4 + 8) * 0.05f;
    o->Angle[0] = (float)(rand() % 360);

    AngleMatrix(Angle, Matrix);
    Vector(0.f, -(float)(rand() % 16 + 8), (float)(rand() % 6 - 3), p);
    VectorRotate(p, Matrix, o->Velocity);
    if (o->Type == BITMAP_BLOOD + 1)
    {
        Vector(0.1f, 0.f, 0.f, o->Light);
    }
    return Outcome::Done;
}

void ParticleBirth::HandleLightWhenSubTypeIs15()
{
    o->LifeTime = rand() % 10 + 100;
    o->Gravity  = rand() % 3 + 2.f;
    o->Scale    = (rand() % 20 + 20.f) / 100.f * Scale;
    VectorCopy(Position, o->StartPosition);
    o->StartPosition[2] = 0;
    VectorCopy(Light, o->TurningForce);
    o->Alpha = 0;
}

void ParticleBirth::HandleLightWhenSubTypeIs4()
{
    o->LifeTime = 10;
    o->Gravity  = 0.f;
    o->Rotation = Scale;
    o->Scale    = 2.f;
}

void ParticleBirth::HandleLightWhen0IsSubTypeOr8IsSubType()
{
    o->LifeTime = rand() % 10 + 10;
    o->Gravity  = rand() % 10 + 10.f;
    o->Scale    = (rand() % 50 + 50.f) / 100.f * Scale;
}

void ParticleBirth::HandleLightWhenSubTypeIs7()
{
    o->LifeTime = rand() % 10 + 30;
    o->Gravity  = rand() % 10 + 10.f;
    o->Scale    = (rand() % 15 + 30.f) / 100.f * Scale;
}

void ParticleBirth::HandleLightWhen6IsSubType()
{
    o->LifeTime = rand() % 10 + 10;
    o->Gravity  = rand() % 10 + 10.f;
    o->Scale    = (rand() % 50 + 50.f) / 100.f * Scale;
}

void ParticleBirth::HandleLightWhen2IsSubType()
{
    o->LifeTime = rand() % 10 + 10;
    o->Gravity  = rand() % 10 + 10.f;
    o->Scale    = (rand() % 50 + 50.f) / 100.f * Scale;
}

void ParticleBirth::HandleLightWhenSubTypeIs11()
{
    o->LifeTime = rand() % 10 + 130;
    o->Gravity  = rand() % 2 + 2.f;
    o->Scale    = (rand() % 20 + 20.f) / 100.f * Scale;
}

Outcome ParticleBirth::OnBitmapLight()
{
    if (0 == o->SubType || 8 == o->SubType)
    {
        HandleLightWhen0IsSubTypeOr8IsSubType();
    }
    else if (o->SubType == 9)
    {
        o->LifeTime = 40 * o->Scale;
    }
    else if (o->SubType == 7)
    {
        HandleLightWhenSubTypeIs7();
    }
    else if (6 == o->SubType)
    {
        HandleLightWhen6IsSubType();
    }
    else if (1 == o->SubType)
    {
        o->LifeTime = 50;
    }
    else if (2 == o->SubType)
    {
        HandleLightWhen2IsSubType();
    }
    else if (3 == o->SubType)
    {
        o->LifeTime = 10;
    }
    else if (o->SubType == 4)
    {
        HandleLightWhenSubTypeIs4();
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 50;
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = 2;
    }
    else if (o->SubType == 10)
    {
        o->LifeTime = 100;
        o->Scale    = Scale + (rand() % 10) * 0.02f;
    }
    else if (o->SubType == 11)
    {
        HandleLightWhenSubTypeIs11();
    }
    else if (o->SubType == 12)
    {
        o->LifeTime = rand() % 10 + 100;
        o->Gravity  = rand() % 2 + 2.f;
        o->Scale    = (rand() % 20 + 20.f) / 100.f * Scale;
    }
    else if (o->SubType == 13)
    {
        o->LifeTime = rand() % 10 + 100;
        o->Gravity  = rand() % 2 + 2.f;
        o->Scale    = (rand() % 20 + 20.f) / 100.f * Scale;
    }
    else if (o->SubType == 14)
    {
        o->LifeTime = 50;
        o->Scale    = Scale + (rand() % 10) * 0.02f;
    }
    else if (o->SubType == 15)
    {
        HandleLightWhenSubTypeIs15();
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapPoundingBall()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 24;
        Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
        o->Scale    = (float)(rand() % 128 + 128) * 0.01f;
        o->Rotation = (float)(rand() % 360);

        Vector(0.5f, 0.5f, 0.5f, o->Light);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 15;
        Vector(0.f, -(float)(rand() % 16 + 32) * 0.1f, 0.f, o->Velocity);
        o->Scale    = (float)(rand() % 128 + 128) * 0.01f;
        o->Rotation = (float)(rand() % 360);

        Vector(0.5f, 0.5f, 0.5f, o->Light);
    }
    else if (o->SubType == 2)
    {
        o->LifeTime = 20;

        o->Scale    = (float)(rand() % 128 + 80) * 0.009f;
        o->Rotation = (float)(rand() % 360);
        o->Gravity  = 0.0f;
        Vector(0.f, 0.f, 0.f, o->Velocity);
        Vector(0.5f, 0.5f, 0.5f, o->Light);
    }
    else if (o->SubType == 3)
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

Outcome ParticleBirth::OnBitmapHole()
{
    o->LifeTime = 30;
    o->Rotation = (float)(rand() % 360);
    Vector(0.1f, 0.1f, 0.1f, o->Light);
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapPlus()
{
    o->LifeTime = 20;
    o->Scale    = Scale;
    o->Position[0] += (rand() % 30 - 15.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 30 - 15.f) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (240.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapCursedtempleEffectMasker()
{
    {
        o->LifeTime = 30;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapAgAdditionEffect()
{
    if (!InitializeAgAdditionParticle(o, Light))
        return Outcome::Stop;
    return Outcome::Done;
}
}

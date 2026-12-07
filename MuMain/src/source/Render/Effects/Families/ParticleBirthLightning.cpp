// 职责：处理该视觉族的出生或固定步动作。
// 入口：Lightning。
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
Outcome ParticleBirth::OnBitmapLightning1()
{
    switch (o->SubType)
    {
        case 0:
            o->Scale = 0.15f;
            break;
        case 4:
            o->Scale = 0.25f;
            break;
        case 1:
            o->LifeTime = 10;
            o->Scale    = 0.f;
            break;
        case 2:
            o->LifeTime = 20;
            o->Scale    = 1.f;
            break;
        case 3:
            o->LifeTime = 1;
            o->Scale    = Scale;
            break;
        case 5:
            o->Scale = Scale;
            break;
    }

    if (o->SubType == 4)
    {
        VectorCopy(Light, o->Light);
    }
    else if (o->SubType == 5)
    {
        VectorCopy(Light, o->Light);
    }
    else
    {
        Vector(Light[0] + 0.5f, Light[1] + 0.5f, Light[2] + 0.5f, o->Light);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapLightning()
{
    o->LifeTime = 10;
    o->Scale    = 1.8f;
    o->Angle[0] = 30.f;
    Vector((float)(rand() % 4 + 6) * 0.1f, (float)(rand() % 4 + 6) * 0.1f, (float)(rand() % 4 + 6) * 0.1f, o->Light);
    o->Position[2] += (260.f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapChromeEnergy2()
{
    o->LifeTime = 8;
    Vector(0.f, 0.f, 0.f, o->Velocity);
    o->Scale    = Scale * (float)(rand() % 64 + 128) * 0.01f;
    o->Rotation = (float)(rand() % 360);
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapEnergy()
{
    //thunder energy
    o->Scale    = Scale * (float)(rand() % 8 + 6) * 0.1f;
    o->Rotation = (float)(rand() % 360);
    o->Gravity  = 20.f;

    if (o->SubType == 1)
    {
        o->LifeTime = 10;
        Vector(0.5f, 0.5f, 0.5f, o->Light);
    }
    else if (o->SubType == 2)
    {
        o->TexType  = BITMAP_MAGIC + 1;
        o->LifeTime = 10;
        o->Scale    = 0.3f + Scale * (float)(rand() % 8 + 6) * 0.1f;
        VectorCopy(o->Light, Light);
        o->Rotation = 0;
        o->Gravity  = 0;
    }
    // ChainLighting
    else if (o->SubType == 3 || o->SubType == 4 || o->SubType == 5)
    {
        o->LifeTime = 25;
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = 20;
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = 5;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapTwintailWater()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 50 + rand() % 10;
            o->Scale    = (float)(rand() % 32 + 140) * 0.01f;
            o->Position[0] += ((float)(rand() % 120 - 60)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 100 - 50)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((float)(rand() % 100)) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 20 + rand() % 10;
            o->Scale    = (float)(rand() % 32 + 50) * 0.01f;
            o->Position[0] += ((float)(rand() % 80 - 40)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 80 - 40)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((float)(rand() % 80)) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 60 + rand() % 10;
            o->Scale    = (float)(rand() % 32 + 50) * 0.02f;
            o->Position[0] += ((float)(rand() % 40 - 20)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((float)(rand() % 40 - 20)) * FPS_ANIMATION_FACTOR;
            o->Position[2] += ((float)(rand() % 40)) * FPS_ANIMATION_FACTOR;
        }
        o->Angle[0] = (float)(rand() % 360);
        o->Angle[2] = (float)(rand() % 360);
        o->Gravity  = (float)(rand() % 10 + 20) * 0.1f;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapLightningMega1()
{
    {
        switch (o->SubType)
        {
            case 0: {
                o->LifeTime = 5;
                o->Rotation = (float)(rand() % 360);
                o->Gravity  = 0;
                o->Alpha    = 1.0f;
                VectorCopy(Light, o->TurningForce);
                Vector(0, 0, 0, o->Light);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapShockWave()
{
    if (o->SubType == 3)
    {
        o->LifeTime = 7;
    }
    else if (o->SubType == 0)
    {
        o->LifeTime = 7;
        o->Scale    = Scale;
        VectorCopy(Light, o->Light);
    }
    if (o->SubType == 4)
    {
        o->Alpha    = 1.0f;
        o->LifeTime = 7;
        o->Scale    = Scale;
        o->Gravity  = 6.f;
        VectorCopy(Light, o->Light);
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapChrome2()
{
    {
        o->LifeTime = rand() % 5 + 5;
        o->Rotation = rand() % 360;

        VectorCopy(Position, o->StartPosition);
        o->Scale *= 1.0f + (rand() % 10) * 0.03f;
        // 					o->StartPosition[2] = 0;
    }
    return Outcome::Done;
}
}

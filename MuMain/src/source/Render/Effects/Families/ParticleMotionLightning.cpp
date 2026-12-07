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
#include "ParticleMotion.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
Outcome ParticleMotion::OnBitmapLightning1()
{
    {
        auto lifeTime = std::max<int>(0, o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Rotation   = (float)((int)WorldTime % 1000) * 0.001f;
        Luminosity    = (float)(lifeTime) / 10.f;
        Vector(Luminosity * 0.5f, Luminosity * 1.f, Luminosity * 0.8f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 3, PrimaryTerrainLight);
        if (o->SubType == 2)
        {
            o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
            Vector(Luminosity * 0.5f, Luminosity * 1.f, Luminosity * 0.8f, o->Light);
            VectorCopy(o->Target->Position, o->Position);
            o->Position[2] += 80.f * FPS_ANIMATION_FACTOR;
        }
        return Outcome::Done;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapLightning()
{
    o->Frame   = rand() % 4;
    Luminosity = (float)(o->LifeTime) / 5.f;
    Vector(Luminosity * 1.f, Luminosity * 1.f, Luminosity * 1.f, o->Light);
    Vector(-Luminosity * 0.6f, -Luminosity * 0.6f, -Luminosity * 0.6f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 6, PrimaryTerrainLight);
    Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 1.f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapChromeEnergy2()
{
    o->Gravity = 0.0f;
    Luminosity = (float)(o->LifeTime) / 24.f;
    o->Scale -= 0.04f * FPS_ANIMATION_FACTOR;
    o->Rotation += (5) * FPS_ANIMATION_FACTOR;
    o->Frame = (23 - o->LifeTime) / 6;
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapEnergy()
{
    {
        o->Rotation += (o->Gravity) * FPS_ANIMATION_FACTOR;

        if (o->SubType == 1)
        {
            o->Light[1] = o->Light[2] = o->Light[0] = o->LifeTime / 15.f;
            o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
        }
        else if (o->SubType == 2)
        {
            o->Light[0] -= (0.01f) * FPS_ANIMATION_FACTOR;
            o->Light[1] -= (0.01f) * FPS_ANIMATION_FACTOR;
            o->Light[2] -= (0.01f) * FPS_ANIMATION_FACTOR;
        }
        // ChainLighting
        else if (o->SubType == 3 || o->SubType == 4 || o->SubType == 5)
        {
            if (o->Target == nullptr || !o->Target->Live || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS)
            {
                o->Live = false;
                return Outcome::Done;
            }

            BMD*   pModel = &Models[o->Target->Type];
            vec3_t vRelativePos, vPos;
            Vector(0.f, 0.f, 0.f, vRelativePos);

            if (o->SubType == 3)
            {
                if (o->Target->BoneTransform != nullptr && pModel->NumBones > 37)
                {
                    pModel->TransformPosition(o->Target->BoneTransform[37], vRelativePos, vPos, true);
                    VectorCopy(vPos, o->Position);
                }
                else
                {
                    VectorCopy(o->Target->Position, o->Position);
                }
            }
            else if (o->SubType == 4)
            {
                if (o->Target->BoneTransform != nullptr && pModel->NumBones > 28)
                {
                    pModel->TransformPosition(o->Target->BoneTransform[28], vRelativePos, vPos, true);
                    VectorCopy(vPos, o->Position);
                }
                else
                {
                    VectorCopy(o->Target->Position, o->Position);
                }
            }
            else if (o->SubType == 5)
            {
                VectorCopy(o->Target->Position, o->Position);
                o->Position[2] += (80.f) * FPS_ANIMATION_FACTOR;
            }

            o->Light[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
        }
        else if (o->SubType == 7)
        {
            VectorScale(o->Light, powf(0.97f, FPS_ANIMATION_FACTOR), o->Light);
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapTwintailWater()
{
    {
        if (o->SubType == 0 || o->SubType == 1)
        {
            o->Scale -= FPS_ANIMATION_FACTOR * 0.013f;
        }
        else if (o->SubType == 2)
        {
            o->Scale -= FPS_ANIMATION_FACTOR * 0.026f;
        }

        o->Position[2] += o->Gravity * FPS_ANIMATION_FACTOR;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.05f;
        o->Light[0] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapLightningMega1()
{
    {
        switch (o->SubType)
        {
            case 0: {
                o->Alpha -= FPS_ANIMATION_FACTOR * 0.15f;

                if (o->Alpha < 0.1f)
                {
                    o->Live = false;
                }
                Luminosity = o->Alpha;
                Vector(o->TurningForce[0] * Luminosity, o->TurningForce[1] * Luminosity,
                       o->TurningForce[2] * Luminosity, o->Light);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapShockWave()
{
    {
        if (o->SubType == 3)
        {
            o->Light[0] *= powf(1.0f / (1.8f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.8f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.8f), FPS_ANIMATION_FACTOR);
            o->Scale += FPS_ANIMATION_FACTOR * 0.3f;
        }
        else if (o->SubType == 0)
        {
            o->Light[0] *= powf(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.5f), FPS_ANIMATION_FACTOR);
            o->Scale += FPS_ANIMATION_FACTOR * 0.8f;
        }
        if (o->SubType == 4)
        {
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
            if (o->Alpha <= 0.0f)
                o->Live = false;
            o->Light[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.03f), FPS_ANIMATION_FACTOR);
            o->Scale += (o->Gravity * 0.015f) * FPS_ANIMATION_FACTOR;
            o->Gravity += (2.4f) * FPS_ANIMATION_FACTOR;
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapChrome2()
{
    {
        if (o->Scale > 0)
            o->Scale -= FPS_ANIMATION_FACTOR * 0.1f;
        else
            o->Scale = 0;

        o->Rotation += (1.0f) * FPS_ANIMATION_FACTOR;
        o->Alpha -= FPS_ANIMATION_FACTOR * 0.05f;
        if (o->Target != NULL)
        {
            o->Position[0] = o->Target->Position[0] - o->StartPosition[0];
            o->Position[1] = o->Target->Position[1] - o->StartPosition[1];
            o->Position[2] = o->Target->Position[2] - o->StartPosition[2];
        }
    }
    return Outcome::Done;
}
}

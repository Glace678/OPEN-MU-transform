// 职责：处理该视觉族的出生或固定步动作。
// 入口：AuraAndBuff。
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
Outcome ParticleMotion::OnBitmapGmAurora()
{
    {
        Luminosity = (float)(o->LifeTime) / 8.f * 0.04f;
        o->Light[0] -= (Luminosity)*FPS_ANIMATION_FACTOR;
        o->Light[1] -= (Luminosity)*FPS_ANIMATION_FACTOR;
        o->Light[2] -= (Luminosity)*FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapMagic1()
{
    {
        o->Light[0] *= powf(0.9f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= powf(0.9f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= powf(0.9f, FPS_ANIMATION_FACTOR);
        o->Scale += FPS_ANIMATION_FACTOR * 0.1f;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapRainCircle()
{
    if (o->LifeTime <= 0)
        o->Live = false;
    if (o->SubType == 1)
    {
        o->Scale += o->Gravity * FPS_ANIMATION_FACTOR;
    }
    else
    {
        o->Scale += FPS_ANIMATION_FACTOR * 0.03f;
    }
    if (M34CryWolf1st::IsCyrWolf1st() == true)
    {
        Vector(1.0f, 1.0f, 0.7f, o->Light);
    }
    else
    {
        if (o->SubType == 2)
        {
            Vector(0.03f, 0.03f, 0.03f, Light);
            VectorSubtractScaled(o->Light, Light, o->Light, FPS_ANIMATION_FACTOR);
        }
        else
        {
            Vector(0.05f, 0.05f, 0.05f, Light);
            VectorSubtractScaled(o->Light, Light, o->Light, FPS_ANIMATION_FACTOR);
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapMagic()
{
    if (o->SubType == 0)
    {
        o->Scale -= 0.05f * FPS_ANIMATION_FACTOR;

        o->Light[0] -= (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[1] -= (0.01f) * FPS_ANIMATION_FACTOR;
        o->Light[2] -= (0.01f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapOrora()
{
    {
        if (o->Target == nullptr || !o->Target->Live || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS)
        {
            o->Live = false;
            return Outcome::Done;
        }
        float  fScale = 0.0f, fLight = 1.0f;
        BMD*   pModel = &Models[o->Target->Type];
        vec3_t vRelativePos, vPos;
        Vector(0.f, 0.f, 0.f, vRelativePos);
        VectorCopy(o->Position, vPos);

        switch (o->SubType)
        {
            case 0:
                fScale = 0.01f;
                fLight = 1.05f;
                o->Rotation += (5.f) * FPS_ANIMATION_FACTOR;
                pModel->TransformByObjectBone(vPos, o->Target, 37);
                break;
            case 1:
                fScale = 0.01f;
                fLight = 1.05f;
                o->Rotation -= (5.f) * FPS_ANIMATION_FACTOR;
                pModel->TransformByObjectBone(vPos, o->Target, 28);
                break;
            case 2:
                fScale = 0.04f;

                fLight = 1.33f;
                o->Rotation += (20.f) * FPS_ANIMATION_FACTOR;
                pModel->TransformByObjectBone(vPos, o->Target, 37);
                break;
            case 3:
                fScale = 0.04f;

                fLight = 1.33f;
                o->Rotation -= (20.f) * FPS_ANIMATION_FACTOR;
                pModel->TransformByObjectBone(vPos, o->Target, 28);
                break;
        }

        VectorCopy(vPos, o->Position);
        o->Scale += fScale * FPS_ANIMATION_FACTOR;
        if (o->Scale >= 0.8f)
        {
            o->Light[0] *= powf(1.0f / (fLight), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (fLight), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (fLight), FPS_ANIMATION_FACTOR);
        }
    }
    return Outcome::Done;
}
}

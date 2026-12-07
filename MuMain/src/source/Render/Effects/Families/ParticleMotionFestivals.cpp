// 职责：处理该视觉族的出生或固定步动作。
// 入口：Festivals。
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
Outcome ParticleMotion::OnBitmapCherryblossomEventPetal()
{
    {
        if (o->SubType == 0)
        {
            o->Rotation = (float)(rand() % 360);
            o->Scale    = sinf(o->LifeTime * (Q_PI / 180.f));
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;
            if (o->Alpha <= 0.0f)
                o->Live = false;
        }
        else if (o->SubType == 1)
        {
            if ((int)o->LifeTime == 69)
            {
                o->Velocity[0] -= (1.f) * FPS_ANIMATION_FACTOR;
                o->Velocity[1] -= (1.f) * FPS_ANIMATION_FACTOR;
                o->Velocity[2] -= (1.f) * FPS_ANIMATION_FACTOR;
            }

            o->Light[0] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= powf(1.0f / (1.01f), FPS_ANIMATION_FACTOR);

            o->Alpha -= FPS_ANIMATION_FACTOR * 0.001f;

            if (o->Alpha <= 0.0f)
                o->Live = false;
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapCherryblossomEventFlower()
{
    {
        if (o->SubType == 0)
        {
            o->Scale = sinf(o->LifeTime * (Q_PI / 180.f));
            o->Alpha -= FPS_ANIMATION_FACTOR * 0.002f;
            if (o->Alpha <= 0.0f)
                o->Live = false;

            o->Position[2] += ((o->Gravity * 0.5f)) * FPS_ANIMATION_FACTOR;
            o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

            o->Rotation = (float)(rand() % 360);

            Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
            if (o->Position[2] < Height + 3.f)
            {
                o->Position[2] = Height + 3.f;
                o->Gravity     = -o->Gravity * 0.3f;
                o->LifeTime -= 2 * FPS_ANIMATION_FACTOR;
            }
        }
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapFirecracker()
{
    o->Velocity[2] -= (.5f) * FPS_ANIMATION_FACTOR;
    return Outcome::Done;
}
}

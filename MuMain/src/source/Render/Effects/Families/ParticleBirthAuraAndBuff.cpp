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
#include "ParticleBirth.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
Outcome ParticleBirth::OnBitmapRainCircle()
{
    o->LifeTime = 20;
    o->Scale    = (rand() % 6 + 8) * 0.1f;
    if (o->Type == BITMAP_RAIN_CIRCLE + 1 || o->SubType == 1)
    {
        o->Position[0] += ((rand() % 10 - 5) * 1.f) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((rand() % 10 - 5) * 1.f) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((rand() % 10 - 5) * 1.f) * FPS_ANIMATION_FACTOR;
    }
    if (o->SubType == 1)
    {
        o->Scale       = Scale;
        o->Gravity     = rand() % 100 / 1000.f;
        o->Velocity[1] = 1.f;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapMagic()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 10;
            o->Scale    = Scale;
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapMagic1()
{
    o->LifeTime = 10;
    o->Scale += (float)(rand() % 32 + 48) * 0.001f * FPS_ANIMATION_FACTOR;
    o->Angle[0] = (float)(rand() % 360);
    o->Rotation = (float)((int)WorldTime % 360);
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapOrora()
{
    o->Scale = 0.2f;
    switch (o->SubType)
    {
        case 0:
        case 1:
            o->LifeTime = 100;
            break;
        case 2:
        case 3:
            o->LifeTime = 25;
            break;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapGmAurora()
{
    o->LifeTime = 20;
    return Outcome::Done;
}
}

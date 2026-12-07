// 职责：处理该视觉族的出生或固定步动作。
// 入口：RageFighter。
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
Outcome ParticleBirth::OnBitmapSbumb()
{
    {
        o->LifeTime = 4;
        o->Scale    = Scale;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapDamage1()
{
    {
        o->LifeTime = 5;
        o->Scale    = Scale;
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapDamage2()
{
    {
        o->LifeTime = 15;
        o->Scale    = Scale * 0.9f + (rand() % 2 + 2) * 0.1f;
        o->Position[2] += (80.0f + rand() % 20) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}
}

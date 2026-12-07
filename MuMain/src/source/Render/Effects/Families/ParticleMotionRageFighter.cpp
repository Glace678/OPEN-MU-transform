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
#include "ParticleMotion.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
Outcome ParticleMotion::OnBitmapSbumb()
{
    {
        o->Frame = 4 - o->LifeTime;
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapDamage1()
{
    {
        o->Scale *= powf(1.2f, FPS_ANIMATION_FACTOR);
        VectorScale(o->Light, 0.8f, o->Light);
    }
    return Outcome::Done;
}

Outcome ParticleMotion::OnBitmapDamage2()
{
    {
        o->Scale *= powf(1.2f, FPS_ANIMATION_FACTOR);
        VectorScale(o->Light, 0.55f, o->Light);
    }
    return Outcome::Done;
}
}

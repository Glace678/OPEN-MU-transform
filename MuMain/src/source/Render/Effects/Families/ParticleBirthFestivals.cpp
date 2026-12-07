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
#include "ParticleBirth.h"
bool          InitializeAgAdditionParticle(PARTICLE*, vec3_t);
void          HandPosition(PARTICLE*);
extern vec3_t g_vParticleWind, g_vParticleWindVelo;

namespace EffectFamilies
{
Outcome ParticleBirth::OnBitmapCherryblossomEventPetal()
{
    {
        if (o->SubType == 0)
        {
            o->Alpha    = 1.0f;
            o->LifeTime = 30;
            o->Scale    = (float)(rand() % 10) / 20.0f + 0.5f;
            o->Rotation = (float)(rand() % 360);
            o->Gravity  = -(float)(rand() % 10 + 10);
            Vector(0.0f, 0.0f, 0.0f, o->Angle);
            o->Velocity[2] = -4.0f + (float)(rand() % 8);
            o->Velocity[1] = (float)(rand() % 4);
            o->Velocity[0] = (float)(rand() % 4);
        }
        else if (o->SubType == 1)
        {
            o->Alpha    = 1.0f;
            o->LifeTime = 70;
            o->Alpha    = 1.0f;

            o->Velocity[0] = -2.0f + (float)(rand() % 6);
            o->Velocity[1] = (float)(rand() % 4);
            o->Velocity[2] = (float)(rand() % 4);

            //o->Velocity[0] = -2.0f + (float)(rand()%2);
            //o->Velocity[1] = (float)(rand()%2);
            //o->Velocity[2] = (float)(rand()%2);
            o->Rotation = (float)(rand() % 360);
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapCherryblossomEventFlower()
{
    {
        if (o->SubType == 0)
        {
            vec3_t vSpeed;
            vSpeed[0] = -8.0f + (float)(rand() % 16);
            vSpeed[1] = -8.0f + (float)(rand() % 16);
            vSpeed[2] = -8.0f + (float)(rand() % 16);

            VectorNormalize(vSpeed);
            VectorScale(vSpeed, 14.0f, vSpeed);
            VectorCopy(vSpeed, o->Velocity);

            o->Alpha = 1.0f;

            o->LifeTime = rand() % 30 + 20;
            o->Angle[2] = (float)(rand() % 360);
            o->Rotation = (float)(rand() % 360);
            AngleMatrix(o->Angle, Matrix);
            o->Gravity = 20.0f;  //(float)(rand()%10+15);
            Vector((float)(rand() % 40 - 20) * 0.1f, (float)(rand() % 40 - 20) * 0.1f, 0.f, p);
            VectorScale(p, 2.5f, p);
            VectorRotate(p, Matrix, o->Velocity);
        }
    }
    return Outcome::Done;
}

Outcome ParticleBirth::OnBitmapFirecracker()
{
    o->Angle[0] = o->Angle[1] = o->Angle[2] = 0.0f;
    o->Rotation                             = (float)(rand() % 360);
    if (SubType == -1)
    {
        o->LifeTime = 2;
        o->Scale    = 0.25f;
    }
    else
    {
        int iSize      = 15 + SubType;
        o->Velocity[0] = (float)(rand() % iSize - iSize / 2) * 0.15f;
        o->Velocity[1] = (float)(rand() % iSize - iSize / 2) * 0.15f;
        o->Velocity[2] = (float)(rand() % iSize - iSize / 2) * 0.15f + 10.0f;
        o->LifeTime    = 50;
        o->Scale       = 0.10f;
    }
    return Outcome::Done;
}
}

// 职责：处理该视觉族的出生或固定步动作。
// 入口：SparkRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/JointRibbonGpu.h"
#include "Render/Effects/EffectStep.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include <SDL3/SDL.h>
#include "Core/Utilities/Log/ErrorReport.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/JointTrail.h"
#include "Render/Effects/RibbonRuntime.h"
#include "Scenes/SceneConstants.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "GameLogic/Pets/CSPetSystem.h"
#include "Scenes/MainScene.h"
extern float      g_fBoneSave[10][3][4];
extern int        EditFlag;
extern EGameScene SceneFlag;
extern float      FPS_ANIMATION_FACTOR;
#include "JointBirth.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointBirth::OnBitmapJointLaser()
{
    o->bTileMapping = true;
    o->Velocity     = 70.f;
    o->LifeTime     = 49;
    o->Scale        = Scale;
    o->MaxTails     = 6;
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapJointSpark()
{
    switch (o->SubType)
    {
        case 0:
            o->Scale    = 2.f;
            o->Velocity = (float)(rand() % 20 + 6);
            o->LifeTime = rand() % 8 + 8;
            o->MaxTails = 2;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
        case 1:
            o->Scale    = 2.f;
            o->Velocity = (float)(rand() % 20 + 16);
            o->LifeTime = rand() % 4 + 4;
            o->MaxTails = 2;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
        case 2:
            o->Scale    = 4.f;
            o->Velocity = 30.0f;
            o->LifeTime = rand() % 4 + 4;
            o->MaxTails = 2;
            Vector(0.3f, 0.3f, 1.f, o->Light);
            break;
        case 3:
            o->Scale    = 2.f;
            o->Velocity = (float)(rand() % 20 + 6);
            o->LifeTime = rand() % 8 + 8;
            o->MaxTails = 2;
            Vector(1.f, 1.f, 1.f, o->Light);
            break;
        case 4:
            o->Scale    = Scale * 2 + 4.f;
            o->Velocity = (float)(rand() % 5 + 4);
            o->LifeTime = rand() % 10 + 8;
            o->MaxTails = 4;
            Vector(1.f, 0.2f, 0.2f, o->Light);
            break;
        case 5:
            o->Scale    = 2.f;
            o->Velocity = (float)(rand() % 20 + 6);
            o->LifeTime = rand() % 8 + 8;
            o->MaxTails = 2;
            Vector(0.7f, 0.1f, 0.1f, o->Light);
            break;
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapJointLaser1()
{
    switch (Type)
    {
        case BITMAP_JOINT_LASER + 1:
            o->bTileMapping = true;
        case BITMAP_BLUR + 1:
            o->Scale    = 60.f;
            o->Velocity = 40.f;
            o->MaxTails = 50;
            o->LifeTime = 2;
            if (o->SubType == 0)
            {
                Vector(1.f, 1.f, 1.f, o->Light);
            }
            else if (o->SubType == 3)
            {
                o->LifeTime = 20;
                o->Velocity = 0.f;
                Vector(1.f, 1.f, 1.f, o->Light);
            }
            else
            {
                if (o->Type == BITMAP_JOINT_LASER + 1)
                {
                    Vector(.35f, .1f, 1.f, o->Light);
                }
                else
                {
                    Vector(0.f, 0.3f, 1.f, o->Light);
                }
            }
            return Outcome::Done;
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapSpark1()
{
    o->LifeTime = 100;
    o->MaxTails = 20;
    o->Scale    = 10.f;
    if (o->SubType == 0)
    {
        o->Direction[2] = (float)(rand() % 20 + 35);
        o->Scale        = rand() % 20 + 20.f;
        o->LifeTime     = 25;
    }
    else if (o->SubType == 1)
    {
        o->Scale    = Scale;
        o->Velocity = (float)(rand() % 55 + 14);
        o->LifeTime = rand() % 10 + 8;
        o->MaxTails = 4;
    }
    Vector(1.f, 1.f, 1.f, o->Light);
    VectorCopy(o->Position, o->TargetPosition);
    return Outcome::Done;
}
}

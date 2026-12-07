// 职责：处理该视觉族的出生或固定步动作。
// 入口：TravelTrails。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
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
Outcome JointBirth::OnBitmapScolpionTail()
{
    o->Scale    = Scale;
    o->LifeTime = 120;
    o->MaxTails = 28;
    o->Velocity = 3.f;
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapPiercing()
{
    o->m_bCreateTails = false;
    if (o->SubType == 0)
    {
        o->LifeTime = 10;
        o->MaxTails = 30;
        o->Scale    = Scale;

        o->Velocity = 20.f;
        Vector(-90.f, 0.f, birthAngle[2], o->Angle);
        Vector(0.f, 0.f, 0.f, o->Direction);
        if (Render::Effects::VisualChance(2))
        {
            Vector(1.f, 0.8f, 0.6f, o->Light);
        }
        else
        {
            Vector(1.f, 1.f, 1.f, o->Light);
        }

        VectorCopy(o->Position, o->StartPosition);
    }
    else if (o->SubType == 1)
    {
        o->LifeTime     = 10;
        o->bTileMapping = TRUE;
        o->MaxTails     = 30;
        o->Scale        = Scale;

        o->Velocity = 20.f;
        Vector(-90.f, 0.f, birthAngle[2], o->Angle);
        Vector(0.f, 0.f, 0.f, o->Direction);
        if (Render::Effects::VisualChance(2))
        {
            Vector(1.f, 0.8f, 0.6f, o->Light);
        }
        else
        {
            Vector(1.f, 1.f, 1.f, o->Light);
        }

        VectorCopy(o->Position, o->StartPosition);
    }
    return Outcome::Done;
}
}

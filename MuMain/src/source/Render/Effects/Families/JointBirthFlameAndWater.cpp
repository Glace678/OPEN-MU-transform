// 职责：处理该视觉族的出生或固定步动作。
// 入口：FlameAndWater。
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
Outcome JointBirth::OnBitmapSmoke()
{
    o->Scale = Scale;
    Vector(1.f, 1.f, 1.f, o->Light);
    if (o->SubType == 0)
    {
        o->MaxTails = 20;
        o->LifeTime = 20;
        o->Velocity = 0.f;
        o->TexType  = BITMAP_FLARE;
    }
    else if (o->SubType == 1)
    {
        o->MaxTails = 15;
        o->LifeTime = 15;
        o->Velocity = 0.f;
    }
    else if (o->SubType == 2)
    {
        o->MaxTails = 25;
        o->LifeTime = 22;
        o->Velocity = 0.f;
        o->TexType  = BITMAP_FLARE;
        Vector(0.1f, 0.3f, 1.0f, o->Light);
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapJointFire()
{
    o->Scale    = 70.f;
    o->Velocity = 50.f;
    o->MaxTails = 8;
    o->LifeTime = 20;
    Vector(0.f, 0.f, 130.f, BitePosition);
    VectorAdd(o->TargetPosition, BitePosition, o->TargetPosition);

    return Outcome::Done;
}

Outcome JointBirth::OnBitmapLava()
{
    {
        o->RenderType     = RENDER_TYPE_ALPHA_BLEND;
        o->RenderFace     = RENDER_FACE_TWO;
        o->Scale          = Scale;
        o->LifeTime       = 10;
        o->MaxTails       = 10;
        o->m_bCreateTails = true;
        Vector(1.0f, 1.0f, 1.0f, o->Light);
        if (o->Target != nullptr && o->Target->Type >= 0 && o->Target->Type < MAX_MODELS &&
            Models[o->Target->Type].Actions != nullptr && o->Target->CurrentAction >= 0 &&
            o->Target->CurrentAction < Models[o->Target->Type].NumActions)
        {
            o->Velocity = Models[o->Target->Type].Actions[o->Target->CurrentAction].PlaySpeed;
        }
        else
        {
            o->Velocity = 0.f;
        }
    }
    return Outcome::Done;
}
}

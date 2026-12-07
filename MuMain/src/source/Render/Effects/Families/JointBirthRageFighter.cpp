// 职责：处理该视觉族的出生或固定步动作。
// 入口：RageFighter。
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
Outcome JointBirth::OnBitmapSwordeff()
{
    {
        o->RenderType     = RENDER_TYPE_ALPHA_BLEND;
        o->RenderFace     = RENDER_FACE_TWO;
        o->Scale          = Scale;
        o->LifeTime       = 10;
        o->MaxTails       = 50;
        o->m_bCreateTails = true;
        Vector(0.6f, 0.6f, 1.0f, o->Light);
    }
    return Outcome::Done;
}

Outcome JointBirth::OnBitmapGroundWind()
{
    {
        o->RenderType     = RENDER_TYPE_ALPHA_BLEND;
        o->RenderFace     = RENDER_FACE_TWO;
        o->Scale          = Scale;
        o->LifeTime       = 10;
        o->MaxTails       = 8;
        o->m_bCreateTails = true;
        Vector(0.7f, 0.7f, 1.0f, o->Light);
    }
    return Outcome::Done;
}
}

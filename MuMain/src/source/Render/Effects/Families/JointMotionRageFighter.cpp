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
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointMotion::OnBitmapSwordeff()
{
    {
        if (o->Target == nullptr || !o->Target->Live || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS)
        {
            o->Live = false;
            return Outcome::Stop;
        }
        Models[o->Target->Type].Animation(BoneTransform, o->Target->AnimationFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);

        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 5);
    }
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapGroundWind()
{
    {
        if (o->Target == nullptr || !o->Target->Live || (o->Target->Type != MODEL_DRAGON_KICK_DUMMY))
        {
            o->Live = false;
            return Outcome::Stop;
        }
        float TargetAniFrame = o->Target->AnimationFrame + (o->SubType * o->Target->AlphaTarget);
        Models[o->Target->Type].Animation(BoneTransform, TargetAniFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);

        Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 2);

        o->Position[2] += (20.0f) * FPS_ANIMATION_FACTOR;
        VectorScale(o->Light, powf(0.7f, FPS_ANIMATION_FACTOR), o->Light);
    }
    return Outcome::Done;
}
}

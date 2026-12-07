// 职责：处理该视觉族的出生或固定步动作。
// 入口：TravelTrails。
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
Outcome JointMotion::OnBitmapScolpionTail()
{
    if (o->Target == nullptr || !o->Target->Live)
    {
        o->Live = false;
        return Outcome::Stop;
    }
    if (IsValidJointPosition(o->Target->EyeLeft))
        VectorCopy(o->Target->EyeLeft, o->Position);
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapPiercing()
{
    if (o->SubType == 0)
    {
        if (o->LifeTime > 9)
        {
            AngleMatrix(o->Angle, Matrix);

            for (int i = 0; i < 30; ++i)
            {
                CreateTail(o, Matrix);

                Vector(0.f, 0.f, -o->Velocity * FPS_ANIMATION_FACTOR, p);
                VectorRotate(p, Matrix, Position);
                VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
            }
        }
        o->Velocity -= FPS_ANIMATION_FACTOR * 2.f;

        VectorScale(o->Light, powf(1.f / 1.4f, FPS_ANIMATION_FACTOR), o->Light);
    }
    else if (o->SubType == 1)
    {
        if (o->LifeTime > 9)
        {
            AngleMatrix(o->Angle, Matrix);

            for (int i = 0; i < 30; ++i)
            {
                CreateTail(o, Matrix);

                Vector(0.f, 0.f, -o->Velocity * FPS_ANIMATION_FACTOR, p);
                VectorRotate(p, Matrix, Position);
                VectorAddScaled(o->Position, Position, o->Position, FPS_ANIMATION_FACTOR);
            }
        }
        o->Velocity -= FPS_ANIMATION_FACTOR * 2.f;

        VectorScale(o->Light, powf(1.f / 1.4f, FPS_ANIMATION_FACTOR), o->Light);
    }
    return Outcome::Done;
}
}

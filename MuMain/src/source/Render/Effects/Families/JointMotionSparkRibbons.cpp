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
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointMotion::OnBitmapJointLaser()
{
    if (o->Target != nullptr)
    {
        VectorCopy(o->Target->Position, o->TargetPosition);
        o->TargetPosition[2] += 130.f;
    }

    Distance = sqrtf(dx * dx + dy * dy);
    if (Distance > 0.0001f)
        MoveHumming(o->Position, o->Angle, o->TargetPosition, 3000.f / Distance);

    if (!o->Collision && Distance <= o->Velocity * 2.f * FPS_ANIMATION_FACTOR)
    {
        o->Collision = true;
        o->LifeTime  = 5;
    }
    //light
    Luminosity = o->LifeTime * 0.1f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
    Luminosity = -(float)(rand() % 4 + 4) * 0.01f;
    Vector(Luminosity, Luminosity, Luminosity, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapJointSpark()
{
    if (o->SubType == 1)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 0.3f;
        o->Light[0] *= powf(1.f / 1.4f, FPS_ANIMATION_FACTOR);
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    else if (o->SubType == 3)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 0.1f;
        o->Light[0] *= powf(1.f / 1.1f, FPS_ANIMATION_FACTOR);
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    else if (o->SubType == 4)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 0.1f;
        o->Light[0] *= powf(1.f / 1.1f, FPS_ANIMATION_FACTOR);
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapSpark1()
{
    if (o->SubType == 0)
    {
        o->Direction[2] += (5.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] = o->TargetPosition[0];
        o->Position[1] = o->TargetPosition[1];
        o->Position[2] += (o->Direction[2]) * FPS_ANIMATION_FACTOR;
    }
    if (o->SubType == 1)
    {
        o->Velocity += FPS_ANIMATION_FACTOR * 0.1f;
        o->Light[0] *= powf(1.f / 1.1f, FPS_ANIMATION_FACTOR);
        o->Light[1] = o->Light[0];
        o->Light[2] = o->Light[0];
    }
    else

        if (o->LifeTime < 5)
    {
        VectorScale(o->Light, powf(1.f / 1.3f, FPS_ANIMATION_FACTOR), o->Light);
    }
    return Outcome::Done;
}
}

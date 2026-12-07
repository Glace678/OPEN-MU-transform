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
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointMotion::OnBitmapJointFire()
{
    Distance = MoveHumming(o->Position, o->Angle, o->TargetPosition, 0.f);
    float Matrix[3][4];
    AngleMatrix(o->Angle, Matrix);
    CreateTail(o, Matrix);
    if (Distance <= o->Velocity)
    {
        o->Live = false;
        CreateParticle(BITMAP_EXPLOTION, o->Position, o->Angle, o->Light);
        /*o->TargetCharacter->TargetCharacter = o->OwnerCharacter;
        if(o->TargetCharacter->Object.CurrentAction != PLAYER_SHOCK)
        {
        Damage(o->Position,o->TargetCharacter,o->Velocity*2.f,rand()%15+5,true);
    }*/
        return Outcome::Done;
    }
    Luminosity = (float)(rand() % 4 + 4) * 0.1f;
    Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 4, PrimaryTerrainLight);
    Vector(0.f, -o->Velocity * FPS_ANIMATION_FACTOR, 0.f, Position);
    VectorRotate(Position, Matrix, p);
    VectorAddScaled(o->Position, p, o->Position, FPS_ANIMATION_FACTOR);
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapSmoke()
{
    if (o->Target != NULL && o->Target->Live &&
        (o->Target->Type == MODEL_MAYASTONE1 || o->Target->Type == MODEL_MAYASTONE2 ||
         o->Target->Type == MODEL_MAYASTONE3 || o->Target->Type == MODEL_FIRE))
    {
        VectorCopy(o->Target->Position, o->Position);
    }
    return Outcome::Done;
}

Outcome JointMotion::OnBitmapLava()
{
    {
        if (o->Target == nullptr || !o->Target->Live || o->Target->Type < 0 || o->Target->Type >= MAX_MODELS)
        {
            o->Live = false;
            return Outcome::Stop;
        }
        int TempFrame = 0;
        TempFrame     = o->SubType;
        if (o->SubType >= 7)
            TempFrame -= 7;

        float TargetAniFrame = o->Target->AnimationFrame - (((o->Velocity * 10.0f) - TempFrame) * 0.1f);
        Models[o->Target->Type].Animation(BoneTransform, TargetAniFrame, o->Target->PriorAnimationFrame,
                                          o->Target->PriorAction, o->Target->Angle, o->Target->HeadAngle, false, false);

        if (o->SubType >= 7)
        {
            Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 28);
        }
        else
        {
            Models[o->Target->Type].TransformByObjectBone(o->Position, o->Target, 36);
        }
        VectorScale(o->Light, powf(0.8f, FPS_ANIMATION_FACTOR), o->Light);
    }
    return Outcome::Done;
}
}

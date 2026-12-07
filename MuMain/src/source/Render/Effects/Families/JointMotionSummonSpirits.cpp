// 职责：处理该视觉族的出生或固定步动作。
// 入口：SummonSpirits。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/OwnerLease.h"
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
Outcome JointMotion::OnBitmapDrainLifeGhost()
{
    {
        switch (o->SubType)
        {
            case 0: {
                OBJECT* pSourceObj = o->Target;
                OBJECT* pTargetObj = Render::Effects::LinkedJointTarget(o);
                if (!pTargetObj)
                {
                    o->Live = false;
                    return Outcome::Stop;
                }

                vec3_t vTargetPos;
                VectorCopy(pTargetObj->Position, vTargetPos);
                vTargetPos[2] = o->TargetPosition[2];

                Distance = MoveHumming(o->Position, o->Angle, vTargetPos, o->Velocity);

                o->Velocity += FPS_ANIMATION_FACTOR * 2.f;

                if (o->LifeTime < 10)
                {
                    VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
                    VectorCopy(o->Light, Light);
                }

                VectorCopy(o->Light, Light);
                float Scale = 2.f * (o->LifeTime / 10) + 2.f;
            }
            break;
        }
    }
    return Outcome::Done;
}
}

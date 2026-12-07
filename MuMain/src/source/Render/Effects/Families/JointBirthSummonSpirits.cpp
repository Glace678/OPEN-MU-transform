// 职责：处理该视觉族的出生或固定步动作。
// 入口：SummonSpirits。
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
Outcome JointBirth::OnBitmapDrainLifeGhost()
{
    {
        switch (o->SubType)
        {
            case 0: {
                o->RenderType = RENDER_TYPE_ALPHA_BLEND;

                // o->Target
                if (Render::Effects::VisualChance(2))
                {
                    o->Angle[2] += 90.f;
                }
                else
                {
                    o->Angle[2] -= 90.f;
                }

                VectorCopy(birthTargetPosition, o->TargetPosition);
                o->Angle[0] += (float)((rand() % 100) - 50);               // -140 ~ 140
                o->Angle[1] += (float)((rand() % 100) - 50);               // -140 ~ 140
                o->Angle[2] += (float)((rand() % 100) - 50);               // -140 ~ 140
                o->Velocity = (float)(1 + ((float)(rand() % 10) * 0.2f));  // 20 ~ 40
                o->LifeTime = (float)(30 + (rand() % 20 - 10));            // 20 ~ 30
                o->Scale    = Scale + (float)((rand() % 60 - 30));         // Scale-30 ~ Scale+30
                o->MaxTails = (float)(20 + (rand() % 10 - 5));             // 5 ~ 15
            }
            break;
        }
    }
    return Outcome::Done;
}
}

// 职责：处理该视觉族的出生或固定步动作。
// 入口：SummonSpirits。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/EffectPresentation.h"
#include "Render/Effects/ModelPresentation.h"
#include "Render/Effects/TickEmissions.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/EffectRegistry.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "Scenes/MainScene.h"
#include "ModelMotion.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelMotion::OnModelSummonerEquipHeadLagul()
{
    {
        OBJECT* pObject = o->Owner;
        if (pObject == nullptr)
        {
            o->Live = false;
            return Outcome::Done;
        }
        o->Position[0] = pObject->Position[0] + cosf(WorldTime * 0.003f + o->Skill * 0.024f) * 60.0f;
        o->Position[1] = pObject->Position[1] + sinf(WorldTime * 0.003f + o->Skill * 0.024f) * 60.0f;
        o->Position[2] = pObject->Position[2] + (sinf(WorldTime * 0.0010f + o->Skill * 0.024f) + 2.0f) * 80.0f - 60.0f;

        if (o->StartPosition[0] != o->Position[0] - pObject->Position[0])
        {
            float fAngle = CreateAngle(o->StartPosition[0], o->StartPosition[1], o->Position[0] - pObject->Position[0],
                                       o->Position[1] - pObject->Position[1]);
            o->Angle[2]  = fAngle + 0;
        }
        VectorSubtract(o->Position, pObject->Position, o->StartPosition);

        if (o->Kind == 1)
        {
            if (o->Alpha > 0.0f)
                o->Alpha -= 0.03f * FPS_ANIMATION_FACTOR;
            else
                DeleteEffect(MODEL_SUMMONER_EQUIP_HEAD_LAGUL, o->Owner);
        }
        else
        {
            if ((Hero != nullptr && Hero->SafeZone) || sinf(WorldTime * 0.0004f + o->Skill * 0.024f) < 0.3f)
                o->Kind = 1;
            if (o->Alpha < 1.0f)
                o->Alpha += 0.03f * FPS_ANIMATION_FACTOR;
        }

        if (pObject->Live)
            o->LifeTime = 100.f;

        if (Render::Effects::VisualChance(1))
        {
            vec3_t vLight;
            Vector(o->Alpha * 0.7f, o->Alpha * 0.3f, o->Alpha * 1.f, vLight);
            CreateParticleFpsChecked(BITMAP_CLUD64, o->Position, o->Angle, vLight, 10, 1.f, pObject);
        }
    }
    {
        if (o->LifeTime < 20)
            o->BlendMeshLight -= 0.03f * FPS_ANIMATION_FACTOR;
        else if (o->BlendMeshLight < 0.5f)
            o->BlendMeshLight += 0.05f * FPS_ANIMATION_FACTOR;

        o->BlendMeshTexCoordV += (0.05f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}
}

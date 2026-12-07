// 职责：处理该视觉族的出生或固定步动作。
// 入口：AuraAndBuff。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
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
Outcome ModelMotion::OnBitmapMagic1()
{
    if (o->SubType >= 1 && o->SubType != 4 && o->SubType != 6 && o->SubType != 7 && o->SubType != 8 &&
        o->SubType != 9 && o->SubType != 10 && o->SubType != 11 && o->SubType != 12 && o->SubType != 13)
    {
        CreateHealing(o);
    }
#ifdef ENABLE_POTION_EFFECT
    if (o->SubType == 15)
    {
        if ((int)o->LifeTime == 1)
        {
            if ((o->State & STATE_HP_RECOVERY) == STATE_HP_RECOVERY)
                o->State ^= STATE_HP_RECOVERY;
        }
    }
#endif  // ENABLE_POTION_EFFECT
    else if (o->SubType == 6)
    {
        if (o->Owner == nullptr || !o->Owner->Live || o->Owner->BoneTransform == nullptr || o->Owner->Type < 0 ||
            o->Owner->Type >= MAX_MODELS)
        {
            o->Live = false;
            return Outcome::Done;
        }
        BMD* b = &Models[o->Owner->Type];
        if (b->NumBones <= 0 || b->Bones == nullptr)
        {
            return Outcome::Done;
        }
        Vector(1, 1, 1, Light);
        VectorCopy(o->StartPosition, b->BodyOrigin);
        o->BlendMeshLight = (float)(rand() % 10) * 0.1f;

        int iIndex;
        for (int i = 0; i < o->LifeTime; i++)
        {
            iIndex = rand() % b->NumBones;
            if (b->Bones[iIndex].Dummy)
                continue;
            Vector(-50 + rand() % 100, -10 + rand() % 20, -10 + rand() % 20, p);
            b->TransformPosition(o->Owner->BoneTransform[iIndex], p, Position, true);
            CreateParticleFpsChecked(BITMAP_LIGHT, Position, o->Owner->Angle, Light, 8);
        }
        o->Owner->Alpha = o->LifeTime / 80.0f;
    }
    else if (o->SubType == 9)
    {
        o->Scale += (0.3f) * FPS_ANIMATION_FACTOR;
        o->Light[0] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSwellOfMagicpower()
{
    {
        if (o->SubType == 0)
        {
            if (o->Owner == nullptr || !o->Owner->Live || o->Owner->Type != MODEL_PLAYER)
                return Outcome::Done;

            BMD* pModel = &Models[o->Owner->Type];
            VectorCopy(o->Owner->Position, o->Position);
            vec3_t vLight, vPos;

            Vector(0.4f, 0.3f, 0.9f, vLight);
            if ((int)o->LifeTime == 45 || (int)o->LifeTime == 35 || (int)o->LifeTime == 25)
            {
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, vLight, 14, o, -1, 0, 0, 0, 5.0f);
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, vLight, 14, o, -1, 0, 0, 0, 5.0f);
                CreateEffectFpsChecked(BITMAP_TWLIGHT, o->Position, o->Angle, vLight, 3, o, -1, 0, 0, 0, 6.0f);
            }

            Vector(0.7f, 0.3f, 0.9f, vLight);
            if (o->LifeTime <= 20)
            {
                vec3_t vDLight;
                float  fDynamicLightVal = o->LifeTime * 0.05f;
                Vector(fDynamicLightVal * vLight[0], fDynamicLightVal * vLight[1], fDynamicLightVal * vLight[2],
                       vDLight);
                for (int i = 0; i < pModel->NumBones; i++)
                {
                    pModel->TransformByObjectBone(vPos, o->Owner, i);

                    CreateSprite(BITMAP_LIGHT, vPos, 1.5f, vDLight, o);
                }
            }

            Vector(0.2f, 0.2f, 0.9f, vLight);
            if ((int)o->LifeTime == 45 && pModel->NumBones > 37)
            {
                pModel->TransformByObjectBone(vPos, o->Owner, 28);
                CreateEffectFpsChecked(MODEL_ARROWSRE06, vPos, o->Angle, vLight, 1, o->Owner, 28);
                pModel->TransformByObjectBone(vPos, o->Owner, 37);
                CreateEffectFpsChecked(MODEL_ARROWSRE06, vPos, o->Angle, vLight, 1, o->Owner, 37);
            }

            if (o->LifeTime >= 30)
            {
                Vector(0.3f, 0.2f, 0.9f, vLight);
                for (int i = 0; i < 2; i++)
                {
                    CreateJointFpsChecked(BITMAP_2LINE_GHOST, o->Position, o->Position, o->Angle, 1, o,
                                          20.0f + rand() % 10, -1, 0, 0, -1, vLight);
                }
            }
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSwellOfMagicpowerBuffEff()
{
    {
        if (o->SubType == 0)
        {
            if (o->Owner == nullptr || !o->Owner->Live)
            {
                o->Live = false;
                return Outcome::Done;
            }
            VectorCopy(o->Owner->Position, o->Position);

            int iPastTime = WorldTime - o->Timer;

            if (iPastTime >= 6000)
            {
                vec3_t vLight;
                Vector(0.2f, 0.2f, 0.9f, vLight);

                // Bip01 R Hand
                CreateEffectFpsChecked(MODEL_ARROWSRE06, o->Position, o->Angle, vLight, 1, o->Owner, 28);

                // Bip01 L Hand
                CreateEffectFpsChecked(MODEL_ARROWSRE06, o->Position, o->Angle, vLight, 1, o->Owner, 37);

                o->Timer = WorldTime;
            }
            o->LifeTime = 999;
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelStarShine()
{
    {
        if (o->SubType == 0)
        {
            if (o->LifeTime <= 10)
            {
                o->Scale *= pow(0.9f, FPS_ANIMATION_FACTOR);
                o->Alpha *= pow(0.9f, FPS_ANIMATION_FACTOR);
                o->Light[0] *= pow(0.9f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(0.9f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(0.9f, FPS_ANIMATION_FACTOR);
            }
            else if (o->LifeTime <= 20)
            {
                CreateSprite(BITMAP_SHINY, o->Position, o->Scale, o->Light, o, o->Angle[0]);
            }
            else if (o->LifeTime <= 30)
            {
                o->Scale *= pow(1.1f, FPS_ANIMATION_FACTOR);
                o->Alpha *= pow(1.1f, FPS_ANIMATION_FACTOR);
                o->Light[0] *= pow(1.1f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(1.1f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(1.1f, FPS_ANIMATION_FACTOR);
            }

            CreateSprite(BITMAP_SHINY, o->Position, o->Scale, o->Light, o, o->Angle[0]);
        }
    }
    return Outcome::Done;
}
}

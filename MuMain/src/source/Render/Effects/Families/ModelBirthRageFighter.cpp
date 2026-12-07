// 职责：处理该视觉族的出生或固定步动作。
// 入口：RageFighter。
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
#include "ModelBirth.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelBirth::OnModelDarklordSkill()
{
    {
        o->LifeTime = 10;
        o->Scale    = 0.2f;
        o->Velocity = 0.1f;

        if (o->SubType <= 1)
        {
            float angle = 45.f + (-90.f * o->SubType);

            if (Render::Effects::VisualChance(2))
            {
                if (o->SubType)
                {
                    angle = 45.f - 90.f;
                }
                else
                {
                    angle = 45.f;
                }
            }
            Vector(45.f, angle, 0.f, o->Angle);
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 12;
            o->Velocity = 0.4f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapDamage01Mono()
{
    if (SubType == 0)
    {
        o->LifeTime = 20;
        o->Scale    = Scale;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 10;
        o->Scale    = 0.1f;
        o->Alpha    = 1.0f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFenrirSkillDamage()
{
    {
        switch (o->SubType)
        {
            case 1:
                Vector(0.6f, 0.2f, 0.2f, o->Light);
                break;
            case 2:
                Vector(0.2f, 0.2f, 0.4f, o->Light);
                break;
            case 3:
                Vector(0.6f, 0.8f, 0.6f, o->Light);
                break;
        }

        vec3_t vPos;
        int    irandom;

        BMD* p_b = &Models[o->Owner->Type];
        for (int i = 0; i < 10 && p_b->NumBones > 0; i++)
        {
            irandom = rand() % p_b->NumBones;
            Vector(0.0f, 0.0f, 0.0f, vPos);
            p_b->TransformPosition(o->Owner->BoneTransform[irandom], vPos, o->Position, true);
            CreateParticle(BITMAP_ENERGY, o->Position, o->Angle, o->Light, 2);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWolfHeadEffect()
{
    {
        BMD* b = &Models[o->Owner->Type];
        b->TransformByObjectBone(p1, o->Owner, 27);
        VectorCopy(p1, o->Position);
        if (o->SubType == 0)
        {
            o->Scale    = 1.0f;
            o->LifeTime = 10.0f / Models[o->Owner->Type].Actions[PLAYER_SKILL_THRUST].PlaySpeed;
        }
        else if (o->SubType == 1)
        {
            o->Velocity     = 0.1f;
            o->Scale        = 1.2f + rand() % 5 * 0.1f;
            o->Direction[1] = -50.f;
            o->LifeTime     = 2 + rand() % 2;
        }
        else if (o->SubType == 2)
        {
            o->Velocity     = 0.1f;
            o->Scale        = 0.8f + rand() % 3 * 0.1f;
            o->Direction[1] = -40.f;
            o->LifeTime     = 3 + rand() % 3;
            o->Angle[2] += ((rand() % 10 - 5.0f)) * FPS_ANIMATION_FACTOR;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapSbumb()
{
    {
        o->LifeTime = 20;
        o->Scale    = Scale;
        BMD* b      = &Models[o->Owner->Type];
        b->TransformByObjectBone(p1, o->Owner, 27);
        o->Position[2] = p1[2];
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDownAttackDummyL()
{
    {
        VectorCopy(Position, o->Position);
        o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_STAMP].PlaySpeed * 2.0f;
        o->LifeTime = 100;
        Models[MODEL_DOWN_ATTACK_DUMMY_L].Actions[0].PlaySpeed =
            Models[o->Owner->Type].Actions[PLAYER_SKILL_STAMP].PlaySpeed;
        Models[MODEL_DOWN_ATTACK_DUMMY_R].Actions[0].PlaySpeed =
            Models[o->Owner->Type].Actions[PLAYER_SKILL_STAMP].PlaySpeed;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapDamage1()
{
    {
        o->LifeTime = 20;
        o->Scale    = Scale;
        BMD* b      = &Models[o->Owner->Type];
        b->TransformByObjectBone(p1, o->Owner, 27);
        o->Position[2] = p1[2];
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWindfoce()
{
    {
        o->LifeTime = 50;
        VectorCopy(Light, o->Light);
        o->Scale = Scale;

        if (o->SubType == 1)
        {
            o->LifeTime = 999;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 70;
        }
        else if (o->SubType == 3)
        {
            o->LifeTime = 70;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWindfoceMirror()
{
    {
        VectorCopy(Light, o->Light);
        o->Scale    = Scale;
        o->LifeTime = 50;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelWolfHeadEffect2()
{
    {
        BMD* b = &Models[o->Owner->Type];
        b->TransformByObjectBone(p1, o->Owner, 27);
        VectorCopy(p1, o->Position);

        if (o->SubType == 3 || o->SubType == 5)
        {
            b->TransformByObjectBone(p1, o->Owner, 5);
            VectorCopy(p1, o->Position);
            o->Scale = 1.0f;
            if (o->SubType == 5)
            {
                o->Scale = 1.5f;
            }
            o->LifeTime = 4.0f / Models[o->Owner->Type].Actions[PLAYER_SKILL_GIANTSWING].PlaySpeed;
        }
        else if (o->SubType == 4)
        {
            o->Velocity     = 0.1f;
            o->Scale        = 0.7f + rand() % 3 * 0.1f;
            o->Direction[1] = -40.0f;
            o->LifeTime     = 5 + rand() % 2;
        }
        else if (o->SubType == 6)
        {
            o->Velocity     = 0.1f;
            o->Scale        = 1.2f + rand() % 5 * 0.1f;
            o->Direction[1] = -50.f;
            o->LifeTime     = 2 + rand() % 2;
        }
        Vector(0.4f, 0.4f, 0.6f, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDragonKickDummy()
{
    {
        VectorCopy(Position, o->Position);
        // ani keyframe 10 : 19
        o->LifeTime = 200;
        Models[MODEL_DRAGON_KICK_DUMMY].Actions[0].PlaySpeed =
            Models[o->Owner->Type].Actions[PLAYER_SKILL_DRAGONKICK].PlaySpeed;
        o->Velocity = Models[MODEL_DRAGON_KICK_DUMMY].Actions[0].PlaySpeed * 2.0f;
        VectorCopy(Light, o->Light);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDragonLowerDummy()
{
    {
        VectorCopy(Light, o->Light);
        o->Scale    = Scale;
        o->Velocity = 0.3f;
        o->LifeTime = 300;
        o->Alpha    = 1.0f;
        vec3_t vPos;
        VectorCopy(o->Position, vPos);
        vPos[2]                                             = RequestTerrainHeight(vPos[0], vPos[1]);
        o->Position[2]                                      = vPos[2] + 10.0f;
        o->Angle[2]                                         = 45.0f + rand() % 180;
        Models[o->Type].Actions[o->CurrentAction].PlaySpeed = 0.03f;
        o->m_iAnimation                                     = 0;
    }
    return Outcome::Done;
}
}

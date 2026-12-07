// 职责：处理该视觉族的出生或固定步动作。
// 入口：BossMagic。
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
Outcome ModelMotion::OnModelSkillFuryStrike1()
{
    o->BlendMeshLight = (o->LifeTime * 0.1f) / 3.f;
    if (o->LifeTime < 10)
    {
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
    if (o->LifeTime > 15 && ((int)o->LifeTime % 3) == 0)
    {
        EarthQuake = (float)(rand() % 8 - 4) * 0.1f;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike3()
{
    o->BlendMeshLight = (o->LifeTime * 0.1f) / 10.f;
    if (o->LifeTime < 13)
    {
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike2()
{
    if (o->Scale > 50)
        o->LifeTime = 0;
    if (o->LifeTime >= 10)
        o->BlendMeshLight = ((20 - o->LifeTime) * 0.1f);
    else
    {
        if (o->LifeTime < 5)
        {
            o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
        }
        o->BlendMeshLight = (o->LifeTime * 0.1f);

        if (o->LifeTime >= 5 && Render::Effects::VisualChance(10))
        {
            vec3_t p, Position;
            vec3_t Angle;
            float  Matrix[3][4];
            Vector(0.f, (float)(rand() % 150), 0.f, p);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, Position);

            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Position, o->Angle, o->Light, 0);
        }
    }

    o->BlendMeshTexCoordU = -(float)(int)o->LifeTime * 0.01f;

    if (o->Owner != NULL)
        if (o->Owner->Type == MODEL_WEREWOLF_HERO)
        {
            Vector(Luminosity * 0.0f, Luminosity * 0.0f, Luminosity * 1.0f, Light);
        }
        else
            Vector(Luminosity * 1.0f, Luminosity * 0.0f, Luminosity * 0.0f, Light);
    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike4()
{
    o->BlendMeshLight = (o->LifeTime * 0.1f) / 3.f;
    if (o->LifeTime < 10)
    {
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike6()
{
    o->BlendMeshLight = (o->LifeTime * 0.1f) / 10.f;
    if (o->LifeTime < 13)
    {
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike5()
{
    if (o->LifeTime >= 30)
        o->BlendMeshLight = ((40 - o->LifeTime) * 0.1f);
    else
    {
        if (o->LifeTime < 15)
        {
            o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
        }

        o->BlendMeshLight = (o->LifeTime * 0.1f);

        if (o->LifeTime >= 5 && Render::Effects::VisualChance(15))
        {
            vec3_t p, Position;
            vec3_t Angle;
            float  Matrix[3][4];
            Vector(0.f, (float)(rand() % 150), 0.f, p);
            Vector(0.f, 0.f, (float)(rand() % 360), Angle);
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(Position, o->Position, Position);

            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, Position, o->Angle, o->Light, 0);
        }
    }

    o->BlendMeshTexCoordU = -(float)(int)o->LifeTime * 0.01f;

    if (o->Owner != NULL)
    {
        if (o->Owner->Type == MODEL_WEREWOLF_HERO)
        {
            Vector(Luminosity * 0.0f, Luminosity * 0.0f, Luminosity * 1.0f, Light);
        }
        else
        {
            Vector(Luminosity * 1.0f, Luminosity * 0.0f, Luminosity * 0.0f, Light);
        }
    }
    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike7()
{
    o->BlendMeshLight = (o->LifeTime * 0.1f) / 3.f;
    if (o->LifeTime < 10)
    {
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSkillFuryStrike8()
{
    if (o->LifeTime >= 30)
        o->BlendMeshLight = ((40 - o->LifeTime) * 0.1f);
    else
    {
        o->BlendMeshLight = (o->LifeTime * 0.1f);
    }
    if (o->LifeTime < 15)
    {
        o->Position[2] -= (0.5f) * FPS_ANIMATION_FACTOR;
    }

    if (o->LifeTime >= 13 && Render::Effects::VisualChance(5))
    {
        vec3_t Position;

        Position[0] = o->Position[0];
        Position[1] = o->Position[1];
        Position[2] = o->Position[2] + 10;
    }

    o->BlendMeshTexCoordU = -(float)(int)o->LifeTime * 0.01f;

    if (o->Owner != NULL)
    {
        if (o->Owner->Type == MODEL_WEREWOLF_HERO)
        {
            Vector(Luminosity * 0.0f, Luminosity * 0.0f, Luminosity * 1.0f, Light);
        }
        else
        {
            Vector(Luminosity * 1.0f, Luminosity * 0.0f, Luminosity * 0.0f, Light);
        }
    }

    AddTerrainLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);
    return Outcome::Done;
}

Outcome ModelMotion::OnModelEffectSapitresAttack1()
{
    {
        if (o->SubType == 0)
        {
            float fMoveSpeed = 40.0f;
            o->Position[0] += ((o->Direction[0] * fMoveSpeed)) * FPS_ANIMATION_FACTOR;
            o->Position[1] += ((o->Direction[1] * fMoveSpeed)) * FPS_ANIMATION_FACTOR;

            vec3_t vLight;
            Vector(0.1f, 0.3f, 1.0f, vLight);
            CreateSprite(BITMAP_LIGHT, o->Position, 3.0f, vLight, o);

            CheckTargetRange(o);

            if ((int)o->LifeTime == 1)
            {
                for (int i = 0; i < 3; i++)
                {
                    CreateEffectFpsChecked(MODEL_EFFECT_SAPITRES_ATTACK_2, o->Position, o->Angle, vLight, 0);
                }
            }
        }
    }
    return Outcome::Done;
}
}

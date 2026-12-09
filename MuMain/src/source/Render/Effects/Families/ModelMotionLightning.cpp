// 职责：处理该视觉族的出生或固定步动作。
// 入口：Lightning。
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
Outcome ModelMotion::OnBitmapEnergy()
{
    if (o->SubType == 0)
    {
        Luminosity = o->LifeTime * 0.2f;
        Vector(Luminosity, Luminosity, Luminosity, Light);
        CreateParticleFpsChecked(BITMAP_ENERGY, o->Position, o->Angle, Light);
        CreateParticleFpsChecked(BITMAP_SPARK + 1, o->Position, o->Angle, Light, 0, 4.f);
        Vector(Luminosity * 0.2f, Luminosity * 0.4f, Luminosity * 1.f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
        CheckTargetRange(o);
    }
    return Outcome::Done;
}

void ModelMotion::HandleLightningOrbWhenSubTypeIs1(auto& fRot)
{
    vec3_t vLight;
    Vector(1.0f, 1.0f, 1.0f, vLight);
    if (o->LifeTime >= 5)
    {
        Vector(0.1f, 0.5f, 1.5f, vLight);
        CreateSprite(BITMAP_SHINY + 5, o->Position, 3.0f, vLight, o, fRot);
        CreateSprite(BITMAP_SHINY + 5, o->Position, 2.0f, vLight, o, -fRot);
        // pin_light
        Vector(o->Light[0] * 0.3f, o->Light[1] * 0.3f, o->Light[2] * 1.0f, vLight);
        CreateSprite(BITMAP_PIN_LIGHT, o->Position, 4.0f, vLight, o, (float)(rand() % 360));
        CreateSprite(BITMAP_PIN_LIGHT, o->Position, 4.0f, vLight, o, (float)(rand() % 360));
        // thunder
        CreateSprite(BITMAP_ENERGY, o->Position, 4.0f, o->Light, o, fRot);
    }

    if (o->LifeTime >= 15)
    {
        for (int i = 0; i < 5; ++i)
        {
            CreateParticleFpsChecked(BITMAP_SPARK + 1, o->Position, o->Angle, o->Light, 20, 1.0f);
        }
    }

    // shockwave
    if (o->LifeTime >= 14)
    {
        Vector(0.4f, 0.3f, 1.0f, vLight);
        CreateParticleFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, vLight, 0, 0.3f);
        CreateParticleFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, vLight, 0, 0.3f);
    }

    Vector(0.2f, 0.2f, 1.0f, vLight);
    for (int i = 0; i < 2; ++i)
    {
        CreateEffectFpsChecked(MODEL_FENRIR_THUNDER, o->Position, o->Angle, vLight, 3, o);
    }

    if (o->LifeTime <= 5)
    {
        for (int i = 0; i < 2; ++i)
        {
            CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 40);
        }
    }

    o->Light[0] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.08f), FPS_ANIMATION_FACTOR);
}

Outcome ModelMotion::OnModelLightningOrb()
{
    {
        float  fRot = (WorldTime * 0.0006f) * 360.0f;
        vec3_t vLight;

        if (o->SubType == 0)
        {
            // shiny
            Vector(0.1f, 0.7f, 1.5f, vLight);
            CreateSprite(BITMAP_SHINY + 1, o->Position, 4.0f, vLight, o, fRot);
            CreateSprite(BITMAP_SHINY + 1, o->Position, 3.0f, vLight, o, -fRot);
            // magic_ground
            Vector(0.1f, 0.1f, 1.5f, vLight);
            CreateSprite(BITMAP_MAGIC, o->Position, 1.0f, vLight, o, fRot);
            CreateSprite(BITMAP_MAGIC, o->Position, 0.5f, vLight, o, -fRot);
            // pin_light
            Vector(0.5f, 0.5f, 1.5f, vLight);
            CreateSprite(BITMAP_PIN_LIGHT, o->Position, 2.0f, vLight, o, (float)(rand() % 360));
            CreateSprite(BITMAP_PIN_LIGHT, o->Position, 2.0f, vLight, o, (float)(rand() % 360));

            Vector(0.4f, 0.4f, 1.5f, vLight);
            CreateParticleFpsChecked(BITMAP_MAGIC, o->Position, o->Angle, vLight, 0, 1.f);
            for (int i = 0; i < 3; ++i)
            {
                CreateParticleFpsChecked(BITMAP_SPARK + 1, o->Position, o->Angle, o->Light, 13, 1.0f);
            }

            CheckTargetRange(o);
        }
        else if (o->SubType == 1)
        {
            HandleLightningOrbWhenSubTypeIs1(fRot);
        }
    }
    return Outcome::Done;
    // ChainLighting
    return Outcome::Done;
}

Outcome ModelMotion::OnBitmapLightning1()
{
    constexpr float ScaleGrowthPerTick = 0.2f;
    o->Scale += ScaleGrowthPerTick * FPS_ANIMATION_FACTOR;
    if (o->SubType == 0)
    {
        Luminosity = o->LifeTime * 0.2f;
        Vector(Luminosity * 0.2f, Luminosity * 0.5f, Luminosity * 1.f, Light);
        AddTerrainLight(o->Position[0], o->Position[1], Light, 2, PrimaryTerrainLight);
    }
    else if (o->SubType == 1)
    {
        o->Alpha += (0.01f) * FPS_ANIMATION_FACTOR;
        if (o->Alpha >= 1.0f)
        {
            o->Alpha = 1.0f;
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnBitmapJointThunder1()
{
    if (o->LifeTime < 5 && (int)o->LifeTime % 2 == 0 && o->SubType == 0)
    {
        VectorCopy(o->Position, Position);

        Position[0] += rand() % 64 - 32.f;
        Position[1] += rand() % 64 - 32.f;

        CreateJointFpsChecked(BITMAP_JOINT_THUNDER + 1, Position, Position, o->Angle, 5, NULL, 50.f + rand() % 10);
    }
    return Outcome::Done;
}
}

// 职责：处理该视觉族的出生或固定步动作。
// 入口：Archery。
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
Outcome ModelMotion::OnModelArrowGamble()
{
    {
        vec3_t vLight;
        Vector(0.2f, 0.8f, 0.5f, vLight);

        o->Angle[1] += (60.f) * FPS_ANIMATION_FACTOR;

        for (int j = 0; j < 2; j++)
        {
            Vector((float)(rand() % 32 - 16), (float)(rand() % 64 - 32), (float)(rand() % 32 - 16), Position);
            VectorAdd(Position, o->Position, Position);

            CreateParticleFpsChecked(BITMAP_SPARK + 1, Position, o->Angle, vLight, 30, 1.f);
        }

        VectorCopy(o->Position, o->EyeLeft);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, vLight, 24, 1.0f);

        Vector(Luminosity * 0.2f, Luminosity * 0.8f, Luminosity * 0.5f, vLight);
        AddTerrainLight(o->Position[0], o->Position[1], vLight, 2, PrimaryTerrainLight);

        CheckClientArrow(o);
    }
    return Outcome::Done;
}

Outcome ModelMotion::HandleArrowsre06WhenSubTypeIs1()
{
    if (o->Owner == nullptr || !o->Owner->Live || o->Owner->Type != MODEL_PLAYER)
        return Outcome::Done;

    BMD* pModel = &Models[o->Owner->Type];
    if (o->PKKey < 0 || o->PKKey >= pModel->NumBones)
        return Outcome::Done;
    vec3_t vPos;
    pModel->TransformByObjectBone(vPos, o->Owner, o->PKKey);
    VectorCopy(vPos, o->Position);

    if (o->LifeTime >= 15)
    {
        o->Scale *= pow(1.05f, FPS_ANIMATION_FACTOR);
    }
    else
    {
        o->Scale *= pow(0.95f, FPS_ANIMATION_FACTOR);
    }

    CreateSprite(BITMAP_LIGHT, o->Position, o->Scale, o->Light, o->Owner);
    CreateSprite(BITMAP_LIGHT, o->Position, o->Scale * 0.8f, o->Light, o->Owner);

    if (o->LifeTime <= 10)
    {
        o->Alpha *= pow(0.95f, FPS_ANIMATION_FACTOR);
    }

    return Outcome::Resume;
}

Outcome ModelMotion::HandleArrowsre06WhenSubTypeIs0()
{
    if (o->Owner == nullptr || !o->Owner->Live || o->Owner->Type != MODEL_PLAYER)
        return Outcome::Done;

    BMD* pModel = &Models[o->Owner->Type];
    if (o->PKKey < 0 || o->PKKey >= pModel->NumBones)
        return Outcome::Done;
    vec3_t vPos;
    pModel->TransformByObjectBone(vPos, o->Owner, o->PKKey);
    VectorCopy(vPos, o->Position);
    o->Scale -= (1.0f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime <= 15)
    {
        o->Scale += (0.5f) * FPS_ANIMATION_FACTOR;
    }

    return Outcome::Resume;
}

Outcome ModelMotion::OnModelArrowsre06()
{
    {
        if (o->SubType == 0)
        {
            if (const auto result = HandleArrowsre06WhenSubTypeIs0(); result != Outcome::Resume)
                return result;
        }
        else if (o->SubType == 1)
        {
            if (const auto result = HandleArrowsre06WhenSubTypeIs1(); result != Outcome::Resume)
                return result;
        }
#ifdef PJH_ADD_PANDA_CHANGERING
        else if (o->SubType == 2)
        {
            if (o->Owner == nullptr || !o->Owner->Live || o->Owner->Type != MODEL_PLAYER ||
                o->Owner->BoneTransform == nullptr)
                return Outcome::Done;

            vec3_t vRelativePos;
            BMD*   b = &Models[o->Owner->Type];
            if (b->NumBones <= 20)
                return Outcome::Done;

            if (o->LifeTime > 15)
            {
                o->Scale *= pow(0.9f, FPS_ANIMATION_FACTOR);
            }
            else if ((int)o->LifeTime == 15)
            {
                o->Scale = 2.f;
            }
            else
            {
                o->Scale *= pow(0.65f, FPS_ANIMATION_FACTOR);
            }

            if (o->PKKey == 0)
            {
                Vector(13.f, 14.f, -10.f, vRelativePos);
                b->TransformPosition(o->Owner->BoneTransform[20], vRelativePos, o->Position);
                VectorAdd(o->Position, o->Owner->Position, o->Position);
            }
            else
            {
                Vector(13.f, 14.f, 10.f, vRelativePos);
                b->TransformPosition(o->Owner->BoneTransform[20], vRelativePos, o->Position);
                VectorAdd(o->Position, o->Owner->Position, o->Position);
            }

            CreateSprite(BITMAP_LIGHT, o->Position, o->Scale, o->Light, o->Owner);
            CreateSprite(BITMAP_LIGHT, o->Position, o->Scale * 0.8f, o->Light, o->Owner);

            if (o->LifeTime <= 10)
            {
                o->Alpha *= pow(0.95f, FPS_ANIMATION_FACTOR);
            }
        }
#endif  //PJH_ADD_PANDA_CHANGERING
    }
    return Outcome::Done;
}
}

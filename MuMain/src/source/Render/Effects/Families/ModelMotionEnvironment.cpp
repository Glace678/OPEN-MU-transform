// 职责：处理该视觉族的出生或固定步动作。
// 入口：Environment。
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
Outcome ModelMotion::On9()
{
    VectorScale(o->Direction, o->Velocity, Position);
    VectorAddScaled(Position, o->Position, o->Position, FPS_ANIMATION_FACTOR);
    //        o->Position[2] -= o->Velocity;
    o->Velocity += (3.f) * FPS_ANIMATION_FACTOR;
    o->Angle[0] += (5.f * o->Velocity) * FPS_ANIMATION_FACTOR;  //rand()%20+20.f) ;

    if (o->Position[2] < 350.f && o->PKKey == 0)
    {
        o->PKKey      = 1;
        int PositionX = (int)(o->Position[0] / TERRAIN_SCALE);
        int PositionY = (int)(o->Position[1] / TERRAIN_SCALE);
        AddWaterWave(PositionX, PositionY, 2, -1000);
    }
    return Outcome::Done;
}

void ModelMotion::HandleShiny6WhenRandFpsCheck2(auto& vWorldPos)
{
    vWorldPos[2] -= 20.f;
    CreateParticleFpsChecked(o->Type, vWorldPos, o->Angle, o->Light, 0, o->Scale);
}

void ModelMotion::HandleShiny6WhenPModelAfterBonesIBoneDummy(auto& iBone, auto& pModel, auto& vRelativePos,
                                                             auto& vWorldPos)
{
    pModel->TransformPosition(o->Owner->BoneTransform[iBone], vRelativePos, vWorldPos, false);
    VectorScale(vWorldPos, pModel->BodyScale, vWorldPos);
    VectorAdd(vWorldPos, o->Owner->Position, vWorldPos);
    if (Render::Effects::VisualChance(2))
    {
        HandleShiny6WhenRandFpsCheck2(vWorldPos);
    }
}

Outcome ModelMotion::OnBitmapShiny6()
{
    switch (o->SubType)
    {
        case 0:
            Position[0] = o->Position[0] + (float)(rand() % 500 - 250);
            Position[1] = o->Position[1] + (float)(rand() % 500 - 250);
            Position[2] = o->Position[2] - (float)(rand() % 100) + 150.0f;
            CreateParticleFpsChecked(o->Type, Position, o->Angle, o->Light, 0, o->Scale);
            break;
        case 1:
        case 2:
            if (o->Owner == NULL || o->Owner->Live == false || o->Owner->BoneTransform == nullptr ||
                o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS)
                o->Live = false;
            else
            {
                o->LifeTime = 100;
                BMD* pModel = &Models[o->Owner->Type];
                if (pModel->NumBones <= 0 || pModel->Bones == nullptr)
                    break;
                int    iBone = rand() % pModel->NumBones;
                vec3_t vRelativePos, vWorldPos;
                Vector(0.f, 0.f, 100.f, vRelativePos);
                if (!pModel->Bones[iBone].Dummy)
                {
                    HandleShiny6WhenPModelAfterBonesIBoneDummy(iBone, pModel, vRelativePos, vWorldPos);
                }
            }
            break;
        case 3: {
            if (o->Owner == nullptr || !o->Owner->Live || o->Owner->Type < 0 || o->Owner->Type >= MAX_MODELS)
            {
                o->Live = false;
                break;
            }
            int iNumBones = Models[o->Owner->Type].NumBones;
            if (iNumBones <= 0)
            {
                break;
            }
            vec3_t Position, P, dp;
            vec3_t vFirePosition;

            float Matrix[3][4];
            Models[o->Owner->Type].TransformByObjectBone(vFirePosition, o->Owner, rand() % iNumBones);
            Vector(0.f, -20.f, 0.f, P);
            AngleMatrix(o->Owner->Angle, Matrix);
            VectorRotate(P, Matrix, dp);
            VectorAdd(dp, vFirePosition, Position);
            CreateSprite(BITMAP_SHINY + 6, Position, 2.0f, o->Light, o, 0, 1);
        }
        break;
    }
    return Outcome::Done;
}

Outcome ModelMotion::HandleLightWhenSubTypeIs2()
{
    if (o->Owner == nullptr || !o->Owner->Live || !g_isCharacterBuff(o->Owner, eBuff_AddAG))
    {
        o->LifeTime = 0;
        return Outcome::Done;
    }
    o->LifeTime = 10;

    if (g_isCharacterBuff(o->Owner, eBuff_Cloaking))
        return Outcome::Done;

    o->Velocity += FPS_ANIMATION_FACTOR;

    if (((int)(o->Velocity) % 50) == 0)
    {
        if (o->Owner != NULL)
        {
            vec3_t Position;
            o->Angle[2] += 50.f;
            VectorCopy(o->Owner->Position, Position);

            o->Position[0] = o->Owner->Position[0] + sinf(o->Angle[2] * 0.1f) * 80.f;
            o->Position[1] = o->Owner->Position[1] + cosf(o->Angle[2] * 0.1f) * 80.f;
            o->Position[2] = o->Owner->Position[2] + 50;

            CreateJointFpsChecked(BITMAP_JOINT_HEALING, o->Position, o->Position, o->Angle, 9, o->Owner, 15.f);
        }
    }

    return Outcome::Resume;
}

Outcome ModelMotion::OnBitmapLight()
{
    if (o->SubType == 0)
    {
        VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
        //o->Direction[2] -= .35f;
        o->Direction[2] -= .01f * FPS_ANIMATION_FACTOR;

        CreateParticleFpsChecked(BITMAP_LIGHT, o->Position, o->Angle, o->Light, 1, o->Scale);
        if (o->Direction[2] < -2.f)
        {
            o->LifeTime = 0;
            /*vec3_t Light = { 1.f, 1.f, 1.f};
    CreateParticleFpsChecked(BITMAP_EXPLOTION,o->Position,o->Angle,o->Light);*/
        }
    }
    else if (o->SubType == 1)
    {
        if (o->Owner == nullptr || !o->Owner->Live || !g_isCharacterBuff(o->Owner, eBuff_Life))
        {
            o->LifeTime = 0;
            return Outcome::Done;
        }
        o->LifeTime = 10;

        if (g_isCharacterBuff(o->Owner, eBuff_Cloaking))
            return Outcome::Done;

        if (!Render::Effects::VisualChance(1))
        {
            return Outcome::Done;
        }

        Vector(1.f, 0.5f, 0.1f, Light);
        Vector(0.f, 0.f, 0.f, Angle);

        Index      = rand() % 7;
        Luminosity = g_byUpperBoneLocation[Index];
        CreateParticleFpsChecked(BITMAP_LIGHT, o->Position, Angle, Light, 4, Luminosity, o->Owner);

        Luminosity = g_byUpperBoneLocation[6 - Index];
        CreateParticleFpsChecked(BITMAP_LIGHT, o->Position, Angle, Light, 4, Luminosity, o->Owner);
    }
    else if (o->SubType == 2)
    {
        if (const auto result = HandleLightWhenSubTypeIs2(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 3)  // Ancient blur
    {
        o->Velocity += FPS_ANIMATION_FACTOR;
        if (((int)o->LifeTime % 15) == 0)
        {
            o->LifeTime = (int)o->LifeTime - 0.01;
            if (o->Owner != NULL)
            {
                vec3_t Position;
                o->Angle[2] += 180;
                VectorCopy(o->Owner->Position, Position);

                o->Position[0] = o->Owner->Position[0] + sinf(o->Angle[2] * 0.1f) * 50.f;
                o->Position[1] = o->Owner->Position[1] + cosf(o->Angle[2] * 0.1f) * 50.f;
                o->Position[2] = o->Owner->Position[2] + 20;

                CreateJointFpsChecked(BITMAP_JOINT_HEALING, o->Position, o->Position, o->Angle, 9, o->Owner, 10.f);
            }
        }
    }
    return Outcome::Done;
}

void ModelMotion::HandleBigMeteo1WhenTerrainWallIndexTWNOGROUNDNotTWNOGROUND()
{
    Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        o->Position[2] = Height;
        o->Live        = false;
        EarthQuake     = (float)(rand() % 8 - 8) * 0.1f;
        for (int j = 0; j < 5; j++)
        {
            if (Render::Effects::VisualChance(1))
            {
                CreateEffectFpsChecked(MODEL_METEO1 + rand() % 2, o->Position, o->Angle, o->Light, 0);
            }
        }
    }
}

Outcome ModelMotion::OnModelBigMeteo1()
{
    Index = TERRAIN_INDEX_REPEAT((int)o->Position[0] / 100, (int)o->Position[1] / 100);
    if ((TerrainWall[Index] & TW_NOGROUND) != TW_NOGROUND)
    {
        HandleBigMeteo1WhenTerrainWallIndexTWNOGROUNDNotTWNOGROUND();
    }
    VectorAddScaled(o->Position, o->Direction, o->Position, FPS_ANIMATION_FACTOR);
    o->Angle[0] += (10.f / o->Scale) * FPS_ANIMATION_FACTOR;
    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, o->Light, 3);

    return Outcome::Stop;
}

Outcome ModelMotion::OnModelSnow2()
{
    if (o->SubType == 5)
    {
        if (o->Owner == nullptr || !o->Owner->Live)
        {
            o->Live = false;
            return Outcome::Done;
        }
        VectorAdd(o->Owner->Position, o->StartPosition, o->Position);
        return Outcome::Done;
    }
    else if (o->SubType == 11)
    {
        if (o->LifeTime < 10)
        {
            o->Alpha *= pow(0.8f, FPS_ANIMATION_FACTOR);
        }
        return Outcome::Done;
    }
    else if (o->SubType == 13 || o->SubType == 14)
    {
        o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;

        o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        o->Angle[0] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        o->Angle[1] += (0.5f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        if (o->Position[2] + o->Direction[2] <= Height)
        {
            o->Position[2] = Height;
            o->HeadAngle[0] *= pow(0.6f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[1] *= pow(0.6f, FPS_ANIMATION_FACTOR);
            o->HeadAngle[2] += (1.0f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            if (o->HeadAngle[2] < 0.5f)
                o->HeadAngle[2] = 0;

            o->Alpha -= (0.1f) * FPS_ANIMATION_FACTOR;
        }

        return Outcome::Done;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelBone1()
{
    if (o->SubType == 5)
    {
        if (o->Owner == nullptr || !o->Owner->Live)
        {
            o->Live = false;
            return Outcome::Done;
        }
        VectorAddScaled(o->Owner->Position, o->StartPosition, o->Position, FPS_ANIMATION_FACTOR);
        return Outcome::Done;
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelSnow1()
{
    o->Direction[2] -= (2.5f) * FPS_ANIMATION_FACTOR;
    CheckTargetRange(o);
    return Outcome::Done;
}

void ModelMotion::HandleTotemgolemPart1WhenPosition2Direction2AtMostHeight()
{
    o->Position[2] = Height;
    o->HeadAngle[0] *= pow(0.8f, FPS_ANIMATION_FACTOR);
    o->HeadAngle[1] *= pow(0.8f, FPS_ANIMATION_FACTOR);
    o->HeadAngle[2] += (0.6f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    if (o->HeadAngle[2] < 5.0f)
        o->HeadAngle[2] = 0;

    o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
}

void ModelMotion::HandleTotemgolemPart1WhenSubTypeIs0()
{
    o->Angle[0] += (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
}

void ModelMotion::HandleTotemgolemPart1OtherwiseSubTypeIs0()
{
    o->Angle[0] -= (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
    o->Angle[1] -= (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
}

void ModelMotion::HandleTotemgolemPart1OtherwisePosition2Direction2AtMostHeight()
{
    if (o->SubType == 0)
    {
        HandleTotemgolemPart1WhenSubTypeIs0();
    }
    else
    {
        HandleTotemgolemPart1OtherwiseSubTypeIs0();
    }
}

Outcome ModelMotion::OnModelTotemgolemPart1()
{
    o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Light, Light);

    o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 20;

    if (o->Position[2] + o->Direction[2] <= Height)
    {
        HandleTotemgolemPart1WhenPosition2Direction2AtMostHeight();
    }
    else
    {
        HandleTotemgolemPart1OtherwisePosition2Direction2AtMostHeight();
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelShadowPawnAnkleLeft()
{
    o->HeadAngle[2] -= (o->Gravity) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Light, Light);

    o->Position[0] += (o->HeadAngle[0]) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (o->HeadAngle[1]) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (o->HeadAngle[2]) * FPS_ANIMATION_FACTOR;

    Height = RequestTerrainHeight(o->Position[0], o->Position[1]) + 20;

    if (o->Position[2] + o->Direction[2] <= Height)
    {
        o->Position[2] = Height;
        o->HeadAngle[0] *= pow(0.5f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[1] *= pow(0.5f, FPS_ANIMATION_FACTOR);
        o->HeadAngle[2] += (0.6f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        if (o->HeadAngle[2] < 5.0f)
            o->HeadAngle[2] = 0;

        o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (o->SubType == 0)
        {
            o->Angle[0] += (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            o->Angle[1] += (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        }
        else
        {
            o->Angle[0] -= (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
            o->Angle[1] -= (0.15f * o->LifeTime) * FPS_ANIMATION_FACTOR;
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelFeatherForeign()
{
    {
        switch (o->SubType)
        {
            case 4: {
                o->Light[0] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Alpha *= pow(0.97f, FPS_ANIMATION_FACTOR);

                VectorAdd(o->EyeRight, o->Angle, o->Angle);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnBitmapJointForce()
{
    if (o->SubType == 0)
    {
        if (o->LifeTime < 11 && (int)o->LifeTime % 2 == 0)
        {
            Vector(90.f, 0.f, 0.f, o->Angle);
            o->HeadAngle[2] += (72.f) * FPS_ANIMATION_FACTOR;
            AngleMatrix(o->HeadAngle, Matrix);
            VectorRotate(o->Direction, Matrix, Position);
            VectorAdd(o->StartPosition, Position, Position);

            Position[2] += rand() % 400 + 700.f;
            CreateJointFpsChecked(BITMAP_FLASH, Position, Position, o->Angle, 5, o, 110.f);
        }
    }
    else if (o->SubType == 1)
    {
        if (o->LifeTime < 11 && (int)o->LifeTime % 2 == 0)
        {
            Vector(90.f, 0.f, 0.f, o->Angle);
            o->HeadAngle[2] += (72.f) * FPS_ANIMATION_FACTOR;
            AngleMatrix(o->HeadAngle, Matrix);
            VectorRotate(o->Direction, Matrix, Position);
            VectorAdd(o->StartPosition, Position, Position);

            Position[2] += 100.f;
            CreateJointFpsChecked(BITMAP_JOINT_THUNDER + 1, Position, Position, o->Angle, 6, o, 80.f);
            CreateJointFpsChecked(BITMAP_JOINT_THUNDER + 1, Position, Position, o->Angle, 6, o, 80.f);
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelFeather()
{
    {
        switch (o->SubType)
        {
            case 2: {
                o->Light[0] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Scale *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Alpha *= pow(0.97f, FPS_ANIMATION_FACTOR);
                VectorAdd(o->EyeRight, o->Angle, o->Angle);
            }
            break;
            case 0: {
                o->Light[0] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Alpha *= pow(0.97f, FPS_ANIMATION_FACTOR);

                VectorAdd(o->EyeRight, o->Angle, o->Angle);
            }
            break;
            case 3: {
                o->Light[0] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Alpha *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Scale *= pow(0.97f, FPS_ANIMATION_FACTOR);

                VectorAdd(o->EyeRight, o->Angle, o->Angle);
            }
            break;
            case 1: {
                o->Light[0] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[1] *= pow(0.97f, FPS_ANIMATION_FACTOR);
                o->Light[2] *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Alpha *= pow(0.97f, FPS_ANIMATION_FACTOR);

                o->Scale *= pow(0.99f, FPS_ANIMATION_FACTOR);

                VectorAdd(o->EyeRight, o->Angle, o->Angle);
            }
            break;
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnBitmapRingOfGradation()
{
    {
        if (o->SubType == 0)
        {
            if ((int)o->LifeTime == 20)
                return Outcome::Done;

            o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;

            o->Light[0] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);

            o->Alpha *= pow(1.0f / (1.1f), FPS_ANIMATION_FACTOR);
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelEffectUmbrellaDie()
{
    {
        if (o->SubType == 0)
        {
            if ((int)o->LifeTime == 28 || (int)o->LifeTime == 18 || (int)o->LifeTime == 8)
            {
                vec3_t vLight;
                Vector(1.0f, 0.2f, 0.5f, vLight);
                CreateEffectFpsChecked(BITMAP_RING_OF_GRADATION, o->Owner != nullptr ? o->Owner->Position : o->Position,
                                       o->Angle, vLight, 0, o->Owner, 0, 0, 0, 0, 1.2f);
            }
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelEffectUmbrellaGold()
{
    {
        o->Angle[0] += (10.f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += ((o->Direction[0] * 2.2f)) * FPS_ANIMATION_FACTOR;
        o->Position[1] += ((o->Direction[1] * 2.2f)) * FPS_ANIMATION_FACTOR;
        o->Position[2] += ((o->Gravity * 1.5f)) * FPS_ANIMATION_FACTOR;
        o->Gravity -= (1.5f) * FPS_ANIMATION_FACTOR;

        Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
        if (o->Position[2] < Height)
        {
            o->Position[2] = Height;
            o->Gravity     = -o->Gravity * 0.3f;
            o->LifeTime -= (2) * FPS_ANIMATION_FACTOR;
        }
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnModelEffectEgGuardiandefenderAttack2()
{
    {
        if (o->LifeTime <= 18)
        {
            o->Light[0] *= pow(1.0f / (1.4f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.4f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.4f), FPS_ANIMATION_FACTOR);
            o->Scale *= pow(1.1f, FPS_ANIMATION_FACTOR);
        }
        CreateSprite(BITMAP_SHOCK_WAVE, o->Position, o->Scale, o->Light, o->Owner);
        CreateParticleFpsChecked(BITMAP_FIRE + 2, o->Position, o->Angle, o->Light, 16, 2.5f);
    }
    return Outcome::Done;
}

Outcome ModelMotion::OnBitmapShiny4()
{
    {
        vec3_t vPosition, Light;
        VectorCopy(o->Position, vPosition);
        VectorCopy(o->Light, Light);
        Vector(vPosition[0] + rand() % 100 - 40, vPosition[1] + rand() % 100 - 40, vPosition[2] + rand() % 100 + 50,
               vPosition);
        CreateParticleFpsChecked(BITMAP_SHINY + 4, vPosition, o->Angle, Light, 2, o->Scale);
    }
    return Outcome::Done;
}
}

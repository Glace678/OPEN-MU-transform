// 职责：处理该视觉族的出生或固定步动作。
// 入口：Lightning。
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
Outcome ModelBirth::OnBitmapEnergy()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 20;
        Vector(0.f, -60.f, 0.f, o->Direction);
        o->Position[2] += (100.f) * FPS_ANIMATION_FACTOR;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelLightningOrb()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;
            Vector(0.f, -60.f, 0.f, o->Direction);
            o->Position[2] += (100.f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 18;
        }
    }
    return Outcome::Done;
    // ChainLighting
    return Outcome::Done;
}

Outcome ModelBirth::OnModelChainLightning()
{
    {
        switch (o->SubType)
        {
            case 0:
            case 1:
            case 2: {
                o->LifeTime = 20;
            }
            break;
        }
    }
    return Outcome::Done;
    // Drain Life
    return Outcome::Done;
}

Outcome ModelBirth::OnModelLightningShock()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;
            o->Position[2] += (280.f) * FPS_ANIMATION_FACTOR;
            o->Velocity = 0.0f;
            o->Gravity  = 1.0f;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 12;
            vec3_t vLight;
            Vector(1.0f, 0.8f, 0.5f, vLight);
            CreateEffect(BITMAP_DAMAGE_01_MONO, o->Position, o->Angle, vLight, 1);
            Vector(1.0f, 0.0f, 0.0f, vLight);
            CreateEffect(BITMAP_DAMAGE_01_MONO, o->Position, o->Angle, vLight, 1);

            // magic_ground
            vec34_t Matrix;
            vec3_t  vAngle, vDirection, vPosition;
            float   fAngle;
            Vector(1.0f, 0.2f, 0.05f, vLight);
            for (int i = 0; i < 5; ++i)
            {
                Vector(0.f, 150.f, 0.f, vDirection);
                fAngle = o->Angle[2] + i * 72.f;
                Vector(0.f, 0.f, fAngle, vAngle);
                AngleMatrix(vAngle, Matrix);
                VectorRotate(vDirection, Matrix, vPosition);
                VectorAdd(vPosition, o->Position, vPosition);

                CreateEffect(BITMAP_MAGIC, vPosition, o->Angle, vLight, 12);
            }

            Vector(1.0f, 0.4f, 0.2f, vLight);
            VectorCopy(o->Position, vPosition);
            vPosition[2] = RequestTerrainHeight(vPosition[0], vPosition[1]) + 10;

            for (int i = 0; i < 3; ++i)
                CreateEffect(MODEL_KNIGHT_PLANCRACK_A, vPosition, o->Angle, vLight, 1, o, 0, 0, 0, 0,
                             rand() % 4 * 0.1f + 1.0f);
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 15;
            vec3_t vLight;
            vec3_t vPosition;
            Vector(1.0f, 0.4f, 0.2f, vLight);
            VectorCopy(o->Position, vPosition);
            vPosition[2] = RequestTerrainHeight(vPosition[0], vPosition[1]) + 10;

            for (int i = 0; i < 3; ++i)
                CreateEffect(MODEL_KNIGHT_PLANCRACK_A, o->Position, o->Angle, vLight, 1, o, 0, 0, 0, 0,
                             rand() % 4 * 0.1f + 0.5f);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapLightning1()
{
    if (o->SubType == 0)
    {
        o->LifeTime = 10;
        o->Scale    = 1.5f;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime = 50;
        o->Alpha    = 0.01f;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapJointThunder()
{
    {
        o->LifeTime = 20;

        VectorCopy(o->Position, o->StartPosition);
        o->StartPosition[2] += (800.0f);
    }
    return Outcome::Done;
}

void ModelBirth::HandleShockWaveWhenSubTypeIs10()
{
    o->LifeTime = 1;
    o->Scale    = 2.f;

    o->Light[0] *= 2.3f;
    o->Light[1] *= 2.3f;
    o->Light[2] *= 2.3f;
}

void ModelBirth::HandleShockWaveWhenSubTypeIs14()
{
    o->LifeTime = 30;
    o->Alpha    = 0.0f;
    o->PKKey    = 0;
    VectorCopy(o->Light, o->EyeRight);
}

void ModelBirth::HandleShockWaveWhenSubTypeIs0()
{
    o->LifeTime = 30;
    o->Scale    = 20.f;
}

void ModelBirth::HandleShockWaveWhenSubTypeIs1()
{
    o->LifeTime = 20;
    o->Scale    = (rand() % 10 + 10.f) / 10.f;
}

void ModelBirth::HandleShockWaveWhenSubTypeIs2()
{
    o->LifeTime = 20;
    o->Scale    = (rand() % 10 + 10.f) / 10.f;
}

Outcome ModelBirth::OnBitmapShockWave()
{
    if (o->SubType == 0)
    {
        HandleShockWaveWhenSubTypeIs0();
    }
    else if (o->SubType == 1)
    {
        HandleShockWaveWhenSubTypeIs1();
    }
    else if (o->SubType == 2)
    {
        HandleShockWaveWhenSubTypeIs2();
    }
    else if (o->SubType == 3)
    {
        o->LifeTime = 15;
        o->Scale    = 1.f;
    }
    else if (o->SubType == 4)
    {
        o->LifeTime = 10;
        o->Scale    = (rand() % 6 + 6.f) / 10.f;
    }
    else if (o->SubType == 5)
    {
        o->LifeTime = 20;
        o->Scale    = 9.f;
    }
    else if (o->SubType == 6)
    {
        o->LifeTime = 50;
        o->Scale    = 9.f;
    }
    else if (o->SubType == 7)
    {
        o->LifeTime = 10;
        o->Scale    = 1.f;
    }
    else if (o->SubType == 8)
    {
        o->LifeTime = 10;
        o->Scale    = (rand() % 10 + 10.f) / 5.f;
    }
    else if (o->SubType == 9)
    {
        o->LifeTime = 5;
        o->Scale    = 5.f;
    }
    else if (o->SubType == 10)
    {
        HandleShockWaveWhenSubTypeIs10();
    }
    else if (o->SubType == 11)
    {
        o->LifeTime = 20;
        o->Scale    = (rand() % 10 + 10.f) / 10.f;
    }
    else if (o->SubType == 12)
    {
        o->LifeTime = 10;
        o->Scale    = Scale;
    }
    else if (o->SubType == 13)
    {
        o->LifeTime = 40;
        o->Scale    = (rand() % 10 + 20.f) / 7.f;
    }
    else if (o->SubType == 14)
    {
        HandleShockWaveWhenSubTypeIs14();
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapJointThunder1()
{
    o->LifeTime = 10;

    if (o->Owner != NULL && o->SubType == 0)
    {
        float  Matrix[3][4];
        vec3_t p, p2;

        Vector(-25.f, -80.f, 0.f, p);
        AngleMatrix(o->Owner->Angle, Matrix);
        VectorRotate(p, Matrix, p2);
        VectorAdd(p2, o->Position, o->Position);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnBitmapChromeEnergy2()
{
    if (o->SubType == 0)
    {
        o->LifeTime         = 30;
        o->StartPosition[0] = 1.5;
        o->StartPosition[1] = 1.5;
    }
    return Outcome::Done;
}

void ModelBirth::HandleFenrirThunderWhenSubTypeIs0()
{
    o->LifeTime     = 100;
    o->Scale        = 0.3f + (float)(rand() % 100) * 0.002f;
    o->m_iAnimation = 0;
    o->Alpha        = 0.7f;

    o->Angle[0] = rand() % 360;
    o->Angle[1] = rand() % 360;
    o->Angle[2] = rand() % 360;

    VectorCopy(Light, o->Light);

    vec3_t vPos;
    Vector(0.0f, 0.0f, 0.0f, vPos);
    BMD* p_b     = &Models[o->Owner->Type];
    int  irandom = rand() % 30;

    if (irandom >= 1 && irandom <= 2)
    {
        p_b->TransformPosition(BoneTransform[10], vPos, o->Position, false);
    }
    else if (irandom == 3)
    {
        o->Scale -= (0.2f) * FPS_ANIMATION_FACTOR;
        p_b->TransformPosition(BoneTransform[14], vPos, o->Position, false);
    }
    else if (irandom >= 4 && irandom <= 5)
    {
        p_b->TransformPosition(BoneTransform[2], vPos, o->Position, false);
    }
    else if (irandom >= 6 && irandom <= 7)
    {
        o->Scale -= (0.2f) * FPS_ANIMATION_FACTOR;
        if (Render::Effects::VisualChance(2))
            p_b->TransformPosition(BoneTransform[50], vPos, o->Position, false);
        else
            p_b->TransformPosition(BoneTransform[51], vPos, o->Position, false);
    }
    else if (irandom == 8)
    {
        o->Scale -= (0.2f) * FPS_ANIMATION_FACTOR;
        p_b->TransformPosition(BoneTransform[53], vPos, o->Position, false);
    }
    else if (irandom >= 9 && irandom <= 10)
    {
        o->Live  = false;
        o->Alpha = 0.0f;
    }
    else
    {
        o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
        o->Position[0] += (rand() % 240 - 120) * FPS_ANIMATION_FACTOR;
        o->Position[1] += (rand() % 10 - 5) * FPS_ANIMATION_FACTOR;
        o->Position[2] += (110) * FPS_ANIMATION_FACTOR;
    }

    vec3_t vLight;
    vLight[0] = o->Light[0] - 0.3f;
    vLight[1] = o->Light[1] - 0.3f;
    vLight[2] = o->Light[2] - 0.3f;
    CreateSprite(BITMAP_LIGHT, o->Position, 2.0f, vLight, o);
}

void ModelBirth::HandleFenrirThunderWhenSubTypeIs1()
{
    o->LifeTime     = 100;
    o->Scale        = 0.3f + (float)(rand() % 100) * 0.002f;
    o->Alpha        = 1.0f;
    o->m_iAnimation = 0;

    o->Angle[0] = rand() % 360;
    o->Angle[1] = rand() % 360;
    o->Angle[2] = rand() % 360;

    VectorCopy(Light, o->Light);

    o->Position[0] += (rand() % 40 - 20) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 40 - 20) * FPS_ANIMATION_FACTOR;
    o->Position[2] += (rand() % 40 - 20) * FPS_ANIMATION_FACTOR;

    vec3_t vLight;
    vLight[0] = o->Light[0] - 0.3f;
    vLight[1] = o->Light[1] - 0.3f;
    vLight[2] = o->Light[2] - 0.3f;
    CreateSprite(BITMAP_LIGHT, o->Position, 2.0f, vLight, o);
}

Outcome ModelBirth::OnModelFenrirThunder()
{
    {
        if (o->SubType == 0)
        {
            HandleFenrirThunderWhenSubTypeIs0();
        }
        else if (o->SubType == 1)
        {
            HandleFenrirThunderWhenSubTypeIs1();
        }
        else if (o->SubType == 2)
        {
            o->LifeTime     = 4;
            o->Scale        = 0.1f + (float)(rand() % 100) * 0.002f;
            o->Alpha        = 1.0f;
            o->m_iAnimation = 0;

            o->Angle[0] = rand() % 360;
            o->Angle[1] = rand() % 360;
            o->Angle[2] = rand() % 360;

            VectorCopy(Light, o->Light);

            o->Position[0] += (rand() % 40 - 20) * FPS_ANIMATION_FACTOR;
            o->Position[1] += (rand() % 40 - 20) * FPS_ANIMATION_FACTOR;
            o->Position[2] += (rand() % 40 - 20) * FPS_ANIMATION_FACTOR;

            vec3_t vLight;
            vLight[0] = o->Light[0] - 0.3f;
            vLight[1] = o->Light[1] - 0.3f;
            vLight[2] = o->Light[2] - 0.3f;
            CreateSprite(BITMAP_LIGHT, o->Position, 2.0f, vLight, o);
        }
        else if (o->SubType == 3)
        {
            o->LifeTime     = 4;
            o->Scale        = 0.5f + (float)(rand() % 100) * 0.002f;
            o->Alpha        = 1.0f;
            o->m_iAnimation = 0;

            o->Angle[0] = rand() % 360;
            o->Angle[1] = rand() % 360;
            o->Angle[2] = rand() % 360;

            VectorCopy(Light, o->Light);

            o->Position[0] += (rand() % 160 - 80) * FPS_ANIMATION_FACTOR;
            o->Position[1] += (rand() % 160 - 80) * FPS_ANIMATION_FACTOR;
            o->Position[2] += (rand() % 160 - 80) * FPS_ANIMATION_FACTOR;

            vec3_t vLight;
            vLight[0] = o->Light[0] - 0.3f;
            vLight[1] = o->Light[1] - 0.3f;
            vLight[2] = o->Light[2] - 0.3f;
            CreateSprite(BITMAP_LIGHT, o->Position, 2.0f, vLight, o);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelFenrirFootThunder()
{
    o->LifeTime     = 200;
    o->m_iAnimation = 0;
    VectorCopy(Position, o->Position);
    VectorCopy(Light, o->Light);
    o->Alpha       = 1.0f;
    o->m_dwTime    = timeGetTime();
    o->Position[2] = 0.0f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelTwintailEffect()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 200;
            VectorCopy(Position, o->Position);
            VectorCopy(Light, o->Light);
            o->Alpha        = 1.0f;
            o->Position[2]  = 0.0f;
            o->m_dwTime     = timeGetTime();
            o->m_iAnimation = 0;
        }
        else if (o->SubType == 1 || o->SubType == 2)
        {
            o->LifeTime = 50;
            o->Scale    = 3.5f;
            VectorCopy(Position, o->Position);
            VectorCopy(Light, o->Light);
            o->Alpha       = 1.0f;
            o->Position[2] = 0.0f;
            o->Angle[0]    = 0.0f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectThunderNapinAttack1()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 30;
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 30;
        }
    }
    return Outcome::Done;
}

void ModelBirth::HandleShockwave01WhenSubTypeIs4()
{
    o->Velocity = 0.6f;
    o->LifeTime = 12.0f;
    o->Scale    = Scale;
    vec3_t vPos, vDir;
    VectorCopy(o->Position, vPos);
    VectorCopy(o->Owner->StartPosition, vDir);
    vPos[2] = RequestTerrainHeight(vPos[0], vPos[1]);
    vDir[2] = RequestTerrainHeight(vDir[0], vDir[1]);
    VectorSubtract(vPos, vDir, vDir);
    VectorNormalize(vDir);
    VectorScale(vDir, 30, vDir);
    VectorCopy(vDir, o->StartPosition);
    vec3_t Transpos;
    VectorNormalize(vDir);
    VectorScale(vDir, 150.0f, vDir);
    VectorCopy(vDir, Transpos);
    VectorAddScaled(o->Position, Transpos, o->Position, FPS_ANIMATION_FACTOR);
}

Outcome ModelBirth::OnModelShockwave01()
{
    {
        if (o->Owner == NULL)
        {
            o->Live = false;
            return Outcome::Done;
        }

        o->Scale = Scale;
        VectorCopy(Light, o->Light);
        if (o->SubType == 1)
        {
            o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_DRAGONLORE].PlaySpeed;
            o->LifeTime = 5.0f / o->Velocity;
        }
        else if (o->SubType == 2)
        {
            o->Velocity = 0.3f;
            o->LifeTime = 5.0f / o->Velocity;
        }
        else if (o->SubType == 3)
        {
            o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_DARKSIDE_READY].PlaySpeed * 2.0f;
            o->LifeTime = 5.0f / o->Velocity;
            o->Scale    = Scale;
            vec3_t vPos, vDir;
            VectorCopy(o->Position, vPos);
            VectorCopy(o->Owner->StartPosition, vDir);
            vPos[2] = RequestTerrainHeight(vPos[0], vPos[1]);
            vDir[2] = RequestTerrainHeight(vDir[0], vDir[1]);
            VectorSubtract(vPos, vDir, vDir);
            VectorNormalize(vDir);
            VectorScale(vDir, 30, vDir);
            VectorCopy(vDir, o->StartPosition);
            vec3_t Transpos;
            VectorScale(vDir, 5.0f, vDir);
            VectorCopy(vDir, Transpos);
            VectorAddScaled(o->Position, Transpos, o->Position, FPS_ANIMATION_FACTOR);
        }
        else if (o->SubType == 4)
        {
            HandleShockwave01WhenSubTypeIs4();
        }
        else
        {
            o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_GIANTSWING].PlaySpeed * 2.0f;
            o->LifeTime = 5.0f / o->Velocity;

            vec3_t vPos, vDir;
            VectorCopy(o->Position, vPos);
            VectorCopy(o->Owner->Position, vDir);
            vPos[2] = RequestTerrainHeight(vPos[0], vPos[1]);
            vDir[2] = RequestTerrainHeight(vDir[0], vDir[1]);
            VectorSubtract(vPos, vDir, vDir);
            VectorNormalize(vDir);
            VectorScale(vDir, 30, vDir);
            VectorCopy(vDir, o->StartPosition);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShockwave02()
{
    {
        o->Scale = Scale;
        VectorCopy(Light, o->Light);
        o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_GIANTSWING].PlaySpeed * 2.0f;
        o->LifeTime = 14.0f / o->Velocity;

        vec3_t vPos, vDir;
        VectorCopy(o->Position, vPos);
        VectorCopy(o->Owner->Position, vDir);
        vPos[2] = RequestTerrainHeight(vPos[0], vPos[1]);
        vDir[2] = RequestTerrainHeight(vDir[0], vDir[1]);
        VectorSubtract(vPos, vDir, vDir);
        VectorNormalize(vDir);
        VectorScale(vDir, 25, vDir);
        VectorCopy(vDir, o->StartPosition);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShockwaveSpin01()
{
    {
        o->Scale = Scale;
        VectorCopy(Light, o->Light);
        o->Velocity = Models[o->Owner->Type].Actions[PLAYER_SKILL_GIANTSWING].PlaySpeed;
        o->LifeTime = 8.0f / o->Velocity;
        if (o->SubType == 0)
        {
            o->Velocity *= 2.0f;
        }
        else if (o->SubType == 1)
        {
            o->Velocity *= 3.0f;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelShockwaveGround01()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;
            VectorCopy(Light, o->Light);
            o->Scale = Scale;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 10;
            VectorCopy(Light, o->Light);
            o->Scale = Scale;
        }
        else
        {
            o->LifeTime = 50;
            VectorCopy(Light, o->Light);
            o->Scale = Scale;
        }
    }
    return Outcome::Done;
}
}

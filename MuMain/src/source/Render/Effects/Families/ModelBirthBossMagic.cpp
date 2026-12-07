// 职责：处理该视觉族的出生或固定步动作。
// 入口：BossMagic。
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
#include "ModelBirth.h"
void MoveCharacter(CHARACTER*, OBJECT*);

namespace EffectFamilies
{
Outcome ModelBirth::OnModelBladeSkill()
{
    {
        o->LifeTime = 10;
        o->Scale    = 1.5f;
        if (o->SubType == 1)
        {
            o->Scale    = 1.f;
            o->LifeTime = 14;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike()
{
    {
        VectorCopy(o->Angle, o->HeadAngle);
        VectorCopy(o->Position, o->StartPosition);

        o->LifeTime = 20;  //18;
        o->SubType  = rand() % 100;
        o->Angle[2] += 330.f;
        o->HeadAngle[0] += 80.f;
        o->HeadAngle[2] += 180.f;
        o->Gravity = 50.f;

        o->Weapon = CharacterMachine->PacketSerial++;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike1()
{
    if (o->SubType == 0)
    {
        o->LifeTime  = 35;
        o->Scale     = PKKey / 100.f;
        o->BlendMesh = 0;
    }
    else if (o->SubType == 1)
    {
        o->LifeTime  = 60;
        o->Scale     = PKKey / 100.f;
        o->BlendMesh = 0;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike2()
{
    if (o->SubType == 0 || o->SubType == 1)
    {
        o->LifeTime  = 20;
        o->Scale     = PKKey / 100.f;
        o->BlendMesh = 0;
        if (SubType == 1)
            o->RenderType = RENDER_DARK;
    }
    else if (o->SubType == 2)
    {
        o->LifeTime  = 50;
        o->Scale     = PKKey / 100.f;
        o->BlendMesh = 0;
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike3()
{
    o->LifeTime = 35;
    o->Scale    = PKKey / 100.f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike4()
{
    o->LifeTime  = 35;
    o->Scale     = PKKey / 100.f;
    o->BlendMesh = 0;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike5()
{
    o->LifeTime  = 40;
    o->Scale     = PKKey / 100.f;
    o->BlendMesh = 0;
    if (SubType == 1)
        o->RenderType = RENDER_DARK;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike6()
{
    o->LifeTime = 35;
    o->Scale    = PKKey / 100.f;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike7()
{
    o->LifeTime  = 40;
    o->Scale     = PKKey / 100.f;
    o->BlendMesh = 0;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelSkillFuryStrike8()
{
    o->LifeTime  = 40;
    o->Scale     = PKKey / 100.f;
    o->BlendMesh = 0;
    if (SubType == 1)
        o->RenderType = RENDER_DARK;
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDarkElfSkill()
{
    o->BlendMesh = -2;
    o->LifeTime  = 30;
    o->Scale     = 0.0f;
    Vector(0.f, -40.f, 0.f, o->Direction);
    return Outcome::Done;
}

Outcome ModelBirth::OnModelMayahandskill()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;
            VectorCopy(o->Light, o->StartPosition);
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 20;
            VectorCopy(o->Light, o->StartPosition);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCundunPart1()
{
    switch (o->SubType)
    {
        case 1:
            o->LifeTime = 100;
            o->Scale    = 2.0f;
            break;
        case 2:
        case 3:
            Vector(o->Position[0], o->Position[1],
                   RequestTerrainHeight(o->Position[0], o->Position[1]) - (float)o->PKKey - 80, o->StartPosition);
            Vector(0, 0, 0, o->Direction);
            o->LifeTime     = 250 * 2;
            o->Scale        = 2.0f;
            o->HeadAngle[0] = (float)(rand() % 2);
            if (o->SubType == 2)
                o->HeadAngle[0] = 0;
            break;
        case 4:
            Vector(o->Position[0], o->Position[1],
                   RequestTerrainHeight(o->Position[0], o->Position[1]) - (float)o->PKKey, o->StartPosition);
            Vector(0, 0, 0, o->Direction);
        case 5:
            o->CurrentAction = 0;
            o->LifeTime      = 170;
            o->Scale         = 2.0f;
            break;
    }
    o->PKKey = -1;
    o->Owner = Owner;
    return Outcome::Done;
}

void ModelBirth::HandleDeasulerWhenSubTypeIs0()
{
    const int TOTAL_LIFETIME = 55;
    vec3_t    v3PosProcess01, v3PosProcessFinal, v3DirModify, v3PosModify, v3PosTargetModify;

    o->ExtState     = TOTAL_LIFETIME;
    o->LifeTime     = TOTAL_LIFETIME;
    o->Gravity      = 0.0f;
    o->HiddenMesh   = 1;
    o->Distance     = 0.0f;
    o->Alpha        = 1.0f;
    o->ChromeEnable = false;

    Vector(o->Angle[0], o->Angle[1], o->Angle[2], o->HeadAngle);
    VectorCopy(o->Position, o->StartPosition);
    VectorSubtract(o->Light, o->Position, o->Direction);

    o->Distance =
        sqrt(o->Direction[0] * o->Direction[0] + o->Direction[1] * o->Direction[1] + o->Direction[2] * o->Direction[2]);

    VectorDivFSelf(o->Direction, o->Distance);

    float  fDistanceResult = 0;
    vec3_t v3DirResult;

    vec3_t v3PosModify02;
    float  fTotalDist = 1700.0f, fFirstDist = 0.0f, fRateFirstDist = 0.0f;
    VectorCopy(o->Owner != nullptr ? o->Owner->Position : o->Position, v3PosModify02);
    VectorCopy(o->Position, v3PosModify);

    v3PosModify02[2] = o->Light[2];
    v3PosModify[2]   = o->Light[2];
    VectorCopy(o->Light, v3PosTargetModify);
    v3PosModify[2]       = v3PosModify[2] + 100.0f;
    v3PosModify02[2]     = v3PosModify02[2] + 100.0f;
    v3PosTargetModify[2] = v3PosTargetModify[2] + 100.0f;
    VectorDistNormalize(v3PosModify02, v3PosTargetModify, v3DirModify);

    fDistanceResult = o->Distance * 0.3f;
    fFirstDist      = fDistanceResult;
    VectorMulF(v3DirModify, fDistanceResult, v3DirResult);
    VectorAdd(v3PosModify, v3DirResult, v3PosProcess01);

    fDistanceResult = fTotalDist;
    VectorMulF(v3DirModify, fDistanceResult, v3DirResult);
    VectorAdd(v3PosModify, v3DirResult, v3PosProcessFinal);

    fRateFirstDist = fFirstDist / fTotalDist;

    o->m_Interpolates.ClearContainer();

    fRateFirstDist = fFirstDist / fTotalDist;

    CInterpolateContainer::INTERPOLATE_FACTOR InsertFactor;
    InsertFactor.fRateStart = 0.0f;            // Start
    InsertFactor.fRateEnd   = fRateFirstDist;  // 01 Ready
    Vector(0.0f, 0.0f, 0.0f, InsertFactor.v3Start);
    Vector(0.0f, 90.0f, 0.0f, InsertFactor.v3End);
    o->m_Interpolates.m_vecInterpolatesAngle.push_back(InsertFactor);

    InsertFactor.fRateStart = fRateFirstDist;  // 02 First Final
    InsertFactor.fRateEnd   = 1.01f;
    Vector(0.0f, 90.0f, 0.0f, InsertFactor.v3Start);
    Vector(0.0f, 90.0f, 2560.0f, InsertFactor.v3End);

    o->m_Interpolates.m_vecInterpolatesAngle.push_back(InsertFactor);
    InsertFactor.fRateStart = 0.0f;
    InsertFactor.fRateEnd   = fRateFirstDist;
    VectorCopy(o->Position, InsertFactor.v3Start);
    VectorCopy(v3PosProcess01, InsertFactor.v3End);
    o->m_Interpolates.m_vecInterpolatesPos.push_back(InsertFactor);

    InsertFactor.fRateStart = fRateFirstDist;
    InsertFactor.fRateEnd   = 1.01f;
    VectorCopy(v3PosProcess01, InsertFactor.v3Start);
    VectorCopy(v3PosProcessFinal, InsertFactor.v3End);
    o->m_Interpolates.m_vecInterpolatesPos.push_back(InsertFactor);
    o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
    o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
}

Outcome ModelBirth::OnModelDeasuler()
{
    if (o->SubType == 0)
    {
        HandleDeasulerWhenSubTypeIs0();
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelDeathSpiSkill()
{
    if (o->SubType == 0)
    {
        o->LifeTime   = 30;
        o->Gravity    = 1.0f;
        o->Velocity   = 10.f;
        o->HiddenMesh = 1;
        o->Scale      = 0.3f;
        o->BlendMesh  = -1;
        o->Alpha      = 0.8f;
        Vector(1.f, 1.f, 1.f, o->Light);
        Vector(0.f, -26.f, 0.f, o->Direction);
        VectorCopy(Light, o->StartPosition);
        VectorCopy(o->Angle, o->HeadAngle);
        Vector(0.f, 0.f, Angle[2], o->Angle);
    }
    else if (o->SubType == 1)
    {

        o->LifeTime   = o->Owner->LifeTime;
        o->HiddenMesh = 1;
        o->Scale      = 0.2f;
        o->BlendMesh  = -1;
        o->Alpha      = (float)((20 - o->LifeTime) / 5.f);
        Vector(0.3f, 0.4f, 1.f, o->Light);
        Vector(0.f, 0.f, 0.f, o->Direction);

        CreateParticle(BITMAP_FIRE + 2, o->Position, o->Angle, o->Light, 0);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCundunDragonHead()
{
    {
        o->LifeTime  = 30;
        o->BlendMesh = -2;
        o->Scale     = 1.0f;
        Vector(0.5, 0.5, 0.5, o->Light);
        o->Alpha = 0;
        vec3_t Position;
        VectorCopy(o->Position, Position);
        o->Position[2] += (100) * FPS_ANIMATION_FACTOR;

        auto fAngle    = float(rand() % 360);
        auto fDistance = float(rand() % 600 + 200);
        Position[0]    = o->Position[0] + sinf(fAngle) * fDistance;
        Position[1]    = o->Position[1] + cosf(fAngle) * fDistance;
        Position[2]    = 0;
        CreateJoint(BITMAP_JOINT_SPIRIT2, Position, Position, o->Angle, 18, o, 100.f, 0, 0);
        o->Angle[0] = -30;
        o->Angle[1] = 0;
        o->Angle[2] = (float)(rand() % 360);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCundunPhoenix()
{
    {
        o->Velocity  = 0.34f;
        o->LifeTime  = 20;
        o->BlendMesh = -2;
        o->Scale     = 0.7f;
        Vector(0.5, 0.5, 0.5, o->Light);
        o->Alpha = 0;
        vec3_t Position, Angle;
        VectorCopy(o->Position, Position);
        //o->Position[2] += 100;
        Vector(0, 0, o->Angle[2] * Q_PI / 180.0f, Angle);
        CreateJoint(BITMAP_JOINT_SPIRIT, Position, Position, Angle, 15, o, 100.f, 0, 0);
        //					o->Angle[2] -= 180;
        o->AnimationFrame = float(rand() % 5);
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelCundunSkill()
{
    switch (o->SubType)
    {
        case 0:
            o->LifeTime = 30;
            break;
        case 1:
            o->LifeTime = 30;
            break;
        case 2:
            o->LifeTime = 40;
            o->PKKey    = 0;
            CreateEffect(MODEL_CUNDUN_GHOST, o->Position, o->Angle, o->Light, 0, o);
            break;
    };
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectSapitresAttack()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 20;

            for (int i = 0; i < 10; i++)
            {
                CreateEffect(MODEL_EFFECT_SAPITRES_ATTACK_2, o->Position, o->Angle, o->Light, 14);
            }
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectSapitresAttack1()
{
    {
        if (o->SubType == 0)
        {
            o->BlendMesh      = 0;
            o->BlendMeshLight = 1.0f;
            o->Position[2] += (100.f) * FPS_ANIMATION_FACTOR;
            o->LifeTime = 17;
            o->Scale    = 1.1f;
            VectorSubtract(o->Owner->Position, o->Position, o->Direction);
            VectorNormalize(o->Direction);
            o->Angle[2] = CreateAngle2D(o->Position, o->Owner->Position);
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEffectSkuraItem()
{
    {
        if ((o->SubType == 0) || (o->SubType == 1))
        {
            o->LifeTime = 52;
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelBlowOfDestruction()
{
    {
        if (o->SubType == 0)
        {
            o->LifeTime = 40;
            vec3_t vPos, vPos2;
            float  Matrix[3][4];
            Vector(-20.f, -100.f, 0.f, vPos);
            AngleMatrix(o->Owner->Angle, Matrix);
            VectorRotate(vPos, Matrix, vPos2);
            VectorAdd(vPos2, o->Position, o->Position);
            VectorCopy(o->Light, o->StartPosition);
            Vector(1.2f, 1.2f, 1.2f, o->Light);
            CreateEffect(MODEL_BLOW_OF_DESTRUCTION, o->StartPosition, o->Angle, o->Light, 1, o->Owner);
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 40;
            Vector(1.2f, 1.2f, 1.2f, o->Light);
            o->Position[2] = 150.f;
            o->Scale       = 5.f;
        }
        else if (o->SubType == 2)
        {
            o->LifeTime = 50;
            vec3_t vPos, vPos2;
            float  Matrix[3][4];
            Vector(0.f, 0.f, 0.f, vPos);
            AngleMatrix(o->Owner->Angle, Matrix);
            VectorRotate(vPos, Matrix, vPos2);
            VectorAdd(vPos2, o->Position, o->Position);
            if (o->Owner->m_sTargetIndex < 0 || o->Owner->m_sTargetIndex >= MAX_CHARACTERS_CLIENT)
            {
                o->Live = false;
                return Outcome::Done;
            }
            VectorCopy(CharactersClient[o->Owner->m_sTargetIndex].Object.Position, o->StartPosition);
            o->Scale = 0.5f;
        }
    }
    return Outcome::Done;
}
}

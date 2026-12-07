// 职责：处理该视觉族的出生或固定步动作。
// 入口：GaionWeapons。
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

namespace
{
void BeginSwordPath(OBJECT& sword, int duration)
{
    sword.ExtState = duration;
    sword.LifeTime = duration;
    sword.Gravity = sword.Distance = 0.f;
    sword.HiddenMesh               = 1;
    sword.Alpha                    = 1.f;
    sword.ChromeEnable             = false;
    VectorCopy(sword.Angle, sword.HeadAngle);
    VectorCopy(sword.Position, sword.StartPosition);
}
}
namespace EffectFamilies
{
void ModelBirth::HandleSwordright01EmpireguardianBossGaionWhenSubTypeIs3()
{
    const int TOTAL_LIFETIME = 60;
    vec3_t    v3PosStart, v3PosTarget;
    vec3_t    arv3PosProcess[4];

    BeginSwordPath(*o, TOTAL_LIFETIME);
    VectorCopy(o->Position, v3PosStart);
    VectorCopy(o->Light, v3PosTarget);

    vec3_t    v3DirDistAD;
    vec3_t    v3PosStartModify, v3PosTargetModify;
    const int iLimitArea1 = 200;
    float     fDistAD, fDistAB, fDistCD;
    float     fHeightTerrainTarget = RequestTerrainHeight(v3PosTarget[0], v3PosTarget[1]);
    int       iOffsetDist          = 100;
    VectorCopy(v3PosStart, v3PosStartModify);
    VectorCopy(v3PosTarget, v3PosTargetModify);
    v3PosTargetModify[2] = v3PosStartModify[2];
    fDistAD              = VectorDistance3D_DirDist(v3PosStartModify, v3PosTargetModify, v3DirDistAD);

    fDistAB = 900.0f + (rand() % iOffsetDist - (iOffsetDist / 2));
    fDistCD;
    VectorCopy(v3PosStart, arv3PosProcess[0]);
    arv3PosProcess[1][0] = arv3PosProcess[0][0] + (float)(rand() % iLimitArea1 - (iLimitArea1 / 2));
    arv3PosProcess[1][1] = arv3PosProcess[0][1] + (float)(rand() % iLimitArea1 - (iLimitArea1 / 2));
    arv3PosProcess[1][2] = v3PosStart[2] + fDistAB;
    VectorAdd(arv3PosProcess[1], v3DirDistAD, arv3PosProcess[2]);

    VectorCopy(v3PosTargetModify, arv3PosProcess[3]);
    arv3PosProcess[3][0] = arv3PosProcess[2][0];  // + (float)(rand()%iLimitArea2 - (iLimitArea2/2));
    arv3PosProcess[3][1] = arv3PosProcess[2][1];  // + (float)(rand()%iLimitArea2 - (iLimitArea2/2));
    arv3PosProcess[3][2] =
        fHeightTerrainTarget + (float)iOffsetDist * 1.2f + ((rand() % iOffsetDist) - (iOffsetDist / 2));

    float arfRates[]  = {0.0f, 0.22f, 0.35f, 0.50f, 1.01f};
    float fOffsetRate = (0.03f * (o->Type - MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_));

    o->m_Interpolates.ClearContainer();
    CInterpolateContainer::INTERPOLATE_FACTOR InsertFactor;
    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(arfRates[0] + fOffsetRate, arfRates[1] + fOffsetRate,
                                                        v3PosStart, arv3PosProcess[1]);

    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(arfRates[1] + fOffsetRate, arfRates[2] + fOffsetRate,
                                                        arv3PosProcess[1], arv3PosProcess[2]);

    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(arfRates[2] + fOffsetRate, arfRates[3] + fOffsetRate,
                                                        arv3PosProcess[2], arv3PosProcess[3]);

    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(arfRates[3] + fOffsetRate, arfRates[4], arv3PosProcess[3],
                                                        arv3PosProcess[3]);

    CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
    InsertFactorF.fRateStart = arfRates[0];
    InsertFactorF.fRateEnd   = arfRates[3];
    InsertFactorF.fStart     = 1.0f;
    InsertFactorF.fEnd       = 1.0f;

    o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(arfRates[3], arfRates[4], 1.0f, 0.0f);
    o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
    o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
    o->m_Interpolates.GetAlphaCurrent(o->Alpha, 0.0f);

    CreateJoint(BITMAP_FLARE + 1, o->Position, o->Position, o->Angle, 20, o, 160.f, 40);
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionWhenSubTypeIs1()
{
    const int TOTAL_LIFETIME = 35;
    vec3_t    v3PosProcess01, v3PosProcessFinal, v3DirModify, v3PosModify, v3PosTargetModify;

    BeginSwordPath(*o, TOTAL_LIFETIME);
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
    o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.0f, fRateFirstDist, vec3_t{0.0f, 0.0f, 0.0f},
                                                          vec3_t{90.0f, 0.0f, 0.0f});

    InsertFactor.fRateStart = fRateFirstDist;
    InsertFactor.fRateEnd   = 1.01f;
    Vector(90.0f, 0.0f, 0.0f, InsertFactor.v3Start);
    Vector(90.0f, 0.0f, 1560.0f, InsertFactor.v3End);

    o->m_Interpolates.m_vecInterpolatesAngle.push_back(InsertFactor);
    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, fRateFirstDist, o->Position, v3PosProcess01);

    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(fRateFirstDist, 1.01f, v3PosProcess01, v3PosProcessFinal);

    o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
    o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionWhenSubTypeIs20()
{
    const int TOTALLIFETIME = 10;
    o->LifeTime             = TOTALLIFETIME;
    o->ExtState             = TOTALLIFETIME;
    o->ChromeEnable         = false;

    switch (o->Type)
    {
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_: {
            o->LifeTime = 10;
        }
        break;
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            o->LifeTime = 5;
        }
        break;
        case MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE: {
            o->LifeTime = 5;
        }
    }
    o->m_Interpolates.ClearContainer();
    CInterpolateContainer::INTERPOLATE_FACTOR InsertFactor;
    InsertFactor.fRateStart = 0.0f;
    InsertFactor.fRateEnd   = 1.0f;
    VectorCopy(o->Angle, InsertFactor.v3Start);
    VectorCopy(o->Angle, InsertFactor.v3End);

    o->m_Interpolates.m_vecInterpolatesAngle.push_back(InsertFactor);
    o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, 1.0f, o->Position, o->Position);

    CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
    o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 1.0f, 0.7f, 0.0f);

    o->m_Interpolates.m_vecInterpolatesScale.emplace_back(0.0f, 1.0f, o->Scale, o->Scale);
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionVariantMODELSWORDLEFT01EMPIREGUARDIANBOSSGAION()
{
    if (o->SubType == 1)
    {
        const int TOTAL_LIFETIME = 35;
        vec3_t    v3PosProcess01, v3PosProcessFinal, v3DirModify, v3PosModify, v3PosTargetModify;

        BeginSwordPath(*o, TOTAL_LIFETIME);
        VectorSubtract(o->Light, o->Position, o->Direction);

        o->Distance = sqrt(o->Direction[0] * o->Direction[0] + o->Direction[1] * o->Direction[1] +
                           o->Direction[2] * o->Direction[2]);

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

        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.0f, fRateFirstDist, vec3_t{0.0f, 0.0f, 0.0f},
                                                              vec3_t{90.0f, 0.0f, 0.0f});

        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(fRateFirstDist, 1.01f, vec3_t{90.0f, 0.0f, 0.0f},
                                                              vec3_t{90.0f, 0.0f, -1560.0f});

        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, fRateFirstDist, o->Position, v3PosProcess01);

        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(fRateFirstDist, 1.01f, v3PosProcess01, v3PosProcessFinal);

        o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
        o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
    }
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionVariantMODELSWORDRIGHT02EMPIREGUARDIANBOSSGAION()
{
    if (o->SubType == 1)  // 일반공격 Animation
    {
        //const int	TOTAL_LIFETIME = 24;
        const int TOTAL_LIFETIME = 30;
        vec3_t    v3PosProcess01, v3PosProcessFinal, v3AngleOffset, v3Dir, v3DirPower, v3DirModify, v3DirModifyR;

        o->ExtState     = TOTAL_LIFETIME;
        o->LifeTime     = TOTAL_LIFETIME;
        o->Gravity      = 0.2f;
        o->HiddenMesh   = 1;
        o->Distance     = 0.0f;
        o->Alpha        = 1.0f;
        o->ChromeEnable = false;

        Vector(o->Angle[0], o->Angle[1], o->Angle[2], o->HeadAngle);
        VectorCopy(o->Position, o->StartPosition);
        vec3_t v3PosStartModify, v3PosEndModify;
        VectorCopy(o->Light, v3PosEndModify);
        VectorCopy(o->StartPosition, v3PosStartModify);
        v3PosStartModify[2] = v3PosEndModify[2];

        VectorSubtract(v3PosEndModify, v3PosStartModify, v3DirModify);
        VectorSubtract(o->Light, o->StartPosition, v3Dir);

        o->Distance = sqrt(v3Dir[0] * v3Dir[0] + v3Dir[1] * v3Dir[1] + v3Dir[2] * v3Dir[2]);

        v3Dir[0] /= o->Distance;
        v3Dir[1] /= o->Distance;
        v3Dir[2] /= o->Distance;

        VectorNormalize(v3DirModify);
        VectorCopy(v3Dir, o->Direction);

        Vector(0.0f, 0.0f, -40.0f, v3AngleOffset);
        AngleMatrix(v3AngleOffset, Matrix);
        VectorRotate(v3DirModify, Matrix, v3DirModifyR);
        VectorMulF(v3DirModifyR, o->Distance * 0.4f, v3DirPower);
        VectorAdd(o->StartPosition, v3DirPower, v3PosProcess01);
        v3PosProcess01[2] -= 100.0f;

        Vector(0.0f, 0.0f, 24.0f, v3AngleOffset);
        AngleMatrix(v3AngleOffset, Matrix);
        VectorRotate(v3DirModify, Matrix, v3DirModifyR);
        VectorMulF(v3DirModifyR, o->Distance + 700.0f, v3DirPower);
        VectorAdd(o->StartPosition, v3DirPower, v3PosProcessFinal);
        v3PosProcessFinal[2] -= 290.0f;

        o->m_Interpolates.ClearContainer();

        CInterpolateContainer::INTERPOLATE_FACTOR InsertFactor;
        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.0f, 0.32f, vec3_t{0.0f, 0.0f, 0.0f},
                                                              vec3_t{90.0f, 0.0f, 0.0f});

        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.32f, 1.01f, vec3_t{90.0f, 0.0f, 0.0f},
                                                              vec3_t{90.0f, 0.0f, 340.0f});
        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, 0.32f, o->Position, v3PosProcess01);

        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.32f, 1.01f, v3PosProcess01, v3PosProcessFinal);

        CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 0.15f, 1.0f, 1.0f);

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.15f, 0.75f, 1.0f, 1.0f);

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.75f, 1.01f, 1.0f, 0.0f);

        o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
        o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, 0.0f);
    }
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionVariantMODELSWORDLEFT02EMPIREGUARDIANBOSSGAION()
{
    if (o->SubType == 1)
    {
        //const int	TOTAL_LIFETIME = 22;
        const int TOTAL_LIFETIME = 30;
        vec3_t    v3PosProcess01, v3PosProcessFinal, v3AngleOffset, v3Dir, v3DirPower, v3DirModify, v3DirModifyR;

        o->ExtState     = TOTAL_LIFETIME;
        o->LifeTime     = TOTAL_LIFETIME;
        o->Gravity      = 0.2f;
        o->HiddenMesh   = 1;
        o->Distance     = 0.0f;
        o->Alpha        = 1.0f;
        o->ChromeEnable = false;

        Vector(o->Angle[0], o->Angle[1], o->Angle[2], o->HeadAngle);
        VectorCopy(o->Position, o->StartPosition);
        vec3_t v3PosStartModify, v3PosEndModify;
        VectorCopy(o->Light, v3PosEndModify);
        VectorCopy(o->StartPosition, v3PosStartModify);
        v3PosStartModify[2] = v3PosEndModify[2];

        VectorSubtract(v3PosEndModify, v3PosStartModify, v3DirModify);
        VectorSubtract(o->Light, o->StartPosition, v3Dir);

        o->Distance = sqrt(v3Dir[0] * v3Dir[0] + v3Dir[1] * v3Dir[1] + v3Dir[2] * v3Dir[2]);

        v3Dir[0] /= o->Distance;
        v3Dir[1] /= o->Distance;
        v3Dir[2] /= o->Distance;

        VectorNormalize(v3DirModify);
        VectorCopy(v3Dir, o->Direction);

        Vector(0.0f, 0.0f, 50.0f, v3AngleOffset);
        AngleMatrix(v3AngleOffset, Matrix);
        VectorRotate(v3DirModify, Matrix, v3DirModifyR);
        VectorMulF(v3DirModifyR, o->Distance * 0.4f, v3DirPower);
        VectorAdd(o->StartPosition, v3DirPower, v3PosProcess01);
        v3PosProcess01[2] -= 100.0f;

        Vector(0.0f, 0.0f, -26.0f, v3AngleOffset);
        AngleMatrix(v3AngleOffset, Matrix);
        VectorRotate(v3DirModify, Matrix, v3DirModifyR);
        VectorMulF(v3DirModifyR, o->Distance + 700.0f, v3DirPower);
        VectorAdd(o->StartPosition, v3DirPower, v3PosProcessFinal);
        v3PosProcessFinal[2] -= 280.0f;

        o->m_Interpolates.ClearContainer();

        CInterpolateContainer::INTERPOLATE_FACTOR InsertFactor;
        InsertFactor.fRateStart = 0.0f;  // Start
        InsertFactor.fRateEnd   = 0.4f;  // 01 Ready
        Vector(0.0f, 0.0f, 0.0f, InsertFactor.v3Start);
        Vector(110.0f, 0.0f, 0.0f, InsertFactor.v3End);
        o->m_Interpolates.m_vecInterpolatesAngle.push_back(InsertFactor);  // 1#

        InsertFactor.fRateStart = 0.4f;   // 01 Ready
        InsertFactor.fRateEnd   = 1.01f;  // 02 First Final
        Vector(110.0f, 0.0f, 0.0f, InsertFactor.v3Start);
        Vector(60.0f, 0.0f, -300.0f, InsertFactor.v3End);
        o->m_Interpolates.m_vecInterpolatesAngle.push_back(InsertFactor);

        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, 0.33f, o->Position, v3PosProcess01);  // 2#

        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.33f, 1.01f, v3PosProcess01, v3PosProcessFinal);

        CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 0.15f, 1.0f, 1.0f);  // 2#

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.15f, 0.75f, 1.0f, 1.0f);  // 2#

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.75f, 1.01f, 1.0f, 0.0f);

        o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
        o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, 0.0f);
    }
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionVariantMODELEMPIREGUARDIANBOSSFRAMESTRIKE()
{
    if (o->SubType == 1)
    {
        const int TOTAL_LIFETIME = 36;
        vec3_t    v3PosProcess01, v3DirModify, v3PosModify, v3PosTargetModify;

        o->ExtState     = TOTAL_LIFETIME;
        o->LifeTime     = TOTAL_LIFETIME;
        o->Gravity      = 0.0f;
        o->HiddenMesh   = 1;
        o->Distance     = 0.0f;
        o->Alpha        = 1.0f;
        o->ChromeEnable = false;
        o->Scale        = 1.0f;
        o->Visible      = false;
        o->Velocity     = 0.4f;

        BMD* b = &Models[o->Type];

        Vector(o->Angle[0], o->Angle[1], o->Angle[2], o->HeadAngle);
        VectorSubtract(o->Light, o->Position, o->Direction);

        o->Distance = sqrt(o->Direction[0] * o->Direction[0] + o->Direction[1] * o->Direction[1] +
                           o->Direction[2] * o->Direction[2]);

        VectorDivFSelf(o->Direction, o->Distance);

        VectorCopy(o->Owner != nullptr ? o->Owner->Position : o->Position, v3PosModify);
        v3PosModify[2] = o->Light[2];
        VectorCopy(o->Light, v3PosTargetModify);

        v3PosModify[2]       = v3PosModify[2] + 100.0f;
        v3PosTargetModify[2] = v3PosTargetModify[2] + 100.0f;
        VectorDistNormalize(v3PosTargetModify, v3PosModify, v3DirModify);

        VectorMA(v3PosTargetModify, 200.0f, v3DirModify, v3PosProcess01);

        VectorCopy(v3PosProcess01, o->StartPosition);

        o->m_Interpolates.ClearContainer();

        CInterpolateContainer::INTERPOLATE_FACTOR InsertFactor;
        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.0f, 0.28f, vec3_t{0.0f, 0.0f, 0.0f},
                                                              vec3_t{0.0f, 0.0f, 0.0f});  // 1#

        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.28f, 0.36f, vec3_t{0.0f, 0.0f, 0.0f},
                                                              vec3_t{-90.0f, 0.0f, 0.0f});  // 2#

        o->m_Interpolates.m_vecInterpolatesAngle.emplace_back(0.36f, 1.01f, vec3_t{-90.0f, 0.0f, 0.0f},
                                                              vec3_t{-90.0f, 0.0f, 880.0f});

        o->m_Interpolates.m_vecInterpolatesPos.emplace_back(0.0f, 1.01f, v3PosProcess01, v3PosProcess01);  // 2#

        CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
        o->m_Interpolates.m_vecInterpolatesScale.emplace_back(0.0f, 1.01f, o->Scale * 1.0f, o->Scale * 1.0f);  // 2#

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 0.15f, 0.0f, 1.0f);  // 2#

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.15f, 0.75f, 1.0f, 1.0f);  // 2#

        o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.75f, 1.01f, 1.0f, 0.0f);  // 2#

        o->m_Interpolates.GetAngleCurrent(o->Angle, 0.0f);
        o->m_Interpolates.GetPosCurrent(o->Position, 0.0f);
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, 0.0f);
        o->m_Interpolates.GetScaleCurrent(o->Scale, 0.0f);
    }
}

void ModelBirth::HandleSwordright01EmpireguardianBossGaionOtherwiseSubTypeIs20()
{
    switch (o->Type)
    {
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_: {
            if (o->SubType == 1)
            {
                HandleSwordright01EmpireguardianBossGaionWhenSubTypeIs1();
            }
        }  // MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_
        break;
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_: {
            HandleSwordright01EmpireguardianBossGaionVariantMODELSWORDLEFT01EMPIREGUARDIANBOSSGAION();
        }  // MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_
        break;
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_: {
            HandleSwordright01EmpireguardianBossGaionVariantMODELSWORDRIGHT02EMPIREGUARDIANBOSSGAION();
        }  // MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_
        break;
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            HandleSwordright01EmpireguardianBossGaionVariantMODELSWORDLEFT02EMPIREGUARDIANBOSSGAION();
        }  // MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_
        break;
        case MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_:  //
        {
            if (o->SubType == 1)
            {
                const int TOTAL_LIFETIME = 10;

                o->ExtState     = TOTAL_LIFETIME;
                o->LifeTime     = TOTAL_LIFETIME;
                o->ChromeEnable = true;

                o->m_Interpolates.ClearContainer();

                CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
                o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 1.01f, 1.0f, 0.0f);
            }
        }  // MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_
        break;
        case MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE: {
            HandleSwordright01EmpireguardianBossGaionVariantMODELEMPIREGUARDIANBOSSFRAMESTRIKE();
        }
    }
}

Outcome ModelBirth::OnModelSwordright01EmpireguardianBossGaion()
{
    {
        OBJECT* blurOwner = o->Owner;
        if (!blurOwner && Hero)
            blurOwner = &Hero->Object;
        if (blurOwner != nullptr)
        {
            for (int i = 113; i <= 155; ++i)
            {
                RemoveObjectBlurs(blurOwner, i);
            }
        }

        if (o->SubType == 0)
        {
            o->LifeTime     = 2;
            o->ChromeEnable = true;
        }
        else if (o->SubType == 3)
        {
            HandleSwordright01EmpireguardianBossGaionWhenSubTypeIs3();
        }
        else if (o->SubType == 11)
        {
            const int TOTALLIFETIME = 24;
            o->LifeTime             = TOTALLIFETIME;
            o->ExtState             = TOTALLIFETIME;
            o->ChromeEnable         = true;
            o->Scale                = Scale;

            o->m_Interpolates.ClearContainer();

            CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
            o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 0.61f, 0.0f, 1.0f);

            o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.61f, 1.01f, 1.0f, 1.0f);
        }
        else if (o->SubType == 12)
        {
            const int TOTALLIFETIME = 14;
            o->LifeTime             = TOTALLIFETIME;
            o->ExtState             = TOTALLIFETIME;
            o->ChromeEnable         = true;
            o->Scale                = Scale;
            o->m_Interpolates.ClearContainer();

            CInterpolateContainer::INTERPOLATE_FACTOR_F InsertFactorF;
            o->m_Interpolates.m_vecInterpolatesAlpha.emplace_back(0.0f, 1.01f, 0.0f, 1.0f);
        }
        else if (o->SubType == 20)
        {
            HandleSwordright01EmpireguardianBossGaionWhenSubTypeIs20();
        }
        else  // SubType == 1
        {
            HandleSwordright01EmpireguardianBossGaionOtherwiseSubTypeIs20();
        }
    }
    return Outcome::Done;
}

Outcome ModelBirth::OnModelEmpireguardianBlowOfDestruction()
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

            CreateEffect(MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION, o->StartPosition, o->Angle, o->Light, 1, o->Owner,
                         -1, 0, 0, 0, o->Scale);
        }
        else if (o->SubType == 1)
        {
            o->LifeTime = 40;
            Vector(1.2f, 1.2f, 1.2f, o->Light);
            o->Position[2] = 150.f;
            o->Scale       = o->Scale * 2.f;
        }
    }
    return Outcome::Done;
}
}

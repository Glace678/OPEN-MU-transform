// 职责：推进同类特效的固定步运动。
// 入口：Move 回调。
// 上游：特效注册表。
// 下游：粒子、技能与场景模拟。
// 不变量：本模块只在固定步内调用。
#include "stdafx.h"
#include <optional>
#include "Render/Effects/VisualChance.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Audio/DSPlaySound.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "Engine/Object/ZzzInterface.h"
#include "MoveHandlers.h"

namespace Render::Effects::Behaviors
{
static void EmitChargedSwordSpark(auto& arrEachBonePos, auto& o)
{
    vec3_t  vAngle, vRandomDir, vRandomDirPosition, vResultRandomPosition;
    vec34_t matRandomRotation;
    vec3_t  vPosition;

    if (o->Type == MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_)
    {
        VectorCopy(arrEachBonePos[12], vPosition);
    }
    else
    {
        VectorCopy(arrEachBonePos[1], vPosition);
    }

    float fRandDistance = (float)(rand() % 100) + 100;
    Vector(0.0f, fRandDistance, 0.0f, vRandomDir);

    CreateParticleFpsChecked(BITMAP_FIRE, vPosition, o->Angle, o->Light, 5, 1.35f);

    Vector((float)(rand() % 360), 0.f, (float)(rand() % 360), vAngle);
    AngleMatrix(vAngle, matRandomRotation);
    VectorRotate(vRandomDir, matRandomRotation, vRandomDirPosition);
    VectorAdd(vPosition, vRandomDirPosition, vResultRandomPosition);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vResultRandomPosition, vPosition, vAngle, 3, NULL, 10.f, 10, 10);
}

struct SwordTrailStyle
{
    int kind, samples, firstBone, secondBone, identity, blend;
};
constexpr SwordTrailStyle swordTrails[] = {
    {MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_, 20, 3, 12, 113, 13},
    {MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_, 20, 13, 1, 119, 13},
    {MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_, 3, 4, 6, 133, 10},
    {MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_, 3, 4, 6, 122, 10},
    {MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE, 6, 4, 9, 155, 2},
};
const SwordTrailStyle& SwordRibbonStyle(int kind)
{
    constexpr static SwordTrailStyle none{-1, 10, 0, 0, 0, 0};
    for (const auto& entry : swordTrails)
        if (entry.kind == kind)
            return entry;
    return none;
}

static std::optional<bool> SampleSwordBlur(BMD* b, float extDenom, OBJECT* o, vec3_t light)
{
    const auto& style = SwordRibbonStyle(o->Type);
    if (style.kind < 0)
        return {};
    if (style.firstBone >= b->NumBones || style.secondBone >= b->NumBones || b->NumBones > MAX_BONES)
        return true;
    const float first     = std::clamp(1.f - (o->LifeTime + 2.f) / extDenom, 0.f, 1.f);
    const float last      = std::clamp(1.f - (o->LifeTime + 1.f) / extDenom, 0.f, 1.f);
    const float increment = (last - first) / style.samples;
    float       rate      = first;
    vec3_t      bones[MAX_BONES], angle{}, position{};
    for (int sample = 0; sample < style.samples; ++sample)
    {
        rate += increment;
        o->m_Interpolates.GetAngleCurrent(angle, rate);
        o->m_Interpolates.GetPosCurrent(position, rate);
        VectorAdd(angle, o->HeadAngle, angle);
        if (o->Type == MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE)
        {
            b->AnimationTransformOnlySelf(bones, angle, position, o->Scale, o, o->Velocity,
                                          static_cast<float>(sample) / style.samples);
            CreateObjectBlur(o, bones[style.firstBone], bones[style.secondBone], light, 13, false, style.identity + 2,
                             11);
            continue;
        }
        b->AnimationTransformOnlySelf(bones, angle, position, o->Scale);
        const bool charged = style.samples == 20;
        CreateObjectBlur(o, bones[style.firstBone], bones[style.secondBone], light, style.blend, false, style.identity,
                         charged ? 25 : 3);
        if (charged && Render::Effects::VisualChance(2))
            EmitChargedSwordSpark(bones, o);
    }
    return {};
}

static std::optional<bool> AdvanceSwordForce(auto& extDenom, auto& fCurrentRate, auto& o)
{
    BMD* b = &Models[o->Type];
    if (b->NumBones <= 0)
    {
        return true;
    }
    vec3_t vLightBlur;
    Vector(1.0f, 1.0f, 1.0f, vLightBlur);
    float fPreRate = 1.0f - (float)((o->LifeTime) + 1) / extDenom;
    SETLIMITS(fPreRate, 1.0f, 0.0f);
    if (fPreRate < fCurrentRate)
    {
        if (const auto result = SampleSwordBlur(b, extDenom, o, vLightBlur))
            return result;
    }  // if( fPreRate < fCurrentRate )

    return {};
}

static void React_Gaionswordwhensubtypeis1VariantmWhenBAfterNumBonesAfter0AndOwner(auto& b, auto& o, auto& swordOffset,
                                                                                   auto& v3LightModify)
{
    BMD* pBMDSwordModel = &Models[o->Type];
    BMD* pOwnerModel    = &Models[o->Owner->Type];
    int  arrBoneIdxs[]  = {4, 2, 8, 10, 6};
    int  iBoneIdx       = arrBoneIdxs[swordOffset];
    if (iBoneIdx >= 0 && iBoneIdx < pOwnerModel->NumBones)
    {
        // 1. BonePosition Particle
        if (b->NumBones <= 0 || b->NumBones > MAX_BONES)
            return;
        vec3_t arrEachBonePos[MAX_BONES];

        // - APPEAR WITH FIRE EFFECT
        vec3_t vRelativePos, vAngle;
        vec3_t v3CurrentHighHierarchyNodePos;

        Vector(4.f, 0.f, 0.0f, vRelativePos);
        VectorCopy(o->Angle, vAngle);

        pBMDSwordModel->AnimationTransformWithAttachHighModel(o->Owner, pOwnerModel, iBoneIdx,
                                                              v3CurrentHighHierarchyNodePos, arrEachBonePos);

        // - END EFFECT
        vec3_t v3LightTerrain;
        Vector(0.9f, 0.4f, 0.1f, v3LightTerrain);

        AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);

        {
            Vector(1.0f, 1.0f, 1.0f, v3LightModify);

            for (int j = 0; j < 11 && j < b->NumBones; ++j)
            {
                if (Render::Effects::VisualChance(20))
                {
                    CreateEffectFpsChecked(BITMAP_FIRE_CURSEDLICH, arrEachBonePos[j], vAngle, v3LightModify, 12, o, -1,
                                           0, 0, 0, o->Scale);
                }
            }
        }
    }
}

static void React_Gaionswordwhensubtypeis1VariantmWhenFCurrentRateAtLeast00fAndFCu(auto& o)
{
    o->Visible = true;  // MoveEffect CreateEffect
    BMD*   b   = &Models[o->Type];
    vec3_t v3LightModify;
    int    swordOffset = o->Type - MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_;
    if (b->NumBones > 0 && o->Owner != nullptr && o->Owner->Type >= 0 && o->Owner->Type < MAX_MODELS &&
        swordOffset >= 0 && swordOffset < 5)
    {
        React_Gaionswordwhensubtypeis1VariantmWhenBAfterNumBonesAfter0AndOwner(b, o, swordOffset, v3LightModify);
    }
}

static void React_Gaionswordwhensubtypeis1VariantMODELSWORDMAIN01EMPIREGUA(auto& fCurrentRate, auto& o)
{
    // 3. APPEAR EFFECT
    if (fCurrentRate >= 0.0f && fCurrentRate <= 0.6f)
    {
        React_Gaionswordwhensubtypeis1VariantmWhenFCurrentRateAtLeast00fAndFCu(o);
    }  // if( fCurrentRate >= 0.0f && fCurrentRate <= 0.01f )
}

static void React_Gaionswordwhensubtypeis1VariantmWhenBAfterNumBonesAfter0(auto& b, auto& o, auto& v3LightModify,
                                                                           auto& v3PosModify, auto& vAngle)
{
    if (b->NumBones <= 0 || b->NumBones > MAX_BONES)
        return;
    vec3_t arrEachBonePos[MAX_BONES];

    b->AnimationTransformOnlySelf(arrEachBonePos, o->Angle, o->Position, o->Scale, o);

    VectorCopy(o->Angle, vAngle);
    Vector(1.0f, 1.0f, 1.0f, v3LightModify);

    for (int i = 0; i < b->NumBones; i++)
    {
        v3PosModify[0] = arrEachBonePos[i][0] + (float)((rand() % 80) - 40);
        v3PosModify[1] = arrEachBonePos[i][1] + (float)((rand() % 80) - 40);
        v3PosModify[2] = arrEachBonePos[i][2] + (float)((rand() % 80) - 40);
        if (Render::Effects::VisualChance(10))
        {
            CreateEffectFpsChecked(BITMAP_FIRE_CURSEDLICH, v3PosModify, vAngle, v3LightModify, 12, o, -1, 0, 0, 0,
                                   o->Scale * 1.5f);
        }
    }
}

static void React_Gaionswordwhensubtypeis1VariantMODELEMPIREGUARDIANBOSSFR(auto& fCurrentRate, auto& o)
{
    if (fCurrentRate >= 0.0f && fCurrentRate <= 0.5f)
    {
        // - APPEAR WITH FIRE EFFECT
        vec3_t vAngle;
        vec3_t v3LightModify, v3PosModify;

        // 1. BonePosition Particle
        BMD* b = &Models[o->Type];
        if (b->NumBones > 0)
        {
            React_Gaionswordwhensubtypeis1VariantmWhenBAfterNumBonesAfter0(b, o, v3LightModify, v3PosModify, vAngle);
        }
    }

    vec3_t v3LightTerrain;
    Vector(0.9f, 0.4f, 0.1f, v3LightTerrain);

    AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);
}

static void React_Gaionswordwhensubtypeis1VariantMODELSWORDLEFT02EMPIREGUA(auto& o)
{
    vec3_t v3LightTerrain;
    switch (o->Type)
    {
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_: {
            Vector(0.0f, 0.2f, 0.9f, v3LightTerrain);
            AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);
        }
        break;
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_: {
            Vector(0.0f, 0.2f, 0.9f, v3LightTerrain);
            AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);
        }
        break;
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_: {
            Vector(0.0f, 0.2f, 0.9f, v3LightTerrain);
            AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);
        }
        break;
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            Vector(0.0f, 0.2f, 0.9f, v3LightTerrain);
            AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);
        }
        break;
    }
}

static void React_Gaionswordwhensubtypeis1WhenIntLifeTimeIsExtState1()
{
    //PlayBuffer( SOUND_ASSASSIN );
    PlayBuffer(SOUND_BLOODATTACK);
}

static void React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs5(auto& o)
{
    CreateEffectFpsChecked(o->Type, o->Position, o->Angle, o->Light, 11, o->Owner, -1, 0, 0, 0, o->Scale);
}

static void React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs3(auto& o)
{
    CreateEffectFpsChecked(o->Type, o->Position, o->Angle, o->Light, 11, o->Owner, -1, 0, 0, 0, o->Scale);
}

static void React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs10(auto& o)
{
    CreateEffectFpsChecked(MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_, o->Position, o->Angle, o->Light, 11, o->Owner,
                           -1, 0, 0, 0, o->Scale);
}

static void React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs1(auto& o)
{
    CreateEffectFpsChecked(MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE, o->Position, o->Angle, o->Light, 1, o->Owner, -1, 0, 0,
                           0, o->Scale);
}

static void React_Gaionswordwhensubtypeis1WhenMInterpolatesMVecInterpolate(auto& fCurrentRate, auto& o,
                                                                           auto& v3RotateAngleRelative)
{
    o->m_Interpolates.GetAngleCurrent(v3RotateAngleRelative, fCurrentRate);

    o->Angle[0] = v3RotateAngleRelative[0] + o->HeadAngle[0];
    o->Angle[1] = v3RotateAngleRelative[1] + o->HeadAngle[1];
    o->Angle[2] = v3RotateAngleRelative[2] + o->HeadAngle[2];
}

static void EmitGaionAppearance(OBJECT* o, float fCurrentRate)
{
    switch (o->Type)
    {
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            React_Gaionswordwhensubtypeis1VariantMODELSWORDLEFT02EMPIREGUA(o);
        }
        break;
        case MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_: {
            React_Gaionswordwhensubtypeis1VariantMODELSWORDMAIN01EMPIREGUA(fCurrentRate, o);
        }
        break;
        case MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE: {
            React_Gaionswordwhensubtypeis1VariantMODELEMPIREGUARDIANBOSSFR(fCurrentRate, o);
        }
        break;
    }
}

static void SpawnTerminalSword(OBJECT* o, float fCurrentRate)
{
    switch (o->Type)
    {
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_: {
            if ((int)o->LifeTime == 5)
            {
                React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs5(o);
            }
        }
        break;
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            if ((int)o->LifeTime == 3)
            {
                React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs3(o);
            }
        }
        break;
        case MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE: {
            if ((int)o->LifeTime == 10)
            {
                React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs10(o);
            }
        }
        break;
        case MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_: {
            if ((int)o->LifeTime == 1)
            {
                React_Gaionswordwhensubtypeis1WhenIntLifeTimeIs1(o);
            }
        }
        break;
    }
}

static void PlayGaionSwingSound(OBJECT* o, float fCurrentRate)
{
    switch (o->Type)
    {
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_: {
            if ((int)o->LifeTime == o->ExtState - 1)
            {
                React_Gaionswordwhensubtypeis1WhenIntLifeTimeIsExtState1();
            }
        }
        break;
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            if ((int)o->LifeTime == o->ExtState - 1)
            {
                PlayBuffer(SOUND_ATTACK_MELEE_HIT5);
                //PlayBuffer( SOUND_ASSASSIN );
            }
        }
        break;
        case MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE: {
            if ((int)o->LifeTime == o->ExtState - 5)
            {
                PlayBuffer(SOUND_SKILL_FLAME_STRIKE);
            }
        }
        break;
    }
}

struct SwordTiming
{
    float begin{}, end{};
    bool  shadow{};
};
static SwordTiming SwordWindow(int kind)
{
    switch (kind)
    {
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_:
            return {.10f, .90f, false};
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
            return {.30f, 1.01f, true};
        case MODEL_EMPIREGUARDIANBOSS_FRAMESTRIKE:
            return {.10f, 1.01f, false};
        default:
            return {};
    }
}
static std::optional<bool> React_GaionswordWhenSubTypeIs1(auto& o)
{
    vec3_t v3RotateAngleRelative;
    o->Visible = true;

    const float extDenom     = (o->ExtState > 0) ? (float)o->ExtState : 1.0f;
    float       fCurrentRate = 1.0f - ((float)o->LifeTime / extDenom);

    if (o->m_Interpolates.m_vecInterpolatesAngle.size() > 0)
    {
        React_Gaionswordwhensubtypeis1WhenMInterpolatesMVecInterpolate(fCurrentRate, o, v3RotateAngleRelative);
    }

    // 6. Position
    if (o->m_Interpolates.m_vecInterpolatesPos.size() > 0)
    {
        o->m_Interpolates.GetPosCurrent(o->Position, fCurrentRate);
    }

    // 8. Scale
    if (o->m_Interpolates.m_vecInterpolatesScale.size() > 0)
    {
        o->m_Interpolates.GetScaleCurrent(o->Scale, fCurrentRate);
    }

    // 9. Alpha
    if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
    {
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
    }

    const auto timing = SwordWindow(o->Type);
    if (fCurrentRate > timing.begin && fCurrentRate < timing.end)
    {
        if (timing.shadow)
            CreateEffectFpsChecked(o->Type, o->Position, o->Angle, o->Light, 20, o, -1, 0, 0, 0, o->Scale);
        else if (const auto stop = AdvanceSwordForce(extDenom, fCurrentRate, o))
            return stop;
    }
    EmitGaionAppearance(o, fCurrentRate);
    SpawnTerminalSword(o, fCurrentRate);
    PlayGaionSwingSound(o, fCurrentRate);
    return {};
}

static void React_Gaionswordwhensubtypeis3WhenIntLifeTimeIs40(auto& o)
{
    vec34_t Matrix;
    vec3_t  vAngle, vDirection, vPosition, vLight;
    float   fAngle;

    Vector(1.0f, 1.0f, 1.0f, vLight);
    for (int i = 0; i < 5; ++i)
    {
        Vector(0.f, 200.f, 0.f, vDirection);
        fAngle = o->Angle[2] + i * 72.f;
        Vector(0.f, 0.f, fAngle, vAngle);
        AngleMatrix(vAngle, Matrix);
        VectorRotate(vDirection, Matrix, vPosition);
        VectorAdd(vPosition, o->Light, vPosition);

        CreateEffectFpsChecked(BITMAP_JOINT_THUNDER, vPosition, o->Angle, vLight, 1);
    }

    Vector(1.f, 1.f, 1.f, vLight);
    VectorCopy(o->Light, vPosition);

    CreateEffectFpsChecked(BITMAP_CRATER, vPosition, o->Angle, vLight, 2, NULL, -1, 0, 0, 0, 1.5f);
    for (int iu = 0; iu < 20; iu++)
    {
        CreateEffectFpsChecked(MODEL_STONE2, vPosition, o->Angle, vLight);
    }

    vec3_t v3Pos;
    int    iLimitPos = 200;

    Vector(0.7f, 0.7f, 1.f, vLight);

    v3Pos[0] = vPosition[0] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[1] = vPosition[1] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[2] = vPosition[2] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    CreateParticleFpsChecked(BITMAP_CLUD64, v3Pos, o->Angle, vLight, 7, 2.0f);

    v3Pos[0] = vPosition[0] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[1] = vPosition[1] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[2] = vPosition[2] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    CreateParticleFpsChecked(BITMAP_CLUD64, v3Pos, o->Angle, vLight, 7, 2.0f);

    v3Pos[0] = vPosition[0] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[1] = vPosition[1] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[2] = vPosition[2] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    CreateParticleFpsChecked(BITMAP_CLUD64, v3Pos, o->Angle, vLight, 7, 2.0f);

    v3Pos[0] = vPosition[0] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[1] = vPosition[1] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[2] = vPosition[2] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    CreateParticleFpsChecked(BITMAP_CLUD64, v3Pos, o->Angle, vLight, 7, 2.0f);

    v3Pos[0] = vPosition[0] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[1] = vPosition[1] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[2] = vPosition[2] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    CreateParticleFpsChecked(BITMAP_CLUD64, v3Pos, o->Angle, vLight, 7, 2.0f);

    v3Pos[0] = vPosition[0] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[1] = vPosition[1] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    v3Pos[2] = vPosition[2] + ((rand() % iLimitPos) - (iLimitPos * 0.5f));
    CreateParticleFpsChecked(BITMAP_CLUD64, v3Pos, o->Angle, vLight, 7, 2.0f);

    Vector(0.3f, 0.2f, 1.f, vLight);
    CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, vPosition, o->Angle, vLight, 11);
    CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, vPosition, o->Angle, vLight, 11);

    vPosition[2] += 100.0f;
    Vector(0.0f, 0.2f, 1.0f, vLight);
    CreateEffectFpsChecked(MODEL_EFFECT_THUNDER_NAPIN_ATTACK_1, vPosition, o->Angle, vLight, 1, NULL, -1, 0, 0, 0,
                           1.0f);
}

static void React_Gaionswordwhensubtypeis3VariantMODELSWORDLEFT02EMPIREGUA(auto& o)
{
    // - SWORD POSTEFFECT
    if ((int)o->LifeTime == 0)
    {
        OBJECT* oHighHier = o->Owner;
        if (oHighHier != nullptr)
        {
            vec3_t v3RelativePos, v3OwnerBonePos;
            Vector(0.0f, 0.0f, 0.0f, v3RelativePos);
            Vector(0.0f, 0.0f, 0.0f, v3OwnerBonePos);

            CreateEffectFpsChecked(o->Type, oHighHier->Position, oHighHier->Angle, oHighHier->Light, 11, o->Owner, -1,
                                   0, 0, 0, o->Scale);
        }
    }

    // - COLOR.
    vec3_t v3LightTerrain;
    Vector(0.0f, 0.2f, 0.9f, v3LightTerrain);
    AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);
}

static void React_Gaionswordwhensubtypeis3WhenMInterpolatesMVecInterpolate(auto& fCurrentRate, auto& o,
                                                                           auto& v3RotateAngleRelative)
{
    o->m_Interpolates.GetAngleCurrent(v3RotateAngleRelative, fCurrentRate);

    o->Angle[0] = v3RotateAngleRelative[0] + o->HeadAngle[0];
    o->Angle[1] = v3RotateAngleRelative[1] + o->HeadAngle[1];
    o->Angle[2] = v3RotateAngleRelative[2] + o->HeadAngle[2];
}

static void React_Gaionswordwhensubtypeis3VariantMODELSWORDMAIN01EMPIREGUA(auto& o)
{
    if ((int)o->LifeTime == 40)
    {
        React_Gaionswordwhensubtypeis3WhenIntLifeTimeIs40(o);
    }
}

static void React_GaionswordWhenSubTypeIs3(auto& o)
{
    o->Visible = true;  // MoveEffect
    vec3_t v3RotateAngleRelative;

    // 2. RATE %
    float extDenom     = (o->ExtState != 0) ? (float)o->ExtState : 1.0f;
    float fCurrentRate = 1.0f - ((float)o->LifeTime / extDenom);

    // 4. Angle
    if (o->m_Interpolates.m_vecInterpolatesAngle.size() > 0)
    {
        React_Gaionswordwhensubtypeis3WhenMInterpolatesMVecInterpolate(fCurrentRate, o, v3RotateAngleRelative);
    }

    // 6. Position
    if (o->m_Interpolates.m_vecInterpolatesPos.size() > 0)
    {
        o->m_Interpolates.GetPosCurrent(o->Position, fCurrentRate);
    }

    // 8. Scale
    if (o->m_Interpolates.m_vecInterpolatesScale.size() > 0)
    {
        o->m_Interpolates.GetScaleCurrent(o->Scale, fCurrentRate);
    }

    // 9. Alpha
    if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
    {
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
    }

    switch (o->Type)
    {
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_: {
            React_Gaionswordwhensubtypeis3VariantMODELSWORDLEFT02EMPIREGUA(o);
        }
        break;
        case MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_: {
            React_Gaionswordwhensubtypeis3VariantMODELSWORDMAIN01EMPIREGUA(o);
        }
        break;
    }

    if ((int)o->LifeTime == 15)
    {
        CreateEffectFpsChecked(o->Type, o->Position, o->Angle, o->Light, 12, o->Owner, -1, 0, 0, 0, o->Scale);
    }

    int iSwordOnTheLand = (o->ExtState / 2) + 5;
    if (o->LifeTime <= iSwordOnTheLand && o->LifeTime > 10)
    {
        EarthQuake = (float)(rand() % 2 - 2) * 0.5f;
    }

    if ((int)o->LifeTime == o->ExtState)
    {
        PlayBuffer(SOUND_ASSASSIN);
    }

    if ((int)o->LifeTime == o->ExtState / 2 + 2)
    {
        PlayBuffer(SOUND_SKILL_GIGANTIC_STORM);
    }

    if ((int)o->LifeTime == (o->ExtState / 2) + 5)
    {
        PlayBuffer(SOUND_FURY_STRIKE2);
    }
}

static void React_Gaionswordwhensubtypeis11WhenIBoneIdxAtLeast0AndIBoneIdxB(auto& b, auto& iBoneIdx, auto& o,
                                                                            auto& pBMDSwordModel, auto& pOwnerModel,
                                                                            auto& v3LightModify)
{
    // 1. BonePosition Particle
    if (b->NumBones <= 0 || b->NumBones > MAX_BONES)
        return;
    vec3_t arrEachBonePos[MAX_BONES];

    // - APPEAR WITH FIRE EFFECT
    vec3_t vRelativePos, vAngle;
    vec3_t v3CurrentHighHierarchyNodePos;

    Vector(4.f, 0.f, 0.0f, vRelativePos);
    VectorCopy(o->Angle, vAngle);

    pBMDSwordModel->AnimationTransformWithAttachHighModel(o->Owner, pOwnerModel, iBoneIdx,
                                                          v3CurrentHighHierarchyNodePos, arrEachBonePos);

    vec3_t v3LightTerrain;
    Vector(0.9f, 0.4f, 0.1f, v3LightTerrain);

    AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);

    switch (o->Type)
    {
        case MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT01_EMPIREGUARDIAN_BOSS_GAION_: {
            for (int j = 0; j < 11 && j < b->NumBones; ++j)
            {
                Vector(1.0f, 1.0f, 1.0f, v3LightModify);
                if (Render::Effects::VisualChance(2))
                {
                    CreateParticleFpsChecked(BITMAP_POUNDING_BALL, arrEachBonePos[j], o->Angle, v3LightModify, 3, 1.3f);
                }
            }
        }
        break;
        case MODEL_SWORDLEFT02_EMPIREGUARDIAN_BOSS_GAION_:
        case MODEL_SWORDRIGHT02_EMPIREGUARDIAN_BOSS_GAION_: {
            Vector(0.3f, 0.4f, 1.0f, v3LightModify);

            for (int j = 0; j < 11 && j < b->NumBones; ++j)
            {
                if (Render::Effects::VisualChance(2))
                {
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK1_MONO, arrEachBonePos[j], o->Angle, v3LightModify, 10,
                                             o->Scale);
                }
            }
        }
        break;
        case MODEL_SWORDMAIN01_EMPIREGUARDIAN_BOSS_GAION_: {
            Vector(1.0f, 1.0f, 1.0f, v3LightModify);

            for (int j = 0; j < 11 && j < b->NumBones; ++j)
            {
                if (Render::Effects::VisualChance(20))
                {
                    CreateEffectFpsChecked(BITMAP_FIRE_CURSEDLICH, arrEachBonePos[j], vAngle, v3LightModify, 12, o, -1,
                                           0, 0, 0, o->Scale);
                }
            }
        }
        break;
        default: {
        }
        break;
    }
    // 3. APPEAR EFFECT
}

static void React_Gaionswordwhensubtypeis11WhenBAfterNumBonesAfter0AndOwner(auto& b, auto& o, auto& swordOffset,
                                                                            auto& v3LightModify)
{
    BMD* pBMDSwordModel = &Models[o->Type];
    BMD* pOwnerModel    = &Models[o->Owner->Type];
    int  arrBoneIdxs[]  = {4, 2, 8, 10, 6};  //INDEX.
    int  iBoneIdx       = arrBoneIdxs[swordOffset];
    if (iBoneIdx >= 0 && iBoneIdx < pOwnerModel->NumBones)
    {
        React_Gaionswordwhensubtypeis11WhenIBoneIdxAtLeast0AndIBoneIdxB(b, iBoneIdx, o, pBMDSwordModel, pOwnerModel,
                                                                        v3LightModify);
    }
}

static void React_Gaionswordwhensubtypeis11WhenFCurrentRateAtLeast00fAndFCu(auto& o)
{
    o->Visible = true;  // MoveEffect CreateEffect
    BMD*   b   = &Models[o->Type];
    vec3_t v3LightModify;
    int    swordOffset = o->Type - MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_;
    if (b->NumBones > 0 && o->Owner != nullptr && o->Owner->Type >= 0 && o->Owner->Type < MAX_MODELS &&
        swordOffset >= 0 && swordOffset < 5)
    {
        React_Gaionswordwhensubtypeis11WhenBAfterNumBonesAfter0AndOwner(b, o, swordOffset, v3LightModify);
    }
}

static void React_GaionswordWhenSubTypeIs11(auto& o)
{
    float extDenom     = (o->ExtState != 0) ? (float)o->ExtState : 1.0f;
    float fCurrentRate = 1.0f - ((float)o->LifeTime / extDenom);

    if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
    {
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
    }

    // 13. APPEAR EFFECT들
    if (fCurrentRate >= 0.0f && fCurrentRate <= 0.5f)
    {
        React_Gaionswordwhensubtypeis11WhenFCurrentRateAtLeast00fAndFCu(o);
    }  // if( fCurrentRate >= 0.0f && fCurrentRate <= 0.01f )
    //

    // 2. ALpha
    if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
    {
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
    }
}

static void React_Gaionswordwhensubtypeis12WhenBAfterNumBonesAfter0AndOwner(auto& b, auto& o, auto& swordOffset,
                                                                            auto& v3LightModify)
{
    BMD* pBMDSwordModel = &Models[o->Type];
    BMD* pOwnerModel    = &Models[o->Owner->Type];
    int  arrBoneIdxs[]  = {4, 2, 8, 10, 6};  //INDEX.
    int  iBoneIdx       = arrBoneIdxs[swordOffset];
    if (iBoneIdx >= 0 && iBoneIdx < pOwnerModel->NumBones)
    {
        // 1. BonePosition Particle
        if (b->NumBones <= 0 || b->NumBones > MAX_BONES)
            return;
        vec3_t arrEachBonePos[MAX_BONES];

        // - APPEAR WITH FIRE EFFECT
        vec3_t vRelativePos, vAngle;
        vec3_t v3CurrentHighHierarchyNodePos;  //ATTACH

        Vector(4.f, 0.f, 0.0f, vRelativePos);
        VectorCopy(o->Angle, vAngle);

        pBMDSwordModel->AnimationTransformWithAttachHighModel(o->Owner, pOwnerModel, iBoneIdx,
                                                              v3CurrentHighHierarchyNodePos, arrEachBonePos);

        // EFFECT
        vec3_t v3LightTerrain;
        Vector(0.9f, 0.4f, 0.1f, v3LightTerrain);

        AddTerrainLight(o->Position[0], o->Position[1], v3LightTerrain, 2, PrimaryTerrainLight);

        {
            Vector(0.3f, 0.4f, 1.0f, v3LightModify);
            for (int j = 0; j < 11 && j < b->NumBones; ++j)
            {
                if (Render::Effects::VisualChance(2))
                {
                    CreateParticleFpsChecked(BITMAP_FIRE_HIK1_MONO, arrEachBonePos[j], o->Angle, v3LightModify, 10,
                                             o->Scale);
                }
            }
        }
    }
}

static void React_Gaionswordwhensubtypeis12WhenFCurrentRateAtLeast00fAndFCu(auto& o)
{
    o->Visible = true;  // MoveEffect CreateEffect
    BMD*   b   = &Models[o->Type];
    vec3_t v3LightModify;
    int    swordOffset = o->Type - MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_;
    if (b->NumBones > 0 && o->Owner != nullptr && o->Owner->Type >= 0 && o->Owner->Type < MAX_MODELS &&
        swordOffset >= 0 && swordOffset < 5)
    {
        React_Gaionswordwhensubtypeis12WhenBAfterNumBonesAfter0AndOwner(b, o, swordOffset, v3LightModify);
    }
}

static void React_GaionswordWhenSubTypeIs12(auto& o)
{
    // 2. RATE %
    float extDenom     = (o->ExtState != 0) ? (float)o->ExtState : 1.0f;
    float fCurrentRate = 1.0f - ((float)o->LifeTime / extDenom);

    // 9. (4) Alpha
    if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
    {
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
    }

    // 3. APPEAR EFFECT들
    if (fCurrentRate >= 0.0f && fCurrentRate <= 0.6f)
    {
        React_Gaionswordwhensubtypeis12WhenFCurrentRateAtLeast00fAndFCu(o);
    }

    // 2. ALpha
    if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
    {
        o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
    }
}

bool Move_MODEL_SWORDLEFT01_EMPIREGUARDIAN_BOSS_GAION_(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
        }
        else if (o->SubType == 1)
        {
            if (const auto result = React_GaionswordWhenSubTypeIs1(o))
                return *result;
        }
        else if (o->SubType == 3)
        {
            React_GaionswordWhenSubTypeIs3(o);
        }
        else if (o->SubType == 11)
        {
            React_GaionswordWhenSubTypeIs11(o);
        }  // else if( o->SubType==11 )
        else if (o->SubType == 12)  // END EFFECT
        {
            React_GaionswordWhenSubTypeIs12(o);
        }  // else if( o->SubType==11 )
        else if (o->SubType == 20)  //ALPHA
        {
            o->Visible = true;  // MoveEffect CreateEffect Move
            //float	fRateStatic = 0.6f;
            float  extDenom     = (o->ExtState != 0) ? (float)o->ExtState : 1.0f;
            float  fCurrentRate = (float)(o->LifeTime) / extDenom;
            vec3_t v3RotateAngleRelative;

            if (o->m_Interpolates.m_vecInterpolatesAngle.size() > 0)
            {
                o->m_Interpolates.GetAngleCurrent(v3RotateAngleRelative, fCurrentRate);

                o->Angle[0] = v3RotateAngleRelative[0];
                o->Angle[1] = v3RotateAngleRelative[1];
                o->Angle[2] = v3RotateAngleRelative[2];
            }

            // 6. Position
            if (o->m_Interpolates.m_vecInterpolatesPos.size() > 0)
            {
                o->m_Interpolates.GetPosCurrent(o->Position, fCurrentRate);
            }

            // 8. Scale
            if (o->m_Interpolates.m_vecInterpolatesScale.size() > 0)
            {
                o->m_Interpolates.GetScaleCurrent(o->Scale, fCurrentRate);
            }

            // 9. Alpha
            if (o->m_Interpolates.m_vecInterpolatesAlpha.size() > 0)
            {
                o->m_Interpolates.GetAlphaCurrent(o->Alpha, fCurrentRate);
            }
        }
    }

    return true;
}

// MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION

static void React_Gaionblastwhensubtypeis0WhenLifeTimeAtMost24(auto& o, auto& vLight)
{
    if (o->LifeTime >= 15.f)
    {
        EarthQuake = (float)(rand() % 8 - 4) * 0.1f;
    }
    else
    {
        EarthQuake = 0.f;
    }

    if ((int)o->LifeTime == 23)
    {
        Vector(0.3f, 0.3f, 1.0f, vLight);
        //CreateEffect(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o);
        //CreateEffect(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o);

        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o, o->PKKey, o->Kind, o->Skill,
                               o->m_bySkillSerialNum, o->Scale * 1.0f);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o, o->PKKey, o->Kind, o->Skill,
                               o->m_bySkillSerialNum, o->Scale * 1.0f);

        CreateEffectFpsChecked(MODEL_KNIGHT_PLANCRACK_A, o->Position, o->Angle, vLight, 0, o, 0, 0, 0, 0,
                               o->Scale * 0.2f);

        vec3_t vDir, vPos, vAngle;
        VectorSubtract(o->StartPosition, o->Position, vDir);
        float fLength = VectorLength(vDir);
        VectorNormalize(vDir);
        int iNum = (int)(fLength / 100) + 1;
        for (int i = 0; i < iNum; ++i)
        {
            VectorScale(vDir, 55.f * i, vPos);
            VectorAdd(o->Position, vPos, vPos);
            VectorCopy(o->Owner->Angle, vAngle);
            if (i % 2 == 0)
            {
                vAngle[2] += (rand() % 20 + 10);
            }
            else
            {
                vAngle[2] -= (rand() % 20 + 10);
            }
            CreateEffectFpsChecked(MODEL_KNIGHT_PLANCRACK_B, vPos, vAngle, vLight, 0, o, 0, 0, 0, 0, o->Scale);
        }
    }

    o->Light[0] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
}

static void React_GaionblastWhenSubTypeIs0(auto& o)
{
    vec3_t vLight;
    if (o->LifeTime <= 24)
    {
        React_Gaionblastwhensubtypeis0WhenLifeTimeAtMost24(o, vLight);
    }
}

static void React_GaionblastWhenLifeTimeAtMost24(auto& index, auto& o)
{
    if (o->LifeTime >= 15)
    {
        vec3_t vPos, vLight;
        for (int i = 0; i < 15; ++i)
        {
            VectorCopy(o->Position, vPos);
            vPos[0] += rand() % 400 - 200;
            vPos[1] += rand() % 400 - 200;
            vPos[2] += rand() % 400 - 200;
            float fScale = (o->Scale * 1.6f) + rand() % 10 * 0.1f;
            Vector(0.3f, 0.3f, 1.0f, vLight);
            int index = (Render::Effects::VisualChance(2)) ? BITMAP_WATERFALL_5 : BITMAP_WATERFALL_3;
            CreateParticleFpsChecked(index, vPos, o->Angle, vLight, 8, fScale);
            Vector(1.0f, 1.0f, 1.0f, vLight);
            if (Render::Effects::VisualChance(2))
            {
                CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 55, o->Scale * 0.9f);
            }
        }
    }

    if ((int)o->LifeTime == 23)
    {
        vec3_t vLight;
        Vector(0.5f, 0.5f, 1.f, vLight);

        Vector(0.3f, 0.3f, 1.0f, vLight);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, o->Scale * 1.1f);
        CreateEffectFpsChecked(MODEL_NIGHTWATER_01, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, o->Scale * 1.2f);
        CreateEffectFpsChecked(MODEL_RAKLION_BOSS_CRACKEFFECT, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0,
                               o->Scale * 0.4f);

        vec3_t vPos, vResult;
        vec3_t vAngle;
        float  Matrix[3][4];
        for (int i = 0; i < (5 + rand() % 3); ++i)
        {
            Vector(0.f, (float)(rand() % 150), 0.f, vPos);
            Vector(0.f, 0.f, (float)(rand() % 360), vAngle);
            AngleMatrix(vAngle, Matrix);
            VectorRotate(vPos, Matrix, vResult);
            VectorAdd(vResult, o->Position, vResult);

            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, vResult, o->Angle, o->Light, 13);
        }
    }

    o->Light[0] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.05f), FPS_ANIMATION_FACTOR);
}

bool Move_MODEL_EMPIREGUARDIAN_BLOW_OF_DESTRUCTION(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            React_GaionblastWhenSubTypeIs0(o);
        }
        else if (o->SubType == 1)
        {
            if (o->LifeTime <= 24)
            {
                React_GaionblastWhenLifeTimeAtMost24(index, o);
            }
        }
    }
    return true;
}

// MODEL_EFFECT_SD_AURA
}

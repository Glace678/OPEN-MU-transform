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
static void React_JointThunderWhenOwnerNotNULLAndOwnerAfterTyp(auto& o)
{
    BMD*   pTargetModel = &Models[o->Owner->Type];
    int    iNumBones    = pTargetModel->NumBones;
    float  fRandom;
    vec3_t vLight, vRelativePos, vPos, vAngle;
    Vector(0.0f, 0.0f, 0.0f, vRelativePos);
    Vector(0.0f, 0.0f, 0.0f, vAngle);
    for (int i = 0; i < iNumBones; ++i)
    {
        if (iNumBones > 100 && rand() % iNumBones > iNumBones / 10)
            continue;
        else if (iNumBones > 50 && rand() % iNumBones > iNumBones / 5)
            continue;
        else if (iNumBones > 20 && rand() % iNumBones > iNumBones / 2)
            continue;
        VectorCopy(o->Owner->Position, pTargetModel->BodyOrigin);
        pTargetModel->TransformPosition(o->Owner->BoneTransform[i], vRelativePos, vPos, true);

        Vector(0.2f, 0.2f, 0.8f, vLight);
        fRandom = 3.0f + ((float)(rand() % 20 - 10) * 0.1f);
        CreateParticleFpsChecked(BITMAP_LIGHT, vPos, vAngle, vLight, 5, fRandom);
    }
}

bool Move_BITMAP_JOINT_THUNDER(OBJECT* o, int index, float Luminosity)
{
    {
        float  fScale = (rand() % 400 + 100) / 10.0f;
        vec3_t vPosition, vStartPosition;
        VectorCopy(o->StartPosition, vStartPosition);
        VectorCopy(o->Position, vPosition);
        vStartPosition[0] += rand() % 100 - 50;
        vStartPosition[1] += rand() % 100 - 50;
        vPosition[0] += rand() % 100 - 50;
        vPosition[1] += rand() % 100 - 50;

        if (Render::Effects::VisualChance(2))
        {
            if (o->SubType == 1)
            {
                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vStartPosition, vPosition, o->Angle, 33, NULL, fScale);
            }
            else
            {
                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vStartPosition, vPosition, o->Angle, 16, NULL, fScale);
            }
        }

        vec3_t vLight = {0.45f, 0.45f, 0.7f};

        if (o->LifeTime > 10)
        {
            if (Render::Effects::VisualChance(2))
                CreateEffectFpsChecked(BITMAP_MAGIC + 1, vPosition, o->Angle, vLight, 11, o);
        }

        if (Render::Effects::VisualChance(4))
            CreateParticleFpsChecked(BITMAP_SMOKE, vPosition, o->Angle, vLight, 54, 2.8f);

        if (Render::Effects::VisualChance(4))
        {
            CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, o->Position, o->Angle, vLight, 13);
        }

        if (o->LifeTime > 5)
        {
            Vector(0.15f, 0.15f, 0.4f, vLight);
            if (Render::Effects::VisualChance(5))
                CreateEffectFpsChecked(BITMAP_CHROME_ENERGY2, vPosition, o->Angle, vLight, 0);
        }

        if (o->Owner != NULL && o->Owner->Type >= 0 && o->Owner->Type < MAX_MODELS &&
            Render::Effects::VisualChance(5) && o->Owner->BoneTransform != NULL)
        {
            React_JointThunderWhenOwnerNotNULLAndOwnerAfterTyp(o);
        }
    }
    return true;
}

// BITMAP_IMPACT

static void React_ChainLightningWhenSubTypeIs1OrSubTypeIs2(auto& pSourceObj, auto& pTargetObj, auto& vLight, auto& vPos)
{
    VectorCopy(pSourceObj->Position, vPos);
    vPos[2] += 80.0f;
    //Vector(0.f, 0.f, (pSourceObj->Angle[2])-60.f, vAngle);
    vec3_t vTargetPos;
    VectorCopy(pTargetObj->Position, vTargetPos);
    vTargetPos[2] += 80.0f;
    //Vector(0.f, 0.f, 0.f, vAngle);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vPos, pTargetObj->Position, pTargetObj->Angle, 0, pTargetObj, 50.f, -1,
                          0, 0, -1, vLight);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vPos, pTargetObj->Position, pTargetObj->Angle, 0, pTargetObj, 10.f, -1,
                          0, 0, -1, vLight);
}

static void React_ChainLightningWhenIntLifeTimeIs15AndPTargetObj(auto& pTargetModel, auto& pTargetObj, auto& vAngle,
                                                                 auto& vLight, auto& vPos, auto& vRelativePos)
{
    int   iNumBones = pTargetModel->NumBones;
    float fRandom;
    for (int i = 0; i < iNumBones; i++)
    {
        VectorCopy(pTargetObj->Position, pTargetModel->BodyOrigin);
        pTargetModel->TransformPosition(pTargetObj->BoneTransform[i], vRelativePos, vPos, true);

        Vector(0.2f, 0.2f, 0.8f, vLight);
        fRandom = 3.0f + ((float)(rand() % 20 - 10) * 0.1f);
        CreateParticleFpsChecked(BITMAP_LIGHT, vPos, vAngle, vLight, 5, fRandom);
    }
}

static void FireChainCast(OBJECT* source, BMD* model, OBJECT* target, vec3_t light, vec3_t relative, vec3_t pos,
                          vec3_t angle)
{
    VectorCopy(source->Position, model->BodyOrigin);
    Vector(0.4f, 0.4f, 1.f, light);
    constexpr int handBones[] = {37, 28};
    for (const int bone : handBones)
    {
        model->TransformPosition(source->BoneTransform[bone], relative, pos, true);
        for (int spray = 0; spray < 2; ++spray)
        {
            const float pitch   = spray ? 0.f : -60.f;
            const float handYaw = bone == 37 ? 60.f : -60.f;
            const float yaw     = spray ? handYaw : 0.f;
            Vector(pitch, 0.f, source->Angle[2] + yaw, angle);
            for (const float width : {50.f, 10.f})
                CreateJointFpsChecked(BITMAP_JOINT_THUNDER, pos, target->Position, angle, 0, target, width, -1, 0, 0,
                                      -1, light);
        }
    }
}

bool Move_MODEL_CHAIN_LIGHTNING(OBJECT* o, int index, float Luminosity)
{
    {
        switch (o->SubType)
        {
            case 0:
            case 1:
            case 2: {
                OBJECT*   pSourceObj  = o->Owner;
                const int targetIndex = FindCharacterIndex(o->m_sTargetIndex);
                if (pSourceObj == nullptr || pSourceObj->Live == false || targetIndex < 0 ||
                    targetIndex >= MAX_CHARACTERS_CLIENT)
                {
                    o->LifeTime = 0;
                    o->Live     = false;
                    break;
                }
                CHARACTER* pTargetChar = &CharactersClient[targetIndex];
                OBJECT*    pTargetObj  = &pTargetChar->Object;

                if (pTargetObj->Live == false || (pTargetChar->Dead > 0) == true || pSourceObj->Type < 0 ||
                    pSourceObj->Type >= MAX_MODELS || pTargetObj->Type < 0 || pTargetObj->Type >= MAX_MODELS)
                {
                    o->LifeTime = 0;
                    o->Live     = false;
                    break;
                }

                BMD* pSourceModel = &Models[pSourceObj->Type];
                BMD* pTargetModel = &Models[pTargetObj->Type];

                vec3_t vLight, vRelativePos, vPos, vAngle;
                Vector(0.4f, 0.4f, 1.0f, vLight);
                Vector(0.0f, 0.0f, 0.0f, vRelativePos);
                Vector(0.0f, 0.0f, 0.0f, vAngle);

                if (o->SubType == 1 || o->SubType == 2)
                {
                    if (pSourceObj == pTargetObj)
                        break;
                }

                if (o->SubType == 0)
                {
                    if (pSourceObj->BoneTransform == nullptr || pSourceModel->NumBones <= 37)
                    {
                        o->LifeTime = 0;
                        o->Live     = false;
                        break;
                    }
                    FireChainCast(pSourceObj, pSourceModel, pTargetObj, vLight, vRelativePos, vPos, vAngle);
                }
                else if (o->SubType == 1 || o->SubType == 2)
                {
                    React_ChainLightningWhenSubTypeIs1OrSubTypeIs2(pSourceObj, pTargetObj, vLight, vPos);
                }

                if ((int)o->LifeTime == 15 && pTargetObj->BoneTransform != nullptr)
                {
                    React_ChainLightningWhenIntLifeTimeIs15AndPTargetObj(pTargetModel, pTargetObj, vAngle, vLight, vPos,
                                                                         vRelativePos);
                }
            }
            break;
        }
    }
    return true;
}

// MODEL_ALICE_DRAIN_LIFE

static void React_LightningShockWhenSubTypeIs0(auto& o, auto& vLight)
{
    if (o->Owner->AnimationFrame > 6.0f || o->LifeTime < 15)
    {
        Vector(0.f, -20.f, -75.f - o->Velocity, o->Direction);
        o->Gravity += (0.1f) * FPS_ANIMATION_FACTOR;
        o->Velocity += (o->Gravity) * FPS_ANIMATION_FACTOR;
    }

    OBJECT* pObject     = o;
    OBJECT* pOwner      = pObject->Owner;
    BMD*    pOwnerModel = &Models[pOwner->Type];

    float fRot   = (WorldTime * 0.0006f) * 360.0f;
    float fScale = 0.8f;

    // shiny
    Vector(1.0f, 0.4f, 0.4f, vLight);
    CreateSprite(BITMAP_SHINY + 1, o->Position, 4.0f * fScale, vLight, o, fRot);
    CreateSprite(BITMAP_SHINY + 1, o->Position, 3.0f * fScale, vLight, o, -fRot);
    // magic_ground
    Vector(1.0f, 0.2f, 0.2f, vLight);
    CreateSprite(BITMAP_MAGIC, o->Position, 1.0f * fScale, vLight, o, fRot);
    CreateSprite(BITMAP_MAGIC, o->Position, 0.5f * fScale, vLight, o, -fRot);
    // pin_light
    Vector(1.0f, 0.4f, 0.4f, vLight);
    CreateSprite(BITMAP_PIN_LIGHT, o->Position, 2.0f * fScale, vLight, o, (float)(rand() % 360));
    CreateSprite(BITMAP_PIN_LIGHT, o->Position, 2.0f * fScale, vLight, o, (float)(rand() % 360));

    Vector(1.0f, 0.3f, 0.3f, vLight);
    CreateParticleFpsChecked(BITMAP_MAGIC, o->Position, o->Angle, vLight, 0, 1.f * fScale);

    vec3_t vPos, vLightFlare, vRelative;
    Vector(1.0f, 0.7f, 0.4f, vLight);
    Vector(1.0f, 0.2f, 0.1f, vLightFlare);
    for (int i = 0; i < 11; ++i)
    {
        fScale = (float)(rand() % 80 + 32) * 0.01f * 1.0f;
        Vector(o->Position[0] + (rand() % 70 - 35) * 1.0f, o->Position[1] + (rand() % 70 - 35) * 1.0f,
               o->Position[2] + (rand() % 70 - 35) * 1.0f, vPos);
        CreateSprite(BITMAP_LIGHT, vPos, 2.2f, vLightFlare, pObject);
        if (rand() % 3 > 0)
            continue;
        CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, pObject->Angle, vLight, 0, fScale);
    }

    Vector(1.0f, 0.5f, 0.4f, vLight);

    for (int i = 0; i < 2; ++i)
    {
        fScale    = (float)(rand() % 60 + 22) * 0.01f * 1.0f;
        int iBone = rand() % 41;
        Vector((rand() % 30 - 15) * 1.0f, (rand() % 30 - 15) * 1.0f, (rand() % 30 - 15) * 1.0f, vRelative);
        pOwnerModel->TransformByObjectBone(vPos, pOwner, iBone, vRelative);
        CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, pObject->Angle, vLight, 0, fScale);
    }

    float Height = RequestTerrainHeight(o->Position[0], o->Position[1]);
    if (o->Position[2] < Height)
    {
        CreateEffectFpsChecked(MODEL_LIGHTNING_SHOCK, o->Position, o->Angle, o->Light, 1, o);
        EffectDestructor(o);
    }
}

static void React_LightningShockWhenSubTypeIs1(auto& o, auto& vLight)
{
    OBJECT* pObject = o;

    float  fScale = 0.8f;
    vec3_t vPos, vLightFlare;
    Vector(1.0f, 0.7f, 0.4f, vLight);
    Vector(1.0f, 0.2f, 0.1f, vLightFlare);
    for (int i = 0; i < 11; ++i)
    {
        fScale = (float)(rand() % 80 + 32) * 0.01f * 1.0f;
        Vector(o->Position[0] + (rand() % 70 - 35) * 1.0f, o->Position[1] + (rand() % 70 - 35) * 1.0f,
               o->Position[2] + (rand() % 70 - 35) * 1.0f, vPos);
        CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, pObject->Angle, vLight, 0,
                                 fScale);  // 전기
    }

    vec34_t Matrix;
    vec3_t  vAngle, vDirection, vPosition;
    float   fAngle;
    Vector(1.0f, 0.0f, 0.0f, vLight);

    for (int i = 0; i < 6; ++i)
    {
        fScale = (float)(rand() % 60 + 22) * 0.01f * 1.0f;
        Vector(0.f, rand() % 400, 0.f, vDirection);
        fAngle = o->Angle[2] + rand() % 360;
        Vector(0.f, 0.f, fAngle, vAngle);
        AngleMatrix(vAngle, Matrix);
        VectorRotate(vDirection, Matrix, vPosition);
        VectorAdd(vPosition, o->Position, vPosition);
        vPosition[2] = RequestTerrainHeight(vPosition[0], vPosition[1]) + 20;

        CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPosition, pObject->Angle, vLight, 0,
                                 fScale);  // 전기
    }

    VectorCopy(o->Position, vPosition);
    vPosition[2] = RequestTerrainHeight(vPosition[0], vPosition[1]) + 10;

    Vector(1.0f, 0.0f, 0.0f, vLight);

    for (int i = 0; i < 2; i++)
        CreateParticleFpsChecked(BITMAP_SMOKE, vPosition, o->Angle, vLight, 58);

    if (Render::Effects::VisualChance(2))
    {
        Vector(1.0f, 0.0f, 0.0f, vLight);
        CreateParticleFpsChecked(BITMAP_SMOKE, vPosition, o->Angle, vLight, 54, 2.8f);
    }

    CreateEffectFpsChecked(MODEL_STONE1 + rand() % 2, vPosition, o->Angle, vLight, 13, o);
}

static void React_LightningShockWhenOwnerNotNULLAndOwnerAfterBon(auto& o)
{
    BMD*   pTargetModel = &Models[o->Owner->Type];
    int    iNumBones    = pTargetModel->NumBones;
    float  fRandom;
    vec3_t vLight, vRelativePos, vPos, vAngle;
    Vector(0.0f, 0.0f, 0.0f, vRelativePos);
    for (int i = 0; i < iNumBones; i++)
    {
        VectorCopy(o->Owner->Position, pTargetModel->BodyOrigin);
        pTargetModel->TransformPosition(o->Owner->BoneTransform[i], vRelativePos, vPos, true);

        Vector(0.8f, 0.0f, 0.0f, vLight);
        if (Render::Effects::VisualChance(60))
        {
            fRandom = 5.0f + ((float)(rand() % 20 - 10) * 0.1f);
            CreateParticleFpsChecked(BITMAP_LIGHT, vPos, vAngle, vLight, 5, fRandom);
        }
        Vector(1.0f, 0.8f, 0.4f, vLight);
        if (Render::Effects::VisualChance(5))
        {
            fRandom = (float)(rand() % 70 + 22) * 0.01f * 1.0f;
            CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, vAngle, vLight, 0, fRandom);
        }
    }

    Vector(1.0f, 0.0f, 0.0f, vLight);
    //for(i=0; i<2; i++)
    CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, vLight, 58);

    if (Render::Effects::VisualChance(4))
    {
        Vector(1.0f, 0.0f, 0.0f, vLight);
        CreateParticleFpsChecked(BITMAP_SMOKE, o->Position, o->Angle, vLight, 54, 2.8f);
    }
}

bool Move_MODEL_LIGHTNING_SHOCK(OBJECT* o, int index, float Luminosity)
{
    {
        vec3_t vLight;

        if (o->SubType == 0)
        {
            React_LightningShockWhenSubTypeIs0(o, vLight);
        }
        else if (o->SubType == 1)
        {
            React_LightningShockWhenSubTypeIs1(o, vLight);
        }
        else if (o->SubType == 2)
        {
            if (o->Owner != NULL && o->Owner->BoneTransform != NULL)
            {
                React_LightningShockWhenOwnerNotNULLAndOwnerAfterBon(o);
            }
        }
    }
    return true;
}

// MODEL_SKILL_BLAST

static std::optional<bool> React_ShockWaveWhenSubTypeIs14(auto& o)
{
    if (o->Owner == nullptr)
    {
        o->Live = false;
        return true;
    }
    VectorCopy(o->Owner->Position, o->Position);
    o->Scale -= (0.15f) * FPS_ANIMATION_FACTOR;
    if (o->LifeTime >= 20)
    {
        o->Alpha += 0.1f * FPS_ANIMATION_FACTOR;
        o->PKKey += FPS_ANIMATION_FACTOR;
        o->Light[0] = o->EyeRight[0] * (o->PKKey * 0.1f);
        o->Light[1] = o->EyeRight[1] * (o->PKKey * 0.1f);
        o->Light[2] = o->EyeRight[2] * (o->PKKey * 0.1f);
    }
    else if (o->LifeTime <= 10)
    {
        o->PKKey -= FPS_ANIMATION_FACTOR;
        o->Alpha -= 0.1f * FPS_ANIMATION_FACTOR;
        o->Light[0] = o->EyeRight[0] * (o->PKKey * 0.1f);
        o->Light[1] = o->EyeRight[1] * (o->PKKey * 0.1f);
        o->Light[2] = o->EyeRight[2] * (o->PKKey * 0.1f);
    }
    return true;

    return {};
}

static std::optional<bool> React_ShockWaveWhenSubTypeIs9(auto& o)
{
    if (o->Owner == nullptr)
    {
        o->Live = false;
        return true;
    }
    o->Scale += (0.8f) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Owner->Position, o->Position);

    return {};
}

static std::optional<bool> React_ShockWaveWhenSubTypeIs10(auto& o)
{
    if (o->Owner == nullptr)
    {
        o->Live = false;
        return true;
    }
    o->Scale -= (0.02f) * FPS_ANIMATION_FACTOR;
    VectorCopy(o->Owner->Position, o->Position);

    return {};
}

static std::optional<bool> React_ShockWaveWhenSubTypeIs6(auto& o)
{
    if (((int)o->LifeTime % 8) == 0)
    {
        CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->Position, o->Angle, o->Light, 5);
    }
    return true;

    return {};
}

static void React_ShockWaveWhenSubTypeIs1(auto& o)
{
    o->Scale += ((rand() % 5) / 10.f) * FPS_ANIMATION_FACTOR;

    o->Position[0] += (rand() % 8 - 4.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 8 - 4.f) * FPS_ANIMATION_FACTOR;
}

static void React_ShockWaveWhenSubTypeIs2(auto& o)
{
    o->Scale += ((rand() % 5) / 40.f) * FPS_ANIMATION_FACTOR;

    o->Position[0] += (rand() % 8 - 4.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 8 - 4.f) * FPS_ANIMATION_FACTOR;
}

static void React_ShockWaveWhenSubTypeIs11(auto& o)
{
    o->Scale += ((rand() % 5) / 10.f) * FPS_ANIMATION_FACTOR;

    o->Position[0] += (rand() % 8 - 4.f) * FPS_ANIMATION_FACTOR;
    o->Position[1] += (rand() % 8 - 4.f) * FPS_ANIMATION_FACTOR;
}

static void React_ShockWaveWhenLifeTimeBefore6(auto& o)
{
    o->Light[0] *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
    o->Light[1] *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
    o->Light[2] *= pow(1.0f / (1.3f), FPS_ANIMATION_FACTOR);
}

static void React_ShockWaveWhenLifeTimeAtMost20(auto& Luminosity, auto& o)
{
    Luminosity = o->LifeTime / 20.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
}

static void React_ShockWaveOtherwiseLifeTimeAtMost20(auto& Luminosity, auto& o)
{
    Luminosity = (40 - o->LifeTime) / 20.f;
    Vector(Luminosity, Luminosity, Luminosity, o->Light);
}

static void React_ShockWaveWhenSubTypeAtLeast0AndSubTypeAtM(auto& Luminosity, auto& o)
{
    if (o->LifeTime <= 20)
    {
        React_ShockWaveWhenLifeTimeAtMost20(Luminosity, o);
    }
    else
    {
        React_ShockWaveOtherwiseLifeTimeAtMost20(Luminosity, o);
    }
}

static void React_ShockWaveOtherwiseSubTypeAtLeast0AndSubTy(auto& o)
{
    if (o->LifeTime < 6)
    {
        React_ShockWaveWhenLifeTimeBefore6(o);
    }
}

static void React_ShockWaveWhenSubTypeIs12(auto& o)
{
    if (o->LifeTime > 4.0f)
        o->Scale += ((o->LifeTime - 4.0f) * 0.25f) * FPS_ANIMATION_FACTOR;
}

bool Move_BITMAP_SHOCK_WAVE(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        o->Scale -= (1.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 1)
    {
        React_ShockWaveWhenSubTypeIs1(o);
    }
    else if (o->SubType == 2)
    {
        React_ShockWaveWhenSubTypeIs2(o);
    }
    else if (o->SubType == 3)
    {
        o->Scale += (2.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 4)
    {
        o->Scale += (0.3f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 5)
    {
        o->Scale -= (0.4f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 6)
    {
        if (const auto result = React_ShockWaveWhenSubTypeIs6(o))
            return *result;
    }
    else if (o->SubType == 7)
    {
        o->Scale += (2.5f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 8)
    {
        o->Scale += (1.f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 9)
    {
        if (const auto result = React_ShockWaveWhenSubTypeIs9(o))
            return *result;
    }
    else if (o->SubType == 10)
    {
        if (const auto result = React_ShockWaveWhenSubTypeIs10(o))
            return *result;
    }
    else if (o->SubType == 11)
    {
        React_ShockWaveWhenSubTypeIs11(o);
    }
    else if (o->SubType == 12)
    {
        React_ShockWaveWhenSubTypeIs12(o);
    }
    else if (o->SubType == 13)
    {
        o->Scale += (0.08f) * FPS_ANIMATION_FACTOR;
    }
    else if (o->SubType == 14)
    {
        if (const auto result = React_ShockWaveWhenSubTypeIs14(o))
            return *result;
    }
    if (o->Scale < 0)
    {
        o->Scale = 0;
    }
    if (o->SubType >= 0 && o->SubType <= 3)
    {
        React_ShockWaveWhenSubTypeAtLeast0AndSubTypeAtM(Luminosity, o);
    }
    else
    {
        React_ShockWaveOtherwiseSubTypeAtLeast0AndSubTy(o);
    }
    return true;
}

// BITMAP_DAMAGE_01_MONO

static void React_FenrirThunderWhenLive(auto& o)
{
    if (o->m_iAnimation == 0)
    {
        o->Alpha += (0.3f) * FPS_ANIMATION_FACTOR;
        if (o->Alpha >= 1.0f)
        {
            o->m_iAnimation = 1;
            o->Alpha        = 1.0f;
        }

        if (o->Alpha < 0.0f)
        {
            o->Alpha = 1.0f;
        }
    }
    else if (o->m_iAnimation == 1)
    {
        o->Alpha -= (0.3f) * FPS_ANIMATION_FACTOR;
        if (o->Alpha <= 0.0f)
        {
            o->Alpha = 0.0f;
            o->Live  = false;
        }
    }
    o->Angle[0] += (0.15f) * FPS_ANIMATION_FACTOR;
    o->Angle[1] += (0.15f) * FPS_ANIMATION_FACTOR;
    o->Angle[2] += (0.15f) * FPS_ANIMATION_FACTOR;
}

static void React_FenrirThunderWhenMIAnimationIs0(auto& o)
{
    o->Alpha += (0.3f) * FPS_ANIMATION_FACTOR;
    if (o->Alpha >= 1.0f)
    {
        o->m_iAnimation = 1;
        o->Alpha        = 1.0f;
    }

    if (o->Alpha < 0.0f)
    {
        o->Alpha = 1.0f;
    }
}

static void React_FenrirThunderWhenMIAnimationIs1(auto& o)
{
    o->Alpha -= (0.3f) * FPS_ANIMATION_FACTOR;
    if (o->Alpha <= 0.0f)
    {
        o->Alpha = 0.0f;
        o->Live  = false;
    }
}

bool Move_MODEL_FENRIR_THUNDER(OBJECT* o, int index, float Luminosity)
{
    if (o->SubType == 0)
    {
        if (o->Live)
        {
            React_FenrirThunderWhenLive(o);
        }
    }
    else if (o->SubType == 1)
    {
        if (o->Live)
        {
            if (o->m_iAnimation == 0)
            {
                React_FenrirThunderWhenMIAnimationIs0(o);
            }
            else if (o->m_iAnimation == 1)
            {
                React_FenrirThunderWhenMIAnimationIs1(o);
            }
            o->Angle[0] += (0.15f) * FPS_ANIMATION_FACTOR;
            o->Angle[1] += (0.15f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] += (0.15f) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// MODEL_FALL_STONE_EFFECT

bool Move_MODEL_FENRIR_FOOT_THUNDER(OBJECT* o, int index, float Luminosity)
{
    if (o->Live == true)
    {
        o->Angle[0] += (0.1f) * FPS_ANIMATION_FACTOR;

        if (o->SubType == 1)
        {
            o->Light[1] -= (0.05f) * FPS_ANIMATION_FACTOR;
            o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 2)
        {
            o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
            o->Light[1] -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 3)
        {
            o->Light[0] -= (0.05f) * FPS_ANIMATION_FACTOR;
            o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
        else if (o->SubType == 4)
        {
            o->Light[2] -= (0.05f) * FPS_ANIMATION_FACTOR;
        }
        o->Alpha -= (0.05f) * FPS_ANIMATION_FACTOR;
        if (o->Alpha <= 0.0f)
            o->Live = false;

        if (timeGetTime() - o->m_dwTime > 200)
        {
            o->m_iAnimation++;
            if (o->m_iAnimation > 4)
                o->Live = false;
            o->m_dwTime = timeGetTime();
        }
    }
    return true;
}

// MODEL_TWINTAIL_EFFECT

bool Move_MODEL_TWINTAIL_EFFECT(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
            if (o->Alpha <= 0.0f)
            {
                o->Live = false;
            }

            o->Light[0] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.02f), FPS_ANIMATION_FACTOR);

            if (timeGetTime() - o->m_dwTime > 1000)
            {
                if (o->m_iAnimation == 0)
                {
                    o->m_iAnimation = 1;
                }
                else
                {
                    o->m_iAnimation = 0;
                }

                o->m_dwTime = timeGetTime();
            }

            if (o->m_iAnimation == 0)
            {
                o->Scale -= (0.015f) * FPS_ANIMATION_FACTOR;
                if (o->Scale <= 0.0f)
                {
                    o->Scale = 0.0f;
                }
            }
            else
            {
                o->Scale += (0.02f) * FPS_ANIMATION_FACTOR;
                if (o->Scale >= 1.2f)
                {
                    o->Scale = 1.2f;
                }
            }
        }
        else if (o->SubType == 1 || o->SubType == 2)
        {
            o->Alpha -= (0.01f) * FPS_ANIMATION_FACTOR;
            if (o->Alpha <= 0.0f)
            {
                o->Live = false;
            }

            o->Light[0] *= pow(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
            o->Light[1] *= pow(1.0f / (1.04f), FPS_ANIMATION_FACTOR);
            o->Light[2] *= pow(1.0f / (1.04f), FPS_ANIMATION_FACTOR);

            if (o->SubType == 1)
                o->Angle[0] = -(WorldTime * 0.3f);
            else if (o->SubType == 2)
                o->Angle[0] = -(WorldTime * 0.1f);

            o->Scale -= (0.02f) * FPS_ANIMATION_FACTOR;
        }
    }
    return true;
}

// MODEL_TOWER_GATE_PLANE

bool Move_BITMAP_CHROME_ENERGY2(OBJECT* o, int index, float Luminosity)
{
    if (o->LifeTime < 10)
    {
        o->Light[0] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[1] *= pow(0.8f, FPS_ANIMATION_FACTOR);
        o->Light[2] *= pow(0.8f, FPS_ANIMATION_FACTOR);
    }
    return true;
}

// MODEL_STUN_STONE

bool Move_MODEL_EFFECT_THUNDER_NAPIN_ATTACK_1(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 0)
        {
            vec3_t vLight, vLightFlare, vPos;
            Vector(0.4f, 0.7f, 1.0f, vLight);
            Vector(0.1f, 0.2f, 0.8f, vLightFlare);
            VectorCopy(o->Position, vPos);
            if (o->LifeTime >= 4)
            {
                o->Scale = 0.8f + ((float)(rand() % 10) * 0.1f);
                vPos[0] += (3.0f * ((float)(rand() % 40) - 20));
                vPos[1] += (3.0f * ((float)(rand() % 40) - 20));
                vPos[2] += (3.0f * ((float)(rand() % 40) - 20));
                CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, o->Angle, vLight, 0, o->Scale);
            }
            CreateSprite(BITMAP_LIGHT, o->Position, 8.0f, vLightFlare, o);
            CreateSprite(BITMAP_LIGHT, o->Position, 8.0f, vLightFlare, o);
        }
        else if (o->SubType == 1)
        {
            const int iOffsetPos = 200;
            vec3_t    vLight, vLightFlare, vPos;

            Vector(0.4f, 0.7f, 1.0f, vLight);
            Vector(0.1f, 0.2f, 0.8f, vLightFlare);
            VectorCopy(o->Position, vPos);

            vPos[0] = vPos[0] + ((rand() % iOffsetPos) - (iOffsetPos * 0.5f));
            vPos[1] = vPos[1] + ((rand() % iOffsetPos) - (iOffsetPos * 0.5f));
            vPos[2] = vPos[2] + ((rand() % (iOffsetPos / 2)) - ((iOffsetPos * 0.5f) * 0.5f));
            if (o->LifeTime >= 4)
            {
                o->Scale = (0.8f + ((float)(rand() % 10) * 0.1f));
                vPos[0] += (3.0f * ((float)(rand() % 40) - 20));
                vPos[1] += (3.0f * ((float)(rand() % 40) - 20));
                vPos[2] += (3.0f * ((float)(rand() % 40) - 20));
                CreateParticleFpsChecked(BITMAP_LIGHTNING_MEGA1 + rand() % 3, vPos, o->Angle, vLight, 0, o->Scale);
            }

            VectorCopy(o->Position, vPos);

            vPos[0] = vPos[0] + ((rand() % iOffsetPos) - (iOffsetPos * 0.5f));
            vPos[1] = vPos[1] + ((rand() % iOffsetPos) - (iOffsetPos * 0.5f));
            vPos[2] = vPos[2] + ((rand() % (iOffsetPos / 2)) - ((iOffsetPos * 0.5f) * 0.5f));
            CreateSprite(BITMAP_LIGHT, vPos, 8.0f, vLightFlare, o);
            CreateSprite(BITMAP_LIGHT, vPos, 8.0f, vLightFlare, o);
        }
    }
    return true;
}

// MODEL_EFFECT_SKURA_ITEM

bool Move_MODEL_SHOCKWAVE01(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 1 || o->SubType == 2)
        {
            o->Alpha = 1.0f;
            o->Scale *= pow(1.24f, FPS_ANIMATION_FACTOR);
            o->Position[2] *= pow(1.19f, FPS_ANIMATION_FACTOR);
            VectorScale(o->Light, 0.45f, o->Light);
            if (o->Light[0] < 0.001f)
            {
                Vector(0.0f, 0.0f, 0.0f, o->Light);
            }
        }
        else if (o->SubType == 3)
        {
            o->Scale *= pow(1.15f, FPS_ANIMATION_FACTOR);
            VectorScale(o->StartPosition, 0.99f, o->StartPosition);
            VectorSubtract(o->Position, o->StartPosition, o->Position);
            VectorScale(o->Light, 0.7f, o->Light);
            if (o->Light[0] > 0.6f)
            {
                o->SubType = 5;
            }
            o->Position[2] = 180.0f + o->Scale * 80.0f;
        }
        else if (o->SubType == 4)
        {
            o->Scale *= pow(1.15f, FPS_ANIMATION_FACTOR);
            VectorScale(o->StartPosition, 1.04f, o->StartPosition);
            VectorSubtract(o->Position, o->StartPosition, o->Position);
            VectorScale(o->Light, 1.5f, o->Light);
            if (o->Light[0] > 0.6f)
            {
                o->SubType = 5;
            }
            o->Position[2] = 160.0f + o->Scale * 10.0f;
        }
        else if (o->SubType == 5)
        {
            o->Scale *= pow(1.15f, FPS_ANIMATION_FACTOR);
            VectorScale(o->StartPosition, 1.04f, o->StartPosition);
            VectorSubtract(o->Position, o->StartPosition, o->Position);
            VectorScale(o->Light, 0.5f, o->Light);
            o->Position[2] = 160.0f + o->Scale * 10.0f;
        }
        else
        {
            o->Alpha = 1.0f;
            o->Scale += (0.2f) * FPS_ANIMATION_FACTOR;
            VectorScale(o->StartPosition, 0.99f, o->StartPosition);
            VectorSubtract(o->Position, o->StartPosition, o->Position);
            VectorScale(o->Light, 0.65f, o->Light);
            o->Position[2] = 220.0f + o->Scale * 80.0f;
        }
    }
    return true;
}

// MODEL_SHOCKWAVE02

bool Move_MODEL_SHOCKWAVE02(OBJECT* o, int index, float Luminosity)
{
    {
        o->Alpha = 1.0f;
        VectorScale(o->Light, 0.8f, o->Light);
        o->Scale += (0.1f) * FPS_ANIMATION_FACTOR;
        VectorScale(o->StartPosition, 0.95f, o->StartPosition);
        VectorSubtract(o->Position, o->StartPosition, o->Position);
    }
    return true;
}

// BITMAP_DAMAGE1

bool Move_MODEL_SHOCKWAVE_SPIN01(OBJECT* o, int index, float Luminosity)
{
    {
        o->Scale *= pow(1.01f, FPS_ANIMATION_FACTOR);
        o->Angle[1] -= (10.0f) * FPS_ANIMATION_FACTOR;
        if (o->SubType == 1)
        {
            o->Angle[1] += (20.0f) * FPS_ANIMATION_FACTOR;
        }
        VectorScale(o->Light, 0.9f, o->Light);
        o->Alpha = 1.0f;
    }
    return true;
}

// BITMAP_EVENT_CLOUD

bool Move_MODEL_SHOCKWAVE_GROUND01(OBJECT* o, int index, float Luminosity)
{
    {
        if (o->SubType == 1)
        {
            o->Scale *= pow(1.2f, FPS_ANIMATION_FACTOR);
            VectorScale(o->Light, 0.9f, o->Light);
        }
        else if (o->SubType == 2)
        {
            o->Scale *= pow(1.2f, FPS_ANIMATION_FACTOR);
            VectorScale(o->Light, 0.7f, o->Light);
        }
        else
        {
            o->Scale *= pow(1.2f, FPS_ANIMATION_FACTOR);
            VectorScale(o->Light, 0.8f, o->Light);
        }
    }
    return true;
}

// MODEL_DRAGON_KICK_DUMMY
}

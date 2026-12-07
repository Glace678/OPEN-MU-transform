// 职责：处理该视觉族的出生或固定步动作。
// 入口：SpearRibbons。
// 上游：特效族分派。
// 下游：真实模型、粒子和关节。
// 不变量：保留原活动槽索引和显式提前终止。
#include "stdafx.h"
#include "Render/Effects/OwnerLease.h"
#include "VariantTable.h"
#include "Render/Effects/VisualChance.h"
#include "Render/Effects/EffectPools.h"
#include "Render/Effects/OwnerLease.h"
#include "Render/Effects/JointRibbonGpu.h"
#include "Render/Effects/EffectStep.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include <SDL3/SDL.h>
#include "Core/Utilities/Log/ErrorReport.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Core/ImmediateRenderer.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/JointTrail.h"
#include "Render/Effects/RibbonRuntime.h"
#include "Scenes/SceneConstants.h"
#include "Audio/DSPlaySound.h"
#include "Network/Server/WSclient.h"
#include "GameLogic/Pets/CSPetSystem.h"
#include "Scenes/MainScene.h"
extern float      g_fBoneSave[10][3][4];
extern int        EditFlag;
extern EGameScene SceneFlag;
extern float      FPS_ANIMATION_FACTOR;
#include "JointMotion.h"
using namespace RibbonRuntime;

namespace EffectFamilies
{
Outcome JointMotion::HandleSpearskillWhenSubTypeIs15OrSubTypeIs17()
{
    const auto* anchor = Render::Effects::LinkedJointTarget(o);
    if (!anchor)
    {
        o->Live = false;
        return Outcome::Done;
    }

    for (int j = o->NumTails; j >= 0; --j)
    {
        for (int k = 0; k < 4; k++)
            VectorSubtract(At(o, j)[k], o->StartPosition, At(o, j)[k]);
    }
    VectorCopy(anchor->Position, o->StartPosition);
    VectorCopy(o->Target->Position, o->TargetPosition);

    for (int j = o->NumTails; j >= 0; --j)
    {
        for (int k = 0; k < 4; k++)
            VectorAdd(At(o, j)[k], o->StartPosition, At(o, j)[k]);
    }

    return Outcome::Resume;
}

Outcome JointMotion::HandleSpearskillWhenSubTypeIs14()
{
    if (o->Target->Type < 0 || o->Target->Type >= MAX_MODELS || o->Target->BoneTransform == nullptr ||
        Models[o->Target->Type].NumBones <= 37)
    {
        o->Live = false;
        return Outcome::Done;
    }
    vec3_t vRelative;
    Vector(0, 0, 0, vRelative);
    BMD* pModel = &Models[o->Target->Type];
    pModel->TransformPosition(o->Target->BoneTransform[37], vRelative, o->TargetPosition, false);
    VectorScale(o->TargetPosition, pModel->BodyScale, o->TargetPosition);
    VectorAdd(o->Target->Position, o->TargetPosition, o->TargetPosition);

    return Outcome::Resume;
}

void JointMotion::HandleSpearskillWhenSubTypeIs10OrSubTypeIs11()
{
    float fLumi = (float)(rand() % 4 + 4) * 0.1f;
    Vector(fLumi * 1.5f, fLumi * 0.6f, fLumi * 0.6f, Light);
    TrackJointLight(o->Position[0], o->Position[1], Light, 1, PrimaryTerrainLight);

    if (Render::Effects::VisualChance(10))
    {
        fLumi *= powf(0.2f, FPS_ANIMATION_FACTOR);
        Vector(0.9f + fLumi, 0.5f + fLumi, 0.5f + fLumi, Light);
        CreateParticle(BITMAP_SPARK + 1, o->Position, o->Angle, Light, 19);
    }
}

Outcome JointMotion::HandleSpearskillWhenTargetIsNullptrOrTargetAfterLive()
{
    o->LifeTime = 0;
    o->Live     = false;
    return Outcome::Done;

    return Outcome::Resume;
}

Outcome JointMotion::HandleSpearskillOtherwiseGIsCharacterBuffTargetEBuffDefenseOrGIsCharacterBu()
{
    o->LifeTime = 0;
    o->Live     = false;
    return Outcome::Done;

    return Outcome::Resume;
}

void JointMotion::HandleSpearskillOtherwiseSubTypeIs15OrSubTypeIs17()
{
    VectorCopy(o->Target->Position, o->TargetPosition);
    o->TargetPosition[2] += 10.f;
}

void JointMotion::HandleSpearskillWhenTargetAfterLive()
{
    o->LifeTime = 100.f;
    Vector(o->Target->Alpha, o->Target->Alpha, o->Target->Alpha, o->Light);
}

void JointMotion::HandleSpearskillWhenSubTypeIs1(auto& fSpeed)
{
    fSpeed[0] *= 0.5f;
    fSpeed[1] *= 0.5f;
    fSpeed[2] *= 0.5f;
}

void JointMotion::HandleSpearskillWhenTargetNotNULL(auto& vDir)
{
    o->Position[0] = o->TargetPosition[0] + vDir[0] * 20.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[1] = o->TargetPosition[1] + vDir[1] * 20.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[2] = 100.0f + o->TargetPosition[2] + vDir[2] * 40.0f;
}

Outcome JointMotion::HandleSpearskillWhenSubTypeIs4OrSubTypeIs9()
{
    if (g_isCharacterBuff(o->Target, eBuff_Defense) || g_isCharacterBuff(o->Target, eBuff_HelpNpc))
    {
        o->LifeTime = 100;
    }
    else
    {
        if (const auto result = HandleSpearskillOtherwiseGIsCharacterBuffTargetEBuffDefenseOrGIsCharacterBu();
            result != Outcome::Resume)
            return result;
    }

    return Outcome::Resume;
}

void JointMotion::HandleSpearskillWhen0IsSubTypeOrSubTypeIs4OrSubTypeIs9OrSubTypeIs10OrS()
{
    for (int j = o->NumTails; j >= 0; --j)
    {
        for (int k = 0; k < 4; k++)
            VectorSubtract(At(o, j)[k], o->TargetPosition, At(o, j)[k]);
    }
}

void JointMotion::HandleSpearskillVariant16(auto& vDir)
{
    if (o->Target != NULL)
    {
        HandleSpearskillWhenTargetNotNULL(vDir);
    }
}

void JointMotion::HandleSpearskillEachJAtLeast0(auto& j)
{
    for (int k = 0; k < 4; k++)
        VectorAdd(At(o, j)[k], o->TargetPosition, At(o, j)[k]);
}

Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_0(auto& fSinAdd, auto& vDir)
{
    o->Position[0] = o->TargetPosition[0] + vDir[0] * 80.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[1] = o->TargetPosition[1] + vDir[1] * 80.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[2] = 110.0f + o->TargetPosition[2] + vDir[2] * 120.0f;
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_9(auto& fSinAdd, auto& vDir)
{
    o->Position[0] = o->TargetPosition[0] + vDir[0] * 80.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[1] = o->TargetPosition[1] + vDir[1] * 80.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[2] = 140.0f + o->TargetPosition[2] + vDir[2] * 120.0f;
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_10(auto& fSinAdd, auto& vDir)
{
    o->Position[0] = o->TargetPosition[0] + vDir[0] * 60.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[1] = o->TargetPosition[1] + vDir[1] * 60.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[2] = 50.0f + o->TargetPosition[2] + vDir[2] * 60.0f;
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_11(auto& fSinAdd, auto& vDir)
{
    o->Position[0] = o->TargetPosition[0] + vDir[0] * 60.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[1] = o->TargetPosition[1] + vDir[1] * 60.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[2] = 100.0f + o->TargetPosition[2] + vDir[2] * 60.0f;
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_1(auto& fSinAdd, auto& vDir)
{
    o->Position[0] = o->TargetPosition[0] + vDir[0] * 70.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[1] = o->TargetPosition[1] + vDir[1] * 70.0f;  // + ( float)( rand() % 11 - 5);
    o->Position[2] = o->TargetPosition[2] + vDir[2] * 140.0f;

    Vector(0.2f, 0.2f, 0.4f + 0.2f * fSinAdd, o->Light);
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_14(auto& fSinAdd, auto& vDir)
{
    // 소환 손목링
    if (o->Target != NULL)
    {
        if (o->Target->Live)
            o->LifeTime = 100.f;  //무한
        else
        {
            DeleteJoint(MODEL_SPEARSKILL, o->Target, 14);
            return Outcome::Resume;
        }

        o->Position[0] = o->TargetPosition[0] + vDir[0] * 15.0f;
        o->Position[1] = o->TargetPosition[1] + vDir[1] * 15.0f;
        o->Position[2] = o->TargetPosition[2] + vDir[2] * 15.0f;
    }
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_15(auto& fSinAdd, auto& vDir)
{
    if (o->Target != NULL)
    {
        if (o->Target->Live)
        {
            HandleSpearskillWhenTargetAfterLive();
        }
        else
        {
            DeleteJoint(MODEL_SPEARSKILL, o->Target, 15);
            return Outcome::Resume;
        }
        VectorCopy(o->TargetPosition, o->Position);
    }
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_16(auto& fSinAdd, auto& vDir)
{
    {
        HandleSpearskillVariant16(vDir);
    }
    return Outcome::Resume;
}
Outcome JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_17(auto& fSinAdd, auto& vDir)
{
    if (o->Target != NULL)
    {
        if (o->Target->Live)
        {
            o->LifeTime = 100.f;
        }
        else
        {
            DeleteJoint(MODEL_SPEARSKILL, o->Target, 17);
            return Outcome::Resume;
        }
        VectorCopy(o->TargetPosition, o->Position);
    }
    return Outcome::Resume;
}
namespace
{
template <class T0, class T1>
constexpr std::pair<int, Outcome (JointMotion::*)(T0&, T1&)> variantsSpearskillOtherwiseSubTypeIs8BySubtype[] = {
    {0, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_0<T0, T1>},
    {4, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_0<T0, T1>},
    {9, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_9<T0, T1>},
    {10, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_10<T0, T1>},
    {11, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_11<T0, T1>},
    {1, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_1<T0, T1>},
    {14, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_14<T0, T1>},
    {15, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_15<T0, T1>},
    {16, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_16<T0, T1>},
    {17, &JointMotion::SpearskillOtherwiseSubTypeIs8BySubtype_17<T0, T1>},
};
}
Outcome JointMotion::HandleSpearskillOtherwiseSubTypeIs8()
{
    if (o->Target == nullptr || !o->Target->Live)
    {
        if (const auto result = HandleSpearskillWhenTargetIsNullptrOrTargetAfterLive(); result != Outcome::Resume)
            return result;
    }

    if (o->SubType == 10 || o->SubType == 11)
    {
        HandleSpearskillWhenSubTypeIs10OrSubTypeIs11();
    }

    if (o->SubType == 4 || o->SubType == 9)
    {
        if (const auto result = HandleSpearskillWhenSubTypeIs4OrSubTypeIs9(); result != Outcome::Resume)
            return result;
    }

    if (0 == o->SubType || o->SubType == 4 || o->SubType == 9 || o->SubType == 10 || o->SubType == 11 ||
        o->SubType == 14 || o->SubType == 16)
    {
        HandleSpearskillWhen0IsSubTypeOrSubTypeIs4OrSubTypeIs9OrSubTypeIs10OrS();
    }

    if (o->SubType == 14)
    {
        if (const auto result = HandleSpearskillWhenSubTypeIs14(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 15 || o->SubType == 17)
    {
        if (const auto result = HandleSpearskillWhenSubTypeIs15OrSubTypeIs17(); result != Outcome::Resume)
            return result;
    }
    else
    {
        HandleSpearskillOtherwiseSubTypeIs15OrSubTypeIs17();
    }

    if (0 == o->SubType || o->SubType == 4 || o->SubType == 9 || o->SubType == 10 || o->SubType == 11 ||
        o->SubType == 14 || o->SubType == 16)
    {
        for (int j = o->NumTails; j >= 0; --j)
        {
            HandleSpearskillEachJAtLeast0(j);
        }
    }
    int iFrame = static_cast<int>(JointTimeMs() / 40.f);

    iFrame = ((iIndex % 2) ? iFrame : -iFrame) + iIndex * 53731;

    vec3_t vDir, vDirTemp;
    float  fSpeed[3] = {0.048f, 0.0613f, 0.1113f};
    if (o->SubType == 1)
    {
        HandleSpearskillWhenSubTypeIs1(fSpeed);
    }
    vDirTemp[0] = sinf((float)(iFrame + 55555) * fSpeed[0]) * cosf((float)iFrame * fSpeed[1]);
    vDirTemp[1] = sinf((float)(iFrame + 55555) * fSpeed[0]) * sinf((float)iFrame * fSpeed[1]);
    vDirTemp[2] = cosf((float)(iFrame + 55555) * fSpeed[0]);

    float fSinAdd = sinf((float)(iFrame + 11111) * fSpeed[2]);
    float fCosAdd = cosf((float)(iFrame + 11111) * fSpeed[2]);
    vDir[2]       = vDirTemp[0];
    vDir[1]       = fSinAdd * vDirTemp[1] + fCosAdd * vDirTemp[2];
    vDir[0]       = fCosAdd * vDirTemp[1] - fSinAdd * vDirTemp[2];

    {
        static constexpr auto index =
            SortVariants(variantsSpearskillOtherwiseSubTypeIs8BySubtype<std::remove_reference_t<decltype(fSinAdd)>,
                                                                        std::remove_reference_t<decltype(vDir)>>);
        const auto handler = PickVariant(index, o->SubType);
        const auto action  = handler ? (this->*handler)(fSinAdd, vDir) : Outcome::Resume;
        if (action != Outcome::Resume)
            return action;
    }

    return Outcome::Resume;
}

void JointMotion::HandleSpearskillWhenSubTypeIs5OrSubTypeIs6OrSubTypeIs7()
{
    for (int i = 0; i < 3; ++i)
    {
        o->Angle[2] += (10.f) * FPS_ANIMATION_FACTOR;
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAdd(o->StartPosition, Position, o->Position);
        CreateTail(o, Matrix);

        if (o->Weapon == 0)
        {
            o->Direction[1] *= powf(0.95f, FPS_ANIMATION_FACTOR);
            if (o->Direction[1] < 10.f)
                o->Direction[1] = -10.f;
        }
        if (o->Weapon > 40)
        {
            o->Direction[1] -= (20.f) * FPS_ANIMATION_FACTOR;
            o->Angle[2] -= (5.f) * FPS_ANIMATION_FACTOR;
            o->Scale += (15.f) * FPS_ANIMATION_FACTOR;
        }
        if (o->Direction[1] < 0)
        {
            if (o->Weapon == 40 && o->SubType <= 6)
            {
                CreateEffectFpsChecked(BITMAP_SHOCK_WAVE, o->StartPosition, o->Angle, o->Light, 3);
            }
            o->Weapon += FPS_ANIMATION_FACTOR;

            if (o->Weapon < 20)
            {
                o->Direction[1] = -30.f;
                o->Scale        = 40.f;
            }
            else
            {
                o->StartPosition[2] += (5.f) * FPS_ANIMATION_FACTOR;
            }
        }
    }

    if (o->LifeTime < 10)
    {
        VectorScale(o->Light, powf(1.f / 1.2f, FPS_ANIMATION_FACTOR), o->Light);
    }

    o->Scale -= (5.f) * FPS_ANIMATION_FACTOR;
}

Outcome JointMotion::HandleSpearskillWhenSubTypeIs3()
{
    if (o->Target == nullptr || !o->Target->Live)
    {
        o->LifeTime = 0;
        o->Live     = false;
        return Outcome::Done;
    }
    if (Render::Effects::VisualChance(5))
    {
        o->LifeTime -= 5 * FPS_ANIMATION_FACTOR;
    }
    else if (Render::Effects::VisualChance(2))
    {
        o->LifeTime += FPS_ANIMATION_FACTOR;
    }
    o->Direction[0] = sinf((o->LifeTime - o->Direction[1]) * 0.05f) * 3.f;
    o->Position[0] += (o->Direction[0]) * FPS_ANIMATION_FACTOR;

    float fAlpha;
    if (o->Target != NULL)
    {
        if (o->Target->LifeTime > 50)
        {
            fAlpha = (100 - o->Target->LifeTime) / 40.f;
        }
        else
        {
            fAlpha = o->Target->LifeTime / 10.f;
        }

        if (fAlpha > 1.f)
            fAlpha = 1.f;

        o->Light[0] = o->Target->Light[0] * fAlpha;
        o->Light[1] = o->Target->Light[1] * fAlpha;
        o->Light[2] = o->Target->Light[2] * fAlpha;
    }

    return Outcome::Resume;
}

void JointMotion::HandleSpearskillWhenMIChaIndexAtLeast0AndMIChaIndexBeforeMAXCHARACTERS(auto& c)
{
    c = &CharactersClient[o->m_iChaIndex];
    if (o->SubType == 4)
    {
        if (c->Helper.Type == MODEL_HORN_OF_FENRIR && !c->SafeZone)
            o->SubType = 9;
    }
    else if (o->SubType == 9)
    {
        if (c->Helper.Type != MODEL_HORN_OF_FENRIR || c->SafeZone)
            o->SubType = 4;
    }
    else if (o->SubType == 10)
    {
        if ((c->Helper.Type == MODEL_HORN_OF_UNIRIA || c->Helper.Type == MODEL_HORN_OF_DINORANT ||
             c->Helper.Type == MODEL_DARK_HORSE_ITEM || c->Helper.Type == MODEL_HORN_OF_FENRIR) &&
            c->SafeZone == false)
        {
            o->SubType = 11;
        }
    }
    else if (o->SubType == 11)
    {
        if ((c->Helper.Type != MODEL_HORN_OF_UNIRIA && c->Helper.Type != MODEL_HORN_OF_DINORANT &&
             c->Helper.Type != MODEL_DARK_HORSE_ITEM && c->Helper.Type != MODEL_HORN_OF_FENRIR) ||
            c->SafeZone == true)
        {
            o->SubType = 10;
        }
    }
}

Outcome JointMotion::OnModelSpearskill()
{
    CHARACTER* c;
    if (o->m_iChaIndex >= 0 && o->m_iChaIndex < MAX_CHARACTERS_CLIENT)
    {
        HandleSpearskillWhenMIChaIndexAtLeast0AndMIChaIndexBeforeMAXCHARACTERS(c);
    }
    if (2 == o->SubType)
    {
        if (!o->Target || !o->Target->Live)
        {
            o->Target = NULL;
            return Outcome::Done;
        }
        o->Scale     = (float)o->LifeTime * 3.0f;
        float fRate1 = std::max<float>(0.0f, std::min<float>((float)(o->LifeTime - 10) / (float)10, 1.0f));
        float fRate2 = 1.0f - fRate1;

        vec3_t MagicPos;
        GetMagicScrew(iIndex * 17721, MagicPos, 1.4f);

        VectorAdd(MagicPos, o->TargetPosition, MagicPos);
        vec3_t TargetPos;
        VectorCopy(o->Target->m_vPosSword, TargetPos);
        //TargetPos[2] += (120.0f) * FPS_ANIMATION_FACTOR;

        for (int i = 0; i < 3; ++i)
        {
            o->Position[i] = fRate2 * TargetPos[i] + fRate1 * MagicPos[i];
        }
    }
    else if (o->SubType == 3)
    {
        if (const auto result = HandleSpearskillWhenSubTypeIs3(); result != Outcome::Resume)
            return result;
    }
    else if (o->SubType == 5 || o->SubType == 6 || o->SubType == 7)
    {
        HandleSpearskillWhenSubTypeIs5OrSubTypeIs6OrSubTypeIs7();
    }
    else if (o->SubType == 8)
    {
        o->Angle[2] += (25.f) * FPS_ANIMATION_FACTOR;
        AngleMatrix(o->Angle, Matrix);
        VectorRotate(o->Direction, Matrix, Position);
        VectorAdd(o->StartPosition, Position, o->Position);
        CreateTail(o, Matrix);

        o->StartPosition[2] += (15.f) * FPS_ANIMATION_FACTOR;
    }
    else
    {
        if (const auto result = HandleSpearskillOtherwiseSubTypeIs8(); result != Outcome::Resume)
            return result;
    }
    return Outcome::Done;
}
}

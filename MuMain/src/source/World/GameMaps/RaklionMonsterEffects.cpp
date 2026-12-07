// Purpose: Raklion monster effects and weapon trails.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Raklion map handler, monster models and the map clock.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Models/BoneManager.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"

using namespace SEASON4A;

extern int g_iLimitAttackTime;
extern float IntensityTransform[MAX_MESH][MAX_VERTICES];

namespace
{
void EmitTwoBoneWeaponBlur(CHARACTER* c, OBJECT* o, BMD* b, int startBone, int endBone, int blurSubType)
{
    vec3_t light;
    Vector(1.0f, 1.2f, 2.f, light);

    vec3_t startPos, startRelative;
    vec3_t endPos, endRelative;

    const float actionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame  = actionSpeed / 10.f;
    float       animationFrame = o->AnimationFrame - actionSpeed;
    for (int i = 0; i < 10; i++)
    {
        b->Animation(BoneTransform, animationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);

        Vector(0.f, 0.f, 0.f, startRelative);
        Vector(0.f, 0.f, 0.f, endRelative);

        b->TransformPosition(BoneTransform[startBone], startRelative, startPos, false);
        b->TransformPosition(BoneTransform[endBone], endRelative, endPos, false);
        CreateBlur(c, startPos, endPos, light, blurSubType);

        animationFrame += speedPerFrame;
    }
}

void EmitIceGiantBlurIfSwinging(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
        return;
    if (o->AnimationFrame < 3.f || o->AnimationFrame > 8.0f)
        return;

    EmitTwoBoneWeaponBlur(c, o, b, 35, 36, 0);
}

void ShatterIceGiantOnDeath(OBJECT* o, BMD* b)
{
    const int shatterBones[8] = {4, 7, 10, 22, 39, 44, 12, 24};
    vec3_t    bonePos, light;

    for (int boneIndex : shatterBones)
    {
        Vector(0.3f, 0.6f, 1.0f, light);
        b->TransformByObjectBone(bonePos, o, boneIndex);
        for (int j = 0; j < 12; ++j)
            CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, bonePos, o->Angle, light, 0);
    }

    o->LifeTime        = 90;
    o->m_bRenderShadow = false;

    Vector(1.0f, 1.0f, 1.0f, light);
    const int partBones[6]  = {5, 3, 11, 23, 39, 45};
    const int partModels[6] = {
        MODEL_ICE_GIANT_PART1, MODEL_ICE_GIANT_PART2, MODEL_ICE_GIANT_PART3,
        MODEL_ICE_GIANT_PART4, MODEL_ICE_GIANT_PART5, MODEL_ICE_GIANT_PART6,
    };
    for (int partIndex = 0; partIndex < 6; ++partIndex)
    {
        b->TransformByObjectBone(bonePos, o, partBones[partIndex]);
        CreateEffect(partModels[partIndex], bonePos, o->Angle, light, 0, o, 0, 0);
    }
}

void RenderIceGiantVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_ATTACK2 && o->AnimationFrame > 7.4f && o->AnimationFrame < 7.7f)
    {
        CreateInferno(o->Position, 5);
    }
    else if (o->CurrentAction == MONSTER01_DIE && static_cast<int>(o->LifeTime) == 100)
    {
        ShatterIceGiantOnDeath(o, b);
    }
}

void EmitIronKnightArmorSmoke(OBJECT* o, BMD* b)
{
    const int armorBones[4] = {20, 37, 45, 51};
    vec3_t    bonePos, light;

    for (int boneIndex : armorBones)
    {
        if (rand() % 6 > 0)
            continue;

        if (rand() % 3 > 0)
        {
            Vector(0.3f, 0.6f, 1.0f, light);
        }
        else
        {
            Vector(0.8f, 0.8f, 0.8f, light);
        }

        b->TransformByObjectBone(bonePos, o, boneIndex);
        CreateParticle(BITMAP_SMOKE, bonePos, o->Angle, light, 50, 1.0f);
        CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, bonePos, o->Angle, light, 2, 0.8f);
    }
}

void EmitIronKnightSpearRain(OBJECT* o)
{
    const float radians  = o->Angle[2] * Q_PI / 180.0f;
    const float distance = 1400.0f;
    for (int j = 0; j < 3; ++j)
    {
        vec3_t curPos, tempPos;
        VectorCopy(o->Position, curPos);
        curPos[2] += 120.0f;
        GetNearRandomPos(curPos, 300, tempPos);
        tempPos[0] += -distance * sinf(radians);
        tempPos[1] += distance * cosf(radians);
        CreateJoint(MODEL_SPEARSKILL, tempPos, tempPos, o->Angle, 2, o, 40.0f);
    }
}

void UpdateIronKnightSwordTipPos(OBJECT* o, BMD* b)
{
    vec3_t localOrigin = {0.0f, 0.0f, 0.0f};
    b->TransformPosition(o->BoneTransform[26], localOrigin, o->m_vPosSword, true);

    const float distance = 300.0f;
    const float radians  = o->Angle[2] * Q_PI / 180.0f;
    o->m_vPosSword[0] += distance * sinf(radians);
    o->m_vPosSword[1] += -distance * cosf(radians);
}

void EmitIronKnightSpearThrust(CHARACTER* c, OBJECT* o, BMD* b)
{
    vec3_t position;
    vec3_t localOrigin = {0.0f, 0.0f, 0.0f};
    b->TransformPosition(o->BoneTransform[26], localOrigin, position, true);

    const float distance = 100.0f + static_cast<float>(c->AttackTime - 8) * 10.0f;
    const float radians  = o->Angle[2] * Q_PI / 180.0f;
    position[0] += distance * sinf(radians);
    position[1] += -distance * cosf(radians);

    vec3_t light = {1.0f, 1.0f, 1.0f};
    CreateEffect(MODEL_SPEAR, position, o->Angle, light, 1, o);

    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
    {
        OBJECT* targetObject = &CharactersClient[c->TargetCharacter].Object;
        if (10 <= c->AttackTime && targetObject->Live)
            targetObject->m_byHurtByDeathstab = 35;
    }
}

void UpdateIronKnightAttack2Effects(CHARACTER* c, OBJECT* o, BMD* b, bool checkFpsGate)
{
    if (2 <= c->AttackTime && c->AttackTime <= 8 && (!checkFpsGate || rand_fps_check(1)))
        EmitIronKnightSpearRain(o);

    if (c->AttackTime <= 8 && (!checkFpsGate || rand_fps_check(1)))
        UpdateIronKnightSwordTipPos(o, b);

    if (6 <= c->AttackTime && c->AttackTime <= 12 && rand_fps_check(2))
        EmitIronKnightSpearThrust(c, o, b);

    if (c->AttackTime >= 12)
    {
        c->AttackTime = g_iLimitAttackTime;
        CreateEffect(MODEL_COMBO, o->Position, o->Angle, o->Light);
    }
}

void EmitIronKnightDeathIceBurst(OBJECT* o, BMD* b)
{
    const int armorBones[4] = {20, 37, 45, 51};
    vec3_t    bonePos, light;

    for (int boneIndex : armorBones)
    {
        Vector(0.3f, 0.5f, 1.0f, light);
        b->TransformByObjectBone(bonePos, o, boneIndex);
        for (int j = 0; j < 6; ++j)
            CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, bonePos, o->Angle, light, 0);
    }
}

void RenderIronKnightVisual(CHARACTER* c, OBJECT* o, BMD* b, bool checkFpsGate)
{
    EmitTwoBoneWeaponBlur(c, o, b, 35, 36, 3);
    EmitIronKnightArmorSmoke(o, b);

    if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        UpdateIronKnightAttack2Effects(c, o, b, checkFpsGate);
    }
    else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame < 1.0f && (!checkFpsGate || rand_fps_check(1)))
    {
        EmitIronKnightDeathIceBurst(o, b);
    }
}

void RenderSelupanStaffFlares(OBJECT* o, BMD* b)
{
    vec3_t bonePos, relativeOffset, light;
    VectorCopy(o->Position, b->BodyOrigin);

    float       lumi1 = (sinf(WorldTime * 0.004f) + 1.f) * 0.25f;
    const float lumi2 = (sinf(WorldTime * 0.004f) + 1.f) * 0.2f;

    Vector(0.3f + lumi1, 0.6f + lumi1, 1.0f + lumi1, light);
    Vector(0.0f, 10.0f, 0.0f, relativeOffset);
    b->TransformByObjectBone(bonePos, o, 9, relativeOffset);
    CreateSprite(BITMAP_LIGHT, bonePos, 2.0f + lumi2, light, o);
    CreateSprite(BITMAP_LIGHT, bonePos, 2.0f + lumi2, light, o);
    CreateSprite(BITMAP_LIGHT, bonePos, 3.0f + lumi2, light, o);

    lumi1 = (sinf(WorldTime * 0.004f) + 1.f) * 0.1f;
    Vector(0.1f + lumi1, 0.2f + lumi1, 1.0f + lumi1, light);
    const int worldTick = static_cast<int>(WorldTime);

    b->TransformByObjectBone(bonePos, o, 70);
    CreateSprite(BITMAP_LIGHT, bonePos, 2.1f + lumi2, light, o, worldTick * 0.08f);
    CreateSprite(BITMAP_SHINY + 6, bonePos, 1.8f + lumi2, light, o);

    b->TransformByObjectBone(bonePos, o, 74);
    CreateSprite(BITMAP_LIGHT, bonePos, 2.1f + lumi2, light, o, worldTick * 0.08f);
    CreateSprite(BITMAP_SHINY + 6, bonePos, 1.8f + lumi2, light, o);

    b->TransformByObjectBone(bonePos, o, 71);
    CreateSprite(BITMAP_EVENT_CLOUD, bonePos, 0.6f, light, o, -worldTick * 0.1f);
    CreateSprite(BITMAP_EVENT_CLOUD, bonePos, 0.40f, light, o, -worldTick * 0.2f);
    CreateSprite(BITMAP_LIGHT, bonePos, 2.3f + lumi2, light, o);
    CreateSprite(BITMAP_SHINY + 1, bonePos, 2.3f + lumi2, light, o, worldTick * 0.08f);
    CreateSprite(BITMAP_SHINY + 6, bonePos, 2.3f + lumi2, light, o, worldTick * 0.15f);
    CreateParticle(BITMAP_SPARK + 1, bonePos, o->Angle, light, 11, 1.5f);

    b->TransformByObjectBone(bonePos, o, 72);
    CreateSprite(BITMAP_LIGHT, bonePos, 1.8f + lumi2, light, o);
    CreateSprite(BITMAP_SHINY + 6, bonePos, 1.3f + lumi2, light, o);
}
}  // namespace

void CGM_Raklion::MoveBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_ICE_GIANT:
        case MODEL_DARK_GIANT:
            EmitIceGiantBlurIfSwinging(c, o, b);
            break;
        default:
            break;
    }
}

bool CGM_Raklion::RenderMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_ICE_GIANT:
        case MODEL_DARK_GIANT:
            RenderIceGiantVisual(o, b);
            break;
        case MODEL_IRON_KNIGHT:
            RenderIronKnightVisual(c, o, b, true);
            break;
        case MODEL_DARK_IRON_KNIGHT:
            RenderIronKnightVisual(c, o, b, false);
            break;
        case MODEL_SELUPAN:
            EmitTwoBoneWeaponBlur(c, o, b, 69, 73, 0);
            RenderSelupanStaffFlares(o, b);
            return true;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3:
            return true;
        default:
            break;
    }

    return true;
}

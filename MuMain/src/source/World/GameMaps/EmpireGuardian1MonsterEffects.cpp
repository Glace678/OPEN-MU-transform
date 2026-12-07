// Purpose: First Empire Guardian monster trails and effects.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Empire Guardian map handlers and the active encounter.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Models/BoneManager.h"
#include "Engine/Physics/PhysicsManager.h"
#include "World/MapInfra/MapManager.h"
#include "Engine/AI/GOBoid.h"

namespace
{
struct WeaponBlurTrailSpec
{
    int startBone;
    int endBone;
    int sampleCount;
    float speedDivisor;
    int blurType;
    vec3_t light;
};

void EmitWeaponBlurTrail(CHARACTER* c, OBJECT* o, BMD* b, const WeaponBlurTrailSpec& spec)
{
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t startPos;
    vec3_t endPos;
    vec3_t light;
    VectorCopy(spec.light, light);

    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    float speedPerFrame = actionSpeed / spec.speedDivisor;
    float animationFrame = o->AnimationFrame - actionSpeed;
    for (int i = 0; i < spec.sampleCount; ++i)
    {
        b->Animation(BoneTransform, animationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
        b->TransformPosition(BoneTransform[spec.startBone], zeroOffset, startPos, false);
        b->TransformPosition(BoneTransform[spec.endBone], zeroOffset, endPos, false);
        CreateBlur(c, startPos, endPos, light, spec.blurType);
        animationFrame += speedPerFrame;
    }
}

void EmitSubtypedAttackBlur(CHARACTER* c, OBJECT* o, BMD* b, int startBone, int endBone, const vec3_t lightColor)
{
    if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
    {
        return;
    }

    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t startPos;
    vec3_t endPos;
    vec3_t light;
    VectorCopy(lightColor, light);

    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    float speedPerFrame = actionSpeed / 10.0f;
    float animationFrame = o->AnimationFrame - actionSpeed;
    for (int i = 0; i < 10; ++i)
    {
        b->Animation(BoneTransform, animationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
        b->TransformPosition(BoneTransform[startBone], zeroOffset, startPos, false);
        b->TransformPosition(BoneTransform[endBone], zeroOffset, endPos, false);
        CreateBlur(c, startPos, endPos, light, 0, false, 0);
        animationFrame += speedPerFrame;
    }
}

void MoveRaymondBlur(CHARACTER* c, OBJECT* o)
{
    float startFrame = 0.0f;
    float endFrame = 0.0f;
    if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        startFrame = 4.0f;
        endFrame = 11.0f;
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2 || o->CurrentAction == MONSTER01_ATTACK3)
    {
        startFrame = 5.0f;
        endFrame = 10.0f;
    }
    else
    {
        return;
    }

    if (o->AnimationFrame < startFrame || o->AnimationFrame > endFrame)
    {
        return;
    }

    WeaponBlurTrailSpec spec = {32, 33, 5, 5.0f, 0, {0.9f, 0.2f, 0.1f}};
    EmitWeaponBlurTrail(c, o, &Models[o->Type], spec);
}

void MoveDevilLordBlur(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 && 4.0f <= o->AnimationFrame && o->AnimationFrame < 6.0f)
    {
        WeaponBlurTrailSpec spec = {69, 49, 28, 10.0f, 7, {1.0f, 0.2f, 0.0f}};
        EmitWeaponBlurTrail(c, o, b, spec);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2 && 4.0f <= o->AnimationFrame && o->AnimationFrame < 7.5f)
    {
        WeaponBlurTrailSpec spec = {69, 49, 28, 10.0f, 2, {1.0f, 1.0f, 1.0f}};
        EmitWeaponBlurTrail(c, o, b, spec);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK3 && 4.5f <= o->AnimationFrame && o->AnimationFrame < 7.8f)
    {
        WeaponBlurTrailSpec spec = {69, 49, 28, 10.0f, 8, {1.0f, 0.4f, 0.0f}};
        EmitWeaponBlurTrail(c, o, b, spec);
    }
}

void MoveCombatInstructorBlur(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 && 4.0f <= o->AnimationFrame && o->AnimationFrame < 11.7f)
    {
        WeaponBlurTrailSpec spec = {36, 37, 18, 10.0f, 7, {1.0f, 0.2f, 0.0f}};
        EmitWeaponBlurTrail(c, o, b, spec);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2 && 4.0f <= o->AnimationFrame && o->AnimationFrame < 6.840f)
    {
        WeaponBlurTrailSpec spec = {36, 37, 16, 10.0f, 1, {1.0f, 1.0f, 1.0f}};
        EmitWeaponBlurTrail(c, o, b, spec);
    }
    else if (o->CurrentAction == MONSTER01_APEAR && 4.0f <= o->AnimationFrame && o->AnimationFrame < 6.0f)
    {
        WeaponBlurTrailSpec spec = {36, 37, 28, 10.0f, 7, {1.0f, 0.2f, 0.0f}};
        EmitWeaponBlurTrail(c, o, b, spec);
    }
}

void MoveEricBlur(CHARACTER* c, OBJECT* o, BMD* b)
{
    bool isAttackAction = o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2;
    if (!isAttackAction || o->AnimationFrame < 0.0f || o->AnimationFrame > 10.0f)
    {
        return;
    }

    WeaponBlurTrailSpec spec = {37, 38, 20, 20.0f, 0, {0.5f, 0.5f, 0.5f}};
    EmitWeaponBlurTrail(c, o, b, spec);
}

void RenderBerserkerRageSmoke(OBJECT* o, BMD* b)
{
    if (g_isNotCharacterBuff(o) != true || g_isCharacterBuff(o, eBuff_Berserker) != true)
    {
        return;
    }

    vec3_t rageLight;
    vec3_t ragePos;
    int boneCount = b->NumBones;
    Vector(1.0f, 0.1f, 0.1f, rageLight);
    for (int i = 0; i < boneCount; ++i)
    {
        if (rand() % 6 <= 0 && i % 5 == 0)
        {
            b->TransformByObjectBone(ragePos, o, i);
            CreateParticleFpsChecked(BITMAP_SMOKE, ragePos, o->Angle, rageLight, 50, 1.0f);
            CreateParticleFpsChecked(BITMAP_SMOKELINE1 + rand() % 3, ragePos, o->Angle, rageLight, 0, 1.0f);
        }
    }
}

void RenderLucasVisual(OBJECT* o, BMD* b)
{
    vec3_t relativePos;
    vec3_t worldPos;
    vec3_t light;
    float lumi = (sinf(WorldTime * 0.004f) + 0.9f) * 0.25f;
    Vector(0.05f + lumi, 0.75f + lumi, 0.35f + lumi, light);

    Vector(0.0f, 0.0f, -10.0f, relativePos);
    b->TransformByObjectBone(worldPos, o, 41, relativePos);
    CreateSprite(BITMAP_LIGHT, worldPos, 1.0f + lumi, light, o);

    Vector(0.0f, 0.0f, 10.0f, relativePos);
    b->TransformByObjectBone(worldPos, o, 41, relativePos);
    CreateSprite(BITMAP_LIGHT, worldPos, 1.0f + lumi, light, o);

    Vector(0.0f, 0.0f, -10.0f, relativePos);
    b->TransformByObjectBone(worldPos, o, 42, relativePos);
    CreateSprite(BITMAP_LIGHT, worldPos, 1.0f + lumi, light, o);

    Vector(0.0f, 0.0f, 10.0f, relativePos);
    b->TransformByObjectBone(worldPos, o, 42, relativePos);
    CreateSprite(BITMAP_LIGHT, worldPos, 1.0f + lumi, light, o);

    float scale = 1.2f;
    Vector(0.0f, 6.0f, 0.0f, relativePos);
    for (int boneIndex = 50; boneIndex <= 55; ++boneIndex)
    {
        b->TransformByObjectBone(worldPos, o, boneIndex, relativePos);
        CreateSprite(BITMAP_LIGHT, worldPos, scale + lumi, light, o);
        scale -= 0.15f;
    }

    RenderBerserkerRageSmoke(o, b);
}

void RenderQuarterMasterVisual(OBJECT* o, BMD* b)
{
    vec3_t light;
    vec3_t worldPos;
    Vector(0.5f, 0.5f, 0.8f, light);
    const int boneNumbers[] = {10, 8, 12, 25};
    for (int i = 1; i < 4; ++i)
    {
        b->TransformByObjectBone(worldPos, o, boneNumbers[i]);
        CreateSprite(BITMAP_LIGHT, worldPos, 3.1f, light, o);
    }

    if (o->AnimationFrame > 2 && o->AnimationFrame < 3)
    {
        o->m_dwTime = 0;
        b->TransformByObjectBone(worldPos, o, 11);
        Vector(1.0f, 1.0f, 1.0f, light);
        CreateParticleFpsChecked(BITMAP_SMOKE, worldPos, o->Angle, light, 4, 1.0f);
    }
}

void RenderForsakerVisual(OBJECT* o, BMD* b)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        return;
    }

    vec3_t relativePos;
    vec3_t worldPos;
    vec3_t light;
    Vector(10.0f, 0.0f, 0.0f, relativePos);
    b->TransformPosition(o->BoneTransform[55], relativePos, worldPos, true);

    float lumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
    Vector(lumi * 0.5f, lumi * 0.5f, lumi * 0.5f, light);
    CreateSprite(BITMAP_FLARE_BLUE, worldPos, 1.5f, light, o);
    Vector(0.5f, 0.5f, 0.5f, light);
    CreateSprite(BITMAP_FLARE_BLUE, worldPos, 1.2f, light, o, -WorldTime * 0.1f);
}
}  // namespace

void GMEmpireGuardian1::MoveBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_RAYMOND:
            MoveRaymondBlur(c, o);
            break;
        case MODEL_DEVIL_LORD:
            MoveDevilLordBlur(c, o, b);
            break;
        case MODEL_QUARTER_MASTER: {
            const vec3_t quarterMasterLight = {0.5f, 0.5f, 0.7f};
            EmitSubtypedAttackBlur(c, o, b, 33, 34, quarterMasterLight);
            break;
        }
        case MODEL_COMBAT_INSTRUCTOR:
            MoveCombatInstructorBlur(c, o, b);
            break;
        case MODEL_OCELOT: {
            const vec3_t ocelotLight = {0.5f, 0.5f, 0.5f};
            EmitSubtypedAttackBlur(c, o, b, 28, 29, ocelotLight);
            break;
        }
        case MODEL_ERIC:
            MoveEricBlur(c, o, b);
            break;
    }
}

bool GMEmpireGuardian1::RenderMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_RAYMOND:
        case MODEL_FRED:
        case MODEL_DEVIL_LORD:
            RenderBerserkerRageSmoke(o, b);
            return true;
        case MODEL_LUCAS:
            RenderLucasVisual(o, b);
            return true;
        case MODEL_QUARTER_MASTER:
            RenderQuarterMasterVisual(o, b);
            return true;
        case MODEL_DEFENDER:
            return true;
        case MODEL_FORSAKER:
            RenderForsakerVisual(o, b);
            return true;
    }

    return false;
}

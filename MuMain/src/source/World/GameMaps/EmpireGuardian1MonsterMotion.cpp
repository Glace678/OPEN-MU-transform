// Purpose: First Empire Guardian monster simulation.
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
bool IsAnyEmpireGuardianMap()
{
    return gMapManager.IsEmpireGuardian1() || gMapManager.IsEmpireGuardian2() ||
           gMapManager.IsEmpireGuardian3() || gMapManager.IsEmpireGuardian4();
}

void ConsumeCommanderRageBurstFpsChecked(OBJECT* o, bool& isEnraged)
{
    if (!isEnraged)
    {
        return;
    }

    vec3_t whiteLight = {1.0f, 1.0f, 1.0f};
    CreateInferno(o->Position);
    CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, whiteLight, 4, o);
    CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, whiteLight, 4, o);
    isEnraged = false;
}

void MoveRaymondWalkSmoke(OBJECT* o, BMD* b)
{
    vec3_t smokeLight = {0.9f, 0.2f, 0.1f};
    vec3_t bonePos;
    if (7.5f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
    {
        b->TransformByObjectBone(bonePos, o, 54);
        CreateParticle(BITMAP_SMOKE + 1, bonePos, o->Angle, smokeLight, 0, 0.1f);
    }
    if (0.0f <= o->AnimationFrame && o->AnimationFrame < 1.0f)
    {
        b->TransformByObjectBone(bonePos, o, 59);
        CreateParticle(BITMAP_SMOKE + 1, bonePos, o->Angle, smokeLight, 0, 0.1f);
    }
}

bool MoveRaymondVisual(OBJECT* o, BMD* b, bool& rageRaymond)
{
    if (!rand_fps_check(1))
    {
        return false;
    }

    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed;
    vec3_t endPos;
    vec3_t endRelative;
    vec3_t whiteLight = {1.0f, 1.0f, 1.0f};

    switch (o->CurrentAction)
    {
        case MONSTER01_STOP1:
        case MONSTER01_STOP2:
        case MONSTER01_ATTACK1:
        case MONSTER01_APEAR:
            if (rageRaymond)
            {
                CreateInferno(o->Position);
                CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, whiteLight, 4, o);
                CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, whiteLight, 4, o);
                rageRaymond = false;
            }
            break;
        case MONSTER01_WALK:
            MoveRaymondWalkSmoke(o, b);
            break;
        case MONSTER01_ATTACK2:
            if (o->AnimationFrame >= 2.5f && o->AnimationFrame < (2.5f + actionSpeed))
            {
                Vector(0.0f, 0.0f, 100.0f, endRelative);
                b->TransformPosition(o->BoneTransform[31], endRelative, endPos, true);
                CreateEffect(MODEL_SKILL_FURY_STRIKE, endPos, o->Angle, whiteLight, 1, o, -1, 0, 0, 0);
            }
            break;
        case MONSTER01_ATTACK3:
            if (o->AnimationFrame >= 7.0f && o->AnimationFrame < (7.0f + actionSpeed))
            {
                CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 0, 0, -1, 0, 0, 0);
                CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light, 0, 0, -1, 0, 0, 0);
            }
            Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2], endPos);
            CreateEffect(MODEL_FIRE, endPos, o->Angle, o->Light);
            break;
    }
    return true;
}

void EmitLucasBladeBlur(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (o->AnimationFrame < 2.0f || o->AnimationFrame >= 15.0f)
    {
        return;
    }

    vec3_t bladeLight = {0.3f, 0.8f, 0.4f};
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t startPos;
    vec3_t endPos;

    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    float speedPerFrame = actionSpeed / 10.0f;
    float animationFrame = o->AnimationFrame - actionSpeed;
    for (int i = 0; i < 25; ++i)
    {
        b->Animation(BoneTransform, animationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);
        b->TransformPosition(BoneTransform[39], zeroOffset, startPos, false);
        b->TransformPosition(BoneTransform[40], zeroOffset, endPos, false);
        CreateBlur(c, startPos, endPos, bladeLight, 0);
        animationFrame += speedPerFrame;
    }
}

void EmitLucasDarkScreamTriplet(OBJECT* o)
{
    if (o->AnimationFrame < 4.0f || o->AnimationFrame >= 4.4f)
    {
        return;
    }

    constexpr int darkScreamSkillIndex = 9;
    vec3_t savedPos;
    vec3_t sideOffset;
    vec3_t rotatedOffset;

    VectorCopy(o->Position, savedPos);
    CreateEffectFpsChecked(MODEL_DARK_SCREAM, o->Position, o->Angle, o->Light, 1, o, o->PKKey, darkScreamSkillIndex);
    CreateEffectFpsChecked(MODEL_DARK_SCREAM_FIRE, o->Position, o->Angle, o->Light, 1, o, o->PKKey,
                           darkScreamSkillIndex);

    Vector(80.0f, 0.0f, 0.0f, sideOffset);
    o->Angle[2] += 10.0f;
    AngleMatrix(o->Angle, o->Matrix);
    VectorRotate(sideOffset, o->Matrix, rotatedOffset);
    VectorAdd(rotatedOffset, o->Position, o->Position);
    CreateEffectFpsChecked(MODEL_DARK_SCREAM, o->Position, o->Angle, o->Light, 1, o, o->PKKey, darkScreamSkillIndex);
    CreateEffectFpsChecked(MODEL_DARK_SCREAM_FIRE, o->Position, o->Angle, o->Light, 1, o, o->PKKey,
                           darkScreamSkillIndex);

    VectorCopy(savedPos, o->Position);
    Vector(-80.0f, 0.0f, 0.0f, sideOffset);
    o->Angle[2] -= 20.0f;
    AngleMatrix(o->Angle, o->Matrix);
    VectorRotate(sideOffset, o->Matrix, rotatedOffset);
    VectorAdd(rotatedOffset, o->Position, o->Position);
    CreateEffectFpsChecked(MODEL_DARK_SCREAM, o->Position, o->Angle, o->Light, 1, o, o->PKKey, darkScreamSkillIndex);
    CreateEffectFpsChecked(MODEL_DARK_SCREAM_FIRE, o->Position, o->Angle, o->Light, 1, o, o->PKKey,
                           darkScreamSkillIndex);
    VectorCopy(savedPos, o->Position);
}

void MoveLucasVisual(CHARACTER* c, OBJECT* o, BMD* b, bool& rageErcanne)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_ATTACK1:
            EmitLucasBladeBlur(c, o, b);
            break;
        case MONSTER01_ATTACK2:
            EmitLucasDarkScreamTriplet(o);
            EmitLucasBladeBlur(c, o, b);
            break;
        case MONSTER01_ATTACK3:
            if (o->AnimationFrame >= 3.4f && o->AnimationFrame <= 9.0f)
            {
                RenderSkillEarthQuake(c, o, b, 12);
            }
            EmitLucasBladeBlur(c, o, b);
            break;
        case MONSTER01_APEAR:
            ConsumeCommanderRageBurstFpsChecked(o, rageErcanne);
            break;
    }
}

void EmitFredDeasulerStrike(CHARACTER* c, OBJECT* o, BMD* b)
{
    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed;
    if (o->AnimationFrame < 4.5f || o->AnimationFrame >= (4.5f + actionSpeed))
    {
        return;
    }
    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    OBJECT* targetObject = &CharactersClient[c->TargetCharacter].Object;
    vec3_t launchAngle = {o->Angle[0], o->Angle[1], o->Angle[2]};
    vec3_t targetPos = {targetObject->Position[0], targetObject->Position[1], targetObject->Position[2]};
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t startPos;

    b->TransformPosition(o->BoneTransform[20], zeroOffset, startPos, true);
    CreateEffectFpsChecked(MODEL_DEASULER, startPos, launchAngle, targetPos, 0, o, -1, 0, 0, 0, 1.8f);
}

void EmitFredHealingPullAndStrike(OBJECT* o, BMD* b)
{
    vec3_t jointAngle;
    vec3_t radialOffset = {0.0f, -500.0f, 0.0f};
    vec3_t position;
    float rotationMatrix[3][4];

    for (int j = 0; j < 3; ++j)
    {
        Vector(static_cast<float>(rand() % 90), 0.0f, static_cast<float>(rand() % 360), jointAngle);
        AngleMatrix(jointAngle, rotationMatrix);
        VectorRotate(radialOffset, rotationMatrix, position);
        VectorSubtract(o->Position, position, position);
        position[2] += 120.0f;
        CreateJointFpsChecked(BITMAP_JOINT_HEALING, position, o->Position, jointAngle, 17, o, 10.0f);
    }

    vec3_t strikeLight = {1.0f, 0.1f, 0.0f};
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 10; ++i)
    {
        b->TransformPosition(o->BoneTransform[rand() % 62], zeroOffset, position, true);
        CreateParticleFpsChecked(BITMAP_LIGHT, position, o->Angle, strikeLight, 5, 0.5f + (rand() % 100) / 50.0f);

        b->TransformPosition(o->BoneTransform[50], zeroOffset, position, true);
        CreateParticleFpsChecked(BITMAP_LIGHT, position, o->Angle, strikeLight, 5, 0.5f + (rand() % 100) / 50.0f);
    }

    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed;
    if (o->AnimationFrame >= 4.5f && o->AnimationFrame < (4.5f + actionSpeed))
    {
        vec3_t endPos;
        b->TransformPosition(o->BoneTransform[11], zeroOffset, endPos, true);
        CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE, endPos, o->Angle, strikeLight, 1, o, -1, 0, 0);
    }
}

void MoveFredVisual(CHARACTER* c, OBJECT* o, BMD* b, bool& rageDaesuler)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_ATTACK2:
            EmitFredDeasulerStrike(c, o, b);
            break;
        case MONSTER01_ATTACK3:
            EmitFredHealingPullAndStrike(o, b);
            break;
        case MONSTER01_APEAR:
            ConsumeCommanderRageBurstFpsChecked(o, rageDaesuler);
            break;
    }
}

void EmitDevilLordBodySprites(OBJECT* o, BMD* b)
{
    struct BoneSpriteNode
    {
        int boneIndex;
        float scale;
    };

    const BoneSpriteNode bodyNodes[] = {
        {81, 0.5f},  {82, 1.3f},  {83, 2.0f},  {105, 0.5f}, {104, 1.3f}, {103, 2.0f}, {10, 1.5f},
        {9, 2.0f},   {6, 4.0f},   {13, 2.0f},  {30, 2.0f},  {32, 2.0f},  {75, 2.0f},
    };

    vec3_t glowLight = {1.0f, 0.8f, 0.2f};
    vec3_t bonePos;
    for (const BoneSpriteNode& node : bodyNodes)
    {
        b->TransformByObjectBone(bonePos, o, node.boneIndex);
        CreateSprite(BITMAP_LIGHT_RED, bonePos, node.scale, glowLight, o);
    }
}

void EmitDevilLordSwordGlow(OBJECT* o, BMD* b, vec3_t outSwordLight)
{
    float luminosity = sinf(WorldTime * 0.003f) * 0.2f + 0.6f;
    Vector(1.0f * luminosity, 0.5f * luminosity, 0.4f * luminosity, outSwordLight);

    const int bladeBones[] = {49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 71, 72};
    vec3_t bonePos;
    for (int boneIndex : bladeBones)
    {
        b->TransformByObjectBone(bonePos, o, boneIndex);
        CreateSprite(BITMAP_LIGHTMARKS, bonePos, 0.6f, outSwordLight, o);
    }

    b->TransformByObjectBone(bonePos, o, 68);
    CreateSprite(BITMAP_LIGHTMARKS, bonePos, 0.3f, outSwordLight, o);
    b->TransformByObjectBone(bonePos, o, 69);
    CreateSprite(BITMAP_LIGHTMARKS, bonePos, 0.2f, outSwordLight, o);
    b->TransformByObjectBone(bonePos, o, 70);
    CreateSprite(BITMAP_LIGHTMARKS, bonePos, 0.3f, outSwordLight, o);
}

void MoveDevilLordVisual(CHARACTER* c, OBJECT* o, BMD* b, bool& rageGallia)
{
    EmitDevilLordBodySprites(o, b);

    vec3_t swordLight;
    EmitDevilLordSwordGlow(o, b, swordLight);

    float actionSpeed = b->Actions[o->CurrentAction].PlaySpeed;
    switch (o->CurrentAction)
    {
        case MONSTER01_ATTACK2:
            if (o->AnimationFrame >= 2.5f && o->AnimationFrame < (2.5f + actionSpeed))
            {
                vec3_t endPos;
                vec3_t endRelative = {0.0f, 0.0f, 100.0f};
                b->TransformPosition(o->BoneTransform[11], endRelative, endPos, true);
                CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE, endPos, o->Angle, swordLight, 1, o, -1, 0, 0);
            }
            break;
        case MONSTER01_ATTACK3:
            if (o->AnimationFrame >= 3.4f && o->AnimationFrame <= 9.0f)
            {
                RenderSkillEarthQuake(c, o, b, 12);
            }
            break;
        case MONSTER01_APEAR:
            ConsumeCommanderRageBurstFpsChecked(o, rageGallia);
            break;
    }
}

void MoveCombatInstructorVisual(OBJECT* o, BMD* b)
{
    vec3_t footPos;
    if (o->CurrentAction == MONSTER01_WALK)
    {
        Vector(0.5f, 0.2f, 0.1f, o->Light);
        if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
        {
            b->TransformByObjectBone(footPos, o, 53);
            footPos[2] += 25.0f;
            CreateParticleFpsChecked(BITMAP_SMOKE + 1, footPos, o->Angle, o->Light, 1);
        }
        if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
        {
            b->TransformByObjectBone(footPos, o, 48);
            footPos[2] += 25.0f;
            CreateParticleFpsChecked(BITMAP_SMOKE + 1, footPos, o->Angle, o->Light, 1);
        }
    }
    else if (o->CurrentAction == MONSTER01_APEAR && o->AnimationFrame >= 5.0f && o->AnimationFrame <= 5.8f)
    {
        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
        CreateEffectFpsChecked(MODEL_PIERCING2, o->Position, o->Angle, o->Light);
        PlayBuffer(SOUND_ATTACK_SPEAR);
    }
}

void MoveDefenderVisual(OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_ATTACK2 && 4.0f <= o->AnimationFrame && o->AnimationFrame < 5.0f)
    {
        vec3_t lookOffset;
        vec3_t effectPos = {0.0f, -100.0f, 100.0f};
        vec3_t shieldLight = {0.8f, 0.8f, 1.0f};
        float rotationMatrix[3][4];

        AngleMatrix(o->Angle, rotationMatrix);
        VectorRotate(effectPos, rotationMatrix, lookOffset);
        VectorAdd(o->Position, lookOffset, effectPos);
        CreateEffectFpsChecked(MODEL_EFFECT_EG_GUARDIANDEFENDER_ATTACK2, effectPos, o->Angle, shieldLight, 0, o);
    }
    else if (o->CurrentAction == MONSTER01_APEAR)
    {
        VectorCopy(o->EyeRight3, o->Angle);
    }

    VectorCopy(o->Angle, o->EyeRight3);
}

void EmitForsakerStaffFlare(OBJECT* o, BMD* b, int flareBitmap, bool scaleByAnimationFrame)
{
    vec3_t relativePos = {10.0f, 0.0f, 0.0f};
    vec3_t staffPos;
    vec3_t light;
    b->TransformPosition(o->BoneTransform[55], relativePos, staffPos, true);

    float lumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
    Vector(lumi * 0.5f, lumi * 0.5f, lumi * 0.5f, light);
    CreateSprite(flareBitmap, staffPos, 1.5f, light, o);

    float secondaryScale = 1.2f;
    if (scaleByAnimationFrame)
    {
        float pulseScale = (sinf(WorldTime * 0.001f) + 1.0f) * 0.5f + 1.0f;
        secondaryScale = 1.2f * pulseScale * o->AnimationFrame * 0.15f;
    }
    Vector(0.5f, 0.5f, 0.5f, light);
    CreateSprite(flareBitmap, staffPos, secondaryScale, light, o, -WorldTime * 0.1f);
}

void MoveForsakerAttack1(CHARACTER* c, OBJECT* o, BMD* b)
{
    EmitForsakerStaffFlare(o, b, BITMAP_FLARE_RED, true);
    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT || o->AnimationFrame <= 10)
    {
        return;
    }

    OBJECT* targetObject = &CharactersClient[c->TargetCharacter].Object;
    vec3_t zeroOffset = {0.0f, 0.0f, 0.0f};
    vec3_t thunderLight = {0.88f, 0.12f, 0.08f};
    vec3_t staffPos;
    vec3_t jointAngle = {-60.0f, 0.0f, o->Angle[2]};

    b->TransformPosition(o->BoneTransform[55], zeroOffset, staffPos, true);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, staffPos, targetObject->Position, jointAngle, 27, targetObject, 50.0f,
                          -1, 0, 0, 0, thunderLight);
    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, staffPos, targetObject->Position, jointAngle, 27, targetObject, 10.0f,
                          -1, 0, 0, 0, thunderLight);
    CreateParticleFpsChecked(BITMAP_ENERGY, staffPos, o->Angle, thunderLight);
}

void MoveForsakerAttack2(CHARACTER* c, OBJECT* o, BMD* b)
{
    EmitForsakerStaffFlare(o, b, BITMAP_FLARE_BLUE, true);
    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    if (o->AnimationFrame > 4.5f && o->AnimationFrame <= 4.8f)
    {
        OBJECT* targetObject = &CharactersClient[c->TargetCharacter].Object;
        CreateEffectFpsChecked(BITMAP_MAGIC + 1, targetObject->Position, targetObject->Angle, targetObject->Light, 1,
                               targetObject);
    }
}

void MoveForsakerVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_STOP1:
        case MONSTER01_STOP2:
        case MONSTER01_WALK:
            EmitForsakerStaffFlare(o, b, BITMAP_FLARE_BLUE, false);
            break;
        case MONSTER01_ATTACK1:
            MoveForsakerAttack1(c, o, b);
            break;
        case MONSTER01_ATTACK2:
            MoveForsakerAttack2(c, o, b);
            break;
    }
}
}  // namespace

bool GMEmpireGuardian1::MoveMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsAnyEmpireGuardianMap())
    {
        return false;
    }

    switch (o->Type)
    {
        case MODEL_RAYMOND:
            return MoveRaymondVisual(o, b, m_runtime.rageRaymond);
        case MODEL_LUCAS:
            MoveLucasVisual(c, o, b, m_runtime.rageErcanne);
            return true;
        case MODEL_FRED:
            MoveFredVisual(c, o, b, m_runtime.rageDaesuler);
            return false;
        case MODEL_DEVIL_LORD:
            MoveDevilLordVisual(c, o, b, m_runtime.rageGallia);
            return true;
        case MODEL_COMBAT_INSTRUCTOR:
            MoveCombatInstructorVisual(o, b);
            return true;
        case MODEL_DEFENDER:
            MoveDefenderVisual(o);
            return true;
        case MODEL_FORSAKER:
            MoveForsakerVisual(c, o, b);
            return true;
    }

    return false;
}

// Purpose: Kanturu outskirts combat updates and weapon trails.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kanturu map hooks and encounter state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/Legacy/UIWindows.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Effects/ZzzEffect.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "Render/Models/BoneManager.h"
#include "Audio/DSPlaySound.h"

using namespace M37Kanturu1st;

namespace
{
struct SingleBladeBlurSpec
{
    float startFrame;
    float endFrame;
    int   startBone;
    int   endBone;
    int   blurSubType;
    float lightR;
    float lightG;
    float lightB;
    float startOffsetX;
    float endOffsetX;
    float endOffsetZ;
};

void EmitIronRiderAttackEffect(CHARACTER* c, OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        vec3_t vPos, vRelative;
        vec3_t vLight = {0.8f, 1.0f, 0.8f};
        Vector(0.f, 0.f, 0.f, vRelative);
        vRelative[0] = static_cast<float>(4 - rand() % 5);
        vRelative[1] = static_cast<float>(4 - rand() % 5);
        vRelative[2] = static_cast<float>(4 - rand() % 5);
        BoneManager::GetBonePosition(o, L"IRON_RIDER_BOW_6", vRelative, vPos);
        CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 10, 4.0f);
    }

    if (c->CheckAttackTime(10))
    {
        vec3_t vPos, vRelative;
        Vector(0.f, 0.f, 0.f, vRelative);
        BoneManager::GetBonePosition(o, L"IRON_RIDER_BOW_6", vRelative, vPos);
        CreateEffect(MODEL_IRON_RIDER_ARROW, vPos, o->Angle, o->Light, 0);
        c->SetLastAttackEffectTime();
    }
}

void EmitBladeHunterAttackEffect(CHARACTER* c, OBJECT* o)
{
    if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
        return;
    if (!c->CheckAttackTime(14))
        return;

    vec3_t vPos, vRelative, light;
    Vector(140.f, 0.f, -30.f, vRelative);
    Vector(0.2f, 0.2f, 1.f, light);
    BoneManager::GetBonePosition(o, L"BLADE_L_HAND", vRelative, vPos);

    CreateEffect(MODEL_BLADE_SKILL, vPos, o->Angle, light, 0);
    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.3f);
    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 2.3f);
    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.8f);
    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.3f);
    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 2.3f);
    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.8f);
    c->SetLastAttackEffectTime();
}

void EmitKentaurosBowSmoke(OBJECT* o)
{
    if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
        return;

    vec3_t       vLight    = {0.3f, 0.5f, 0.7f};
    const int    smokeType = 31;
    const float  width     = 2.f;
    vec3_t       vPos, vRelative;
    Vector(0.f, 0.f, 0.f, vRelative);

    const wchar_t* const boneNames[] = {
        L"KENTAUROS_BIP_23", L"KENTAUROS_BIP_24", L"KENTAUROS_BIP_25", L"KENTAUROS_BIP_26",
        L"KENTAUROS_BIP_18", L"KENTAUROS_BIP_19", L"KENTAUROS_BIP_20", L"KENTAUROS_BIP_21",
    };
    for (const wchar_t* boneName : boneNames)
    {
        BoneManager::GetBonePosition(o, boneName, vRelative, vPos);
        CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, smokeType, width);
    }
}

void EmitKentaurosArrowVolley(CHARACTER* c, OBJECT* o)
{
    if (!c->CheckAttackTime(14))
        return;

    vec3_t vPos, vRelative;
    if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        Vector(30.f, -30.f, 0.f, vRelative);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_25", vRelative, vPos);
        CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
    }
    else
    {
        Vector(60.f, -30.f, 50.f, vRelative);
        BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_23", vRelative, vPos);
        CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
        o->Angle[2] += 15.f;
        CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
        o->Angle[2] -= 30.f;
        CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
        o->Angle[2] += 15.f;
    }

    c->SetLastAttackEffectTime();
}

bool IsWithinAttackSwingWindow(const OBJECT* o, float startFrame, float endFrame)
{
    if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
        return false;
    return o->AnimationFrame >= startFrame && o->AnimationFrame <= endFrame;
}

void EmitSingleBladeBlurTrail(CHARACTER* c, OBJECT* o, BMD* b, const SingleBladeBlurSpec& spec)
{
    if (!IsWithinAttackSwingWindow(o, spec.startFrame, spec.endFrame))
        return;

    vec3_t light;
    Vector(spec.lightR, spec.lightG, spec.lightB, light);

    vec3_t startPos, startRelative;
    vec3_t endPos, endRelative;

    const float actionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame  = actionSpeed / 10.f;
    float       animationFrame = o->AnimationFrame - actionSpeed;
    for (int i = 0; i < 10; ++i)
    {
        b->Animation(BoneTransform, animationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);

        Vector(spec.startOffsetX, 0.f, 0.f, startRelative);
        Vector(spec.endOffsetX, 0.f, spec.endOffsetZ, endRelative);

        b->TransformPosition(BoneTransform[spec.startBone], startRelative, startPos, false);
        b->TransformPosition(BoneTransform[spec.endBone], endRelative, endPos, false);
        CreateBlur(c, startPos, endPos, light, spec.blurSubType);

        animationFrame += speedPerFrame;
    }
}

void EmitQuadClawBlurTrail(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsWithinAttackSwingWindow(o, 5.5f, 6.9f))
        return;

    vec3_t light;
    Vector(1.0f, 0.2f, 0.0f, light);

    vec3_t startPos, startRelative;
    vec3_t endPos, endRelative;

    const float actionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame  = actionSpeed / 10.f;
    float       animationFrame = o->AnimationFrame - actionSpeed;
    const int   clawBones[4]   = {49, 51, 50, 52};

    for (int i = 0; i < 18; ++i)
    {
        b->Animation(BoneTransform, animationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle, o->HeadAngle);

        Vector(-40.f, 0.f, 0.f, startRelative);
        Vector(10.f, 0.f, 0.f, endRelative);

        for (int clawIndex = 0; clawIndex < 4; ++clawIndex)
        {
            const int boneIndex = clawBones[clawIndex];
            b->TransformPosition(BoneTransform[boneIndex], startRelative, startPos, false);
            b->TransformPosition(BoneTransform[boneIndex], endRelative, endPos, false);
            CreateBlur(c, startPos, endPos, light, 0, true, clawIndex);
        }

        animationFrame += speedPerFrame;
    }
}
}  // namespace

bool M37Kanturu1st::AttackEffectKanturu1stMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsKanturu1st())
        return false;

    switch (o->Type)
    {
        case MODEL_BERSERK:
        case MODEL_GIGANTIS:
        case MODEL_GENOCIDER:
        case MODEL_SPLINTER_WOLF:
        case MODEL_BERSERKER_WARRIOR:
        case MODEL_GIGANTIS_WARRIOR:
        case MODEL_SOCCERBALL:
            return true;
        case MODEL_IRON_RIDER:
            EmitIronRiderAttackEffect(c, o);
            return true;
        case MODEL_BLADE_HUNTER:
            EmitBladeHunterAttackEffect(c, o);
            return true;
        case MODEL_KENTAUROS:
        case MODEL_KENTAUROS_WARRIOR:
            EmitKentaurosBowSmoke(o);
            EmitKentaurosArrowVolley(c, o);
            return true;
    }

    return false;
}

bool M37Kanturu1st::MoveKanturu1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_BERSERK:
        case MODEL_GIGANTIS:
        case MODEL_GENOCIDER:
        case MODEL_KENTAUROS:
        case MODEL_BERSERKER_WARRIOR:
        case MODEL_KENTAUROS_WARRIOR:
        case MODEL_GIGANTIS_WARRIOR:
        case MODEL_SOCCERBALL:
            break;
    }

    return false;
}

void M37Kanturu1st::MoveKanturu1stBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_SATYROS: {
            const SingleBladeBlurSpec spec = {3.6f, 6.0f, 44, 44, 1, 0.3f, 1.0f, 3.5f, 0.f, 0.f, -200.f};
            EmitSingleBladeBlurTrail(c, o, b, spec);
            break;
        }
        case MODEL_BERSERK:
        case MODEL_BERSERKER_WARRIOR: {
            const SingleBladeBlurSpec spec = {3.5f, 6.7f, 33, 34, 1, 0.3f, 2.0f, 0.5f, -20.f, 100.f, 0.f};
            EmitSingleBladeBlurTrail(c, o, b, spec);
            break;
        }
        case MODEL_BLADE_HUNTER: {
            const SingleBladeBlurSpec spec = {5.9f, 7.55f, 55, 54, 0, 1.0f, 1.2f, 2.f, 0.f, 0.f, 0.f};
            EmitSingleBladeBlurTrail(c, o, b, spec);
            break;
        }
        case MODEL_GIGANTIS:
        case MODEL_KENTAUROS_WARRIOR: {
            const SingleBladeBlurSpec spec = {3.5f, 5.9f, 34, 33, 0, 1.0f, 1.2f, 2.f, 0.f, 0.f, 0.f};
            EmitSingleBladeBlurTrail(c, o, b, spec);
            break;
        }
        case MODEL_GENOCIDER:
        case MODEL_GIGANTIS_WARRIOR:
            EmitQuadClawBlurTrail(c, o, b);
            break;
    }
}

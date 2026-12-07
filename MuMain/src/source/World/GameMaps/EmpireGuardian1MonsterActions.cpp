// Purpose: First Empire Guardian monster behavior and sound.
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
constexpr float MonsterSoundHearingRange = 500.0f;

bool IsAnyEmpireGuardianMap()
{
    return gMapManager.IsEmpireGuardian1() || gMapManager.IsEmpireGuardian2() ||
           gMapManager.IsEmpireGuardian3() || gMapManager.IsEmpireGuardian4();
}

bool ApplyCommanderMonsterAction(CHARACTER* c, OBJECT* o, bool& isEnraged, int attack2Skill, int attack3Skill)
{
    if (isEnraged)
    {
        SetAction(o, MONSTER01_APEAR);
        c->MonsterSkill = -1;
        return true;
    }

    if (c->MonsterSkill == attack2Skill)
    {
        SetAction(o, MONSTER01_ATTACK2);
    }
    else if (c->MonsterSkill == attack3Skill)
    {
        SetAction(o, MONSTER01_ATTACK3);
    }
    else if (c->MonsterSkill == ATMON_SKILL_EMPIREGUARDIAN_BERSERKER)
    {
        SetAction(o, MONSTER01_APEAR);
        isEnraged = true;
    }
    else
    {
        SetAction(o, MONSTER01_ATTACK1);
    }

    c->MonsterSkill = -1;
    return true;
}

bool ApplyCombatInstructorAction(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterSkill == 47)
    {
        SetAction(o, MONSTER01_ATTACK2);
    }
    else if (c->MonsterSkill == 49)
    {
        SetAction(o, MONSTER01_APEAR);
    }
    else
    {
        SetAction(o, MONSTER01_ATTACK1);
    }

    c->MonsterSkill = -1;
    return true;
}

bool ApplyDefenderAction(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterSkill == 44)
    {
        SetAction(o, MONSTER01_APEAR);
    }
    else if (c->MonsterSkill == 45)
    {
        SetAction(o, MONSTER01_ATTACK2);
    }
    else
    {
        SetAction(o, MONSTER01_ATTACK1);
    }

    c->MonsterSkill = -1;
    return true;
}

bool ApplyForsakerAction(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterSkill == 46)
    {
        SetAction(o, MONSTER01_ATTACK2);
    }
    else
    {
        SetAction(o, MONSTER01_ATTACK1);
    }

    c->MonsterSkill = -1;
    return true;
}

void PlayTimedJerintFootsteps(const OBJECT* o)
{
    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
    {
        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
    }
    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
    {
        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
    }
}

void PlayRaymondSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            PlayTimedJerintFootsteps(o);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
        case MONSTER01_ATTACK3:
            PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_ATTACK02);
            break;
        case MONSTER01_APEAR:
            PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_RAGE);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
            break;
    }
}

void PlayLucasSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            if (rand_fps_check(2))
            {
                PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
            }
            else
            {
                PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
            }
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK03);
            break;
        case MONSTER01_ATTACK3:
            PlayBuffer(SOUND_EMPIREGUARDIAN_ERCANNE_MONSTER_ATTACK03);
            break;
        case MONSTER01_APEAR:
            PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_RAGE);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
            break;
    }
}

void PlayFredSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            PlayTimedJerintFootsteps(o);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_EMPIREGUARDIAN_1CORP_DEASULER_MONSTER_ATTACK02);
            break;
        case MONSTER01_ATTACK3:
            PlayBuffer(SOUND_EMPIREGUARDIAN_1CORP_DEASULER_MONSTER_ATTACK03);
            break;
        case MONSTER01_APEAR:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_RAGE);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
            break;
    }
}

void PlayDevilLordSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            PlayBuffer(SOUND_EMPIREGUARDIAN_3CORP_CATO_MOVE);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
        case MONSTER01_ATTACK3:
            PlayBuffer(SOUND_EMPIREGUARDIAN_4CORP_GALLIA_ATTACK02);
            break;
        case MONSTER01_APEAR:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_RAGE);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_2CORP_VERMONT_MONSTER_DEATH);
            break;
    }
}

void PlayQuarterMasterSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            PlayTimedJerintFootsteps(o);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
        case MONSTER01_ATTACK3:
            PlayBuffer(SOUND_EMPIREGUARDIAN_QUATERMASTER_ATTACK02);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
            break;
    }
}

void PlayCombatInstructorSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            PlayTimedJerintFootsteps(o);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK02);
            break;
        case MONSTER01_ATTACK3:
            PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK03);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
            break;
    }
}

void PlayDefenderSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_WALK:
            PlayTimedJerintFootsteps(o);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01);
            break;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK02);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
            break;
    }
}

void PlayForsakerSound(const OBJECT* o)
{
    switch (o->CurrentAction)
    {
        case MONSTER01_STOP1:
        case MONSTER01_STOP2:
            PlayBuffer(SOUND_EMPIREGUARDIAN_PRIEST_STOP);
            break;
        case MONSTER01_ATTACK1:
            PlayBuffer(SOUND_THUNDERS01);
            break;
        case MONSTER01_ATTACK2:
            PlayBuffer(SOUND_RAKLION_SERUFAN_CURE);
            break;
        case MONSTER01_DIE:
            PlayBuffer(SOUND_DARKLORD_DEAD);
            break;
    }
}
}  // namespace

bool GMEmpireGuardian1::SetCurrentActionMonster(CHARACTER* c, OBJECT* o)
{
    if (!IsAnyEmpireGuardianMap())
    {
        return false;
    }

    switch (c->MonsterIndex)
    {
        case MONSTER_RAYMOND:
            return ApplyCommanderMonsterAction(c, o, m_runtime.rageRaymond, 60, 52);
        case MONSTER_LUCAS:
            return ApplyCommanderMonsterAction(c, o, m_runtime.rageErcanne, 62, 63);
        case MONSTER_FRED:
            return ApplyCommanderMonsterAction(c, o, m_runtime.rageDaesuler, 57, 58);
        case MONSTER_DEVIL_LORD:
            return ApplyCommanderMonsterAction(c, o, m_runtime.rageGallia, 58, 60);
        case MONSTER_COMBAT_INSTRUCTOR:
            return ApplyCombatInstructorAction(c, o);
        case MONSTER_DEFENDER:
            return ApplyDefenderAction(c, o);
        case MONSTER_FORSAKER:
            return ApplyForsakerAction(c, o);
    }
    return false;
}

bool GMEmpireGuardian1::AttackEffectMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.IsEmpireGuardian1() == false)
        return false;

    return false;
}

bool GMEmpireGuardian1::PlayMonsterSound(OBJECT* o)
{
    if (!IsAnyEmpireGuardianMap())
    {
        return false;
    }

    float deltaX = o->Position[0] - Hero->Object.Position[0];
    float deltaY = o->Position[1] - Hero->Object.Position[1];
    float distance = sqrtf(deltaX * deltaX + deltaY * deltaY);
    if (distance > MonsterSoundHearingRange)
    {
        return true;
    }

    switch (o->Type)
    {
        case MODEL_RAYMOND:
            PlayRaymondSound(o);
            return true;
        case MODEL_LUCAS:
            PlayLucasSound(o);
            return true;
        case MODEL_FRED:
            PlayFredSound(o);
            return true;
        case MODEL_DEVIL_LORD:
            PlayDevilLordSound(o);
            return true;
        case MODEL_QUARTER_MASTER:
            PlayQuarterMasterSound(o);
            return true;
        case MODEL_COMBAT_INSTRUCTOR:
            PlayCombatInstructorSound(o);
            return true;
        case MODEL_DEFENDER:
            PlayDefenderSound(o);
            return true;
        case MODEL_FORSAKER:
            PlayForsakerSound(o);
            return true;
    }

    return false;
}

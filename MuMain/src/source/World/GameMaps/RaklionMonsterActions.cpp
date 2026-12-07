// Purpose: Raklion monster action transitions and sound.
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
void ApplySkillOrBasicMonsterAttack(CHARACTER* c, OBJECT* o, int specialSkill, bool resetSkillOnBasic)
{
    if (c->MonsterSkill == specialSkill)
    {
        SetAction(o, MONSTER01_ATTACK2);
        c->MonsterSkill = -1;
    }
    else
    {
        SetAction(o, MONSTER01_ATTACK1);
        if (resetSkillOnBasic)
            c->MonsterSkill = -1;
    }
}

void EmitSelupanCureActionEffects(OBJECT* o)
{
    vec3_t vLight, vPos, vAngle;
    Vector(1.f, 1.f, 1.f, vLight);
    for (int i = 0; i < 20; ++i)
    {
        Vector(0.f, 0.f, rand() % 360, vAngle);
        VectorCopy(o->Position, vPos);
        vPos[0] += rand() % 400 - 200;
        vPos[1] += rand() % 400 - 200;
        vPos[2] -= 100.f;
        CreateJoint(BITMAP_FLARE, vPos, vPos, vAngle, 2, NULL, 40);
    }

    Vector(1.f, 0.5f, 0.1f, vLight);
    CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, vLight, 13, o, -1, 0, 0, 0, 8.f);
    CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, vLight, 13, o, -1, 0, 0, 0, 8.f);
}

void EmitSelupanSummonActionEffects(OBJECT* o)
{
    vec3_t vLight;
    Vector(0.3f, 0.2f, 0.1f, vLight);
    CreateEffect(MODEL_STORM2, o->Position, o->Angle, vLight, 1, NULL, -1, 0, 0, 0, 1.6f);
    CreateEffect(MODEL_SUMMON, o->Position, o->Angle, vLight, 3);
}

void PlayAttackWalkDieMonsterSound(const OBJECT* o, ESound attackSound, ESound walkSound, int walkFpsDivisor,
                                   ESound deathSound)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayBuffer(attackSound);
    }
    else if (o->CurrentAction == MONSTER01_WALK)
    {
        if (rand_fps_check(walkFpsDivisor))
            PlayBuffer(walkSound);
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        PlayBuffer(deathSound);
    }
}

void PlayIceGiantMonsterSound(const OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_WALK)
    {
        if (rand_fps_check(100))
            PlayBuffer(SOUND_RAKLION_ICEGIANT_MOVE);
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        PlayBuffer(SOUND_RAKLION_ICEGIANT_DEATH);
    }
}

void PlayIronKnightMonsterSound(const OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayBuffer(SOUND_RAKLION_IRON_KNIGHT_ATTACK);
    }
    else if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2 ||
             o->CurrentAction == MONSTER01_WALK)
    {
        PlayBuffer(SOUND_RAKLION_IRON_KNIGHT_MOVE);
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        PlayBuffer(SOUND_MONSTER_DEATH1);
    }
}

void PlaySelupanMonsterSound(const OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayBuffer(SOUND_RAKLION_SERUFAN_ATTACK1);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK3)
    {
        PlayBuffer(SOUND_RAKLION_SERUFAN_ATTACK2);
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        PlayBuffer(SOUND_RAKLION_SERUFAN_WORD2);
    }
}
}  // namespace

bool CGM_Raklion::SetCurrentActionMonster(CHARACTER* c, OBJECT* o)
{
    if (IsIceCity() == false)
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_ICE_WALKER:
            ApplySkillOrBasicMonsterAttack(c, o, 29, false);
            return true;
        case MONSTER_GIANT_MAMMOTH:
            ApplySkillOrBasicMonsterAttack(c, o, 30, false);
            return true;
        case MONSTER_ICE_GIANT:
            ApplySkillOrBasicMonsterAttack(c, o, 31, false);
            return true;
        case MONSTER_COOLUTIN:
            ApplySkillOrBasicMonsterAttack(c, o, 32, false);
            return true;
        case MONSTER_IRON_KNIGHT:
            ApplySkillOrBasicMonsterAttack(c, o, 33, false);
            return true;
        case MONSTER_SELUPAN:
            SetBossMonsterAction(c, o);
            return true;
        case MONSTER_SPIDER_EGGS_1:
        case MONSTER_SPIDER_EGGS_2:
        case MONSTER_SPIDER_EGGS_3:
            return false;
        case MONSTER_DARK_MAMMOTH:
            ApplySkillOrBasicMonsterAttack(c, o, ATMON_SKILL_EX_DARKMEMUD_ATTACKSKILL, true);
            return true;
        case MONSTER_DARK_GIANT:
            ApplySkillOrBasicMonsterAttack(c, o, ATMON_SKILL_EX_DARKGIANT_ATTACKSKILL, true);
            return true;
        case MONSTER_DARK_IRON_KNIGHT:
            ApplySkillOrBasicMonsterAttack(c, o, ATMON_SKILL_EX_DARKAIONNIGHT_ATTACKSKILL, true);
            return true;
        case MONSTER_DARK_COOLUTIN:
            ApplySkillOrBasicMonsterAttack(c, o, ATMON_SKILL_EX_DARKCOOLERTIN_ATTACKSKILL, true);
            return true;
    }

    return false;
}

void CGM_Raklion::SetBossMonsterAction(CHARACTER* c, OBJECT* o)
{
    if (c->MonsterSkill == 37 || !(c->MonsterSkill >= 34 && c->MonsterSkill <= 42) || m_bBossHeightMove == true)
    {
        c->Object.Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]);
        m_bBossHeightMove     = false;
    }

    switch (c->MonsterSkill)
    {
        case 34:
            SetAction(o, MONSTER01_ATTACK2);
            break;
        case 35:
            SetAction(o, MONSTER01_ATTACK1);
            break;
        case 36:
            SetAction(o, MONSTER01_ATTACK3);
            break;
        case 37:
            SetAction(o, MONSTER01_APEAR);
            break;
        case 38:
            SetAction(o, MONSTER01_ATTACK4);
            PlayBuffer(SOUND_RAKLION_SERUFAN_WORD4);
            break;
        case 39:
            SetAction(o, MONSTER01_ATTACK4);
            PlayBuffer(SOUND_RAKLION_SERUFAN_CURE);
            EmitSelupanCureActionEffects(o);
            break;
        case 40:
            SetAction(o, MONSTER01_ATTACK4);
            PlayBuffer(SOUND_RAKLION_SERUFAN_WORD3);
            break;
        case 41:
            break;
        case 42:
            SetAction(o, MONSTER01_ATTACK4);
            EmitSelupanSummonActionEffects(o);
            break;
        default:
            SetAction(o, MONSTER01_ATTACK4);
            break;
    }
}

bool CGM_Raklion::AttackEffectMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (IsIceCity() == false)
        return false;

    return false;
}

bool CGM_Raklion::PlayMonsterSound(OBJECT* o)
{
    if (IsIceCity() == false)
        return false;

    const float deltaX   = o->Position[0] - Hero->Object.Position[0];
    const float deltaY   = o->Position[1] - Hero->Object.Position[1];
    const float distance = sqrtf(deltaX * deltaX + deltaY * deltaY);
    if (distance > 500.0f)
        return true;

    switch (o->Type)
    {
        case MODEL_ICE_WALKER:
            PlayAttackWalkDieMonsterSound(o, SOUND_RAKLION_ICEWALKER_ATTACK, SOUND_RAKLION_ICEWALKER_MOVE, 20,
                                          SOUND_ELBELAND_WOLFHUMAN_DEATH01);
            return true;
        case MODEL_GIANT_MAMMOTH:
        case MODEL_DARK_MAMMOTH:
            PlayAttackWalkDieMonsterSound(o, SOUND_RAKLION_GIANT_MAMUD_ATTACK, SOUND_RAKLION_GIANT_MAMUD_MOVE, 100,
                                          SOUND_RAKLION_GIANT_MAMUD_DEATH);
            return true;
        case MODEL_ICE_GIANT:
        case MODEL_DARK_GIANT:
            PlayIceGiantMonsterSound(o);
            return true;
        case MODEL_COOLUTIN:
        case MODEL_DARK_COOLUTIN:
            PlayAttackWalkDieMonsterSound(o, SOUND_RAKLION_COOLERTIN_ATTACK, SOUND_RAKLION_COOLERTIN_MOVE, 20,
                                          SOUND_MONSTER_HELLSPIDERDIE);
            return true;
        case MODEL_IRON_KNIGHT:
        case MODEL_DARK_IRON_KNIGHT:
            PlayIronKnightMonsterSound(o);
            return true;
        case MODEL_SELUPAN:
            PlaySelupanMonsterSound(o);
            return true;
    }

    return false;
}

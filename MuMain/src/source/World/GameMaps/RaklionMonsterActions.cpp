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

bool CGM_Raklion::SetCurrentActionMonster(CHARACTER* c, OBJECT* o)
{
    if (IsIceCity() == false)
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_ICE_WALKER: {
            if (c->MonsterSkill == 29)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
            }
            return true;
        }
        break;
        case MONSTER_GIANT_MAMMOTH: {
            if (c->MonsterSkill == 30)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
            }
            return true;
        }
        break;
        case MONSTER_ICE_GIANT: {
            if (c->MonsterSkill == 31)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
            }
            return true;
        }
        break;
        case MONSTER_COOLUTIN: {
            if (c->MonsterSkill == 32)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
            }
            return true;
        }
        case MONSTER_IRON_KNIGHT: {
            if (c->MonsterSkill == 33)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
            }
            return true;
        }
        break;
        case MONSTER_SELUPAN: {
            SetBossMonsterAction(c, o);
            return true;
        }
        break;
        case MONSTER_SPIDER_EGGS_1:
        case MONSTER_SPIDER_EGGS_2:
        case MONSTER_SPIDER_EGGS_3: {
            return false;
        }
        break;
        case MONSTER_DARK_MAMMOTH: {
            if (c->MonsterSkill == ATMON_SKILL_EX_DARKMEMUD_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
                c->MonsterSkill = -1;
            }
            return true;
        }
        break;
        case MONSTER_DARK_GIANT: {
            if (c->MonsterSkill == ATMON_SKILL_EX_DARKGIANT_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
                c->MonsterSkill = -1;
            }
            return true;
        }
        break;
        case MONSTER_DARK_IRON_KNIGHT: {
            if (c->MonsterSkill == ATMON_SKILL_EX_DARKAIONNIGHT_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
                c->MonsterSkill = -1;
            }
            return true;
        }
        break;
        case MONSTER_DARK_COOLUTIN: {
            if (c->MonsterSkill == ATMON_SKILL_EX_DARKCOOLERTIN_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
            {
                SetAction(o, MONSTER01_ATTACK1);
                c->MonsterSkill = -1;
            }
            return true;
        }
        break;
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

    if (c->MonsterSkill == 34)
    {
        SetAction(o, MONSTER01_ATTACK2);
    }
    else if (c->MonsterSkill == 35)
    {
        SetAction(o, MONSTER01_ATTACK1);
    }
    else if (c->MonsterSkill == 36)
    {
        SetAction(o, MONSTER01_ATTACK3);
    }
    else if (c->MonsterSkill == 37)
    {
        SetAction(o, MONSTER01_APEAR);
    }
    else if (c->MonsterSkill == 38)
    {
        SetAction(o, MONSTER01_ATTACK4);
        PlayBuffer(SOUND_RAKLION_SERUFAN_WORD4);
    }
    else if (c->MonsterSkill == 39)
    {
        SetAction(o, MONSTER01_ATTACK4);
        PlayBuffer(SOUND_RAKLION_SERUFAN_CURE);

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
    else if (c->MonsterSkill == 40)
    {
        SetAction(o, MONSTER01_ATTACK4);
        PlayBuffer(SOUND_RAKLION_SERUFAN_WORD3);
    }
    else if (c->MonsterSkill == 41)
    {
    }
    else if (c->MonsterSkill == 42)
    {
        SetAction(o, MONSTER01_ATTACK4);

        vec3_t vLight;
        Vector(0.3f, 0.2f, 0.1f, vLight);
        CreateEffect(MODEL_STORM2, o->Position, o->Angle, vLight, 1, NULL, -1, 0, 0, 0, 1.6f);
        CreateEffect(MODEL_SUMMON, o->Position, o->Angle, vLight, 3);
    }
    else
    {
        SetAction(o, MONSTER01_ATTACK4);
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

    float fDis_x, fDis_y;
    fDis_x          = o->Position[0] - Hero->Object.Position[0];
    fDis_y          = o->Position[1] - Hero->Object.Position[1];
    float fDistance = sqrtf(fDis_x * fDis_x + fDis_y * fDis_y);

    if (fDistance > 500.0f)
        return true;

    switch (o->Type)
    {
        case MODEL_ICE_WALKER:  // Ice Walker
            if (MONSTER01_ATTACK1 == o->CurrentAction || MONSTER01_ATTACK2 == o->CurrentAction)
            {
                PlayBuffer(SOUND_RAKLION_ICEWALKER_ATTACK);
            }
            else if (MONSTER01_WALK == o->CurrentAction)
            {
                if (rand_fps_check(20))
                {
                    PlayBuffer(SOUND_RAKLION_ICEWALKER_MOVE);
                }
            }
            else if (MONSTER01_DIE == o->CurrentAction)
            {
                {
                    PlayBuffer(SOUND_ELBELAND_WOLFHUMAN_DEATH01);
                }
            }
            return true;
        case MODEL_GIANT_MAMMOTH:
            if (MONSTER01_ATTACK1 == o->CurrentAction || MONSTER01_ATTACK2 == o->CurrentAction)
            {
                PlayBuffer(SOUND_RAKLION_GIANT_MAMUD_ATTACK);
            }
            else if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(100))
                {
                    PlayBuffer(SOUND_RAKLION_GIANT_MAMUD_MOVE);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                PlayBuffer(SOUND_RAKLION_GIANT_MAMUD_DEATH);
            }
            return true;
        case MODEL_ICE_GIANT:
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(100))
                {
                    PlayBuffer(SOUND_RAKLION_ICEGIANT_MOVE);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                PlayBuffer(SOUND_RAKLION_ICEGIANT_DEATH);
            }
            return true;
        case MODEL_COOLUTIN:
            if (MONSTER01_ATTACK1 == o->CurrentAction || MONSTER01_ATTACK2 == o->CurrentAction)
            {
                PlayBuffer(SOUND_RAKLION_COOLERTIN_ATTACK);
            }
            else if (MONSTER01_WALK == o->CurrentAction)
            {
                if (rand_fps_check(20))
                {
                    PlayBuffer(SOUND_RAKLION_COOLERTIN_MOVE);
                }
            }
            else if (MONSTER01_DIE == o->CurrentAction)
            {
                {
                    PlayBuffer(SOUND_MONSTER_HELLSPIDERDIE);
                }
            }

            return true;
        case MODEL_IRON_KNIGHT:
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
            return true;

        case MODEL_SELUPAN:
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
            return true;

        case MODEL_DARK_MAMMOTH:
            if (MONSTER01_ATTACK1 == o->CurrentAction || MONSTER01_ATTACK2 == o->CurrentAction)
            {
                PlayBuffer(SOUND_RAKLION_GIANT_MAMUD_ATTACK);
            }
            else if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(100))
                {
                    PlayBuffer(SOUND_RAKLION_GIANT_MAMUD_MOVE);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                PlayBuffer(SOUND_RAKLION_GIANT_MAMUD_DEATH);
            }
            return true;
        case MODEL_DARK_GIANT:
            if (o->CurrentAction == MONSTER01_WALK)
            {
                if (rand_fps_check(100))
                {
                    PlayBuffer(SOUND_RAKLION_ICEGIANT_MOVE);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                PlayBuffer(SOUND_RAKLION_ICEGIANT_DEATH);
            }
            return true;
        case MODEL_DARK_IRON_KNIGHT:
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
            return true;
        case MODEL_DARK_COOLUTIN:
            if (MONSTER01_ATTACK1 == o->CurrentAction || MONSTER01_ATTACK2 == o->CurrentAction)
            {
                PlayBuffer(SOUND_RAKLION_COOLERTIN_ATTACK);
            }
            else if (MONSTER01_WALK == o->CurrentAction)
            {
                if (rand_fps_check(20))
                {
                    PlayBuffer(SOUND_RAKLION_COOLERTIN_MOVE);
                }
            }
            else if (MONSTER01_DIE == o->CurrentAction)
            {
                {
                    PlayBuffer(SOUND_MONSTER_HELLSPIDERDIE);
                }
            }

            return true;
    }

    return false;
}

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

bool GMEmpireGuardian1::SetCurrentActionMonster(CHARACTER* c, OBJECT* o)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return false;
    }

    switch (c->MonsterIndex)
    {
        case MONSTER_RAYMOND: {
            if (m_runtime.rageRaymond == true)
            {
                SetAction(o, MONSTER01_APEAR);
                c->MonsterSkill = -1;
                return true;
            }

            switch (c->MonsterSkill)
            {
                case 60: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                case 52: {
                    SetAction(o, MONSTER01_ATTACK3);
                    c->MonsterSkill = -1;
                }
                break;
                case ATMON_SKILL_EMPIREGUARDIAN_BERSERKER: {
                    SetAction(o, MONSTER01_APEAR);
                    c->MonsterSkill = -1;

                    m_runtime.rageRaymond = true;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
        case MONSTER_LUCAS: {
            if (m_runtime.rageErcanne == true)
            {
                SetAction(o, MONSTER01_APEAR);
                c->MonsterSkill = -1;
                return true;
            }

            switch (c->MonsterSkill)
            {
                case 62: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                case 63: {
                    SetAction(o, MONSTER01_ATTACK3);
                    c->MonsterSkill = -1;
                }
                break;
                case ATMON_SKILL_EMPIREGUARDIAN_BERSERKER: {
                    SetAction(o, MONSTER01_APEAR);
                    c->MonsterSkill = -1;

                    m_runtime.rageErcanne = true;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
        case MONSTER_FRED: {
            if (m_runtime.rageDaesuler == true)
            {
                SetAction(o, MONSTER01_APEAR);
                c->MonsterSkill = -1;
                return true;
            }

            switch (c->MonsterSkill)
            {
                case 57: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                case 58: {
                    SetAction(o, MONSTER01_ATTACK3);
                    c->MonsterSkill = -1;
                }
                break;
                case ATMON_SKILL_EMPIREGUARDIAN_BERSERKER: {
                    SetAction(o, MONSTER01_APEAR);
                    c->MonsterSkill = -1;

                    m_runtime.rageDaesuler = true;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
        case MONSTER_DEVIL_LORD: {
            if (m_runtime.rageGallia == true)
            {
                SetAction(o, MONSTER01_APEAR);
                c->MonsterSkill = -1;
                return true;
            }

            switch (c->MonsterSkill)
            {
                case 58: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                case 60: {
                    SetAction(o, MONSTER01_ATTACK3);
                    c->MonsterSkill = -1;
                }
                break;
                case ATMON_SKILL_EMPIREGUARDIAN_BERSERKER: {
                    SetAction(o, MONSTER01_APEAR);
                    c->MonsterSkill = -1;

                    m_runtime.rageGallia = true;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
        case MONSTER_COMBAT_INSTRUCTOR: {
            switch (c->MonsterSkill)
            {
                case 47: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                case 49: {
                    SetAction(o, MONSTER01_APEAR);
                    c->MonsterSkill = -1;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
        case MONSTER_DEFENDER: {
            switch (c->MonsterSkill)
            {
                case 44: {
                    SetAction(o, MONSTER01_APEAR);
                    c->MonsterSkill = -1;
                }
                break;
                case 45: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
        case MONSTER_FORSAKER: {
            switch (c->MonsterSkill)
            {
                case 46: {
                    SetAction(o, MONSTER01_ATTACK2);
                    c->MonsterSkill = -1;
                }
                break;
                default: {
                    SetAction(o, MONSTER01_ATTACK1);
                    c->MonsterSkill = -1;
                }
                break;
            }
        }
            return true;
    }
    return false;
}

bool GMEmpireGuardian1::AttackEffectMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.IsEmpireGuardian1() == false)
        return false;

    //  switch(c->MonsterIndex)
    //  {
    //  }

    return false;
}

bool GMEmpireGuardian1::PlayMonsterSound(OBJECT* o)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return false;
    }

    float fDis_x, fDis_y;
    fDis_x          = o->Position[0] - Hero->Object.Position[0];
    fDis_y          = o->Position[1] - Hero->Object.Position[1];
    float fDistance = sqrtf(fDis_x * fDis_x + fDis_y * fDis_y);

    if (fDistance > 500.0f)
        return true;

    switch (o->Type)
    {
        case MODEL_RAYMOND: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
                    }
                    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
                }
                break;
                case MONSTER01_ATTACK2: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_ATTACK02);  // Raymond_attack2.wav
                    // 					PlayBuffer(SOUND_SKILL_BLOWOFDESTRUCTION);
                }
                break;
                case MONSTER01_ATTACK3: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_ATTACK02);  // Raymond_attack2.wav
                    // 					PlayBuffer(SOUND_METEORITE01);
                    // 					PlayBuffer(SOUND_EXPLOTION01);
                }
                break;
                case MONSTER01_APEAR: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_RAGE);  // Raymond_rage.wav
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
                }
                break;
            }
        }
            return true;
        case MODEL_LUCAS: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    if (rand_fps_check(2))
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
                    }
                    else
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);  // Attack 1 sound
                }
                break;
                case MONSTER01_ATTACK2: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK03);  // Attack 2 sound
                }
                break;
                case MONSTER01_ATTACK3: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_ERCANNE_MONSTER_ATTACK03);  // Attack 3 sound
                }
                break;
                case MONSTER01_APEAR: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_RAYMOND_MONSTER_RAGE);  // Rage sound
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);  // Death sound
                }
                break;
            }
        }
            return true;
        case MODEL_FRED: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
                    }
                    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01);
                }
                break;
                case MONSTER01_ATTACK2: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_1CORP_DEASULER_MONSTER_ATTACK02);  // 1Deasuler_attack2.wav
                }
                break;
                case MONSTER01_ATTACK3: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_1CORP_DEASULER_MONSTER_ATTACK03);  // 1Deasuler_attack3.wav
                }
                break;
                case MONSTER01_APEAR: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_RAGE);
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
                }
                break;
            }
        }
            return true;

        case MODEL_DEVIL_LORD: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_3CORP_CATO_MOVE);
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
                }
                break;
                case MONSTER01_ATTACK2:
                case MONSTER01_ATTACK3: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_4CORP_GALLIA_ATTACK02);  // 4Gallia_attack2.wav
                }
                break;
                case MONSTER01_APEAR: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_RAGE);
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_2CORP_VERMONT_MONSTER_DEATH);
                }
                break;
            }
        }
            return true;

        case MODEL_QUARTER_MASTER: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
                    }
                    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_ATTACK01);
                }
                break;
                case MONSTER01_ATTACK2:
                case MONSTER01_ATTACK3: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_QUATERMASTER_ATTACK02);  // QuaterMaster_attack2.wav
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
                }
                break;
            }
        }
            return true;

        case MODEL_COMBAT_INSTRUCTOR: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
                    }
                    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01);  // CombatMaster_attack1.wav
                }
                break;

                case MONSTER01_ATTACK2: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK02);  // CombatMaster_attack2.wav
                }
                break;

                case MONSTER01_ATTACK3: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK03);  // CombatMaster_attack3.wav
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_DEATH);
                }
                break;
            }
        }
            return true;
        case MODEL_DEFENDER: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE01);
                    }
                    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
                    {
                        PlayBuffer(SOUND_EMPIREGUARDIAN_JERINT_MONSTER_MOVE02);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK01);  // CombatMaster_attack1.wav
                }
                break;

                case MONSTER01_ATTACK2: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_COMBATMASTER_ATTACK02);  // CombatMaster_attack2.wav
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_DEFENDER_ATTACK02);
                }
                break;
            }
        }
            return true;

        case MODEL_FORSAKER: {
            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2: {
                    PlayBuffer(SOUND_EMPIREGUARDIAN_PRIEST_STOP);
                }
                break;
                case MONSTER01_ATTACK1: {
                    PlayBuffer(SOUND_THUNDERS01);
                }
                break;

                case MONSTER01_ATTACK2: {
                    PlayBuffer(SOUND_RAKLION_SERUFAN_CURE);
                }
                break;
                case MONSTER01_DIE: {
                    PlayBuffer(SOUND_DARKLORD_DEAD);
                }
                break;
            }
        }
            return true;
    }

    return false;
}

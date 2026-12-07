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

bool M40GMArea::IsGmArea()
{
    return (gMapManager.WorldActive == WD_40AREA_FOR_GM) ? true : false;
}

bool M37Kanturu1st::IsKanturu1st()
{
    return (gMapManager.WorldActive == WD_37KANTURU_1ST) ? true : false;
}

bool M37Kanturu1st::CreateKanturu1stObject(OBJECT* pObject)
{
    if (!IsKanturu1st())
        return false;

    return true;
}

bool M37Kanturu1st::MoveKanturu1stObject(OBJECT* pObject)
{
    if (!(IsKanturu1st() || M40GMArea::IsGmArea()))
        return false;

    vec3_t Light;
    float  Luminosity;

    switch (pObject->Type)
    {
        case 59:
        case 62:
        case 81:
        case 82:
        case 83:
        case 107:
        case 108:
            pObject->HiddenMesh = -2;
            break;
        case 44:
            pObject->Velocity = 0.02f;
            break;
        case 46:
            pObject->Velocity       = 0.01f;
            pObject->BlendMeshLight = (float)sinf(WorldTime * 0.0015f) * 0.8f + 1.0f;
            ::PlayBuffer(SOUND_KANTURU_1ST_BG_WHEEL);
            break;
        case 60:
            Luminosity = (float)(rand() % 4 + 3) * 0.1f;
            Vector(Luminosity * 0.9f, Luminosity * 0.2f, Luminosity * 0.1f, Light);
            AddTerrainLight(pObject->Position[0], pObject->Position[1], Light, 3, PrimaryTerrainLight);
            pObject->HiddenMesh = -2;
            break;
        case 61:
            Luminosity = (float)(rand() % 4 + 3) * 0.1f;
            Vector(Luminosity, Luminosity * 0.6f, Luminosity * 0.2f, Light);
            AddTerrainLight(pObject->Position[0], pObject->Position[1], Light, 3, PrimaryTerrainLight);
            pObject->HiddenMesh = -2;
            break;
        case 70:
            pObject->Velocity = 0.04f;
            Luminosity        = (float)sinf(WorldTime * 0.002f) * 0.45f + 0.55f;
            Vector(Luminosity * 1.4f, Luminosity * 0.7f, Luminosity * 0.4f, Light);
            AddTerrainLight(pObject->Position[0], pObject->Position[1], Light, 4, PrimaryTerrainLight);
            break;
        case 76:
            pObject->Alpha = 0.5f;
            break;
        case 77:
            pObject->BlendMeshTexCoordV = -(int)WorldTime % 10000 * 0.0002f;
            ::PlayBuffer(SOUND_KANTURU_1ST_BG_WATERFALL);
            break;
        case 90:
            pObject->Velocity = 0.04f;
            break;
        case 92:
            ::PlayBuffer(SOUND_KANTURU_1ST_BG_ELEC);
            break;
        case 96:
            pObject->Alpha = 0.5f;
            break;
        case 97:
            pObject->HiddenMesh = -2;
            pObject->Timer += 0.1f * FPS_ANIMATION_FACTOR;
            if (pObject->Timer > 10.f)
                pObject->Timer = 0.f;
            if (pObject->Timer > 5.f)
                CreateParticleFpsChecked(BITMAP_BUBBLE, pObject->Position, pObject->Angle, pObject->Light, 5);
            break;
        case 98:
            ::PlayBuffer(SOUND_KANTURU_1ST_BG_PLANT);
            break;
        case 102:
            pObject->BlendMeshLight = (float)sinf(WorldTime * 0.0010f) + 1.0f;
            break;
    }

    ::PlayBuffer(SOUND_KANTURU_1ST_BG_GLOBAL);

    return true;
}

CHARACTER* M37Kanturu1st::CreateKanturu1stMonster(int iType, int PosX, int PosY, int Key)
{
    CHARACTER* pCharacter = NULL;

    switch (iType)
    {
        case MONSTER_BERSERK:
        case MONSTER_BERSERKER: {
            OpenMonsterModel(MONSTER_MODEL_BERSERK);
            pCharacter = CreateCharacter(Key, MODEL_BERSERK, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 0.95f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;

            BoneManager::RegisterBone(pCharacter, L"BERSERK_MOUTH", 9);
        }
        break;
        case MONSTER_GIGANTIS2:
        case MONSTER_GIGANTIS: {
            OpenMonsterModel(MONSTER_MODEL_GIGANTIS);
            pCharacter = CreateCharacter(Key, MODEL_GIGANTIS, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.2f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_GENOCIDER: {
            OpenMonsterModel(MONSTER_MODEL_GENOCIDER);
            pCharacter = CreateCharacter(Key, MODEL_GENOCIDER, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.2f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;

            BoneManager::RegisterBone(pCharacter, L"GENO_WP", 47);
        }
        break;
        case MONSTER_SPLINTER_WOLF: {
            OpenMonsterModel(MONSTER_MODEL_SPLINTER_WOLF);
            pCharacter = CreateCharacter(Key, MODEL_SPLINTER_WOLF, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 0.8f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"SPL_WOLF_EYE_26", 16);
            BoneManager::RegisterBone(pCharacter, L"SPL_WOLF_EYE_25", 17);

            OBJECT* o = &pCharacter->Object;
            BMD*    b = &Models[o->Type];

            MoveEye(o, b, 16, 17);
            vec3_t vColor = {1.5f, 0.01f, 0.0f};
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 24, o, 10.f, -1, 0, 0, -1, vColor);
            CreateJoint(BITMAP_JOINT_ENERGY, o->Position, o->Position, o->Angle, 25, o, 10.f, -1, 0, 0, -1, vColor);
        }
        break;

        case MONSTER_IRON_RIDER: {
            OpenMonsterModel(MONSTER_MODEL_IRON_RIDER);
            pCharacter = CreateCharacter(Key, MODEL_IRON_RIDER, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.3f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"IRON_RIDER_BIP01", 2);
            BoneManager::RegisterBone(pCharacter, L"IRON_RIDER_BOW_6", 42);
            BoneManager::RegisterBone(pCharacter, L"IRON_RIDER_BOW_15", 52);
            BoneManager::RegisterBone(pCharacter, L"IRON_RIDER_BOW_16", 47);
        }
        break;
        case MONSTER_BLADE_HUNTER: {
            OpenMonsterModel(MONSTER_MODEL_BLADE_HUNTER);
            pCharacter = CreateCharacter(Key, MODEL_BLADE_HUNTER, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale    = 1.3f;
            pCharacter->Object.Gravity  = 0.0f;
            pCharacter->Object.Distance = (float)(rand() % 20) / 10.0f;
            pCharacter->Object.Angle[0] = 0.0f;
            pCharacter->Weapon[0].Type  = -1;
            pCharacter->Weapon[1].Type  = -1;
            BoneManager::RegisterBone(pCharacter, L"BLADE_L_HAND", 12);
            BoneManager::RegisterBone(pCharacter, L"BOX1", 54);
            BoneManager::RegisterBone(pCharacter, L"BOX2", 55);
        }
        break;
        case MONSTER_SATYROS: {
            OpenMonsterModel(MONSTER_MODEL_SATYROS);
            pCharacter = CreateCharacter(Key, MODEL_SATYROS, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.3f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_KENTAUROS: {
            OpenMonsterModel(MONSTER_MODEL_KENTAUROS);
            pCharacter = CreateCharacter(Key, MODEL_KENTAUROS, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            pCharacter->Object.Scale   = 1.1f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_23", 27);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_24", 28);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_25", 29);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_26", 30);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_18", 34);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_19", 35);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_20", 36);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_21", 37);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_TAIL", 81);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_TAIL_1", 82);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_TAIL_2", 83);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_SPAIN_1", 4);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_SPAIN_2", 5);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_SPAIN_3", 6);
        }
        break;
        case MONSTER_BERSERKER_WARRIOR: {
            OpenMonsterModel(MONSTER_MODEL_BERSERKER_WARRIOR);
            pCharacter = CreateCharacter(Key, MODEL_BERSERKER_WARRIOR, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 0.95f;
            pCharacter->Object.Scale   = 1.15f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"BERSERK_MOUTH", 9);
        }
        break;
        case MONSTER_KENTAUROS_WARRIOR: {
            OpenMonsterModel(MONSTER_MODEL_KENTAUROS_WARRIOR);
            pCharacter = CreateCharacter(Key, MODEL_KENTAUROS_WARRIOR, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.1f;
            pCharacter->Object.Scale   = 1.3f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_23", 27);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_24", 28);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_25", 29);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_26", 30);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_18", 34);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_19", 35);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_20", 36);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_21", 37);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_TAIL", 81);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_TAIL_1", 82);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_TAIL_2", 83);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_SPAIN_1", 4);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_SPAIN_2", 5);
            BoneManager::RegisterBone(pCharacter, L"KENTAUROS_BIP_SPAIN_3", 6);
        }
        break;
        case MONSTER_GIGANTIS_WARRIOR: {
            OpenMonsterModel(MONSTER_MODEL_GIGANTIS_WARRIOR);
            pCharacter = CreateCharacter(Key, MODEL_GIGANTIS_WARRIOR, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.2f;
            pCharacter->Object.Scale   = 1.5f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_GENOCIDER_WARRIOR: {
            OpenMonsterModel(MONSTER_MODEL_SOCCERBALL);
            pCharacter = CreateCharacter(Key, MODEL_SOCCERBALL, PosX, PosY);
            if (!pCharacter)
                return nullptr;
            //pCharacter->Object.Scale = 1.2f;
            pCharacter->Object.Scale   = 1.35f;
            pCharacter->Weapon[0].Type = -1;
            pCharacter->Weapon[1].Type = -1;

            BoneManager::RegisterBone(pCharacter, L"GENO_WP", 47);
        }
        break;
    }

    return pCharacter;
}

bool M37Kanturu1st::SetCurrentActionKanturu1stMonster(CHARACTER* c, OBJECT* o)
{
    if (!IsKanturu1st())
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_BERSERKER:
        case MONSTER_GIGANTIS:
        case MONSTER_GENOCIDER:
        case MONSTER_SPLINTER_WOLF:
        case MONSTER_IRON_RIDER: {
            if (rand_fps_check(2))
                SetAction(o, MONSTER01_ATTACK1);
            else
                SetAction(o, MONSTER01_ATTACK2);

            return true;
        }
        break;
        case MONSTER_KENTAUROS: {
            if (c->MonsterSkill == ATMON_SKILL_NUM9)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
                SetAction(o, MONSTER01_ATTACK1);
        }
        break;
        case MONSTER_BERSERKER_WARRIOR: {
            if (c->MonsterSkill == ATMON_SKILL_EX_BERSERKERWARRIOR_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
                SetAction(o, MONSTER01_ATTACK1);
        }
        break;
        case MONSTER_KENTAUROS_WARRIOR: {
            if (c->MonsterSkill == ATMON_SKILL_EX_KENTAURUSWARRIOR_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
                SetAction(o, MONSTER01_ATTACK1);
        }
        break;
        case MONSTER_GIGANTIS_WARRIOR: {
            if (rand_fps_check(2))
                SetAction(o, MONSTER01_ATTACK1);
            else
                SetAction(o, MONSTER01_ATTACK2);

            return true;
        }
        break;
        case MONSTER_GENOCIDER_WARRIOR: {
            if (c->MonsterSkill == ATMON_SKILL_EX_GENOSIDEWARRIOR_ATTACKSKILL)
            {
                SetAction(o, MONSTER01_ATTACK2);
                c->MonsterSkill = -1;
            }
            else
                SetAction(o, MONSTER01_ATTACK1);
        }
        break;
    }

    return false;
}

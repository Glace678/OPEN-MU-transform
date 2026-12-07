// Purpose: Kalima creature creation, skill requests and attack handlers.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kalima map hooks, creature models and water state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Core/Time/FrameScaling.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Terrain/CSWaterTerrain.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"
#include "I18N/All.h"
#include "World/GameMaps/HellasRuntime.h"

using hellas::detail::runtime;

void CreateMonsterSkill_ReduceDef(OBJECT* o, int AttackTime, BYTE time, float Height)
{
    if (AttackTime >= time)
    {
        vec3_t Angle, Light, Position, p;

        Vector(0.f, 0.f, 0.f, Light);
        Vector(0.f, 0.f, 0.f, p);
        VectorCopy(o->Position, Position);

        Position[2] += Height;
        for (int i = 0; i < 3; i++)
        {
            Vector(0.f, 0.f, i * 120.f, Angle);
            CreateEffectFpsChecked(MODEL_SKULL, Position, Angle, Light, 1, o);
        }

        PlayBuffer(SOUND_SKILL_SKULL);
    }
}

void CreateMonsterSkill_Poison(OBJECT* o, int AttackTime, BYTE time)
{
    if (AttackTime >= time)
    {
        float  Matrix[3][4];
        vec3_t Angle, Light, Position, p;

        Vector(0.f, 0.f, (float)(rand() % 360), Angle);
        Vector(0.f, 300.f, 0.f, p);
        Vector(0.8f, 0.5f, 0.1f, Light);
        for (int i = 0; i < 5; i++)
        {
            Angle[2] += 72.f;
            AngleMatrix(Angle, Matrix);
            VectorRotate(p, Matrix, Position);
            VectorAdd(o->Position, Position, Position);

            CreateEffectFpsChecked(MODEL_FIRE, Position, o->Angle, Light, 8, NULL, 0);
        }

        PlayBuffer(SOUND_GREAT_POISON);
    }
}

void CreateMonsterSkill_Summon(OBJECT* o, int AttackTime, BYTE time)
{
    if (AttackTime >= time)
    {
        CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 3, o);
        CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light, 4);
    }
}
CHARACTER* CreateHellasMonster(EMonsterType Type, int PositionX, int PositionY, int Key)
{
    CHARACTER* c = NULL;
    OBJECT*    o = NULL;
    switch (Type)
    {
        case MONSTER_DEATH_ANGEL_1:
        case MONSTER_DEATH_ANGEL_2:
        case MONSTER_DEATH_ANGEL_3:
        case MONSTER_DEATH_ANGEL_4:
        case MONSTER_DEATH_ANGEL_5:
        case MONSTER_DEATH_ANGEL_6:
        case MONSTER_DEATH_ANGEL_7:
            OpenMonsterModel(MONSTER_MODEL_DEATH_ANGEL);
            c = CreateCharacter(Key, MODEL_DEATH_ANGEL, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = -1;
            c->Weapon[0].Level = 0;
            c->Object.Scale    = 1.2f;
            o                  = &c->Object;
            o->BlendMesh       = 1;
            wcscpy(c->ID, L"\uc7a5\uc218\uac70\ubd81");
            break;
        case MONSTER_DEATH_CENTURION_1:
        case MONSTER_DEATH_CENTURION_2:
        case MONSTER_DEATH_CENTURION_3:
        case MONSTER_DEATH_CENTURION_4:
        case MONSTER_DEATH_CENTURION_5:
        case MONSTER_DEATH_CENTURION_6:
        case MONSTER_DEATH_CENTURION_7:
            OpenMonsterModel(MONSTER_MODEL_DEATH_CENTURION);
            c = CreateCharacter(Key, MODEL_DEATH_CENTURION, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = MODEL_DRAGON_SPEAR;
            c->Weapon[0].Level = 7;
            c->Object.Scale    = 1.5f;
            o                  = &c->Object;
            o->SubType         = 9;
            o->BlendMesh       = 0;
            wcscpy(c->ID, L"\ub300\ud615 \ube14\ub8e8\ub098\uc774\ud2b8");
            break;
        case MONSTER_BLOOD_SOLDIER_1:
        case MONSTER_BLOOD_SOLDIER_2:
        case MONSTER_BLOOD_SOLDIER_3:
        case MONSTER_BLOOD_SOLDIER_4:
        case MONSTER_BLOOD_SOLDIER_5:
        case MONSTER_BLOOD_SOLDIER_6:
        case MONSTER_BLOOD_SOLDIER_7:
            OpenMonsterModel(MONSTER_MODEL_BLOOD_SOLDIER);
            c = CreateCharacter(Key, MODEL_BLOOD_SOLDIER, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = -1;
            c->Weapon[0].Level = 0;
            c->Object.Scale    = 0.8f;
            o                  = &c->Object;
            wcscpy(c->ID, L"\ub78d\uc2a4\ud130");
            break;
        case MONSTER_AEGIS_1:
        case MONSTER_AEGIS_2:
        case MONSTER_AEGIS_3:
        case MONSTER_AEGIS_4:
        case MONSTER_AEGIS_5:
        case MONSTER_AEGIS_6:
        case MONSTER_AEGIS_7:
            OpenMonsterModel(MONSTER_MODEL_AEGIS);
            c = CreateCharacter(Key, MODEL_AEGIS, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = -1;
            c->Weapon[0].Level = 0;
            c->Object.Scale    = 1.4f;
            o                  = &c->Object;
            o->BlendMesh       = 1;
            wcscpy(c->ID, L"\uac00\uc624\ub9ac");
            break;
        case MONSTER_ROGUE_CENTURION_1:
        case MONSTER_ROGUE_CENTURION_2:
        case MONSTER_ROGUE_CENTURION_3:
        case MONSTER_ROGUE_CENTURION_4:
        case MONSTER_ROGUE_CENTURION_5:
        case MONSTER_ROGUE_CENTURION_6:
        case MONSTER_ROGUE_CENTURION_7:
            OpenMonsterModel(MONSTER_MODEL_DEATH_CENTURION);
            c = CreateCharacter(Key, MODEL_DEATH_CENTURION, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = MODEL_DRAGON_SPEAR;
            c->Weapon[0].Level = 7;
            c->Object.Scale    = 1.f;
            o                  = &c->Object;
            o->BlendMesh       = 0;
            wcscpy(c->ID, L"\ube14\ub8e8\ub098\uc774\ud2b8");
            break;
        case MONSTER_NECRON_1:
        case MONSTER_NECRON_2:
        case MONSTER_NECRON_3:
        case MONSTER_NECRON_4:
        case MONSTER_NECRON_5:
        case MONSTER_NECRON_6:
        case MONSTER_NECRON_7:
            OpenMonsterModel(MONSTER_MODEL_NECRON);
            c = CreateCharacter(Key, MODEL_NECRON, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = -1;
            c->Weapon[0].Level = 7;
            c->Object.Scale    = 1.2f;
            o                  = &c->Object;
            o->BlendMesh       = 3;
            wcscpy(c->ID, L"\ub9c8\ub9b0\ubcf4\uc774");
            break;
        case MONSTER_SCHRIKER_1:
        case MONSTER_SCHRIKER_2:
        case MONSTER_SCHRIKER_3:
        case MONSTER_SCHRIKER_4:
        case MONSTER_SCHRIKER_5:
        case MONSTER_SCHRIKER_6:
        case MONSTER_SCHRIKER_7:
            OpenMonsterModel(MONSTER_MODEL_SHRIKER);
            c = CreateCharacter(Key, MODEL_SHRIKER, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = MODEL_DOUBLE_BLADE;
            c->Weapon[0].Level = 0;
            c->Weapon[1].Type  = MODEL_DOUBLE_BLADE;
            c->Weapon[1].Level = 0;
            c->Object.Scale    = 1.2f;
            o                  = &c->Object;
            wcscpy(c->ID, L"\ucfe4\ub454\ud6c4\ubcf4");
            break;
        case MONSTER_ILLUSION_OF_KUNDUN_1:
        case MONSTER_ILLUSION_OF_KUNDUN_2:
        case MONSTER_ILLUSION_OF_KUNDUN_3:
        case MONSTER_ILLUSION_OF_KUNDUN_4:
        case MONSTER_ILLUSION_OF_KUNDUN_5:
        case MONSTER_ILLUSION_OF_KUNDUN_6:
            OpenMonsterModel(MONSTER_MODEL_SHRIKER);
            c = CreateCharacter(Key, MODEL_SHRIKER, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[0].Type  = MODEL_DOUBLE_BLADE;
            c->Weapon[0].Level = 0;
            c->Weapon[1].Type  = MODEL_DOUBLE_BLADE;
            c->Weapon[1].Level = 0;
            o                  = &c->Object;
            o->SubType         = 9;
            o->Scale           = 1.5f;
            wcscpy(c->ID, L"\ucfe4\ub454\ud6c4\ubcf4");
            break;

        case MONSTER_ILLUSION_OF_KUNDUN_7:
            OpenMonsterModel(MONSTER_MODEL_ILLUSION_OF_KUNDUN);
            c = CreateCharacter(Key, MODEL_ILLUSION_OF_KUNDUN, PositionX, PositionY);
            if (!c)
                return nullptr;
            c->Weapon[1].Type  = MODEL_STAFF_OF_KUNDUN;
            c->Weapon[1].Level = 0;
            c->Object.Scale    = 2.0f;
            //		c->Object.Scale = 1.9f;
            o = &c->Object;
            wcscpy(c->ID, L"\uc9c4\uc9dc\ucfe4\ub454");
            o->LifeTime = 100;
            break;
    }

    if (c && c->Object.Type == MODEL_WARCRAFT)
        runtime.warcraftSmoke.erase(&c->Object);
    if (c && c->Object.Type == MODEL_ILLUSION_OF_KUNDUN)
        runtime.kundunDeath.erase(&c->Object);

    return c;
}

bool SettingHellasMonsterLinkBone(CHARACTER* c, int Type)
{
    switch (Type)
    {
        case MODEL_ILLUSION_OF_KUNDUN:
            c->Weapon[0].LinkBone = 29;
            c->Weapon[1].LinkBone = 49;
            return true;
        case MODEL_AEGIS:
            c->Weapon[0].LinkBone = 13;
            c->Weapon[1].LinkBone = 14;
            return true;
        case MODEL_DEATH_CENTURION:
            c->Weapon[0].LinkBone = 56;
            c->Weapon[1].LinkBone = 42;
            return true;
        case MODEL_NECRON:
            c->Weapon[0].LinkBone = 60;
            c->Weapon[1].LinkBone = 60;
            return true;
        case MODEL_SHRIKER:
            c->Weapon[0].LinkBone = 41;
            c->Weapon[1].LinkBone = 51;
            return true;
    }

    return false;
}

bool SetCurrentAction_HellasMonster(CHARACTER* c, OBJECT* o)
{
    switch (c->MonsterIndex)
    {
        case MONSTER_DEATH_CENTURION_1:
        case MONSTER_DEATH_CENTURION_2:
        case MONSTER_DEATH_CENTURION_3:
        case MONSTER_DEATH_CENTURION_4:
        case MONSTER_DEATH_CENTURION_5:
        case MONSTER_DEATH_CENTURION_6:
            switch ((c->Skill))
            {
                case AT_SKILL_ENERGYBALL:
                case AT_SKILL_FIRE_SLASH:
                case AT_SKILL_FIRE_SLASH_STR:
                case AT_SKILL_POISON:
                case AT_SKILL_POISON_STR:
                case AT_SKILL_MONSTER_SUMMON:
                case AT_SKILL_MONSTER_MAGIC_DEF:
                case AT_SKILL_MONSTER_PHY_DEF:
                    SetAction(o, MONSTER01_ATTACK2);
                    break;

                default:
                    SetAction(o, MONSTER01_ATTACK1);
                    break;
            }
            return true;

        case MONSTER_AEGIS_1:
        case MONSTER_AEGIS_2:
        case MONSTER_AEGIS_3:
        case MONSTER_AEGIS_4:
        case MONSTER_AEGIS_5:
        case MONSTER_AEGIS_6:
            switch ((c->Skill))
            {
                case AT_SKILL_ENERGYBALL:
                    SetAction(o, MONSTER01_ATTACK2);
                    break;

                default:
                    SetAction(o, MONSTER01_ATTACK1);
                    break;
            }
            return true;

        case MONSTER_ROGUE_CENTURION_1:
        case MONSTER_ROGUE_CENTURION_2:
        case MONSTER_ROGUE_CENTURION_3:
        case MONSTER_ROGUE_CENTURION_4:
        case MONSTER_ROGUE_CENTURION_5:
        case MONSTER_ROGUE_CENTURION_6:
            switch ((c->Skill))
            {
                case AT_SKILL_ENERGYBALL:
                    SetAction(o, MONSTER01_ATTACK2);
                    break;

                default:
                    SetAction(o, MONSTER01_ATTACK1);
                    break;
            }
            return true;

        case MONSTER_NECRON_1:
        case MONSTER_NECRON_2:
        case MONSTER_NECRON_3:
        case MONSTER_NECRON_4:
        case MONSTER_NECRON_5:
        case MONSTER_NECRON_6:
            switch ((c->Skill))
            {
                case AT_SKILL_POISON:
                case AT_SKILL_POISON_STR:
                    SetAction(o, MONSTER01_ATTACK2);
                    break;

                case AT_SKILL_ENERGYBALL:
                    SetAction(o, MONSTER01_ATTACK1);
                    break;
            }
            return true;

        case MONSTER_SCHRIKER_1:
        case MONSTER_SCHRIKER_2:
        case MONSTER_SCHRIKER_3:
        case MONSTER_SCHRIKER_4:
        case MONSTER_SCHRIKER_5:
        case MONSTER_SCHRIKER_6:
        case MONSTER_ILLUSION_OF_KUNDUN_1:
        case MONSTER_ILLUSION_OF_KUNDUN_2:
        case MONSTER_ILLUSION_OF_KUNDUN_3:
        case MONSTER_ILLUSION_OF_KUNDUN_4:
        case MONSTER_ILLUSION_OF_KUNDUN_5:
            SetAction(o, MONSTER01_ATTACK1 + rand() % 2);
            return true;

        case MONSTER_ILLUSION_OF_KUNDUN_7:
            SetAction(o, MONSTER01_ATTACK1 + rand() % 2);
            return true;
    }
    return false;
}

bool AttackEffect_HellasMonster(CHARACTER* c, CHARACTER* tc, OBJECT* o, OBJECT* to, BMD* b)
{
    vec3_t Light;
    vec3_t p, Position;
    Vector(0.f, 0.f, 0.f, p);
    Vector(1.f, 1.f, 1.f, Light);
    switch (c->MonsterIndex)
    {
        case MONSTER_DEATH_ANGEL_1:
        case MONSTER_DEATH_ANGEL_2:
        case MONSTER_DEATH_ANGEL_3:
        case MONSTER_DEATH_ANGEL_4:
        case MONSTER_DEATH_ANGEL_5:
        case MONSTER_DEATH_ANGEL_6:
        case MONSTER_DEATH_ANGEL_7:
            if (c->CheckAttackTime(14))
            {
                Vector(1.f, 1.f, 1.f, Light);

                if (to != NULL)
                {
                    VectorCopy(to->Position, Position);
                }
                else
                {
                    VectorCopy(Hero->Object.Position, Position);
                }
                Position[2] += 150.f;
                CreateParticle(BITMAP_SHINY + 4, Position, o->Angle, Light, 1, 1.f);
                c->SetLastAttackEffectTime();
            }
            return true;

        case MONSTER_DEATH_CENTURION_1:
        case MONSTER_DEATH_CENTURION_2:
        case MONSTER_DEATH_CENTURION_3:
        case MONSTER_DEATH_CENTURION_4:
        case MONSTER_DEATH_CENTURION_5:
        case MONSTER_DEATH_CENTURION_6:
            switch ((c->Skill))
            {
                case AT_SKILL_FIRE_SLASH:
                case AT_SKILL_FIRE_SLASH_STR:
                    CreateMonsterSkill_ReduceDef(o, c->AttackTime, 13, 200.f);
                    break;

                case AT_SKILL_POISON:
                case AT_SKILL_POISON_STR:
                    CreateMonsterSkill_Poison(o, c->AttackTime, 13);
                    break;

                case AT_SKILL_MONSTER_SUMMON:
                    CreateMonsterSkill_Summon(o, c->AttackTime, 13);
                    break;

                case AT_SKILL_MONSTER_MAGIC_DEF:
                    if ((int)c->AttackTime >= 13)
                    {
                        g_CharacterRegisterBuff(o, eBuff_WizDefense);
                        c->AttackTime = 15;
                        PlayBuffer(SOUND_GREAT_SHIELD);
                    }
                    break;

                case AT_SKILL_MONSTER_PHY_DEF:
                    if ((int)c->AttackTime >= 13)
                    {
                        g_CharacterRegisterBuff(o, eBuff_Defense);
                        c->AttackTime = 15;
                        PlayBuffer(SOUND_GREAT_SHIELD);
                    }
                    break;

                default:
                    break;
            }
            if (o->CurrentAction == MONSTER01_ATTACK2 && c->AttackTime == 14)
            {
                CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 0, o, -1, 0, 1);
                CreateEffect(BITMAP_JOINT_THUNDER + 1, o->Position, o->Angle, o->Light, 0, o, -1, 0, 1);
                c->AttackTime = 15;
            }
            return true;

        case MONSTER_BLOOD_SOLDIER_1:
        case MONSTER_BLOOD_SOLDIER_2:
        case MONSTER_BLOOD_SOLDIER_3:
        case MONSTER_BLOOD_SOLDIER_4:
        case MONSTER_BLOOD_SOLDIER_5:
        case MONSTER_BLOOD_SOLDIER_6:
        case MONSTER_BLOOD_SOLDIER_7:
            if (c->CheckAttackTime(14))
            {
                Vector(1.f, 1.f, 1.f, Light);

                if (to != NULL)
                {
                    VectorCopy(to->Position, Position);
                }
                else
                {
                    VectorCopy(Hero->Object.Position, Position);
                }
                Position[2] += 150.f;
                CreateParticle(BITMAP_SHINY + 4, Position, o->Angle, Light, 1, 1.f);
                c->SetLastAttackEffectTime();
            }
            return true;

        case MONSTER_AEGIS_1:
        case MONSTER_AEGIS_2:
        case MONSTER_AEGIS_3:
        case MONSTER_AEGIS_4:
        case MONSTER_AEGIS_5:
        case MONSTER_AEGIS_6:
        case MONSTER_AEGIS_7:
            if (o->CurrentAction == MONSTER01_ATTACK2 && c->AttackTime == 14)
            {
                CreateEffect(MODEL_WATER_WAVE, o->Position, o->Angle, o->Light);
            }
            return true;

        case MONSTER_ROGUE_CENTURION_1:
        case MONSTER_ROGUE_CENTURION_2:
        case MONSTER_ROGUE_CENTURION_3:
        case MONSTER_ROGUE_CENTURION_4:
        case MONSTER_ROGUE_CENTURION_5:
        case MONSTER_ROGUE_CENTURION_6:
        case MONSTER_ROGUE_CENTURION_7:
            switch ((c->Skill))
            {
                case AT_SKILL_ENERGYBALL:
                    if (c->CheckAttackTime(14))
                    {
                        CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 1, o, -1, 0, 1);
                        c->SetLastAttackEffectTime();
                    }
                    break;

                default:
                    break;
            }
            return true;

        case MONSTER_NECRON_1:
        case MONSTER_NECRON_2:
        case MONSTER_NECRON_3:
        case MONSTER_NECRON_4:
        case MONSTER_NECRON_5:
        case MONSTER_NECRON_6:
        case MONSTER_NECRON_7:
            switch ((c->Skill))
            {
                case AT_SKILL_POISON:
                case AT_SKILL_POISON_STR:
                    if (c->CheckAttackTime(14))
                    {
                        vec3_t Light, Position;

                        Vector(0.8f, 0.5f, 0.1f, Light);

                        for (int i = 0; i < 3; ++i)
                        {
                            Position[0] = Hero->Object.Position[0] + (rand() % 200 - 100);
                            Position[1] = Hero->Object.Position[1] + (rand() % 200 - 100);
                            Position[2] = Hero->Object.Position[2];

                            CreateEffect(MODEL_FIRE, Position, o->Angle, Light, 7, NULL, 0);
                        }
                        c->SetLastAttackEffectTime();
                    }
                    break;

                case AT_SKILL_ENERGYBALL:
                    if (c->CheckAttackTime(14))
                    {
                        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
                        {
                            CHARACTER* tc = &CharactersClient[c->TargetCharacter];
                            OBJECT*    to = &tc->Object;

                            vec3_t Angle;
                            Vector(0.f, 0.f, 0.f, p);
                            VectorCopy(o->Angle, Angle);
                            b->TransformPosition(o->BoneTransform[60], p, Position, true);

                            CreateJoint(BITMAP_FLARE + 1, Position, to->Position, Angle, 6, to, 30.f, 50);
                            Angle[2] -= 30.f;
                            CreateJoint(BITMAP_FLARE + 1, Position, to->Position, Angle, 6, to, 30.f, 50);
                            Angle[2] += 15.f;
                            CreateJoint(BITMAP_FLARE + 1, Position, to->Position, Angle, 6, to, 30.f, 50);
                        }

                        c->SetLastAttackEffectTime();
                    }
                    break;
            }
            return true;

        case MONSTER_SCHRIKER_1:
        case MONSTER_SCHRIKER_2:
        case MONSTER_SCHRIKER_3:
        case MONSTER_SCHRIKER_4:
        case MONSTER_SCHRIKER_5:
        case MONSTER_SCHRIKER_6:
            if (o->CurrentAction == MONSTER01_ATTACK1 && c->AttackTime >= 13)
            {
                CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 5, o);
                CreateEffect(BITMAP_FLAME, o->Position, o->Angle, o->Light, 2, o);
                c->AttackTime = 15;
            }
            return true;

        case MONSTER_ILLUSION_OF_KUNDUN_1:
        case MONSTER_ILLUSION_OF_KUNDUN_2:
        case MONSTER_ILLUSION_OF_KUNDUN_3:
        case MONSTER_ILLUSION_OF_KUNDUN_4:
        case MONSTER_ILLUSION_OF_KUNDUN_5:
            switch ((c->Skill))
            {
                case AT_SKILL_FIRE_SLASH:
                case AT_SKILL_FIRE_SLASH_STR:
                    CreateMonsterSkill_ReduceDef(o, c->AttackTime, 13, 200.f);
                    break;

                case AT_SKILL_POISON:
                case AT_SKILL_POISON_STR:
                    CreateMonsterSkill_Poison(o, c->AttackTime, 13);
                    break;

                case AT_SKILL_MONSTER_SUMMON:
                    CreateMonsterSkill_Summon(o, c->AttackTime, 13);
                    break;

                case AT_SKILL_MONSTER_MAGIC_DEF:
                    if ((int)c->AttackTime >= 13)
                    {
                        g_CharacterRegisterBuff(o, eBuff_WizDefense);
                        c->AttackTime = 15;
                        PlayBuffer(SOUND_GREAT_SHIELD);
                    }
                    break;

                case AT_SKILL_MONSTER_PHY_DEF:
                    if ((int)c->AttackTime >= 13)
                    {
                        g_CharacterRegisterBuff(o, eBuff_Defense);
                        c->AttackTime = 15;
                        PlayBuffer(SOUND_GREAT_SHIELD);
                    }
                    break;

                default:
                    break;
            }

            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (c->CheckAttackTime(7))
                {
                    CreateEffect(MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 0, o, -1, 0, 0);
                    c->SetLastAttackEffectTime();
                }
                else if (c->CheckAttackTime(13))
                {
                    CreateEffect(MODEL_SKILL_INFERNO, o->Position, o->Angle, o->Light, 0, o);
                    CreateEffect(BITMAP_FLAME, o->Position, o->Angle, o->Light, 1, o);
                    c->SetLastAttackEffectTime();
                }
            }
            return true;
        case MONSTER_ILLUSION_OF_KUNDUN_7:
            switch ((c->Skill))
            {
                case AT_SKILL_FIRE_SLASH:
                case AT_SKILL_FIRE_SLASH_STR:
                    CreateMonsterSkill_ReduceDef(o, c->AttackTime, 13, 200.f);
                    break;

                case AT_SKILL_POISON:
                case AT_SKILL_POISON_STR:
                    CreateMonsterSkill_Poison(o, c->AttackTime, 13);
                    break;

                case AT_SKILL_MONSTER_SUMMON:
                    CreateMonsterSkill_Summon(o, c->AttackTime, 13);
                    break;

                case AT_SKILL_MONSTER_MAGIC_DEF:
                    if ((int)c->AttackTime >= 13)
                    {
                        g_CharacterRegisterBuff(o, eBuff_WizDefense);
                        c->AttackTime = 15;

                        PlayBuffer(SOUND_GREAT_SHIELD);
                    }
                    break;

                case AT_SKILL_MONSTER_PHY_DEF:
                    if ((int)c->AttackTime >= 13)
                    {
                        g_CharacterRegisterBuff(o, eBuff_Defense);
                        c->AttackTime = 15;

                        PlayBuffer(SOUND_GREAT_SHIELD);
                    }
                    break;

                default:
                    break;
            }
            return true;
    }
    return false;
}

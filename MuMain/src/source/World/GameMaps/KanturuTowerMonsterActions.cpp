// Purpose: Kanturu tower combat and Maya encounter state.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kanturu map hooks and encounter state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Render/Models/BoneManager.h"
#include "Core/Time/CTimCheck.h"
#include "Audio/DSPlaySound.h"
#include "World/MapInfra/MapManager.h"

#include "World/GameMaps/KanturuTowerState.h"

extern unsigned int WindowWidth;

CHARACTER* M39Kanturu3rd::CreateKanturu3rdMonster(int iType, int PosX, int PosY, int Key)
{
    if (!IsInKanturu3rd())
        return NULL;

    CHARACTER* c = NULL;

    switch (iType)
    {
        case MONSTER_NIGHTMARE: {
            OpenMonsterModel(MONSTER_MODEL_DARK_SKULL_SOLDIER_5);
            c = CreateCharacter(Key, MODEL_DARK_SKULL_SOLDIER_5, PosX, PosY);
            if (c == nullptr)
                break;  // #MG-38: CreateCharacter failed
            c->Object.Scale   = 1.6f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"Body_Bone1", 61);
            BoneManager::RegisterBone(c, L"Body_Bone2", 62);
            BoneManager::RegisterBone(c, L"Body_Bone3", 54);
            BoneManager::RegisterBone(c, L"Body_Bone4", 55);
            BoneManager::RegisterBone(c, L"Body_Bone5", 21);
            BoneManager::RegisterBone(c, L"Body_Bone6", 22);
            BoneManager::RegisterBone(c, L"Body_Bone7", 25);
            BoneManager::RegisterBone(c, L"Body_Bone8", 26);
            BoneManager::RegisterBone(c, L"Body_Bone9", 71);
            BoneManager::RegisterBone(c, L"Body_Bone10", 70);
            BoneManager::RegisterBone(c, L"Body_Bone11", 43);
            BoneManager::RegisterBone(c, L"Body_Bone12", 44);

            BoneManager::RegisterBone(c, L"LHand_Bone", 14);

            BoneManager::RegisterBone(c, L"Body_Bone13", 63);

            BoneManager::RegisterBone(c, L"Sword_Bone1", 39);
            BoneManager::RegisterBone(c, L"Sword_Bone2", 40);

            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 20, &c->Object,
                        10.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 21, &c->Object,
                        10.f);

            BoneManager::RegisterBone(c, L"Eye_Bone1", 9);
            BoneManager::RegisterBone(c, L"Eye_Bone2", 10);

            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 18, &c->Object,
                        10.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 19, &c->Object,
                        10.f);

            BoneManager::RegisterBone(c, L"Windmill_Bone1", 47);
        }
        break;
        case MONSTER_MAYA_HAND_LEFT: {
            OpenMonsterModel(MONSTER_MODEL_MAYA_HAND_LEFT);
            c = CreateCharacter(Key, MODEL_MAYA_HAND_LEFT, PosX, PosY);
            if (c == nullptr)
                break;  // #MG-38: CreateCharacter failed
            c->Object.Scale   = 2.28f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"L_Hand01", 7);
            BoneManager::RegisterBone(c, L"L_Hand02", 13);
            BoneManager::RegisterBone(c, L"L_Hand03", 19);
            BoneManager::RegisterBone(c, L"L_Hand04", 25);
            BoneManager::RegisterBone(c, L"L_Hand05", 31);

            BoneManager::RegisterBone(c, L"L_Hand11", 11);
            BoneManager::RegisterBone(c, L"L_Hand12", 17);
            BoneManager::RegisterBone(c, L"L_Hand13", 23);
            BoneManager::RegisterBone(c, L"L_Hand14", 29);
            BoneManager::RegisterBone(c, L"L_Hand15", 5);

            BoneManager::RegisterBone(c, L"L_Hand21", 12);
            BoneManager::RegisterBone(c, L"L_Hand22", 18);
            BoneManager::RegisterBone(c, L"L_Hand23", 24);
            BoneManager::RegisterBone(c, L"L_Hand24", 30);
            BoneManager::RegisterBone(c, L"L_Hand25", 6);

            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 18, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 19, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 20, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 21, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 27, &c->Object,
                        15.f);
        }
        break;
        case MONSTER_MAYA_HAND_RIGHT: {
            OpenMonsterModel(MONSTER_MODEL_MAYA_HAND_RIGHT);
            c = CreateCharacter(Key, MODEL_MAYA_HAND_RIGHT, PosX, PosY);
            if (c == nullptr)
                break;  // #MG-38: CreateCharacter failed
            c->Object.Scale   = 2.28f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"R_Hand01", 59);
            BoneManager::RegisterBone(c, L"R_Hand02", 48);
            BoneManager::RegisterBone(c, L"R_Hand03", 11);
            BoneManager::RegisterBone(c, L"R_Hand04", 37);
            BoneManager::RegisterBone(c, L"R_Hand05", 26);

            BoneManager::RegisterBone(c, L"R_Hand11", 54);
            BoneManager::RegisterBone(c, L"R_Hand12", 43);
            BoneManager::RegisterBone(c, L"R_Hand13", 32);
            BoneManager::RegisterBone(c, L"R_Hand14", 6);
            BoneManager::RegisterBone(c, L"R_Hand15", 21);

            BoneManager::RegisterBone(c, L"R_Hand21", 5);
            BoneManager::RegisterBone(c, L"R_Hand22", 53);
            BoneManager::RegisterBone(c, L"R_Hand23", 42);
            BoneManager::RegisterBone(c, L"R_Hand24", 20);
            BoneManager::RegisterBone(c, L"R_Hand25", 31);

            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 28, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 29, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 30, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 31, &c->Object,
                        15.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 33, &c->Object,
                        15.f);
        }
        break;
        case MONSTER_MAYA: {
            OpenMonsterModel(MONSTER_MODEL_MAYA);
            c = CreateCharacter(Key, MODEL_MAYA, PosX, PosY);
            if (c == nullptr)
                break;  // #MG-38: CreateCharacter failed
            c->Object.Scale      = 0.2f;
            c->Weapon[0].Type    = -1;
            c->Weapon[1].Type    = -1;
            c->Object.HiddenMesh = -2;
        }
        break;
    }

    return c;
}

bool M39Kanturu3rd::MoveKanturu3rdMonsterVisual(OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    vec3_t Position, Direction, Angle, Light;

    switch (o->Type)
    {
        case MODEL_DARK_SKULL_SOLDIER_5: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_KANTURU_3RD_NIGHTMARE_IDLE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_ATT1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_ATT2);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK3)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_ATT3);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK4)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_ATT4);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_KANTURU_3RD_NIGHTMARE_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_ATTACK3)
            {
                Vector(0.f, 0.f, (float)(rand() % 360), Angle);

                for (int i = 0; i < 2; i++)
                {
                    Position[0] = o->StartPosition[0] + rand() % 440 - 220;
                    Position[1] = o->StartPosition[1] + rand() % 440 - 220;
                    Position[2] = o->StartPosition[2];
                    CreateJoint(BITMAP_FLARE, Position, Position, Angle, 2, NULL, 40);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2 && (o->AnimationFrame >= 5.2f && o->AnimationFrame <= 5.8f))
            {
                float Matrix[3][4];
                Vector(0.0f, 0.0f, 0.0f, Angle);
                Vector(0.0f, -rand() % 20 - 40.0f, 0.0f, Direction);
                AngleMatrix(Angle, Matrix);
                VectorRotate(Direction, Matrix, Position);

                Vector(0.5f, 0.7f, 1.0f, Light);
                BoneManager::GetBonePosition(o, L"LHand_Bone", Position, Position);
                CreateEffect(MODEL_STORM2, Position, o->Angle, Light, 0);
                CreateEffect(BITMAP_BOSS_LASER, Position, o->Angle, Light, 2);
            }
            else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame >= 3.0f && rand_fps_check(1))
            {
                vec3_t Position;
                BoneManager::GetBonePosition(o, L"Body_Bone13", Position);
                CreateParticle(BITMAP_SMOKE + 3, Position, o->Angle, Light, 3, 1.5f);
                CreateParticle(BITMAP_SMOKE + 3, Position, o->Angle, Light, 3, 1.5f);

                vec3_t Angle;
                Vector((float)(rand() % 100) - 50.0f, (float)(rand() % 100) - 50.0f, (float)(rand() % 360), Angle);
                float Scale = (float)(rand() % 40) + 30.0f;
                CreateJoint(BITMAP_JOINT_SPIRIT2, Position, Position, Angle, 8, NULL, Scale, 0, 0);
            }
            else if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
        break;
        case MODEL_MAYA_HAND_LEFT: {
            vec3_t Pos;

            if (o->CurrentAction == MONSTER01_DIE &&
                g_Direction.m_CKanturu.m_iMayaState < KANTURU_MAYA_DIRECTION_MAYA3 && rand_fps_check(1))
            {
                o->BlendMesh = -2;
                Vector(0.0f, 0.0f, 0.0f, Position);
                Vector(0.4f, 0.6f, 1.0f, Light);

                for (int i = 0; i < 5; i++)
                {
                    b->TransformPosition(o->BoneTransform[rand() % 45], Position, Pos, true);
                    CreateParticle(BITMAP_WATERFALL_3, Pos, o->Angle, Light, 6, 2.f, o);
                }
            }
            else
                o->BlendMesh = -1;

            if (o->CurrentAction == MONSTER01_STOP2 &&
                g_Direction.m_CKanturu.m_iMayaState >= KANTURU_MAYA_DIRECTION_MAYA3 && rand_fps_check(1))
            {
                Vector(1.0f, 1.0f, 1.0f, Light);
                Vector(0.0f, -50.0f, 0.0f, Position);
                b->TransformPosition(o->BoneTransform[24], Position, Pos, true);
                CreateParticle(BITMAP_SMOKE + 3, Pos, o->Angle, Light, 3, 1.5f);
                CreateParticle(BITMAP_SMOKE + 3, Pos, o->Angle, Light, 4, 0.8f);
            }
        }
        break;
        case MODEL_MAYA_HAND_RIGHT: {
            vec3_t Pos;

            if (o->CurrentAction == MONSTER01_DIE &&
                g_Direction.m_CKanturu.m_iMayaState < KANTURU_MAYA_DIRECTION_MAYA3 && rand_fps_check(1))
            {
                o->BlendMesh = -2;
                Vector(0.0f, 0.0f, 0.0f, Position);
                Vector(0.4f, 0.6f, 1.0f, Light);

                for (int i = 0; i < 5; i++)
                {
                    b->TransformPosition(o->BoneTransform[rand() % 45], Position, Pos, true);
                    CreateParticle(BITMAP_WATERFALL_3, Pos, o->Angle, Light, 6, 2.f, o);
                }
            }
            else
                o->BlendMesh = -1;

            if (o->CurrentAction == MONSTER01_STOP2 &&
                g_Direction.m_CKanturu.m_iMayaState >= KANTURU_MAYA_DIRECTION_MAYA3 && rand_fps_check(1))
            {
                Vector(1.0f, 1.0f, 1.0f, Light);
                Vector(50.0f, 0.0f, 0.0f, Position);
                b->TransformPosition(o->BoneTransform[12], Position, Pos, true);
                CreateParticle(BITMAP_SMOKE + 3, Pos, o->Angle, Light, 3, 1.5f);
                CreateParticle(BITMAP_SMOKE + 3, Pos, o->Angle, Light, 4, 0.8f);
            }
        }
        break;
        case MODEL_MAYA: {
        }
        break;
        case MODEL_SMELTING_NPC: {
            o->Angle[2]    = 0.0f;
            o->Position[2] = -60.0f + sinf(WorldTime * 0.002f) * 5.8f;
        }
        break;
    }

    return false;
}

bool M39Kanturu3rd::AttackEffectKanturu3rdMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    vec3_t Light, Position, Direction, Angle;

    switch (c->MonsterIndex)
    {
        case MONSTER_DEATH_SPIRIT: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (c->CheckAttackTime(14))
                {
                    vec3_t vPos, vRelative, Light;
                    Vector(140.f, 0.f, -30.f, vRelative);
                    Vector(0.2f, 0.2f, 1.f, Light);
                    BoneManager::GetBonePosition(o, L"BLADE_L_HAND", vRelative, vPos);

                    CreateEffect(MODEL_BLADE_SKILL, vPos, o->Angle, Light, 0);

                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 2.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.8f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 2.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.8f);
                    c->SetLastAttackEffectTime();
                }
            }
        }
            return true;
        case MONSTER_NIGHTMARE: {
            if (o->CurrentAction == MONSTER01_ATTACK3 && c->AttackTime >= 14 && rand_fps_check(1))
            {
                Vector(0.3f, 0.2f, 0.1f, Light);
                CreateEffect(MODEL_SUMMON, o->Position, o->Angle, Light, 3);
            }
            else if (o->CurrentAction == MONSTER01_ATTACK4 && c->AttackTime >= 10 && rand_fps_check(1))
            {
                Vector(1.0f, 1.0f, 1.0f, Light);
                CreateInferno(o->Position);
                if (c->CheckAttackTime(10))
                {
                    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                    c->SetLastAttackEffectTime();
                }
                else if (c->CheckAttackTime(14))
                {
                    CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                    c->SetLastAttackEffectTime();
                }
            }
        }
            return true;
        case MONSTER_MAYA_HAND_LEFT: {
            if (o->CurrentAction == MONSTER01_ATTACK1 && c->CheckAttackTime(14))
            {
                CreateInferno(o->Position, 2);
                Vector(0.0f, 0.5f, 1.0f, Light);
                CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, Light, 7);

                PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK1);
                c->SetLastAttackEffectTime();
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2 && c->CheckAttackTime(14))
            {
                float Matrix[3][4];
                Vector(0.0f, 0.0f, 0.0f, Angle);
                Vector(0.0f, -160.0f, 0.0f, Direction);
                AngleMatrix(Angle, Matrix);
                VectorRotate(Direction, Matrix, Position);
                VectorAdd(o->Position, Position, Position);

                Vector(0.3f, 0.5f, 1.0f, Light);
                CreateEffect(MODEL_MAYAHANDSKILL, Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 1.0f);

                PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK2);
                c->SetLastAttackEffectTime();
            }
        }
            return true;
        case MONSTER_MAYA_HAND_RIGHT: {
            if (o->CurrentAction == MONSTER01_ATTACK1 && c->CheckAttackTime(14))
            {
                CreateInferno(o->Position, 3);
                Vector(1.0f, 0.5f, 0.0f, Light);
                CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, Light, 7);

                PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK1);
                c->SetLastAttackEffectTime();
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2 && c->CheckAttackTime(14))
            {
                float Matrix[3][4];
                Vector(0.0f, 0.0f, 0.0f, Angle);
                Vector(0.0f, -160.0f, 0.0f, Direction);
                AngleMatrix(Angle, Matrix);
                VectorRotate(Direction, Matrix, Position);
                VectorAdd(o->Position, Position, Position);

                Vector(1.0f, 0.6f, 0.4f, Light);
                CreateEffect(MODEL_MAYAHANDSKILL, Position, o->Angle, Light, 0, NULL, -1, 0, 0, 0, 1.0f);

                PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK2);
                c->SetLastAttackEffectTime();
            }
        }
            return true;
        case MONSTER_MAYA:
            return true;
    }

    return false;
}

bool M39Kanturu3rd::SetCurrentActionKanturu3rdMonster(CHARACTER* c, OBJECT* o)
{
    if (!IsInKanturu3rd())
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_NIGHTMARE:
        case MONSTER_MAYA_HAND_LEFT:
        case MONSTER_MAYA_HAND_RIGHT:
        case MONSTER_MAYA:
            return CheckMonsterSkill(c, o);
    }

    return false;
}

void M39Kanturu3rd::MayaSceneMayaAction(BYTE Skill)
{
    iMayaAction = Skill;

    switch (iMayaAction)
    {
        case 0:
            break;
        case 1:
            bMayaSkill2 = true;
            break;
    }
}

void M39Kanturu3rd::MayaAction(OBJECT* o, BMD* b)
{
    vec3_t Angle, Direction, Position, Pos, Light;

    if (g_Direction.m_CKanturu.GetMayaExplotion())
        iMayaAction = 2;

    switch (iMayaAction)
    {
        case 0: {
            float Matrix[3][4];

            Vector(0.0f, 0.0f, 0.0f, Angle);
            Vector(-200.0f + (rand() % 60 + 50.0f), 0.0f, 0.0f, Direction);
            AngleMatrix(Angle, Matrix);
            VectorRotate(Direction, Matrix, Position);

            Vector(0.2f, 0.2f, 0.4f, Light);
            b->TransformPosition(BoneTransform[34], Position, Pos, false);
            CreateEffect(MODEL_STORM3, Pos, o->Angle, Light);

            for (int i = 0; i < 100; i++)
            {
                Vector(1.0f, 1.0f, 1.0f, Light);
                Pos[0] = Hero->Object.Position[0] + (float)(rand() % 20 - 10) * 90.0f;
                Pos[1] = Hero->Object.Position[1] + (float)(rand() % 20 - 10) * 90.0f;
                Pos[2] = Hero->Object.Position[2] - (float)(rand() % 5) * 100.0f - 500.0f;
                CreateEffect(MODEL_STONE1 + rand() % 2, Pos, o->Angle, Light, 2);
            }
            iMayaAction = -1;

            PlayBuffer(SOUND_KANTURU_3RD_MAYA_STORM);
        }
        break;
        case 1: {
            if (bMayaSkill2)
            {
                if (iMayaSkill2_Counter == 0 || g_Time.GetTimeCheck(0, 1000))
                {
                    for (int i = 0; i < 10; i++)
                    {
                        Pos[0]      = Hero->Object.Position[0] + (float)(rand() % 20 - 10) * 80.0f + 500.0f;
                        Pos[1]      = Hero->Object.Position[1] + (float)(rand() % 20 - 10) * 80.0f;
                        Pos[2]      = Hero->Object.Position[2] + 300.0f + (float)(rand() % 10) * 100.0f;
                        float Scale = 5.0f + rand() % 10 / 3.0f;
                        int   index = MODEL_MAYASTONE1 + rand() % 3;
                        Vector(1.0f, 1.0f, 1.0f, Light);
                        CreateEffect(index, Pos, o->Angle, Light, 0, NULL, -1, 0, 0, 0, Scale);
                        CreateEffect(MODEL_MAYASTONEFIRE, Pos, o->Angle, Light, index, NULL, -1, 0, 0, 0, Scale);
                    }

                    iMayaSkill2_Counter++;
                }

                if (iMayaSkill2_Counter > 3)
                {
                    iMayaAction         = -1;
                    bMayaSkill2         = false;
                    iMayaSkill2_Counter = 0;
                }
            }
        }
        break;
        case 2: {
            if (g_Direction.m_CKanturu.GetMayaExplotion())
            {
                int Index[11] = {3, 5, 18, 19, 23, 25, 26, 27, 28, 29, 30};

                if (iMayaDie_Counter == 0)
                {
                    if (rand_fps_check(5))
                    {
                        for (int j = 0; j < 3; j++)
                        {
                            Vector(rand() % 20 - 10.0f, rand() % 20 - 10.0f, rand() % 20 - 10.0f, Position);
                            Vector(0.0f, 0.0f, 0.0f, Position);
                            Vector(1.0f, 1.0f, 1.0f, Light);
                            b->TransformPosition(BoneTransform[33 + rand() % 42], Position, Pos, false);
                            CreateParticle(BITMAP_EXPLOTION, Pos, o->Angle, Light, 1, (1.5f + rand() % 10 / 20.0f));
                        }
                    }

                    if (g_Time.GetTimeCheck(1, 1200))
                        iMayaDie_Counter++;

                    PlayBuffer(SOUND_KANTURU_3RD_MAYA_END);
                }
                else if (iMayaDie_Counter == 1 || iMayaDie_Counter == 3)
                {
                    Vector(0.0f, -100.0f, 0.0f, Position);
                    Vector(1.0f, 1.0f, 1.0f, Light);
                    b->TransformPosition(BoneTransform[11], Position, Pos, false);
                    CreateEffect(MODEL_MAYASTAR, Pos, o->Angle, Light);

                    Vector(0.0f, -0.0f, 0.0f, Position);
                    b->TransformPosition(BoneTransform[21], Position, Pos, false);
                    CreateEffect(MODEL_MAYASTAR, Pos, o->Angle, Light);

                    Vector(0.0f, -0.0f, 0.0f, Position);
                    b->TransformPosition(BoneTransform[24], Position, Pos, false);
                    CreateEffect(MODEL_MAYASTAR, Pos, o->Angle, Light);

                    iMayaDie_Counter++;
                }
                else if (iMayaDie_Counter >= 5)
                {
                    iMayaAction = -1;
                    g_Direction.m_CKanturu.SetMayaExplotion(false);
                    iMayaDie_Counter = 0;
                }
                else
                {
                    for (int i = 0; i < 3; i++)
                    {
                        Vector(1.0f, 1.0f, 1.0f, Light);
                        Vector(rand() % 100 - 50.0f, rand() % 100 - 50.0f, rand() % 100 - 50.0f, Position);
                        b->TransformPosition(BoneTransform[Index[rand() % 11]], Position, Pos, false);
                        CreateParticle(BITMAP_EXPLOTION, Pos, o->Angle, Light, 1,
                                       1.0f + (i * 1.5f) + rand() % 10 / 10.0f);

                        Vector(1.0f, 0.5f, 0.3f, Light);
                        Vector(rand() % 200 - 100.0f, rand() % 200 - 100.0f, rand() % 200 - 100.0f, Position);
                        b->TransformPosition(BoneTransform[Index[rand() % 11]], Position, Pos, false);
                        CreateParticle(BITMAP_SMOKE, Pos, o->Angle, Light, 47, 1.5f + rand() % 4);
                    }

                    if (g_Time.GetTimeCheck(2, 1200))
                        iMayaDie_Counter++;
                }
            }
        }
        break;
    }
}

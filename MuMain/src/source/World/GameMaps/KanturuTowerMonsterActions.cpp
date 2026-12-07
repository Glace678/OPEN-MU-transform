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

namespace
{
CHARACTER* CreateNightmareMonster(int posX, int posY, int key)
{
    OpenMonsterModel(MONSTER_MODEL_DARK_SKULL_SOLDIER_5);
    CHARACTER* c = CreateCharacter(key, MODEL_DARK_SKULL_SOLDIER_5, posX, posY);
    if (c == nullptr)
        return nullptr;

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

    CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 20, &c->Object, 10.f);
    CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 21, &c->Object, 10.f);

    BoneManager::RegisterBone(c, L"Eye_Bone1", 9);
    BoneManager::RegisterBone(c, L"Eye_Bone2", 10);

    CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 18, &c->Object, 10.f);
    CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 19, &c->Object, 10.f);

    BoneManager::RegisterBone(c, L"Windmill_Bone1", 47);
    return c;
}

CHARACTER* CreateMayaLeftHandMonster(int posX, int posY, int key)
{
    OpenMonsterModel(MONSTER_MODEL_MAYA_HAND_LEFT);
    CHARACTER* c = CreateCharacter(key, MODEL_MAYA_HAND_LEFT, posX, posY);
    if (c == nullptr)
        return nullptr;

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

    const int jointSubTypes[5] = {18, 19, 20, 21, 27};
    for (int subType : jointSubTypes)
    {
        CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, subType, &c->Object,
                    15.f);
    }
    return c;
}

CHARACTER* CreateMayaRightHandMonster(int posX, int posY, int key)
{
    OpenMonsterModel(MONSTER_MODEL_MAYA_HAND_RIGHT);
    CHARACTER* c = CreateCharacter(key, MODEL_MAYA_HAND_RIGHT, posX, posY);
    if (c == nullptr)
        return nullptr;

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

    const int jointSubTypes[5] = {28, 29, 30, 31, 33};
    for (int subType : jointSubTypes)
    {
        CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, subType, &c->Object,
                    15.f);
    }
    return c;
}

CHARACTER* CreateMayaBodyMonster(int posX, int posY, int key)
{
    OpenMonsterModel(MONSTER_MODEL_MAYA);
    CHARACTER* c = CreateCharacter(key, MODEL_MAYA, posX, posY);
    if (c == nullptr)
        return nullptr;

    c->Object.Scale      = 0.2f;
    c->Weapon[0].Type    = -1;
    c->Weapon[1].Type    = -1;
    c->Object.HiddenMesh = -2;
    return c;
}

void PlayOneShotSubTypeSound(OBJECT* o, ESound soundId)
{
    if (o->SubType == FALSE)
    {
        o->SubType = TRUE;
        PlayBuffer(soundId);
    }
}

void UpdateNightmareActionSound(OBJECT* o)
{
    if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
    {
        if (rand_fps_check(15))
            PlayBuffer(static_cast<ESound>(SOUND_KANTURU_3RD_NIGHTMARE_IDLE1 + rand() % 2));
    }
    else if (o->CurrentAction == MONSTER01_ATTACK1)
    {
        PlayOneShotSubTypeSound(o, SOUND_KANTURU_3RD_NIGHTMARE_ATT1);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayOneShotSubTypeSound(o, SOUND_KANTURU_3RD_NIGHTMARE_ATT2);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK3)
    {
        PlayOneShotSubTypeSound(o, SOUND_KANTURU_3RD_NIGHTMARE_ATT3);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK4)
    {
        PlayOneShotSubTypeSound(o, SOUND_KANTURU_3RD_NIGHTMARE_ATT4);
    }
    else if (o->CurrentAction == MONSTER01_DIE)
    {
        PlayOneShotSubTypeSound(o, SOUND_KANTURU_3RD_NIGHTMARE_DIE);
    }
}

void UpdateNightmareActionVisuals(OBJECT* o)
{
    vec3_t position, direction, angle;
    vec3_t light = {0.0f, 0.0f, 0.0f};

    if (o->CurrentAction == MONSTER01_ATTACK3)
    {
        Vector(0.f, 0.f, static_cast<float>(rand() % 360), angle);
        for (int i = 0; i < 2; i++)
        {
            position[0] = o->StartPosition[0] + rand() % 440 - 220;
            position[1] = o->StartPosition[1] + rand() % 440 - 220;
            position[2] = o->StartPosition[2];
            CreateJoint(BITMAP_FLARE, position, position, angle, 2, NULL, 40);
        }
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2 && (o->AnimationFrame >= 5.2f && o->AnimationFrame <= 5.8f))
    {
        float matrix[3][4];
        Vector(0.0f, 0.0f, 0.0f, angle);
        Vector(0.0f, -rand() % 20 - 40.0f, 0.0f, direction);
        AngleMatrix(angle, matrix);
        VectorRotate(direction, matrix, position);

        Vector(0.5f, 0.7f, 1.0f, light);
        BoneManager::GetBonePosition(o, L"LHand_Bone", position, position);
        CreateEffect(MODEL_STORM2, position, o->Angle, light, 0);
        CreateEffect(BITMAP_BOSS_LASER, position, o->Angle, light, 2);
    }
    else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame >= 3.0f && rand_fps_check(1))
    {
        BoneManager::GetBonePosition(o, L"Body_Bone13", position);
        CreateParticle(BITMAP_SMOKE + 3, position, o->Angle, light, 3, 1.5f);
        CreateParticle(BITMAP_SMOKE + 3, position, o->Angle, light, 3, 1.5f);

        Vector(static_cast<float>(rand() % 100) - 50.0f, static_cast<float>(rand() % 100) - 50.0f,
               static_cast<float>(rand() % 360), angle);
        const float scale = static_cast<float>(rand() % 40) + 30.0f;
        CreateJoint(BITMAP_JOINT_SPIRIT2, position, position, angle, 8, NULL, scale, 0, 0);
    }
    else if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
    {
        o->SubType = FALSE;
    }
}

void MoveMayaHandVisual(OBJECT* o, BMD* b, int stopSmokeBone, float smokeOffsetX, float smokeOffsetY)
{
    vec3_t position, worldPos, light;

    if (o->CurrentAction == MONSTER01_DIE && g_Direction.m_CKanturu.m_iMayaState < KANTURU_MAYA_DIRECTION_MAYA3 &&
        rand_fps_check(1))
    {
        o->BlendMesh = -2;
        Vector(0.0f, 0.0f, 0.0f, position);
        Vector(0.4f, 0.6f, 1.0f, light);

        for (int i = 0; i < 5; i++)
        {
            b->TransformPosition(o->BoneTransform[rand() % 45], position, worldPos, true);
            CreateParticle(BITMAP_WATERFALL_3, worldPos, o->Angle, light, 6, 2.f, o);
        }
    }
    else
    {
        o->BlendMesh = -1;
    }

    if (o->CurrentAction == MONSTER01_STOP2 && g_Direction.m_CKanturu.m_iMayaState >= KANTURU_MAYA_DIRECTION_MAYA3 &&
        rand_fps_check(1))
    {
        Vector(1.0f, 1.0f, 1.0f, light);
        Vector(smokeOffsetX, smokeOffsetY, 0.0f, position);
        b->TransformPosition(o->BoneTransform[stopSmokeBone], position, worldPos, true);
        CreateParticle(BITMAP_SMOKE + 3, worldPos, o->Angle, light, 3, 1.5f);
        CreateParticle(BITMAP_SMOKE + 3, worldPos, o->Angle, light, 4, 0.8f);
    }
}

void EmitDeathSpiritAttackEffect(CHARACTER* c, OBJECT* o)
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

void EmitNightmareAttackEffect(CHARACTER* c, OBJECT* o)
{
    vec3_t light;
    if (o->CurrentAction == MONSTER01_ATTACK3 && c->AttackTime >= 14 && rand_fps_check(1))
    {
        Vector(0.3f, 0.2f, 0.1f, light);
        CreateEffect(MODEL_SUMMON, o->Position, o->Angle, light, 3);
    }
    else if (o->CurrentAction == MONSTER01_ATTACK4 && c->AttackTime >= 10 && rand_fps_check(1))
    {
        Vector(1.0f, 1.0f, 1.0f, light);
        CreateInferno(o->Position);
        if (c->CheckAttackTime(10))
        {
            CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, light, 4, o);
            c->SetLastAttackEffectTime();
        }
        else if (c->CheckAttackTime(14))
        {
            CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, light, 4, o);
            c->SetLastAttackEffectTime();
        }
    }
}

void EmitMayaHandAttackEffect(CHARACTER* c, OBJECT* o, int infernoType, const vec3_t shockLight,
                              const vec3_t skillLight)
{
    vec3_t light;
    if (o->CurrentAction == MONSTER01_ATTACK1 && c->CheckAttackTime(14))
    {
        CreateInferno(o->Position, infernoType);
        VectorCopy(shockLight, light);
        CreateEffect(BITMAP_SHOCK_WAVE, o->Position, o->Angle, light, 7);

        PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK1);
        c->SetLastAttackEffectTime();
    }
    else if (o->CurrentAction == MONSTER01_ATTACK2 && c->CheckAttackTime(14))
    {
        float  matrix[3][4];
        vec3_t angle, direction, position;
        Vector(0.0f, 0.0f, 0.0f, angle);
        Vector(0.0f, -160.0f, 0.0f, direction);
        AngleMatrix(angle, matrix);
        VectorRotate(direction, matrix, position);
        VectorAdd(o->Position, position, position);

        VectorCopy(skillLight, light);
        CreateEffect(MODEL_MAYAHANDSKILL, position, o->Angle, light, 0, NULL, -1, 0, 0, 0, 1.0f);

        PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK2);
        c->SetLastAttackEffectTime();
    }
}

void RunMayaStormSkill(OBJECT* o, BMD* b)
{
    float  matrix[3][4];
    vec3_t angle, direction, position, worldPos, light;

    Vector(0.0f, 0.0f, 0.0f, angle);
    Vector(-200.0f + (rand() % 60 + 50.0f), 0.0f, 0.0f, direction);
    AngleMatrix(angle, matrix);
    VectorRotate(direction, matrix, position);

    Vector(0.2f, 0.2f, 0.4f, light);
    b->TransformPosition(BoneTransform[34], position, worldPos, false);
    CreateEffect(MODEL_STORM3, worldPos, o->Angle, light);

    for (int i = 0; i < 100; i++)
    {
        Vector(1.0f, 1.0f, 1.0f, light);
        worldPos[0] = Hero->Object.Position[0] + static_cast<float>(rand() % 20 - 10) * 90.0f;
        worldPos[1] = Hero->Object.Position[1] + static_cast<float>(rand() % 20 - 10) * 90.0f;
        worldPos[2] = Hero->Object.Position[2] - static_cast<float>(rand() % 5) * 100.0f - 500.0f;
        CreateEffect(MODEL_STONE1 + rand() % 2, worldPos, o->Angle, light, 2);
    }
    iMayaAction = -1;
    PlayBuffer(SOUND_KANTURU_3RD_MAYA_STORM);
}

void RunMayaStoneShowerSkill(OBJECT* o)
{
    if (!bMayaSkill2)
        return;

    if (iMayaSkill2_Counter == 0 || g_Time.GetTimeCheck(0, 1000))
    {
        vec3_t worldPos, light;
        for (int i = 0; i < 10; i++)
        {
            worldPos[0]       = Hero->Object.Position[0] + static_cast<float>(rand() % 20 - 10) * 80.0f + 500.0f;
            worldPos[1]       = Hero->Object.Position[1] + static_cast<float>(rand() % 20 - 10) * 80.0f;
            worldPos[2]       = Hero->Object.Position[2] + 300.0f + static_cast<float>(rand() % 10) * 100.0f;
            const float scale = 5.0f + rand() % 10 / 3.0f;
            const int   index = MODEL_MAYASTONE1 + rand() % 3;
            Vector(1.0f, 1.0f, 1.0f, light);
            CreateEffect(index, worldPos, o->Angle, light, 0, NULL, -1, 0, 0, 0, scale);
            CreateEffect(MODEL_MAYASTONEFIRE, worldPos, o->Angle, light, index, NULL, -1, 0, 0, 0, scale);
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

void EmitMayaInitialDieExplosions(OBJECT* o, BMD* b)
{
    if (rand_fps_check(5))
    {
        vec3_t position, worldPos, light;
        for (int j = 0; j < 3; j++)
        {
            Vector(rand() % 20 - 10.0f, rand() % 20 - 10.0f, rand() % 20 - 10.0f, position);
            Vector(0.0f, 0.0f, 0.0f, position);
            Vector(1.0f, 1.0f, 1.0f, light);
            b->TransformPosition(BoneTransform[33 + rand() % 42], position, worldPos, false);
            CreateParticle(BITMAP_EXPLOTION, worldPos, o->Angle, light, 1, (1.5f + rand() % 10 / 20.0f));
        }
    }

    if (g_Time.GetTimeCheck(1, 1200))
        iMayaDie_Counter++;

    PlayBuffer(SOUND_KANTURU_3RD_MAYA_END);
}

void EmitMayaStarBurst(OBJECT* o, BMD* b)
{
    vec3_t position, worldPos, light;
    Vector(0.0f, -100.0f, 0.0f, position);
    Vector(1.0f, 1.0f, 1.0f, light);
    b->TransformPosition(BoneTransform[11], position, worldPos, false);
    CreateEffect(MODEL_MAYASTAR, worldPos, o->Angle, light);

    Vector(0.0f, -0.0f, 0.0f, position);
    b->TransformPosition(BoneTransform[21], position, worldPos, false);
    CreateEffect(MODEL_MAYASTAR, worldPos, o->Angle, light);

    Vector(0.0f, -0.0f, 0.0f, position);
    b->TransformPosition(BoneTransform[24], position, worldPos, false);
    CreateEffect(MODEL_MAYASTAR, worldPos, o->Angle, light);

    iMayaDie_Counter++;
}

void EmitMayaCollapseDebris(OBJECT* o, BMD* b)
{
    const int boneTable[11] = {3, 5, 18, 19, 23, 25, 26, 27, 28, 29, 30};
    vec3_t    position, worldPos, light;

    for (int i = 0; i < 3; i++)
    {
        Vector(1.0f, 1.0f, 1.0f, light);
        Vector(rand() % 100 - 50.0f, rand() % 100 - 50.0f, rand() % 100 - 50.0f, position);
        b->TransformPosition(BoneTransform[boneTable[rand() % 11]], position, worldPos, false);
        CreateParticle(BITMAP_EXPLOTION, worldPos, o->Angle, light, 1, 1.0f + (i * 1.5f) + rand() % 10 / 10.0f);

        Vector(1.0f, 0.5f, 0.3f, light);
        Vector(rand() % 200 - 100.0f, rand() % 200 - 100.0f, rand() % 200 - 100.0f, position);
        b->TransformPosition(BoneTransform[boneTable[rand() % 11]], position, worldPos, false);
        CreateParticle(BITMAP_SMOKE, worldPos, o->Angle, light, 47, 1.5f + rand() % 4);
    }

    if (g_Time.GetTimeCheck(2, 1200))
        iMayaDie_Counter++;
}

void RunMayaExplosionSequence(OBJECT* o, BMD* b)
{
    if (!g_Direction.m_CKanturu.GetMayaExplotion())
        return;

    if (iMayaDie_Counter == 0)
    {
        EmitMayaInitialDieExplosions(o, b);
    }
    else if (iMayaDie_Counter == 1 || iMayaDie_Counter == 3)
    {
        EmitMayaStarBurst(o, b);
    }
    else if (iMayaDie_Counter >= 5)
    {
        iMayaAction = -1;
        g_Direction.m_CKanturu.SetMayaExplotion(false);
        iMayaDie_Counter = 0;
    }
    else
    {
        EmitMayaCollapseDebris(o, b);
    }
}
}  // namespace

CHARACTER* M39Kanturu3rd::CreateKanturu3rdMonster(int iType, int PosX, int PosY, int Key)
{
    if (!IsInKanturu3rd())
        return NULL;

    switch (iType)
    {
        case MONSTER_NIGHTMARE:
            return CreateNightmareMonster(PosX, PosY, Key);
        case MONSTER_MAYA_HAND_LEFT:
            return CreateMayaLeftHandMonster(PosX, PosY, Key);
        case MONSTER_MAYA_HAND_RIGHT:
            return CreateMayaRightHandMonster(PosX, PosY, Key);
        case MONSTER_MAYA:
            return CreateMayaBodyMonster(PosX, PosY, Key);
    }

    return NULL;
}

bool M39Kanturu3rd::MoveKanturu3rdMonsterVisual(OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    switch (o->Type)
    {
        case MODEL_DARK_SKULL_SOLDIER_5:
            UpdateNightmareActionSound(o);
            UpdateNightmareActionVisuals(o);
            break;
        case MODEL_MAYA_HAND_LEFT:
            MoveMayaHandVisual(o, b, 24, 0.0f, -50.0f);
            break;
        case MODEL_MAYA_HAND_RIGHT:
            MoveMayaHandVisual(o, b, 12, 50.0f, 0.0f);
            break;
        case MODEL_MAYA:
            break;
        case MODEL_SMELTING_NPC:
            o->Angle[2]    = 0.0f;
            o->Position[2] = -60.0f + sinf(WorldTime * 0.002f) * 5.8f;
            break;
    }

    return false;
}

bool M39Kanturu3rd::AttackEffectKanturu3rdMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsInKanturu3rd())
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_DEATH_SPIRIT:
            EmitDeathSpiritAttackEffect(c, o);
            return true;
        case MONSTER_NIGHTMARE:
            EmitNightmareAttackEffect(c, o);
            return true;
        case MONSTER_MAYA_HAND_LEFT: {
            const vec3_t shockLight = {0.0f, 0.5f, 1.0f};
            const vec3_t skillLight = {0.3f, 0.5f, 1.0f};
            EmitMayaHandAttackEffect(c, o, 2, shockLight, skillLight);
            return true;
        }
        case MONSTER_MAYA_HAND_RIGHT: {
            const vec3_t shockLight = {1.0f, 0.5f, 0.0f};
            const vec3_t skillLight = {1.0f, 0.6f, 0.4f};
            EmitMayaHandAttackEffect(c, o, 3, shockLight, skillLight);
            return true;
        }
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
    if (g_Direction.m_CKanturu.GetMayaExplotion())
        iMayaAction = 2;

    switch (iMayaAction)
    {
        case 0:
            RunMayaStormSkill(o, b);
            break;
        case 1:
            RunMayaStoneShowerSkill(o);
            break;
        case 2:
            RunMayaExplosionSequence(o, b);
            break;
    }
}

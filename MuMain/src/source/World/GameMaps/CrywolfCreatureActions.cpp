// Purpose: Crywolf creature creation, motion, and attacks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Crywolf encounter state, visuals and legacy client entry points.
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
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "I18N/All.h"

extern void MonsterMoveSandSmoke(OBJECT* o);
extern void MonsterDieSandSmoke(OBJECT* o);
#include "UI/Legacy/UIControls.h"
#include "World/GameMaps/CrywolfState.h"

namespace
{
CHARACTER* SpawnCrywolfMonsterBase(
    int key, EMonsterModelType openModel, int characterModel, int posX, int posY, float scale)
{
    OpenMonsterModel(openModel);
    CHARACTER* character = CreateCharacter(key, characterModel, posX, posY);
    if (!character)
    {
        return NULL;
    }
    character->Object.Scale   = scale;
    character->Weapon[0].Type = -1;
    character->Weapon[1].Type = -1;
    return character;
}

CHARACTER* CreateCrywolfScoutOrWerewolf(int monsterType, int posX, int posY, int key)
{
    CHARACTER* character = NULL;
    switch (monsterType)
    {
        case MONSTER_HAMMER_SCOUT:
            return SpawnCrywolfMonsterBase(key, MONSTER_MODEL_SCOUT, MODEL_SCOUT, posX, posY, 1.2f);

        case MONSTER_LANCE_SCOUT:
            return SpawnCrywolfMonsterBase(key, MONSTER_MODEL_SOLAM, MODEL_SOLAM, posX, posY, 1.2f);

        case MONSTER_BOW_SCOUT:
            character = SpawnCrywolfMonsterBase(key, MONSTER_MODEL_VALAM, MODEL_VALAM, posX, posY, 1.2f);
            if (character)
            {
                BoneManager::RegisterBone(character, L"Monster96_Top", 27);
                BoneManager::RegisterBone(character, L"Monster96_Center", 28);
                BoneManager::RegisterBone(character, L"Monster96_Bottom", 29);
            }
            return character;

        case MONSTER_WEREWOLF:
            character = SpawnCrywolfMonsterBase(
                key, MONSTER_MODEL_WEREWOLF_HERO, MODEL_WEREWOLF_HERO, posX, posY, 1.25f);
            if (character)
            {
                character->Object.SubType = 0;
                BoneManager::RegisterBone(character, L"Monster95_Head", 6);
            }
            return character;

        case MONSTER_SCOUTHERO:
            return SpawnCrywolfMonsterBase(key, MONSTER_MODEL_SCOUT, MODEL_SCOUT, posX, posY, 1.6f);

        case MONSTER_WEREWOLFHERO:
            character = SpawnCrywolfMonsterBase(
                key, MONSTER_MODEL_WEREWOLF_HERO, MODEL_WEREWOLF_HERO, posX, posY, 1.65f);
            if (character)
            {
                character->Object.SubType = 1;
                BoneManager::RegisterBone(character, L"Monster95_Head", 6);
            }
            return character;

        default:
            return NULL;
    }
}

CHARACTER* CreateCrywolfCommanderOrSiegeUnit(int monsterType, int posX, int posY, int key)
{
    CHARACTER* character = NULL;
    switch (monsterType)
    {
        case MONSTER_VALAM:
        case MONSTER_BALRAM:
            return SpawnCrywolfMonsterBase(key, MONSTER_MODEL_BALRAM, MODEL_BALRAM, posX, posY, 1.25f);

        case MONSTER_SOLAM:
        case MONSTER_SORAM:
            return SpawnCrywolfMonsterBase(key, MONSTER_MODEL_SORAM, MODEL_SORAM, posX, posY, 1.3f);

        case MONSTER_BALGASS:
            character = SpawnCrywolfMonsterBase(key, MONSTER_MODEL_BALGASS, MODEL_BALGASS, posX, posY, 2.f);
            if (character)
            {
                CreateJoint(
                    BITMAP_JOINT_ENERGY, character->Object.Position, character->Object.Position,
                    character->Object.Angle, 2, &character->Object, 30.f);
                CreateJoint(
                    BITMAP_JOINT_ENERGY, character->Object.Position, character->Object.Position,
                    character->Object.Angle, 3, &character->Object, 30.f);
            }
            return character;

        case MONSTER_DEATH_SPIRIT:
            character = SpawnCrywolfMonsterBase(
                key, MONSTER_MODEL_DEATH_SPIRIT, MODEL_DEATH_SPIRIT, posX, posY, 1.25f);
            if (character)
            {
                BoneManager::RegisterBone(character, L"Monster94_zx", 27);
                BoneManager::RegisterBone(character, L"Monster94_zx01", 28);
            }
            return character;

        case MONSTER_DARK_ELF:
        case MONSTER_DARKELF:
            character = SpawnCrywolfMonsterBase(key, MONSTER_MODEL_DARK_ELF_1, MODEL_DARK_ELF_1, posX, posY, 1.5f);
            if (character)
            {
                BoneManager::RegisterBone(character, L"Left_Hand", 17);
            }
            return character;

        case MONSTER_BALLISTA:
            OpenMonsterModel(MONSTER_MODEL_BALLISTA);
            character = CreateCharacter(key, MODEL_BALLISTA, posX, posY, 180);
            if (character)
            {
                character->Object.Scale   = 1.0f;
                character->Weapon[0].Type = -1;
                character->Weapon[1].Type = -1;
                if (posX == 62 || posX == 183)
                {
                    character->Object.Angle[2] = 90.0f;
                }
            }
            return character;

        default:
            return NULL;
    }
}

void EmitCrywolfWalkSmoke(OBJECT* object, vec3_t light)
{
    if ((object->CurrentAction == MONSTER01_WALK || object->CurrentAction == MONSTER01_RUN) && rand_fps_check(10))
    {
        CreateParticle(BITMAP_SMOKE + 1, object->Position, object->Angle, light);
    }
}

void UpdateScoutVisual(OBJECT* object, BMD* model)
{
    const float actionSpeed    = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float animationFrame = object->AnimationFrame - actionSpeed;
    model->Animation(
        BoneTransform, animationFrame, object->PriorAnimationFrame,
        object->PriorAction, object->Angle, object->HeadAngle);

    vec3_t light;
    Vector(1.f, 1.f, 1.f, light);
    if (object->CurrentAction == MONSTER01_ATTACK2)
    {
        if (object->AnimationFrame >= 5.5f && object->AnimationFrame < (5.5f + actionSpeed))
        {
            vec3_t endPos0;
            vec3_t endPos1;
            vec3_t endRelative;
            Vector(0.f, 0.f, 0.f, endRelative);
            model->TransformPosition(BoneTransform[24], endRelative, endPos0, false);
            model->TransformPosition(BoneTransform[16], endRelative, endPos1, false);
            Vector(1.f, 1.f, 1.f, light);

            for (int i = 0; i < 6; i++)
            {
                CreateEffectFpsChecked(MODEL_STONE2, endPos0, object->Angle, object->Light);
                CreateEffectFpsChecked(MODEL_STONE2, endPos1, object->Angle, object->Light);
            }
        }
        return;
    }

    EmitCrywolfWalkSmoke(object, light);
}

void UpdateSoramVisual(OBJECT* object, BMD* model)
{
    const float actionSpeed = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    vec3_t light;
    Vector(1.f, 1.f, 1.f, light);

    if (object->CurrentAction == MONSTER01_ATTACK1)
    {
        if (object->AnimationFrame >= 6.5f && object->AnimationFrame < (6.5f + actionSpeed) && rand_fps_check(1))
        {
            vec3_t endPos;
            vec3_t endRelative;
            Vector(0.0f, 0.0f, 0.0f, endRelative);
            model->TransformPosition(object->BoneTransform[27], endRelative, endPos, true);
            CreateEffect(BITMAP_CRATER, endPos, object->Angle, object->Light, 2);
            CreateParticle(BITMAP_BLUE_BLUR, endPos, object->Angle, light, 1);
            CreateParticle(BITMAP_BLUE_BLUR, endPos, object->Angle, light, 1);
            Vector(1.0f, 0.6f, 0.4f, light);
            for (int wave = 0; wave < 5; ++wave)
            {
                CreateEffect(BITMAP_SHOCK_WAVE, endPos, object->Angle, light, 8);
            }
            for (int stone = 0; stone < 4; stone++)
            {
                CreateEffect(MODEL_BIG_STONE1, endPos, object->Angle, object->Light, 10);
                CreateEffect(MODEL_STONE2, endPos, object->Angle, object->Light);
            }
        }
        return;
    }

    EmitCrywolfWalkSmoke(object, light);
}

void UpdateBalgassVisual(OBJECT* object, BMD* model)
{
    MoveEye(object, model, 9, 10);
    const float actionSpeed    = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float animationFrame = object->AnimationFrame - actionSpeed;
    model->Animation(
        BoneTransform, animationFrame, object->PriorAnimationFrame,
        object->PriorAction, object->Angle, object->HeadAngle);

    vec3_t light;
    if (object->CurrentAction == MONSTER01_ATTACK2)
    {
        if (object->AnimationFrame >= 7.5f && object->AnimationFrame < (7.5f + actionSpeed) && rand_fps_check(1))
        {
            vec3_t endPos;
            vec3_t endRelative;
            Vector(0.f, 0.f, 0.f, endRelative);
            model->TransformPosition(BoneTransform[33], endRelative, endPos, false);
            Vector(1.f, 1.f, 1.f, light);
            CreateEffect(BITMAP_CRATER, endPos, object->Angle, object->Light, 2);
            CreateParticle(BITMAP_EXPLOTION, endPos, object->Angle, light, 2);
            for (int i = 0; i < 6; i++)
            {
                CreateEffect(MODEL_BIG_STONE1, endPos, object->Angle, object->Light, 10);
            }
        }
        return;
    }

    EmitCrywolfWalkSmoke(object, light);
}

void UpdateDarkElfIntroVisual(OBJECT* object, BMD* model)
{
    if (m_CrywolfState != CRYWOLF_STATE_START || !Dark_Elf_Check)
    {
        return;
    }

    Dark_Elf_Check = false;

    vec3_t light;
    vec3_t endPos;
    vec3_t endRelative;
    Vector(1.f, 0.2f, 0.2f, light);
    Vector(0.0f, 0.0f, 0.0f, endRelative);
    model->TransformPosition(object->BoneTransform[27], endRelative, endPos, true);
    CreateEffect(BITMAP_CRATER, endPos, object->Angle, object->Light, 2);
    CreateParticle(BITMAP_BLUE_BLUR, endPos, object->Angle, light, 1);
    CreateParticle(BITMAP_BLUE_BLUR, endPos, object->Angle, light, 1);
    Vector(1.0f, 0.2f, 0.2f, light);
    for (int wave = 0; wave < 5; ++wave)
    {
        CreateEffect(BITMAP_SHOCK_WAVE, endPos, object->Angle, light, 8);
    }
}

void UpdateWerewolfHeroVisual(OBJECT* object, BMD* model)
{
    vec3_t position;
    vec3_t light;
    if (object->CurrentAction != MONSTER01_DIE)
    {
        Vector(0.9f, 0.2f, 0.1f, light);
        BoneManager::GetBonePosition(object, L"Monster95_Head", position);
        CreateSprite(BITMAP_LIGHT, position, 3.5f, light, object);
    }

    const float actionSpeed = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    Vector(1.f, 1.f, 1.f, light);

    if (object->CurrentAction == MONSTER01_ATTACK1)
    {
        if (object->AnimationFrame >= 2.5f && object->AnimationFrame < (2.5f + actionSpeed) && rand_fps_check(1))
        {
            vec3_t endPos;
            vec3_t endRelative;
            Vector(0.0f, 0.0f, 100.0f, endRelative);
            model->TransformPosition(object->BoneTransform[20], endRelative, endPos, true);
            if (object->Scale > 1.25f)
            {
                CreateEffect(MODEL_SKILL_FURY_STRIKE, endPos, object->Angle, light, 1, object, -1, 0, 1);
            }
        }
        return;
    }

    EmitCrywolfWalkSmoke(object, light);
}

void UpdateSolamVisual(OBJECT* object)
{
    if (object->CurrentAction != MONSTER01_ATTACK2
        || object->AnimationFrame < 4.0f || object->AnimationFrame > 6.0f)
    {
        return;
    }

    vec3_t position;
    vec3_t light;
    float  rotationMatrix[3][4];
    AngleMatrix(object->Angle, rotationMatrix);
    VectorRotate(object->Direction, rotationMatrix, position);
    Vector(1.f, 0.0f, 0.5f, light);
    CreateEffectFpsChecked(MODEL_PIERCING2, object->Position, object->Angle, light, 1);
}

void UpdateValamVisual(OBJECT* object)
{
    vec3_t      position;
    vec3_t      light;
    const float rotation   = (float)(rand() % 360);
    const float luminosity = sinf(WorldTime * 0.0012f) * 0.8f + 1.3f;

    float scalePercent = 1.f;
    if (object->CurrentAction == MONSTER01_ATTACK1 || object->CurrentAction == MONSTER01_ATTACK2)
    {
        scalePercent = 0.5f;
    }

    BoneManager::GetBonePosition(object, L"Monster96_Center", position);
    Vector(luminosity * 0.f, luminosity * 0.5f, luminosity * 0.1f, light);
    CreateSprite(BITMAP_LIGHT, position, scalePercent, light, object);

    Vector(0.5f, 0.5f, 0.5f, light);
    const float shinyScale = 0.5f * scalePercent;

    BoneManager::GetBonePosition(object, L"Monster96_Top", position);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, rotation);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, 360.f - rotation);

    BoneManager::GetBonePosition(object, L"Monster96_Bottom", position);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, rotation);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, 360.f - rotation);
}

bool UpdateBallistaVisual(OBJECT* object)
{
    if (m_CrywolfState != CRYWOLF_STATE_START)
    {
        return false;
    }

    if (rand_fps_check(100))
    {
        SetAction(object, MONSTER01_ATTACK1);
        object->Timer = 1;
    }

    if (object->CurrentAction == MONSTER01_ATTACK1 && object->Timer == 1 && object->AnimationFrame >= 5.0f)
    {
        CreateEffect(MODEL_ARROW_TANKER, object->Position, object->Angle, object->Light, 1, object, object->PKKey);
        object->Timer = 0;
        return true;
    }
    return false;
}

void TriggerTantallosAttackEffect(CHARACTER* character, OBJECT* object)
{
    if (character->CheckAttackTime(1))
    {
        CreateInferno(object->Position);
        character->SetLastAttackEffectTime();
    }
    if (!character->CheckAttackTime(14))
    {
        return;
    }

    if (character->MonsterIndex == MONSTER_ZAIKAN && character->Skill == AT_SKILL_BOSS)
    {
        vec3_t angle;
        for (int i = 0; i < 18; i++)
        {
            VectorCopy(object->Angle, angle);
            angle[2] += i * 20.f;
            CreateEffect(MODEL_STAFF_OF_DESTRUCTION, object->Position, angle, object->Light);
        }
    }
    character->SetLastAttackEffectTime();
}

void TriggerBeamKnightAttackEffect(CHARACTER* character, OBJECT* object, BMD* model, OBJECT* targetObject)
{
    vec3_t origin;
    vec3_t position;
    vec3_t angle;
    Vector(0.f, 0.f, 0.f, origin);

    for (int i = 0; i < 6; i++)
    {
        int handIndex = 0;
        if (i >= 3)
        {
            handIndex = 1;
        }
        model->TransformPosition(
            object->BoneTransform[character->Weapon[handIndex].LinkBone], origin, position, true);
        Vector(0.f, 0.f, (float)(rand() % 360), angle);

        if (targetObject != NULL)
        {
            CreateJointFpsChecked(
                BITMAP_JOINT_THUNDER, position, targetObject->Position, angle, 2, targetObject, 50.f);
            CreateJointFpsChecked(
                BITMAP_JOINT_THUNDER, position, targetObject->Position, angle, 2, targetObject, 10.f);
        }
    }

    if (character->CheckAttackTime(1))
    {
        PlayBuffer(SOUND_EVIL);
        character->SetLastAttackEffectTime();
    }

    for (int i = 0; i < 4; i++)
    {
        int handIndex = 0;
        if (i >= 2)
        {
            handIndex = 1;
        }
        model->TransformPosition(
            object->BoneTransform[character->Weapon[handIndex].LinkBone], origin, position, true);
        Vector(0.f, 0.f, (float)(rand() % 360), angle);
        if (targetObject != NULL)
        {
            CreateJointFpsChecked(
                BITMAP_JOINT_LASER + 1, position, targetObject->Position, angle, 0, targetObject, 50.f);
        }
        CreateParticleFpsChecked(BITMAP_FIRE, position, object->Angle, object->Light);
    }
}
}

CHARACTER* M34CryWolf1st::CreateCryWolf1stMonster(int iType, int PosX, int PosY, int Key)
{
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return NULL;

    switch (iType)
    {
        case MONSTER_HAMMER_SCOUT:
        case MONSTER_LANCE_SCOUT:
        case MONSTER_BOW_SCOUT:
        case MONSTER_WEREWOLF:
        case MONSTER_SCOUTHERO:
        case MONSTER_WEREWOLFHERO:
            return CreateCrywolfScoutOrWerewolf(iType, PosX, PosY, Key);

        case MONSTER_VALAM:
        case MONSTER_BALRAM:
        case MONSTER_SOLAM:
        case MONSTER_SORAM:
        case MONSTER_BALGASS:
        case MONSTER_DEATH_SPIRIT:
        case MONSTER_DARK_ELF:
        case MONSTER_DARKELF:
        case MONSTER_BALLISTA:
            return CreateCrywolfCommanderOrSiegeUnit(iType, PosX, PosY, Key);

        default:
            return NULL;
    }
}

bool M34CryWolf1st::MoveCryWolf1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_SCOUT:
            UpdateScoutVisual(o, b);
            break;

        case MODEL_SORAM:
            UpdateSoramVisual(o, b);
            break;

        case MODEL_BALGASS:
            UpdateBalgassVisual(o, b);
            break;

        case MODEL_BALRAM:
        case MODEL_DEATH_SPIRIT: {
            vec3_t redSmokeLight;
            Vector(0.9f, 0.2f, 0.1f, redSmokeLight);
            EmitCrywolfWalkSmoke(o, redSmokeLight);
            break;
        }

        case MODEL_DARK_ELF_1:
            UpdateDarkElfIntroVisual(o, b);
            break;

        case MODEL_WEREWOLF_HERO:
            UpdateWerewolfHeroVisual(o, b);
            break;

        case MODEL_SOLAM:
            UpdateSolamVisual(o);
            break;

        case MODEL_VALAM:
            UpdateValamVisual(o);
            break;

        case MODEL_BALLISTA:
            return UpdateBallistaVisual(o);
    }
    return false;
}

bool M34CryWolf1st::AttackEffectCryWolf1stMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    OBJECT* to = NULL;
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return false;

    switch (o->Type)
    {
        case MODEL_VALAM:
            if (c->CheckAttackTime(14))
            {
                CreateEffect(MODEL_ARROW_NATURE, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                c->SetLastAttackEffectTime();
                return true;
            }
            break;

        case MODEL_BALRAM:
            if (c->CheckAttackTime(14))
            {
                CreateEffect(MODEL_ARROW_HOLY, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                c->SetLastAttackEffectTime();
                return true;
            }
            break;

        case MODEL_TANTALLOS:
            TriggerTantallosAttackEffect(c, o);
            break;

        case MODEL_BEAM_KNIGHT:
            TriggerBeamKnightAttackEffect(c, o, b, to);
            break;

        case MODEL_BALLISTA:
            if (c->CheckAttackTime(15))
            {
                CreateEffect(MODEL_ARROW_TANKER, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                c->SetLastAttackEffectTime();
                return true;
            }
            break;
    }
    return false;
}

bool M34CryWolf1st::SetCurrentActionCrywolfMonster(CHARACTER* c, OBJECT* o)
{
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_DARK_ELF:
        case MONSTER_DARKELF:
        case MONSTER_BALRAM:
        case MONSTER_DEATH_SPIRIT:
        case MONSTER_SORAM:
        case MONSTER_BALGASS:
            return CheckMonsterSkill(c, o);
    }
    return false;
}

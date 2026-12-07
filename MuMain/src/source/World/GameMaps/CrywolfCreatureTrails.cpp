// Purpose: Crywolf creature weapon blur submission.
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
void EmitSoramAttackBlur(OBJECT* object, BMD* model)
{
    if (object->CurrentAction != MONSTER01_ATTACK2)
    {
        return;
    }

    vec3_t light;
    vec3_t endRelative;
    vec3_t endPos;
    vec3_t offsetLocal;
    vec3_t rotatedOffset;
    vec3_t worldOffset;
    vec3_t sparkAngle;
    vec3_t savedAngle;
    float  rotationMatrix[3][4];
    Vector(1.0f, 1.0f, 1.0f, light);

    const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame = actionSpeed / 10.f;
    float       frameCursor   = object->AnimationFrame - actionSpeed;
    VectorCopy(object->Angle, savedAngle);
    for (int i = 0; i < 10; i++)
    {
        model->Animation(
            BoneTransform, frameCursor, object->PriorAnimationFrame,
            object->PriorAction, object->Angle, object->HeadAngle);
        Vector(0.f, 100.f, -150.f, endRelative);
        model->TransformPosition(BoneTransform[16], endRelative, endPos, false);

        if (object->AnimationFrame > 5.0f && object->AnimationFrame < 7.0f)
        {
            CreateParticle(BITMAP_FIRE, endPos, object->Angle, light);
        }

        Vector(0.f, -150.f, 0.f, offsetLocal);
        AngleMatrix(object->Angle, rotationMatrix);
        VectorRotate(offsetLocal, rotationMatrix, rotatedOffset);
        VectorAdd(rotatedOffset, object->Position, worldOffset);
        object->Angle[2] -= 18;
        Vector((float)(rand() % 60 + 60 - 90), 0.f, (float)(rand() % 30 + 90), sparkAngle);
        VectorAdd(sparkAngle, object->Angle, sparkAngle);
        VectorCopy(worldOffset, rotatedOffset);
        frameCursor += speedPerFrame;
    }
    VectorCopy(savedAngle, object->Angle);
}

void EmitScoutAttackBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (object->CurrentAction != MONSTER01_ATTACK1)
    {
        return;
    }

    vec3_t light;
    vec3_t startPos;
    vec3_t startRelative;
    vec3_t endPos;
    vec3_t endRelative;
    Vector(1.0f, 1.0f, 1.0f, light);

    const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame = actionSpeed / 10.f;
    float       frameCursor   = object->AnimationFrame - actionSpeed;
    for (int i = 0; i < 10; i++)
    {
        model->Animation(
            BoneTransform, frameCursor, object->PriorAnimationFrame,
            object->PriorAction, object->Angle, object->HeadAngle);
        Vector(20.f, 0.f, 0.f, startRelative);
        Vector(60.f, 0.f, 0.f, endRelative);

        model->TransformPosition(BoneTransform[12], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[16], endRelative, endPos, false);
        CreateBlur(character, startPos, endPos, light, 3, true, 23);

        model->TransformPosition(BoneTransform[20], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[24], endRelative, endPos, false);
        CreateBlur(character, startPos, endPos, light, 3, true, 24);
        frameCursor += speedPerFrame;
    }
}

void EmitBalgassAttackBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (object->CurrentAction != MONSTER01_ATTACK1)
    {
        return;
    }

    vec3_t light;
    vec3_t startPos;
    vec3_t startRelative;
    vec3_t endPos;
    vec3_t endRelative;
    vec3_t savedAngle;
    Vector(1.f, 1.f, 1.f, light);

    const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame = actionSpeed / 10.f;
    float       frameCursor   = object->AnimationFrame - actionSpeed;
    VectorCopy(object->Angle, savedAngle);
    for (int i = 0; i < 10; i++)
    {
        model->Animation(
            BoneTransform, frameCursor, object->PriorAnimationFrame,
            object->PriorAction, object->Angle, object->HeadAngle);
        Vector(0.f, 0.f, -60.f, startRelative);
        Vector(0.f, 0.f, -150.f, endRelative);
        model->TransformPosition(BoneTransform[character->Weapon[0].LinkBone], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[character->Weapon[0].LinkBone], endRelative, endPos, false);

        if (object->AnimationFrame > 3.5f && object->AnimationFrame < 4.5f)
        {
            CreateParticle(BITMAP_BLUE_BLUR, endPos, object->Angle, light, 0);
        }
        Vector(0.f, 0.f, 5.f, light);
        CreateBlur(character, startPos, endPos, light, 3, true, 80);
        frameCursor += speedPerFrame;
    }
    VectorCopy(savedAngle, object->Angle);
}

void EmitDarkElfAttackBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (object->CurrentAction == MONSTER01_ATTACK1 || object->CurrentAction == MONSTER01_ATTACK2)
    {
        vec3_t light;
        vec3_t startPos;
        vec3_t startRelative;
        vec3_t endPos;
        vec3_t endRelative;
        vec3_t savedAngle;
        Vector(1.f, 1.f, 1.f, light);

        const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
            * static_cast<float>(FPS_ANIMATION_FACTOR);
        const float speedPerFrame = actionSpeed / 10.f;
        float       frameCursor   = object->AnimationFrame - actionSpeed;

        if (object->CurrentAction == MONSTER01_ATTACK2
            && object->AnimationFrame > 4.5f && object->AnimationFrame < 5.0f)
        {
            CreateEffect(MODEL_DARK_ELF_SKILL, object->Position, object->Angle, object->Light, 2, object);
        }

        VectorCopy(object->Angle, savedAngle);
        for (int i = 0; i < 10; i++)
        {
            model->Animation(
                BoneTransform, frameCursor, object->PriorAnimationFrame,
                object->PriorAction, object->Angle, object->HeadAngle);
            Vector(0.f, 0.f, -60.f, startRelative);
            Vector(0.f, 0.f, -150.f, endRelative);
            model->TransformPosition(BoneTransform[character->Weapon[0].LinkBone], startRelative, startPos, false);
            model->TransformPosition(BoneTransform[character->Weapon[0].LinkBone], endRelative, endPos, false);
            CreateBlur(character, startPos, endPos, light, 3, true, 80);
            frameCursor += speedPerFrame;
        }
        VectorCopy(savedAngle, object->Angle);
        return;
    }

    if (object->CurrentAction == MONSTER01_ATTACK3)
    {
        vec3_t handPosition;
        vec3_t light;
        BoneManager::GetBonePosition(object, L"Left_Hand", handPosition);
        Vector(0.2f, 0.2f, 0.7f, light);
        CreateParticle(BITMAP_SMOKE, handPosition, object->Angle, light, 27, 1.0f);
        Vector(0.3f, 0.3f, 0.4f, light);
        CreateParticle(BITMAP_LIGHT + 1, handPosition, object->Angle, light, 2, 0.8f);
        CreateParticle(BITMAP_LIGHT + 1, handPosition, object->Angle, light, 2, 0.6f);
    }
}

void EmitDeathSpiritAttackBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (object->CurrentAction != MONSTER01_ATTACK1 && object->CurrentAction != MONSTER01_ATTACK2)
    {
        return;
    }

    vec3_t light;
    vec3_t startPos;
    vec3_t startRelative;
    vec3_t endPos;
    vec3_t endRelative;
    vec3_t savedAngle;
    Vector(0.2f, 1.f, 0.4f, light);

    const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame = actionSpeed / 10.f;
    float       frameCursor   = object->AnimationFrame - actionSpeed;
    VectorCopy(object->Angle, savedAngle);
    for (int i = 0; i < 10; i++)
    {
        model->Animation(
            BoneTransform, frameCursor, object->PriorAnimationFrame,
            object->PriorAction, object->Angle, object->HeadAngle);
        Vector(0.f, 250.f, 0.f, startRelative);
        Vector(0.f, 0.f, 0.f, endRelative);
        model->TransformPosition(BoneTransform[27], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[27], endRelative, endPos, false);
        CreateBlur(character, startPos, endPos, light, 3, true, 80);
        frameCursor += speedPerFrame;
    }
    VectorCopy(savedAngle, object->Angle);

    const bool canSpawnSkill = object->AnimationFrame > 4.5f && object->AnimationFrame < 5.0f
        && character->TargetCharacter >= 0 && character->TargetCharacter < MAX_CHARACTERS_CLIENT;
    if (canSpawnSkill)
    {
        CHARACTER* targetChar   = &CharactersClient[character->TargetCharacter];
        OBJECT*    targetObject = &targetChar->Object;
        vec3_t     skillAngle   = {0.f, 0.f, object->Angle[2]};
        vec3_t     targetBox    = {0.f, 0.f, (targetObject->BoundingBoxMax[2] / 1.f)};
        vec3_t     localOffset;
        vec3_t     spawnPosition;

        Vector(80.f, 0.f, 20.f, localOffset);
        model->TransformPosition(object->BoneTransform[0], localOffset, spawnPosition, true);
        spawnPosition[2] += 50.0f;
        skillAngle[2] = object->Angle[2] + 90;
        CreateEffect(MODEL_DEATH_SPI_SKILL, spawnPosition, skillAngle, targetBox, 0, targetObject);
        CreateEffect(MODEL_DEATH_SPI_SKILL, spawnPosition, skillAngle, targetBox, 1, targetObject);
        skillAngle[2] = object->Angle[2] - 90;
        CreateEffect(MODEL_DEATH_SPI_SKILL, spawnPosition, skillAngle, targetBox, 0, targetObject);
        CreateEffect(MODEL_DEATH_SPI_SKILL, spawnPosition, skillAngle, targetBox, 1, targetObject);
    }
}

void EmitWerewolfHeroAttackBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (object->CurrentAction != MONSTER01_ATTACK2)
    {
        return;
    }

    vec3_t light;
    vec3_t startPos;
    vec3_t startRelative;
    vec3_t endPos;
    vec3_t endRelative;
    Vector(1.f, 1.f, 1.f, light);

    const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame = actionSpeed / 10.f;
    float       frameCursor   = object->AnimationFrame - actionSpeed;
    for (int i = 0; i < 10; i++)
    {
        model->Animation(
            BoneTransform, frameCursor, object->PriorAnimationFrame,
            object->PriorAction, object->Angle, object->HeadAngle);
        Vector(0.f, 0.f, -90.f, startRelative);
        Vector(0.f, 0.f, 0.f, endRelative);
        model->TransformPosition(BoneTransform[80], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[80], endRelative, endPos, false);
        CreateBlur(character, startPos, endPos, light, 3, true, 80);

        Vector(0.f, 0.f, 90.f, startRelative);
        Vector(0.f, 0.f, 0.f, endRelative);
        model->TransformPosition(BoneTransform[82], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[82], endRelative, endPos, false);
        CreateBlur(character, startPos, endPos, light, 3, true, 84);
        frameCursor += speedPerFrame;
    }
}

void EmitSolamAttackBlur(CHARACTER* character, OBJECT* object, BMD* model)
{
    if (object->CurrentAction != MONSTER01_ATTACK1)
    {
        return;
    }

    vec3_t light;
    vec3_t startPos;
    vec3_t startRelative;
    vec3_t endPos;
    vec3_t endRelative;
    Vector(1.f, 1.f, 1.f, light);

    const float actionSpeed   = model->Actions[object->CurrentAction].PlaySpeed
        * static_cast<float>(FPS_ANIMATION_FACTOR);
    const float speedPerFrame = actionSpeed / 10.f;
    float       frameCursor   = object->AnimationFrame - actionSpeed;
    for (int i = 0; i < 10; i++)
    {
        model->Animation(
            BoneTransform, frameCursor, object->PriorAnimationFrame,
            object->PriorAction, object->Angle, object->HeadAngle);
        Vector(0.f, 0.f, 120.f, startRelative);
        Vector(0.f, 0.f, 0.f, endRelative);
        model->TransformPosition(BoneTransform[25], startRelative, startPos, false);
        model->TransformPosition(BoneTransform[25], endRelative, endPos, false);
        CreateBlur(character, startPos, endPos, light, 3, true, 25);
        frameCursor += speedPerFrame;
    }
}
}

void M34CryWolf1st::MoveCryWolf1stBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_SORAM:
            EmitSoramAttackBlur(o, b);
            break;

        case MODEL_SCOUT:
            EmitScoutAttackBlur(c, o, b);
            break;

        case MODEL_BALGASS:
            EmitBalgassAttackBlur(c, o, b);
            break;

        case MODEL_DARK_ELF_1:
            EmitDarkElfAttackBlur(c, o, b);
            break;

        case MODEL_DEATH_SPIRIT:
            EmitDeathSpiritAttackBlur(c, o, b);
            break;

        case MODEL_WEREWOLF_HERO:
            EmitWerewolfHeroAttackBlur(c, o, b);
            break;

        case MODEL_SOLAM:
            EmitSolamAttackBlur(c, o, b);
            break;
    }
}

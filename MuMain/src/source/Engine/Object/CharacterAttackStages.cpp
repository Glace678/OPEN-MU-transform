// Advance attack animations, impact stages and per-skill timing.
// Called synchronously by the character pipeline; traversal and random draws retain their original order.
#include "stdafx.h"
#include "Engine/Object/CharacterPipelineInternal.h"
#include "Engine/Object/PlayerActionState.h"
#include "Audio/DSPlaySound.h"
#include "Character/CharacterManager.h"
#include "Core/Time/FrameScaling.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzObject.h"
#include "GameLogic/Social/PartyManager.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Scenes/MainScene.h"
#include "Scenes/SceneCore.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <array>


bool CheckMonsterSkill(CHARACTER* pCharacter, OBJECT* pObject)
{
    if (pCharacter == nullptr || pCharacter->MonsterIndex < 0 ||
        pCharacter->MonsterIndex >= static_cast<EMonsterType>(MODEL_MONSTER_END))
    {
        return false;
    }

    if (pCharacter->MonsterIndex == MONSTER_MAYA)
    {
        M39Kanturu3rd::MayaSceneMayaAction(pCharacter->MonsterSkill);
        return true;
    }

    int iCheckAttackAni = -1;

    for (int i = 0; i < MAX_MONSTERSKILL_NUM; i++)
    {
        if (MonsterSkill[pCharacter->MonsterIndex].Skill_Num[i] == pCharacter->MonsterSkill)
        {
            iCheckAttackAni = i;
            break;
        }
        else
        {
            iCheckAttackAni = -1;
        }
    }

    switch (iCheckAttackAni)
    {
        case 0:
            SetAction(pObject, MONSTER01_ATTACK1);
            break;
        case 1:
            SetAction(pObject, MONSTER01_ATTACK2);
            break;
        case 2:
            SetAction(pObject, MONSTER01_ATTACK3);
            break;
        case 3:
            SetAction(pObject, MONSTER01_ATTACK4);
            break;
        case 4:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 5:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 6:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 7:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 8:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
        case 9:
            SetAction(pObject, MONSTER01_ATTACK5);
            break;
    }

    pCharacter->MonsterSkill = -1;

    if (iCheckAttackAni < 0)
    {
        SetAction(pObject, MONSTER01_ATTACK1);
    }

    if (iCheckAttackAni > 4)
        return false;

    return true;
}

namespace
{
float GetModelActionSpeed(const BMD& model, const OBJECT& object)
{
    if (model.CurrentAction >= 0 && model.CurrentAction < model.NumActions)
        return model.Actions[model.CurrentAction].PlaySpeed;
    if (object.CurrentAction >= 0 && object.CurrentAction < model.NumActions)
        return model.Actions[object.CurrentAction].PlaySpeed;
    return model.Actions[0].PlaySpeed;
}

// All multipliers apply to the reference-rate speed, not the scaled frame delta.
float ApplyCharacterSkillSpeed(CHARACTER* character, const OBJECT& object, float speed)
{
    if (character->Change && object.CurrentAction >= MONSTER01_ATTACK1 && object.CurrentAction <= MONSTER01_ATTACK2)
        speed *= 1.5f;

    const bool isTeleport = object.CurrentAction == PLAYER_ATTACK_TELEPORT ||
                            object.CurrentAction == PLAYER_ATTACK_RIDE_TELEPORT ||
                            object.CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT;
    if (object.CurrentAction == PLAYER_SKILL_VITALITY && object.AnimationFrame > 6.f)
    {
        speed *= 0.5f;
    }
    else if (isTeleport && object.AnimationFrame > 5.5f)
    {
        speed *= 0.1f;
    }
    else if (gCharacterManager.GetBaseClass(character->Class) == CLASS_DARK_LORD)
    {
        const bool isFlash = object.CurrentAction == PLAYER_SKILL_FLASH ||
                             object.CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                             object.CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH;
        if (isFlash && object.AnimationFrame > 1.f && object.AnimationFrame < 3.f)
        {
            const bool isPartyMember = g_pPartyManager->IsPartyMemberChar(character);
            speed *= isPartyMember ? 0.125f : 0.5f;
        }
    }

    if (object.CurrentAction == PLAYER_SKILL_HELL_BEGIN)
        speed *= 0.5f;
    return speed;
}

float ApplyNonPlayerAnimationSpeed(const OBJECT& object, float speed)
{
    if (object.Type == MODEL_ILLUSION_OF_KUNDUN && object.CurrentAction == MONSTER01_DIE &&
        object.AnimationFrame > 6.f)
        return speed * 4.0f;
    if (object.Type >= MODEL_FACE && object.Type <= MODEL_FACE + 6)
        return speed * 2.0f;
    if (object.Type == MODEL_EROHIM && object.CurrentAction == MONSTER01_DIE)
        return speed * 0.5f;
    return speed;
}
}

bool CharacterAnimation(CHARACTER* character, OBJECT* object)
{
    if (character == nullptr || object == nullptr || object->Type < 0 || object->Type >= MAX_MODELS)
        return false;

    auto& model = Models[object->Type];
    float playSpeed = 0.f;
    if (model.NumActions > 0)
    {
        playSpeed = GetModelActionSpeed(model, *object);
        if (playSpeed < 0.f)
            playSpeed = 0.f;
        playSpeed = ApplyCharacterSkillSpeed(character, *object, playSpeed);
        playSpeed = ApplyNonPlayerAnimationSpeed(*object, playSpeed);
    }

    if (g_isCharacterBuff(object, eDeBuff_Stun) || g_isCharacterBuff(object, eDeBuff_Sleep))
        return false;

    const bool playing = model.PlayAnimation(&object->AnimationFrame, &object->PriorAnimationFrame,
                                             &object->PriorAction, playSpeed, object->Position, object->Angle);
    if (object->CurrentAction == PLAYER_CHANGE_UP && !playing)
        SetPlayerStop(character);
    if (object->CurrentAction == PLAYER_RECOVER_SKILL && !playing)
        SetPlayerStop(character);
    return playing;
}

int GetHandOfWeapon(OBJECT* o)
{
    int Hand = 0;
    if (o->Type == MODEL_PLAYER)
    {
        if (o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 || o->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2)
            Hand = 1;
    }

    return (Hand);
}

namespace
{
// The frame at which an attack animation lands its hit; before this the swing
// is still winding up.
constexpr float ATTACK_IMPACT_FRAME = 5.f;

bool IsMonsterAttackAction(const OBJECT* o)
{
    return o->Type >= MODEL_MONSTER01 && o->Type < MODEL_MONSTER_END && o->CurrentAction >= MONSTER01_ATTACK1 &&
           o->CurrentAction <= MONSTER01_ATTACK2;
}

// True once a player or monster swing has reached its impact frame, i.e. the
// moment the hit, damage numbers and sound should fire.
bool IsAttackImpactFrame(const OBJECT* o)
{
    if (o->AnimationFrame < ATTACK_IMPACT_FRAME)
        return false;

    const bool bPlayerAttack = o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction);
    return bPlayerAttack || IsMonsterAttackAction(o);
}
}

namespace
{
void EmitDeathStabSpearCone(CHARACTER* c, OBJECT* o, BMD* b, int hand)
{
    if (rand_fps_check(2))
    {
        vec3_t Position;

        //memcpy( Position, o->Position, sizeof ( vec3_t));
        vec3_t Position2 = {0.0f, 0.0f, 0.0f};

        b->TransformPosition(o->BoneTransform[c->Weapon[hand].LinkBone], Position2, Position, true);

        float fDistance = 100.0f + (float)(c->AttackTime - 8) * 10.0f;
        Position[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
        Position[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
        //Position[2] += 110.0f;
        vec3_t Light = {1.0f, 1.0f, 1.0f};
        CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 1, o);
        CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 1, o);
    }

    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
    {
        CHARACTER* tc = &CharactersClient[c->TargetCharacter];
        OBJECT*    to = &tc->Object;
        if (10 <= c->AttackTime && to->Live)
        {
            //PlayBuffer( SOUND_THUNDER01);
            to->m_byHurtByDeathstab = 35;
        }
    }
}

void ApplyDeathStabStage(CHARACTER* c, OBJECT* o, int Hand, int)
{
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD* b = &Models[o->Type];

    if (c->Weapon[Hand].LinkBone < 0 || c->Weapon[Hand].LinkBone >= b->NumBones ||
        b->Bones[c->Weapon[Hand].LinkBone].Dummy)
    {
        return;
    }

    if (c->CheckAttackTime(8))
    {
        if (SceneFlag != LOG_IN_SCENE)
            PlayBuffer(SOUND_SKILL_SWORD2);

        c->SetLastAttackEffectTime();
    }

    if (2 <= c->AttackTime && c->AttackTime <= 8 && rand_fps_check(1))
    {
        for (int j = 0; j < 3; ++j)
        {
            vec3_t CurPos;
            VectorCopy(o->Position, CurPos);
            CurPos[2] += 120.0f;
            vec3_t TempPos;
            GetNearRandomPos(CurPos, 300, TempPos);
            float fDistance = 1400.0f;
            TempPos[0] += -fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
            TempPos[1] += fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
            CreateJoint(MODEL_SPEARSKILL, TempPos, TempPos, o->Angle, 2, o, 40.0f);
        }
    }

    if (c->AttackTime <= 8 && rand_fps_check(1))
    {  // 기 모일 곳 위치
        vec3_t Position2 = {0.0f, 0.0f, 0.0f};
        b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Position2, o->m_vPosSword, true);

        float fDistance = 300.0f;
        o->m_vPosSword[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
        o->m_vPosSword[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
    }

    if (6 <= c->AttackTime && c->AttackTime <= 12)
        EmitDeathStabSpearCone(c, o, b, Hand);
    if (c->AttackTime >= 12)
    {
        c->AttackTime = g_iLimitAttackTime;
    }
}

void ApplyImpaleStage(CHARACTER* c, OBJECT* o, int Hand, int)
{
    if (o->Type < 0 || o->Type >= MAX_MODELS)
        return;
    BMD* b = &Models[o->Type];

    vec3_t p;
    if (c->CheckAttackTime(10))
    {
        PlayBuffer(SOUND_RIDINGSPEAR);
        c->SetLastAttackEffectTime();
    }
    else if (c->CheckAttackTime(4))
    {  // 준비동작
        vec3_t Light     = {1.0f, 1.0f, .5f};
        vec3_t Position2 = {0.0f, 0.0f, 0.0f};
        if (c->Weapon[Hand].LinkBone >= 0 && c->Weapon[Hand].LinkBone < b->NumBones)
            b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], Position2, p, true);
        else
            VectorCopy(o->Position, p);
        CreateEffect(MODEL__SPEAR, p, o->Angle, Light, c->Weapon[Hand].Type, o);
        //CreateEffect(BITMAP_MAGIC+1,o->Position,o->Angle,Light,4,o);
        c->SetLastAttackEffectTime();
    }
    else if (c->CheckAttackTime(8))
    {  // 꼬깔 만들기
        vec3_t Position;
        memcpy(Position, o->Position, sizeof(vec3_t));
        Position[0] += 50.0f * sinf(o->Angle[2] * Q_PI / 180.0f);
        Position[1] += -50.0f * cosf(o->Angle[2] * Q_PI / 180.0f);
        Position[2] += 110.0f;
        vec3_t Light = {1.0f, 1.0f, 1.0f};
        CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 0, o);
        CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 0, o);
        c->SetLastAttackEffectTime();
    }
    if (13 <= c->AttackTime && c->AttackTime <= 14 && rand_fps_check(1))
    {  // 현란한 창술
        for (int i = 0; i < 3; ++i)
        {
            vec3_t Position;
            memcpy(Position, o->Position, sizeof(vec3_t));
            Position[0] += 145.0f * sinf(o->Angle[2] * Q_PI / 180.0f);
            Position[1] += -145.0f * cosf(o->Angle[2] * Q_PI / 180.0f);
            Position[2] += 110.0f;
            //vec3_t Light = { .6f, .6f, .2f};
            vec3_t Light = {.3f, .3f, .3f};
            if (c->CheckAttackTime(11))
            {
                /*Light[0] = 1.0f;
            Light[1] = 0.5f;
            Light[2] = 0.5f;*/
            }
            else
            {
                Position[0] += (rand() % 60 - 30);
                Position[1] += (rand() % 60 - 30);
                Position[2] += (rand() % 60 - 30);
            }
            CreateEffect(MODEL_SPEARSKILL, Position, o->Angle, Light, c->Weapon[Hand].Type, o);
        }
    }
}

void ApplyArrowPenetrationStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_PENETRATION:
        case AT_SKILL_PENETRATION_STR:
            if (o->Type == MODEL_PLAYER && Engine::Object::IsAttackAction(o->CurrentAction))
            {
                if (o->AnimationFrame >= 5.f)
                {
                    o->PriorAnimationFrame = 4.f;
                    o->AnimationFrame      = 5.f;
                }
            }

            if (c->CheckAttackTime(3))  //  氣 모으기.
            {
                CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 0, o);
                PlayBuffer(SOUND_PIERCING, o);
                c->SetLastAttackEffectTime();
            }
            g_iLimitAttackTime = 5;
            break;
    }
}

void RenderFireSlashImpact(CHARACTER* c, OBJECT* o, int iSkill)
{
    if (o->Type != MODEL_PLAYER)
        return;
    SetAction(o, PLAYER_ATTACK_SKILL_WHEEL);

    if (c->CheckAttackTime(1) || c->CheckAttackTime(2))
    {
        vec3_t Angle;
        Vector(1.f, 0.f, 0.f, Angle);
        CreateEffect(BITMAP_GATHERING, o->Position, o->Angle, o->Light, 1, o);
        c->SetLastAttackEffectTime();
    }

    if (o->AnimationFrame >= 3.f && rand_fps_check(1))
    {
        o->PKKey = getTargetCharacterKey(c, SelectedCharacter);

        PlayBuffer(SOUND_SKILL_SWORD3);

        if (iSkill == AT_SKILL_FIRE_SLASH_STR)
        {
            CreateEffect(BITMAP_SWORD_FORCE, o->Position, o->Angle, o->Light, 1, o, o->PKKey,
                         FindHotKey(iSkill));
        }
        else
        {
            CreateEffect(BITMAP_SWORD_FORCE, o->Position, o->Angle, o->Light, 0, o, o->PKKey,
                         FindHotKey(iSkill));
        }

        float AttackSpeed1 = CharacterAttribute->AttackSpeed * 0.004f;  //
        Models[MODEL_PLAYER].Actions[PLAYER_ATTACK_SKILL_WHEEL].PlaySpeed = 0.54f + AttackSpeed1;
        c->AttackTime                                                     = 15;
    }
}

void RenderPowerSlashImpact(CHARACTER* c, OBJECT* o)
{
    if (!(o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_ATTACK_TWO_HAND_SWORD_TWO && rand_fps_check(1)))
        return;
    vec3_t Angle;

    VectorCopy(o->Angle, Angle);

    Angle[2] -= 40.f;
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
    Angle[2] += 20.f;
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
    Angle[2] += 20.f;
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
    Angle[2] += 20.f;
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);
    Angle[2] += 20.f;
    CreateEffect(MODEL_MAGIC2, o->Position, Angle, o->Light, 2, o);

    PlayBuffer(SOUND_SKILL_SWORD3);

    c->AttackTime = 15;
}

void ApplyElementalSlashStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_FIRE_SLASH:
        case AT_SKILL_FIRE_SLASH_STR:
            RenderFireSlashImpact(c, o, iSkill);
            g_iLimitAttackTime = 15;
            break;

        case AT_SKILL_POWER_SLASH:
        case AT_SKILL_POWER_SLASH_STR:
            RenderPowerSlashImpact(c, o);
            g_iLimitAttackTime = 15;
            break;
    }
}

void ApplyNovaAndSupportStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_NOVA:
            if (o->AnimationFrame >= 14.f && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_SKILL_HELL_START)
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_SWELL_LIFE:
        case AT_SKILL_SWELL_LIFE_STR:
        case AT_SKILL_SWELL_LIFE_PROFICIENCY:
            if ((int)c->AttackTime > 9 && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_SKILL_VITALITY)
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_IMPROVE_AG:
            if (IsAttackImpactFrame(o))
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyDarkLordForceStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_FORCE:
        case AT_SKILL_FORCE_WAVE:
        case AT_SKILL_FORCE_WAVE_STR:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_STRIKE || o->CurrentAction == PLAYER_ATTACK_RIDE_STRIKE ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE))
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_FIREBURST:
        case AT_SKILL_FIREBURST_STR:
        case AT_SKILL_FIREBURST_MASTERY:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_STRIKE || o->CurrentAction == PLAYER_ATTACK_RIDE_STRIKE ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE))
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_THUNDER_STRIKE:
            if (o->AnimationFrame >= 5.5f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_SKILL_FLASH || o->CurrentAction == PLAYER_ATTACK_RIDE_ATTACK_FLASH ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_FLASH))
            {
                c->AttackTime = 15;
            }
            else
            {
                c->AttackTime = 10;
            }
            break;
        case AT_SKILL_EARTHSHAKE:
        case AT_SKILL_EARTHSHAKE_STR:
        case AT_SKILL_EARTHSHAKE_MASTERY:
            if (o->AnimationFrame >= 5.f && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_ATTACK_DARKHORSE)
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyTeleportAndRiderStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_PARTY_TELEPORT:
            if ((int)c->AttackTime > 5 && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_TELEPORT || o->CurrentAction == PLAYER_ATTACK_RIDE_TELEPORT ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_TELEPORT))
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_RIDER:
            if (o->AnimationFrame >= 5.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_SKILL_RIDER || o->CurrentAction == PLAYER_SKILL_RIDER_FLY))
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplySiegeSkillStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_STUN:
        case AT_SKILL_MANA:
            break;
        case AT_SKILL_INVISIBLE:
            c->AttackTime = 15;
            break;
        case AT_SKILL_REMOVAL_STUN:
        case AT_SKILL_REMOVAL_INVISIBLE:
            c->AttackTime = 15;
            break;
        case AT_SKILL_REMOVAL_BUFF:
            if (o->AnimationFrame >= 3.5f)
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyRushStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_RUSH:
        case AT_SKILL_OCCUPY:
            if (o->AnimationFrame > 5.f)
            {
                c->AttackTime = 15;
            }
            if (rand_fps_check(1))
            {
                vec3_t Position;
                vec3_t Angle;

                VectorCopy(o->Position, Position);
                Position[0] += rand() % 30 - 15.f;
                Position[1] += rand() % 30 - 15.f;
                Position[2] += 20.f;
                for (int i = 0; i < 4; i++)
                {
                    Vector((float)(rand() % 60 + 60 + 90), 0.f, o->Angle[2], Angle);
                    CreateJoint(BITMAP_JOINT_SPARK, Position, Position, Angle);
                    if (iSkill == AT_SKILL_OCCUPY)
                        CreateParticle(BITMAP_FIRE, Position, Angle, o->Light, 18, 1.5f);
                    else
                        CreateParticle(BITMAP_FIRE, Position, Angle, o->Light, 2, 1.5f);
                }
            }
            break;
    }
}

void ApplySpiralSlashStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_SPIRAL_SLASH:
            if (o->AnimationFrame > 5.f && rand_fps_check(1))
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 0);
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 1);
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 4);
                c->AttackTime = 15;

                PlayBuffer(SOUND_BCS_ONE_FLASH);
            }
            else if (o->AnimationFrame > 2.3f && o->AnimationFrame < 2.6f && rand_fps_check(1))
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 2);
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 23, NULL, 40.f, 3);

                PlayBuffer(SOUND_BCS_ONE_FLASH);
            }
            g_iLimitAttackTime = 15;
            break;
    }
}

void ApplyLargeSpellStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_SPACE_SPLIT:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER &&
                (o->CurrentAction == PLAYER_ATTACK_STRIKE || o->CurrentAction == PLAYER_ATTACK_RIDE_STRIKE ||
                 o->CurrentAction == PLAYER_FENRIR_ATTACK_DARKLORD_STRIKE))
            {
                c->AttackTime = 15;
            }
            break;

        case AT_SKILL_DEATH_CANNON:
            if (o->AnimationFrame >= 3.f && o->Type == MODEL_PLAYER && o->CurrentAction == PLAYER_ATTACK_DEATH_CANNON)
            {
                c->AttackTime = 15;
            }
            break;
        case AT_SKILL_FLAME_STRIKE: {
            c->AttackTime = 15;
        }
        break;
        case AT_SKILL_GIGANTIC_STORM:
            if (o->AnimationFrame > 7.f)
            {
                c->AttackTime = 15;
            }
            break;
    }
}

void ApplyInstantSkillStage(CHARACTER* c, OBJECT*, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_LIGHTNING_SHOCK_STR:
        case AT_SKILL_LIGHTNING_SHOCK: {
            c->AttackTime = 15;
        }
        break;
        case AT_SKILL_STRIKE_OF_DESTRUCTION:
        case AT_SKILL_STRIKE_OF_DESTRUCTION_STR: {
            c->AttackTime = 15;
        }
        break;
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY: {
            c->AttackTime = 15;
        }
        break;
    }
}

void ApplyRageFighterStage(CHARACTER* c, OBJECT* o, int, int iSkill)
{
    switch (iSkill)
    {
        case AT_SKILL_DRAGON_KICK: {
            c->AttackTime = 1;
        }
        break;
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY: {
            o->m_sTargetIndex = c->TargetCharacter;
        }
        break;
    }
}

void ApplyBasicAttackStage(CHARACTER* c, OBJECT* o, int, int)
{
    if (o->AnimationFrame >= 1.f && o->Type == MODEL_PLAYER &&
        o->CurrentAction == PLAYER_ATTACK_SKILL_FURY_STRIKE)
    {
        c->AttackTime = 15;
    }
    else if (IsAttackImpactFrame(o))
    {
            int LeftType  = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;

        if (c->AttackTime >= 1 && LeftType == ITEM_SYLPH_WIND_BOW && o->Type == MODEL_PLAYER &&
            rand_fps_check(1))
        {
            for (int i = 0; i < 20; i++)
            {
                CreateParticle(BITMAP_SPARK + 1, o->Position, o->Angle, o->Light, 12, 2.0f);
            }
        }

        c->AttackTime = 15;
    }

}


using AttackStageHandler = void (*)(CHARACTER*, OBJECT*, int, int);
struct AttackStageRule
{
    int skill;
    AttackStageHandler apply;
};

constexpr AttackStageRule kAttackStageRules[] = {
    {AT_SKILL_DEATHSTAB, ApplyDeathStabStage},
    {AT_SKILL_DEATHSTAB_STR, ApplyDeathStabStage},
    {AT_SKILL_IMPALE, ApplyImpaleStage},
    {AT_SKILL_PENETRATION, ApplyArrowPenetrationStage},
    {AT_SKILL_PENETRATION_STR, ApplyArrowPenetrationStage},
    {AT_SKILL_FIRE_SLASH, ApplyElementalSlashStage},
    {AT_SKILL_FIRE_SLASH_STR, ApplyElementalSlashStage},
    {AT_SKILL_POWER_SLASH, ApplyElementalSlashStage},
    {AT_SKILL_POWER_SLASH_STR, ApplyElementalSlashStage},
    {AT_SKILL_NOVA, ApplyNovaAndSupportStage},
    {AT_SKILL_SWELL_LIFE, ApplyNovaAndSupportStage},
    {AT_SKILL_SWELL_LIFE_STR, ApplyNovaAndSupportStage},
    {AT_SKILL_SWELL_LIFE_PROFICIENCY, ApplyNovaAndSupportStage},
    {AT_SKILL_IMPROVE_AG, ApplyNovaAndSupportStage},
    {AT_SKILL_FORCE, ApplyDarkLordForceStage},
    {AT_SKILL_FORCE_WAVE, ApplyDarkLordForceStage},
    {AT_SKILL_FORCE_WAVE_STR, ApplyDarkLordForceStage},
    {AT_SKILL_FIREBURST, ApplyDarkLordForceStage},
    {AT_SKILL_FIREBURST_STR, ApplyDarkLordForceStage},
    {AT_SKILL_FIREBURST_MASTERY, ApplyDarkLordForceStage},
    {AT_SKILL_THUNDER_STRIKE, ApplyDarkLordForceStage},
    {AT_SKILL_EARTHSHAKE, ApplyDarkLordForceStage},
    {AT_SKILL_EARTHSHAKE_STR, ApplyDarkLordForceStage},
    {AT_SKILL_EARTHSHAKE_MASTERY, ApplyDarkLordForceStage},
    {AT_SKILL_PARTY_TELEPORT, ApplyTeleportAndRiderStage},
    {AT_SKILL_RIDER, ApplyTeleportAndRiderStage},
    {AT_SKILL_STUN, ApplySiegeSkillStage},
    {AT_SKILL_MANA, ApplySiegeSkillStage},
    {AT_SKILL_INVISIBLE, ApplySiegeSkillStage},
    {AT_SKILL_REMOVAL_STUN, ApplySiegeSkillStage},
    {AT_SKILL_REMOVAL_INVISIBLE, ApplySiegeSkillStage},
    {AT_SKILL_REMOVAL_BUFF, ApplySiegeSkillStage},
    {AT_SKILL_RUSH, ApplyRushStage},
    {AT_SKILL_OCCUPY, ApplyRushStage},
    {AT_SKILL_SPIRAL_SLASH, ApplySpiralSlashStage},
    {AT_SKILL_SPACE_SPLIT, ApplyLargeSpellStage},
    {AT_SKILL_DEATH_CANNON, ApplyLargeSpellStage},
    {AT_SKILL_FLAME_STRIKE, ApplyLargeSpellStage},
    {AT_SKILL_GIGANTIC_STORM, ApplyLargeSpellStage},
    {AT_SKILL_LIGHTNING_SHOCK_STR, ApplyInstantSkillStage},
    {AT_SKILL_LIGHTNING_SHOCK, ApplyInstantSkillStage},
    {AT_SKILL_STRIKE_OF_DESTRUCTION, ApplyInstantSkillStage},
    {AT_SKILL_STRIKE_OF_DESTRUCTION_STR, ApplyInstantSkillStage},
    {AT_SKILL_ATT_UP_OURFORCES, ApplyInstantSkillStage},
    {AT_SKILL_HP_UP_OURFORCES, ApplyInstantSkillStage},
    {AT_SKILL_HP_UP_OURFORCES_STR, ApplyInstantSkillStage},
    {AT_SKILL_DEF_UP_OURFORCES, ApplyInstantSkillStage},
    {AT_SKILL_DEF_UP_OURFORCES_STR, ApplyInstantSkillStage},
    {AT_SKILL_DEF_UP_OURFORCES_MASTERY, ApplyInstantSkillStage},
    {AT_SKILL_DRAGON_KICK, ApplyRageFighterStage},
    {AT_SKILL_CHAIN_DRIVE, ApplyRageFighterStage},
    {AT_SKILL_CHAIN_DRIVE_STR, ApplyRageFighterStage},
    {AT_SKILL_BEAST_UPPERCUT, ApplyRageFighterStage},
    {AT_SKILL_BEAST_UPPERCUT_STR, ApplyRageFighterStage},
    {AT_SKILL_BEAST_UPPERCUT_MASTERY, ApplyRageFighterStage},
};

constexpr auto BuildAttackStageIndex()
{
    std::array<AttackStageHandler, MAX_SKILLS> index{};
    for (const auto& rule : kAttackStageRules)
        index.at(rule.skill) = rule.apply;
    return index;
}

constexpr auto kAttackStageIndex = BuildAttackStageIndex();
}

bool AttackStage(CHARACTER* character, OBJECT* object)
{
    const int hand = GetHandOfWeapon(object);
    const int skill = character->Skill;
    g_iLimitAttackTime = 15;

    if (skill >= 0 && skill < MAX_SKILLS)
    {
        const auto apply = kAttackStageIndex[skill];
        if (apply != nullptr)
        {
            apply(character, object, hand, skill);
            return true;
        }
    }

    ApplyBasicAttackStage(character, object, hand, skill);
    return true;
}

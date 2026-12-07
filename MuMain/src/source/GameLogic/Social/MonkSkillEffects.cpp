// Purpose: Render rage fighter skill, damage, and combo effects.
// Entry points: Skill effects, cast restrictions, and repeated hit indicators.
// Collaborators: CMonkSystem, character models and world effects.
// Invariant: Keep legacy skill and item values unchanged unless explicitly sampled.
#include "stdafx.h"

#include "GameLogic/Social/MonkSystem.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include "Data/DataHandler/LoadData.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "GameLogic/Skills/SkillManager.h"
#include "World/MapInfra/MapManager.h"
#include "Network/Server/WSclient.h"
#include "Engine/Object/ZzzInterface.h"

void CMonkSystem::InitConsecutiveState(float _fFirstFrame, float _fSecondFrame, BYTE _btAttState)
{
    m_comboTarget = {};
    m_fFirstFrame = _fFirstFrame;

    if (_fFirstFrame < _fSecondFrame)
        m_fSecondFrame = _fSecondFrame;
    else
        m_fSecondFrame = 9999.f;

    m_btAttState = _btAttState;
}

void CMonkSystem::BeginTargetedConsecutiveState(GameLogic::Social::RageComboTarget target,
                                                float firstFrame, float secondFrame)
{
    InitConsecutiveState(firstFrame, secondFrame);
    m_comboTarget = target;
}

bool CMonkSystem::IsConsecutiveAtt(float _fAttFrame)
{
    if (_fAttFrame >= m_fFirstFrame && _fAttFrame < m_fSecondFrame)
    {
        if (m_btAttState == FRAME_FIRSTATT)
            return false;
        else
        {
            m_btAttState = FRAME_FIRSTATT;
            return true;
        }
    }
    else if (_fAttFrame >= m_fSecondFrame)
    {
        if (m_btAttState == FRAME_SECONDATT)
            return false;
        else
        {
            m_btAttState = FRAME_SECONDATT;
            return true;
        }
    }
    return false;
}

void CMonkSystem::RenderRepeatedly(int _Key, OBJECT* pObj)
{
    vec3_t Position, Light, Light2;
    VectorCopy(pObj->Position, Position);
    WORD Damage;
    for (int _index = 0; _index < m_nRepeatedlyCnt; _index++)
    {
        Damage      = m_arrRepeatedly[_index].m_Damage;
        float scale = 15.0f;

        switch (m_arrRepeatedly[_index].m_DamageType)
        {

            case 0:
                if (_Key == HeroKey)
                {
                    Vector(1.f, 0.f, 0.f, Light);
                }
                else
                {
                    Vector(1.f, 0.6f, 0.f, Light);
                }
                break;
            case 1:
                scale = 50.f;
                Vector(0.0f, 1.f, 1.f, Light);
                break;
            case 2:
                scale = 50.f;
                Vector(0.f, 1.f, 0.6f, Light);
                break;
            case 3:
                scale = 50.f;
                Vector(0.f, 0.6f, 1.f, Light);
                break;
            case 4:
                Vector(1.f, 0.f, 1.f, Light);
                break;
            case 5:
                Vector(0.f, 1.f, 0.f, Light);
                break;
            case 6:
                Vector(0.7f, 0.4f, 1.0f, Light);
                break;
            default:
                Vector(1.f, 1.f, 1.f, Light);
                break;
        }

        if (!Damage)
        {
            if (_Key == HeroKey)
            {
                Vector(1.f, 1.f, 1.f, Light);
            }
            else
            {
                Vector(0.5f, 0.5f, 0.5f, Light);
            }
            CreatePoint(Position, -1, Light, 15.0f, true, true);
        }
        else
        {
            CreatePoint(Position, Damage, Light, scale, true, true);
        }

        if (m_arrRepeatedly[_index].m_Double)
        {

            Position[2] += 10.f;
            Vector(Light[0] - 0.2f, Light[1] - 0.2f, Light[2] - 0.2f, Light2);
            CreatePoint(Position, Damage, Light2, scale + 5.f, true);
        }

        Position[1] += (_index % 2 == 0) ? -40.0f : 40.0f;
        Position[2] -= (rand() % 10 + 15.0f);
    }
    m_nRepeatedlyCnt = 0;
}

bool CMonkSystem::IsRideNotUseSkill(int _nSkill, short _Type)
{
    if (_Type != MODEL_HORN_OF_FENRIR && _Type != MODEL_HORN_OF_UNIRIA && _Type != MODEL_HORN_OF_DINORANT)
        return false;


    switch (_nSkill)
    {
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY:
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
        case AT_SKILL_DRAGON_KICK:
        case AT_SKILL_OCCUPY:
            return true;
        default:
            return false;
    }
    return false;
}

bool CMonkSystem::IsSwordformGlovesUseSkill(int _nSkill)
{
    switch (_nSkill)
    {
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR:
        case AT_SKILL_DRAGON_KICK: {
            ITEM* pOtherHand = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT];
            if (g_CMonkSystem.IsSwordformGlovesItemType(pOtherHand->Type))
            {
                return true;
            }
            else
            {
                pOtherHand = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT];
                if (g_CMonkSystem.IsSwordformGlovesItemType(pOtherHand->Type))
                {
                    return true;
                }
            }
        }
            return false;
        default:
            return true;
    }
    return true;
}

bool CMonkSystem::IsChangeringNotUseSkill(short _LType, short _RType, int _LLevel, int _RLevel)
{
    if (_LType == ITEM_SNOWMAN_TRANSFORMATION_RING || _RType == ITEM_SNOWMAN_TRANSFORMATION_RING)
    {
        return true;
    }

    if (((_LType == ITEM_TRANSFORMATION_RING) &&
         (_LLevel == 0 || _LLevel == 8 || _LLevel == 24 || _LLevel == 32 || _LLevel == 40)) ||
        ((_RType == ITEM_TRANSFORMATION_RING) &&
         (_RLevel == 0 || _RLevel == 8 || _RLevel == 24 || _RLevel == 32 || _RLevel == 40)))
    {
        return true;
    }

    return false;
}

void CMonkSystem::InitEffectOnce()
{
    m_bUseEffectOnce = false;
}

bool CMonkSystem::GetSkillUseState()
{
    return m_bUseEffectOnce;
}

bool CMonkSystem::RageCreateEffect(OBJECT* object, int skill)
{
    if (!object)
        return false;
    return RageCreateEffectWithTarget(object, skill, GameLogic::Pets::CaptureCharacter(object->m_sTargetIndex));
}

bool CMonkSystem::RageCreateEffectWithTarget(OBJECT* object, int skill, GameLogic::Entity::SlotLease target)
{
    if (!object)
        return false;

    switch (skill)
    {
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY:
            return EmitKillingBlow(*object, target);
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
            return EmitBeastUppercut(*object);
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
            return EmitChainDrive(*object);
        case AT_SKILL_ATT_UP_OURFORCES:
            return EmitPartyAttack(*object);
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
            return EmitPartyHealth(*object);
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY:
            return EmitPartyDefense(*object);
        case AT_SKILL_DRAGON_KICK:
            return EmitDragonKick(*object, target);
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR:
            return EmitDragonRoar(*object);
        case AT_SKILL_DARKSIDE:
        case AT_SKILL_DARKSIDE_STR:
            return EmitDarkside(*object);
        case AT_SKILL_OCCUPY:
            return EmitOccupy(*object);
        case AT_SKILL_PHOENIX_SHOT:
            return EmitPhoenixShot(*object, target);
        default:
            return false;
    }
}

bool CMonkSystem::EmitKillingBlow(OBJECT& object, GameLogic::Entity::SlotLease lease)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;
    vec3_t vPosition;
    if (const auto* target = GameLogic::Pets::ResolveCharacter(lease))
    {
        VectorCopy(target->Object.Position, vPosition);
    }
    else
    {
        VectorCopy(object.Position, vPosition);
    }
    object.Angle[2] = CreateAngle2D(object.Position, vPosition);
    CreateEffect(MODEL_WOLF_HEAD_EFFECT, object.Position, object.Angle, object.Light, 0, &object);
    CreateEffect(BITMAP_SBUMB, vPosition, object.Angle, object.Light, 0, &object, -1, 0, 0, 0, 2.1f);

    PlayBuffer(SOUND_RAGESKILL_THRUST);
    return true;
}

bool CMonkSystem::EmitBeastUppercut(OBJECT& object)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;
    CreateEffect(MODEL_DOWN_ATTACK_DUMMY_R, object.Position, object.Angle, object.Light, 0, &object);

    PlayBuffer(SOUND_RAGESKILL_STAMP);
    return true;
}

bool CMonkSystem::EmitChainDrive(OBJECT& object)
{
    CreateEffect(BITMAP_SWORDEFF, object.Position, object.Angle, object.Light, 0, &object);

    PlayBuffer(SOUND_RAGESKILL_GIANTSWING);
    return true;
}

bool CMonkSystem::EmitPartyAttack(OBJECT& object)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    vec3_t vLight;
    Vector(0.2f, 0.4f, 1.0f, vLight);

    CreateEffect(BITMAP_SWORD_EFFECT_MONO, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);

    for (int i = 0; i < 3; ++i)
    {
        Vector(0.6f, 0.65f, 1.0f, vLight);
        CreateEffect(MODEL_SHOCKWAVE_GROUND01, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0,
                     1.0f - (i * 0.15f));

        Vector(0.65f, 0.8f, 1.0f, vLight);
        CreateEffect(BITMAP_EVENT_CLOUD, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);
    }
    Vector(0.5f, 0.55f, 1.0f, vLight);
    CreateEffect(MODEL_WINDFOCE, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);

    Vector(0.5f, 0.55f, 0.9f, vLight);
    CreateEffect(BITMAP_MAGIC, object.Position, object.Angle, vLight, 13);
    return true;
}

bool CMonkSystem::EmitPartyHealth(OBJECT& object)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    vec3_t vLight;
    Vector(0.5f, 0.28f, 1.0f, vLight);
    CreateEffect(BITMAP_SWORD_EFFECT_MONO, object.Position, object.Angle, vLight, 1, &object, -1, 0, 0, 0, 1.0f);
    for (int i = 0; i < 3; ++i)
    {
        Vector(1.0f, 0.35f, 1.0f, vLight);
        CreateEffect(MODEL_SHOCKWAVE_GROUND01, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0,
                     1.0f - (i * 0.15f));

        Vector(0.8f, 0.4f, 1.0f, vLight);
        CreateEffect(BITMAP_EVENT_CLOUD, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);
    }
    Vector(0.85f, 0.2f, 1.0f, vLight);
    CreateEffect(MODEL_WINDFOCE, object.Position, object.Angle, vLight, 4, &object, -1, 0, 0, 0, 1.0f);

    Vector(0.78f, 0.2f, 1.0f, vLight);
    CreateEffect(BITMAP_MAGIC, object.Position, object.Angle, vLight, 13);
    return true;
}

bool CMonkSystem::EmitPartyDefense(OBJECT& object)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    vec3_t vLight;
    Vector(1.0f, 0.15f, 0.0f, vLight);
    CreateEffect(BITMAP_SWORD_EFFECT_MONO, object.Position, object.Angle, vLight, 2, &object, -1, 0, 0, 0, 1.0f);

    for (int i = 0; i < 3; ++i)
    {
        Vector(1.0f, 0.1f, 0.0f, vLight);
        CreateEffect(MODEL_SHOCKWAVE_GROUND01, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0,
                     1.0f - (i * 0.15f));

        Vector(1.0f, 0.3f, 0.2f, vLight);
        CreateEffect(BITMAP_EVENT_CLOUD, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);
    }
    Vector(1.0f, 0.2f, 0.0f, vLight);
    CreateEffect(MODEL_WINDFOCE, object.Position, object.Angle, vLight, 5, &object, -1, 0, 0, 0, 1.0f);

    Vector(1.0f, 0.15f, 0.0f, vLight);
    CreateEffect(BITMAP_MAGIC, object.Position, object.Angle, vLight, 13);
    return true;
}

bool CMonkSystem::EmitDragonKick(OBJECT& object, GameLogic::Entity::SlotLease lease)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    vec3_t vLight;
    Vector(0.7f, 0.7f, 1.0f, vLight);
    CreateEffect(MODEL_DRAGON_KICK_DUMMY, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);

    vec3_t Light, Position, P, dp, vAngle;

    auto* target = GameLogic::Pets::ResolveCharacter(lease);
    if (!target)
        return true;

    VectorCopy(target->Object.Position, Position);
    VectorCopy(object.Angle, vAngle);
    vAngle[2] = CreateAngle2D(object.Position, Position);

    float Matrix[3][4];
    Vector(0.f, 20.f, 0.f, P);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, object.Position, Position);
    Vector(0.8f, 0.9f, 1.6f, Light);
    CreateEffect(MODEL_MULTI_SHOT3, Position, vAngle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT3, Position, vAngle, Light, 0);

    Vector(0.f, 0.f, 0.f, P);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, object.Position, Position);

    CreateEffect(MODEL_MULTI_SHOT1, Position, vAngle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT1, Position, vAngle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT1, Position, vAngle, Light, 0);

    Vector(0.f, 20.f, 0.f, P);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, object.Position, Position);
    CreateEffect(MODEL_MULTI_SHOT2, Position, vAngle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT2, Position, vAngle, Light, 0);

    PlayBuffer(SOUND_RAGESKILL_DRAGONKICK);
    return true;
}

bool CMonkSystem::EmitDragonRoar(OBJECT& object)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    vec3_t vLight;
    Vector(1.0f, 1.0f, 1.0f, vLight);
    CreateEffect(BITMAP_LAVA, object.Position, object.Angle, vLight, 0, &object, -1, 0, 0, 0, 1.0f);

    CreateEffect(MODEL_BLOW_OF_DESTRUCTION, object.Position, object.Angle, vLight, 2, &object);

    InitLower();

    PlayBuffer(SOUND_RAGESKILL_DRAGONLOWER);
    return false;
}

bool CMonkSystem::EmitDarkside(OBJECT& object)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    vec3_t vLight;
    Vector(1.0f, 0.6f, 0.6f, vLight);
    CreateEffect(BITMAP_EVENT_CLOUD, object.Position, object.Angle, vLight, 1, &object, -1, 0, 0, 0, 1.0f);

    Vector(1.0f, 0.4f, 0.0f, vLight);
    CreateEffect(BITMAP_MAGIC, object.Position, object.Angle, vLight, 14);

    Vector(1.0f, 0.5f, 0.2f, vLight);
    CreateEffect(MODEL_WINDFOCE, object.Position, object.Angle, vLight, 2, &object, -1, 0, 0, 0, 1.0f);

    InitDummyCal();

    PlayBuffer(SOUND_RAGESKILL_DARKSIDE);
    return false;
}

bool CMonkSystem::EmitOccupy(OBJECT& object)
{
    vec3_t Light, Position, P, dp;

    float Matrix[3][4];
    Vector(0.f, 20.f, 0.f, P);
    AngleMatrix(object.Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, object.Position, Position);
    Vector(0.8f, 0.9f, 1.6f, Light);
    CreateEffect(MODEL_MULTI_SHOT3, Position, object.Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT3, Position, object.Angle, Light, 0);

    Vector(0.f, 0.f, 0.f, P);
    AngleMatrix(object.Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, object.Position, Position);

    CreateEffect(MODEL_MULTI_SHOT1, Position, object.Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT1, Position, object.Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT1, Position, object.Angle, Light, 0);

    Vector(0.f, 20.f, 0.f, P);
    AngleMatrix(object.Angle, Matrix);
    VectorRotate(P, Matrix, dp);
    VectorAdd(dp, object.Position, Position);
    CreateEffect(MODEL_MULTI_SHOT2, Position, object.Angle, Light, 0);
    CreateEffect(MODEL_MULTI_SHOT2, Position, object.Angle, Light, 0);
    return false;
}

bool CMonkSystem::EmitPhoenixShot(OBJECT& object, GameLogic::Entity::SlotLease lease)
{
    if (m_bUseEffectOnce)
        return false;

    m_bUseEffectOnce = true;

    auto* target = GameLogic::Pets::ResolveCharacter(lease);
    if (!target)
        return true;

    vec3_t Position, vAngle, Light;
    object.Owner = &target->Object;
    VectorCopy(target->Object.Position, Position);
    VectorCopy(object.Angle, vAngle);
    vAngle[2] = CreateAngle2D(object.Position, Position);
    Vector(1.f, 1.f, 1.f, Light);
    CreateEffect(MODEL_PHOENIX_SHOT, Position, vAngle, Light, 0, &object, -1, 0, 0, 0, 1.f);
    return false;
}

void CMonkSystem::InitLower()
{
    m_nLowerEffCnt = 0;
}

int CMonkSystem::GetLowerEffCnt()
{
    return m_nLowerEffCnt;
}

bool CMonkSystem::SetLowerEffEct()
{
    if (m_nLowerEffCnt > 3)
    {
        return false;
    }
    m_nLowerEffCnt++;

    return true;
}

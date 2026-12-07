// MonkSystem.cpp: implementation of the CMonkSystem class.
//
//////////////////////////////////////////////////////////////////////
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

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////
CMonkSystem g_CMonkSystem;

CMonkSystem::CMonkSystem()
{
    m_nRepeatedlyCnt = 0;
    memset(m_arrRepeatedly, 0, sizeof(DamageInfo) * MAX_REPEATEDLY);
    Init();
    RegistItem();

    SetSwordformGlovesItemType();
    InitLower();
}

CMonkSystem::~CMonkSystem()
{
    Destroy();
}

void CMonkSystem::Init()
{
    m_gloveModelsRegistered = false;
    m_gloveItemsRegistered = false;
    InitEffectOnce();
}

void CMonkSystem::Destroy()
{
    m_gloveModelsRegistered = false;
    m_gloveItemsRegistered = false;
    m_DarksideIndex.clear();
    m_DarkTargetIndex.clear();
}

bool CMonkSystem::SetRepeatedly(int _Damage, int _DamageType, bool _Double, bool _bEndRepeatedly)
{
    if (m_nRepeatedlyCnt < MAX_REPEATEDLY)
    {
        if (!_bEndRepeatedly)
        {
            if (m_nRepeatedlyCnt == MAX_REPEATEDLY - 1)
            {
                m_nRepeatedlyCnt = MAX_REPEATEDLY - 1;
                return false;
            }
        }

        m_arrRepeatedly[m_nRepeatedlyCnt].m_Damage     = _Damage;
        m_arrRepeatedly[m_nRepeatedlyCnt].m_DamageType = _DamageType;
        m_arrRepeatedly[m_nRepeatedlyCnt].m_Double     = _Double;
        m_nRepeatedlyCnt++;

        return true;
    }
    return false;
}

int CMonkSystem::GetRepeatedlyDamage(int _index)
{
    if (_index < 0 || _index >= m_nRepeatedlyCnt || _index >= MAX_REPEATEDLY)
        return 0;
    return m_arrRepeatedly[_index].m_Damage;
}

int CMonkSystem::GetRepeatedlyDamageType(int _index)
{
    if (_index < 0 || _index >= m_nRepeatedlyCnt || _index >= MAX_REPEATEDLY)
        return 0;
    return m_arrRepeatedly[_index].m_DamageType;
}

bool CMonkSystem::GetRepeatedlyDouble(int _index)
{
    if (_index < 0 || _index >= m_nRepeatedlyCnt || _index >= MAX_REPEATEDLY)
        return false;
    return m_arrRepeatedly[_index].m_Double;
}

int CMonkSystem::GetRepeatedlyCnt()
{
    return m_nRepeatedlyCnt;
}

bool CMonkSystem::SetRageSkillAni(int _nSkill, OBJECT* _pObj)
{
    switch (_nSkill)
    {
        case AT_SKILL_KILLING_BLOW:
        case AT_SKILL_KILLING_BLOW_STR:
        case AT_SKILL_KILLING_BLOW_MASTERY:
            SetAction(_pObj, PLAYER_SKILL_THRUST);
            return true;
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
            SetAction(_pObj, PLAYER_SKILL_STAMP);
            return true;
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
            SetAction(_pObj, PLAYER_SKILL_GIANTSWING);
            return true;
        case AT_SKILL_DARKSIDE:
        case AT_SKILL_DARKSIDE_STR:
            SetAction(_pObj, PLAYER_SKILL_DARKSIDE_READY);
            return true;
        case AT_SKILL_DRAGON_ROAR:
        case AT_SKILL_DRAGON_ROAR_STR:
            SetAction(_pObj, PLAYER_SKILL_DRAGONLORE);
            return true;
        case AT_SKILL_DRAGON_KICK:
            SetAction(_pObj, PLAYER_SKILL_DRAGONKICK);
            return true;
        case AT_SKILL_ATT_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES:
        case AT_SKILL_HP_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES:
        case AT_SKILL_DEF_UP_OURFORCES_STR:
        case AT_SKILL_DEF_UP_OURFORCES_MASTERY:
            return false;
    }
    return false;
}

bool CMonkSystem::IsRageHalfwaySkillAni(int _nSkill)
{
    switch (_nSkill)
    {
        case AT_SKILL_BEAST_UPPERCUT:
        case AT_SKILL_BEAST_UPPERCUT_STR:
        case AT_SKILL_BEAST_UPPERCUT_MASTERY:
        case AT_SKILL_CHAIN_DRIVE:
        case AT_SKILL_CHAIN_DRIVE_STR:
        case AT_SKILL_DRAGON_KICK:
            return true;
        default:
            return false;
    }
    return false;
}

bool CMonkSystem::SendAttackPacket(CHARACTER* _pCha, int _nMoveTarget, int _nSkill)
{
    if (!m_comboTarget.Resolve(_pCha, _nMoveTarget, _nSkill))
        return false;

    OBJECT* pObj = &_pCha->Object;

    BYTE TargetPosX = (BYTE)(_pCha->TargetPosition[0] / TERRAIN_SCALE);
    BYTE TargetPosY = (BYTE)(_pCha->TargetPosition[1] / TERRAIN_SCALE);

    vec3_t vDis;
    Vector(0.0f, 0.0f, 0.0f, vDis);
    VectorSubtract(_pCha->TargetPosition, _pCha->Object.Position, vDis);
    VectorNormalize(vDis);
    VectorScale(vDis, TERRAIN_SCALE, vDis);
    VectorSubtract(_pCha->TargetPosition, vDis, vDis);
    BYTE CharPosX = (BYTE)(vDis[0] / TERRAIN_SCALE);
    BYTE CharPosY = (BYTE)(vDis[1] / TERRAIN_SCALE);

    int TargetIndex = TERRAIN_INDEX(TargetPosX, TargetPosY);
    if (TargetIndex < 0 || TargetIndex >= TERRAIN_SIZE * TERRAIN_SIZE)
    {
        return false;
    }

    if ((TerrainWall[TargetIndex] & TW_NOMOVE) != TW_NOMOVE && (TerrainWall[TargetIndex] & TW_NOGROUND) != TW_NOGROUND)
    {
#ifdef SEND_POSITION_TO_SERVER
        // if(!InChaosCastle())
        SocketClient->ToGameServer()->SendInstantMoveRequest(CharPosX, CharPosY);
#endif

        const auto* target = m_comboTarget.Resolve(_pCha, _nMoveTarget, _nSkill);
        if (!target)
            return false;
        VectorCopy(target->Object.Position, _pCha->TargetPosition);
        //몬스터의 넉백효과의 의해 이펙트가 혼란스러움 방지
        if (!(pObj->CurrentAction == PLAYER_SKILL_GIANTSWING && m_btAttState == FRAME_SECONDATT))
            pObj->Angle[2] = CreateAngle2D(pObj->Position, _pCha->TargetPosition);

        SendRequestMagic(_nSkill, target->Key);
        return true;
    }

    return false;
}

bool CMonkSystem::RageFighterEffect(OBJECT* _pObj, int _Type)
{
    BMD* b = &Models[_Type];
    if (_pObj->CurrentAction == PLAYER_SKILL_DARKSIDE_READY)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        float fAlpha    = 1.0f;
        int   _nAniKey  = Models[_pObj->Type].Actions[PLAYER_SKILL_DARKSIDE_READY].NumAnimationKeys;
        float _nRoop    = (float)(180.0f / _nAniKey) * _pObj->AnimationFrame + 180.0f;
        fAlpha          = sinf(_nRoop * Q_PI / 180) * 0.7f + 1.0f;
        _pObj->Angle[2] = 45.0f;
        b->RenderBody(RENDER_TEXTURE, fAlpha, _pObj->BlendMesh, _pObj->BlendMeshLight, _pObj->BlendMeshTexCoordU,
                      _pObj->BlendMeshTexCoordV);
        return true;
    }
    else if (_pObj->CurrentAction == PLAYER_SKILL_DARKSIDE_ATTACK)
    {
        Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
        float fAlpha = _pObj->Alpha;
        VectorScale(b->BodyLight, fAlpha, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, fAlpha, _pObj->BlendMesh, _pObj->BlendMeshLight,
                      _pObj->BlendMeshTexCoordU, _pObj->BlendMeshTexCoordV);
        return true;
    }
    else if (_pObj->CurrentAction == PLAYER_SKILL_ATT_UP_OURFORCES ||
             _pObj->CurrentAction == PLAYER_SKILL_HP_UP_OURFORCES)
    {
        float fAlpha = 1.0f;
        if (_pObj->AnimationFrame < 4)
        {
            fAlpha = fAlpha - _pObj->AnimationFrame * 0.1f;
        }
        else if (_pObj->AnimationFrame > 8)
        {
            fAlpha = (_pObj->AnimationFrame - 6) * 0.1f + 0.4f;
        }
        else
        {
            fAlpha = 0.0f;
        }
        Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_COLOR, _pObj->Alpha, _pObj->BlendMesh, _pObj->BlendMeshLight,
                      _pObj->BlendMeshTexCoordU, _pObj->BlendMeshTexCoordV);
        b->RenderBody(RENDER_TEXTURE, fAlpha, _pObj->BlendMesh, _pObj->BlendMeshLight, _pObj->BlendMeshTexCoordU,
                      _pObj->BlendMeshTexCoordV);

        return false;
    }
    return false;
}

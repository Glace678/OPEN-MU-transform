// Purpose: Resolve rage fighter equipment model variants without allocation.
// Entry points: Model loading and glove equipment queries.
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

CItemEqualType::CItemEqualType()
{
    m_nModelType    = 0;
    m_nSubLeftType  = 0;
    m_nSubRightType = 0;
}

CItemEqualType::~CItemEqualType() {}

void CItemEqualType::SetModelType(int _ModelIndex, int _Left, int _Right)
{
    m_nModelType    = _ModelIndex;
    m_nSubLeftType  = _Left;
    m_nSubRightType = _Right;
}

namespace
{
struct MonkGlovePair
{
    int model;
    int left;
    int right;
};

constexpr std::array kMonkGloves{
    MonkGlovePair{MODEL_SACRED_GLOVE, MODEL_SWORD_32_LEFT, MODEL_SWORD_32_RIGHT},
    MonkGlovePair{MODEL_STORM_HARD_GLOVE, MODEL_SWORD_33_LEFT, MODEL_SWORD_33_RIGHT},
    MonkGlovePair{MODEL_PIERCING_BLADE_GLOVE, MODEL_SWORD_34_LEFT, MODEL_SWORD_34_RIGHT},
    MonkGlovePair{MODEL_PHOENIX_SOUL_STAR, MODEL_SWORD_35_LEFT, MODEL_SWORD_35_RIGHT},
};

constexpr const MonkGlovePair* FindGloveByModel(int model)
{
    for (const auto& pair : kMonkGloves)
    {
        if (pair.model == model)
            return &pair;
    }
    return nullptr;
}
}

void CMonkSystem::RegistItem()
{
    m_gloveModelsRegistered = true;
    m_nTotalCnt = static_cast<int>(kMonkGloves.size());
}

void CMonkSystem::LoadModelItem()
{
    gLoadData.AccessModel(MODEL_SACRED_GLOVE, L"Data\\Item\\", L"Sword33");
    gLoadData.AccessModel(MODEL_SWORD_32_LEFT, L"Data\\Item\\", L"SwordL33");
    gLoadData.AccessModel(MODEL_SWORD_32_RIGHT, L"Data\\Item\\", L"SwordR33");

    gLoadData.AccessModel(MODEL_STORM_HARD_GLOVE, L"Data\\Item\\", L"Sword34");
    gLoadData.AccessModel(MODEL_SWORD_33_LEFT, L"Data\\Item\\", L"SwordL34");
    gLoadData.AccessModel(MODEL_SWORD_33_RIGHT, L"Data\\Item\\", L"SwordR34");

    gLoadData.AccessModel(MODEL_PIERCING_BLADE_GLOVE, L"Data\\Item\\", L"Sword35");
    gLoadData.AccessModel(MODEL_SWORD_34_LEFT, L"Data\\Item\\", L"SwordL35");
    gLoadData.AccessModel(MODEL_SWORD_34_RIGHT, L"Data\\Item\\", L"SwordR35");

    gLoadData.AccessModel(MODEL_PHOENIX_SOUL_STAR, L"Data\\Item\\", L"Sword36");
    gLoadData.AccessModel(MODEL_SWORD_35_LEFT, L"Data\\Item\\", L"Sword36L");
    gLoadData.AccessModel(MODEL_SWORD_35_RIGHT, L"Data\\Item\\", L"Sword36R");

    gLoadData.AccessModel(MODEL_ARMORINVEN_60, L"Data\\player\\", L"Armor_inventory60");
    gLoadData.AccessModel(MODEL_ARMORINVEN_61, L"Data\\player\\", L"ArmorMale61_inventory");
    gLoadData.AccessModel(MODEL_ARMORINVEN_62, L"Data\\player\\", L"ArmorMale62_inventory");
    gLoadData.AccessModel(MODEL_ARMORINVEN_74, L"Data\\player\\", L"ArmorMale74_inven");
}

void CMonkSystem::LoadModelItemTexture()
{
    gLoadData.OpenTexture(MODEL_SACRED_GLOVE, L"player\\");
    gLoadData.OpenTexture(MODEL_SWORD_32_LEFT, L"player\\");
    gLoadData.OpenTexture(MODEL_SWORD_32_RIGHT, L"player\\");

    gLoadData.OpenTexture(MODEL_STORM_HARD_GLOVE, L"Item\\");
    gLoadData.OpenTexture(MODEL_SWORD_33_LEFT, L"Item\\");
    gLoadData.OpenTexture(MODEL_SWORD_33_RIGHT, L"Item\\");

    gLoadData.OpenTexture(MODEL_PIERCING_BLADE_GLOVE, L"player\\");
    gLoadData.OpenTexture(MODEL_SWORD_34_LEFT, L"player\\");
    gLoadData.OpenTexture(MODEL_SWORD_34_RIGHT, L"player\\");

    gLoadData.OpenTexture(MODEL_PHOENIX_SOUL_STAR, L"player\\");
    gLoadData.OpenTexture(MODEL_SWORD_35_LEFT, L"player\\");
    gLoadData.OpenTexture(MODEL_SWORD_35_RIGHT, L"player\\");

    gLoadData.OpenTexture(MODEL_ARMORINVEN_60, L"player\\");
    gLoadData.OpenTexture(MODEL_ARMORINVEN_61, L"player\\");
    gLoadData.OpenTexture(MODEL_ARMORINVEN_62, L"player\\");
    gLoadData.OpenTexture(MODEL_ARMORINVEN_74, L"player\\");
}

int CMonkSystem::GetSubItemType(int model, int left)
{
    const auto* glove = m_gloveModelsRegistered ? FindGloveByModel(model) : nullptr;
    if (!glove)
        return model;

    return left ? glove->left : glove->right;
}

int CMonkSystem::GetModelItemType(int model)
{
    if (!m_gloveModelsRegistered)
        return model;

    for (const auto& pair : kMonkGloves)
    {
        if (pair.left == model || pair.right == model)
            return pair.model;
    }
    return model;
}

int CMonkSystem::OrginalTypeCommonItemMonk(int _ModifyType)
{
    if (_ModifyType >= MODEL_HELM_MONK && _ModifyType <= MODEL_BOOTS_MONK + MODEL_ITEM_COMMONCNT_RAGEFIGHTER)
    {
        int nItemType    = (_ModifyType - MODEL_HELM_MONK) / MODEL_ITEM_COMMONCNT_RAGEFIGHTER + 7;
        int nItemSubType = (_ModifyType - MODEL_HELM_MONK) % MODEL_ITEM_COMMONCNT_RAGEFIGHTER + 5;

        int OrgItemType    = (nItemType == 10) ? nItemType + 1 : nItemType;
        int OrgItemSubType = (nItemSubType >= 7) ? nItemSubType + 1 : nItemSubType;
        _ModifyType        = OrgItemType * MAX_ITEM_INDEX + OrgItemSubType + MODEL_ITEM;
    }
    return _ModifyType;
}

int CMonkSystem::ModifyTypeCommonItemMonk(int _OrginalType)
{
    int nItemType                                     = (_OrginalType - MODEL_ITEM) / MAX_ITEM_INDEX;
    int nItemSubType                                  = (_OrginalType - MODEL_ITEM) % MAX_ITEM_INDEX;
    int nCommonItem[MODEL_ITEM_COMMONCNT_RAGEFIGHTER] = {5, 6, 8, 9};

    if (nItemType >= 7 && nItemType <= 11)
    {
        for (int i = 0; i < MODEL_ITEM_COMMONCNT_RAGEFIGHTER; ++i)
        {
            if (nItemSubType == nCommonItem[i])
            {
                int _TempItemType = (nItemType == 11) ? nItemType - 1 : nItemType;
                _OrginalType      = MODEL_HELM_MONK + (_TempItemType - 7) * MODEL_ITEM_COMMONCNT_RAGEFIGHTER + i;
                break;
            }
        }
    }

    return _OrginalType;
}

bool CMonkSystem::IsRagefighterCommonWeapon(CLASS_TYPE _Class, int _Type)
{
    if ((gCharacterManager.GetBaseClass(_Class) == CLASS_RAGEFIGHTER) &&
        ((_Type == MODEL_KRIS) || (_Type == MODEL_SHORT_SWORD) || (_Type == MODEL_SMALL_AXE) ||
         (_Type == MODEL_HAND_AXE) || (_Type == MODEL_TOMAHAWK) || (_Type == MODEL_SMALLMACE) ||
         (_Type == MODEL_MORNING_STAR) || (_Type == MODEL_FLAIL) || (_Type == MODEL_GREAT_HAMMER) ||
         (_Type == MODEL_CRYSTAL_MORNING_STAR)))
    {
        return true;
    }

    return false;
}

bool CMonkSystem::IsSwordformGloves(int model)
{
    return m_gloveModelsRegistered && FindGloveByModel(EqualItemModelType(model)) != nullptr;
}

void CMonkSystem::RenderPhoenixGloves(CHARACTER* _pCha, BYTE _Hand)
{
    PART_t* w   = &_pCha->Weapon[_Hand];
    w->LinkBone = _Hand ? 37 : 28;
    RenderLinkObject(_Hand ? 100.f : 80.f, 10.0, -75.0, _pCha, w, MODEL_SWORD_35_WING, 0, 0, true, true, 0, 1);
}

void CMonkSystem::RenderSwordformGloves(CHARACTER* _pCha, int _ModelType, int _Hand, float _Alpha, bool _Translate,
                                        int _Select)
{
    PART_t* w = &_pCha->Weapon[_Hand];
    RenderPartObject(&_pCha->Object, ModifyTypeSwordformGloves(_ModelType, _Hand), w, _pCha->Light, _Alpha, w->Level,
                     w->ExcellentFlags, w->AncientDiscriminator, false, false, _Translate, _Select);
}

int CMonkSystem::ModifyTypeSwordformGloves(int _ModelType, int _LeftHand)
{
    return GetSubItemType(_ModelType, _LeftHand);
}

int CMonkSystem::EqualItemModelType(int _Type)
{
    return GetModelItemType(_Type);
}

void CMonkSystem::MoveBlurEffect(CHARACTER* _pCha, OBJECT* _pObj, BMD* pModel)
{
    if (_pCha == NULL)
        return;
    if (_pObj == NULL)
        return;
    if (pModel == NULL)
        return;

    BMD*   b = &Models[_pObj->Type];
    vec3_t Light;
    vec3_t StartPos, StartLocal, EndPos, EndLocal;
    float  fDelay          = 10.0f;
    float  fPlaySpeed      = b->Actions[_pObj->CurrentAction].PlaySpeed * FPS_ANIMATION_FACTOR;
    float  fSpeedPerFrame  = fPlaySpeed / fDelay;
    float  fAnimationFrame = _pObj->AnimationFrame - fPlaySpeed;

    if (fAnimationFrame > 5.5f)
        return;

    for (int i = 0; i < fDelay; i++)
    {
        b->Animation(BoneTransform, fAnimationFrame, _pObj->PriorAnimationFrame, _pObj->PriorAction, _pObj->Angle,
                     _pObj->HeadAngle);

        Vector(1.0f, 1.0f, 1.0f, Light);
        int _LeftHand = 0;
        if (_pObj->CurrentAction == PLAYER_ATTACK_SWORD_LEFT1 || _pObj->CurrentAction == PLAYER_ATTACK_SWORD_LEFT2)
            _LeftHand = 1;

        Vector(-30.0f, 0.0f, 0.0f, StartLocal);
        Vector(30.0f, 0.0f, 0.0f, EndLocal);

        b->TransformPosition(BoneTransform[_pCha->Weapon[_LeftHand].LinkBone], StartLocal, StartPos, false);
        b->TransformPosition(BoneTransform[_pCha->Weapon[_LeftHand].LinkBone], EndLocal, EndPos, false);
        CreateBlur(_pCha, StartPos, EndPos, Light, 5, true);

        fAnimationFrame += fSpeedPerFrame;
    }
}

void CMonkSystem::SetSwordformGlovesItemType()
{
    m_gloveItemsRegistered = m_gloveItemsRegistered || m_gloveModelsRegistered;
}

bool CMonkSystem::IsSwordformGlovesItemType(int itemType)
{
    if (!m_gloveItemsRegistered)
        return false;

    for (const auto& pair : kMonkGloves)
    {
        if (pair.model % MODEL_ITEM == itemType)
            return true;
    }
    return false;
}

bool CMonkSystem::RageEquipmentWeapon(int _Index, short _ItemType)
{
    int   _OtherEquip = (_Index == EQUIPMENT_WEAPON_LEFT) ? EQUIPMENT_WEAPON_RIGHT : EQUIPMENT_WEAPON_LEFT;
    ITEM* pOtherHand  = &CharacterMachine->Equipment[_OtherEquip];

    if (g_CMonkSystem.IsSwordformGlovesItemType(_ItemType))
    {
        if (pOtherHand->Type == -1)
            return true;
        else if (!g_CMonkSystem.IsSwordformGlovesItemType(pOtherHand->Type))
            return false;
    }
    else
    {
        if (pOtherHand->Type == -1)
            return true;
        else if (g_CMonkSystem.IsSwordformGlovesItemType(pOtherHand->Type))
            return false;
    }
    return true;
}

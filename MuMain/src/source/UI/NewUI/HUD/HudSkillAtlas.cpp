// Purpose: Resolve skill atlas icons, badges, and cooldown masks.
// Entry points: CNewUISkillList icon and delay rendering.
// Collaborators: The main HUD and shared layout bridge.
// Invariant: Advisory availability preserves the runtime cast eligibility rules.
#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"

#include <optional>
#include <array>
#include <cmath>
#include <algorithm>
#include "I18N/All.h"

#include "UI/NewUI/HUD/NewUIMainFrameWindow.h"  // self
#include "UI/NewUI/HUD/HudBarLayoutSpec.h"
#include "UI/NewUI/Widgets/NewUIRenderNumber.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/Widgets/UIBaseDef.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInventory.h"

#include "GameLogic/Items/CSItemOption.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "UI/NewUI/HUD/Skills/SkillTooltip.h"
#include "Core/Time/CTimCheck.h"
#include "GameLogic/Social/MonkSystem.h"

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "GameShop/InGameShopSystem.h"
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

#include "UI/NewUI/HUD/HudBarPresentation.h"

using namespace UI::HUD::Presentation;

namespace
{
constexpr float kSkillAtlasSize = 256.f;
struct SkillAtlasCell { float u; float v; int kind; };

void CheckSkillAttributeAndMountRestrictions(ActionSkillType skillType, BYTE skillUseType, bool& unavailable)
{
    if (!gSkillManager.AreSkillAttributeRequirementsMet(skillType))
    {
        unavailable = true;
    }

    if (IsCanBCSkill(skillType) == false)
    {
        unavailable = true;
    }
    if (g_isCharacterBuff((&Hero->Object), eBuff_AddSkill) && skillUseType == SKILL_USE_TYPE_BRAND)
    {
        unavailable = true;
    }
    auto isSittingOnPet = (Hero->Helper.Type == MODEL_HORN_OF_UNIRIA || Hero->Helper.Type == MODEL_HORN_OF_DINORANT ||
                           Hero->Helper.Type == MODEL_HORN_OF_FENRIR);
    if (skillType == AT_SKILL_IMPALE && !isSittingOnPet)
    {
        unavailable = true;
    }

    if (skillType == AT_SKILL_IMPALE && isSittingOnPet)
    {
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;
        if ((leftWeaponType < ITEM_SPEAR || leftWeaponType >= ITEM_BOW) &&
            (rightWeaponType < ITEM_SPEAR || rightWeaponType >= ITEM_BOW))
        {
            unavailable = true;
        }
    }

    if (isSittingOnPet && ((skillType >= AT_SKILL_BLOCKING && skillType <= AT_SKILL_SLASH) ||
                           skillType == AT_SKILL_FALLING_SLASH_STR || skillType == AT_SKILL_LUNGE_STR ||
                           skillType == AT_SKILL_CYCLONE_STR || skillType == AT_SKILL_CYCLONE_STR_MG ||
                           skillType == AT_SKILL_SLASH_STR))
    {
        unavailable = true;
    }

    if ((skillType == AT_SKILL_POWER_SLASH || skillType == AT_SKILL_POWER_SLASH_STR) && isSittingOnPet)
    {
        unavailable = true;
    }
}

void CheckPartyAndPetRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (skillType == AT_SKILL_PARTY_TELEPORT && PartyNumber <= 0)
    {
        unavailable = true;
    }

    if (skillType == AT_SKILL_PARTY_TELEPORT &&
        (IsDoppelGanger1() || IsDoppelGanger2() || IsDoppelGanger3() || IsDoppelGanger4()))
    {
        unavailable = true;
    }

    if (skillType == AT_SKILL_EARTHSHAKE || skillType == AT_SKILL_EARTHSHAKE_STR ||
        skillType == AT_SKILL_EARTHSHAKE_MASTERY)
    {
        BYTE byDarkHorseLife = 0;
        byDarkHorseLife      = CharacterMachine->Equipment[EQUIPMENT_HELPER].Durability;
        if (byDarkHorseLife == 0 || Hero->Helper.Type != MODEL_DARK_HORSE_ITEM)
        {
            unavailable = true;
        }
    }
#ifdef PJH_FIX_SPRIT
    /*\ubc15\uc885\ud6c8*/
    if (skillType >= AT_PET_COMMAND_DEFAULT && skillType < AT_PET_COMMAND_END)
    {
        int      iCharisma = CharacterAttribute->Charisma + CharacterAttribute->AddCharisma;
        PET_INFO PetInfo;
        giPetManager::GetPetInfo(PetInfo, 421 - PET_TYPE_DARK_SPIRIT);
        int RequireCharisma = (185 + (PetInfo.m_wLevel * 15));
        if (RequireCharisma > iCharisma)
        {
            unavailable = true;
        }
    }
#endif  //PJH_FIX_SPRIT
    if ((skillType == AT_SKILL_INFINITY_ARROW) || (skillType == AT_SKILL_INFINITY_ARROW_STR) ||
        (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY) || (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY_STR) ||
        (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY))
    {
        if ((g_isCharacterBuff((&Hero->Object), eBuff_InfinityArrow)) ||
            (g_isCharacterBuff((&Hero->Object), eBuff_SwellOfMagicPower)))
        {
            unavailable = true;
        }
    }
}

void CheckWeaponAndAttributeRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (skillType == AT_SKILL_FIRE_SLASH || skillType == AT_SKILL_FIRE_SLASH_STR)
    {
        WORD       Strength;
        const WORD wRequireStrength = 596;
        Strength                    = CharacterAttribute->Strength + CharacterAttribute->AddStrength;
        if (Strength < wRequireStrength)
        {
            unavailable = true;
        }
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;

        const bool rightIsStaff = rightWeaponType >= ITEM_STAFF && rightWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        const bool leftIsStaff = leftWeaponType >= ITEM_STAFF && leftWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        if (rightWeaponType == -1 || rightIsStaff || leftIsStaff)
        {
            unavailable = true;
        }
    }

    switch (skillType)
    {

        case AT_SKILL_ICE_ARROW:
        case AT_SKILL_ICE_ARROW_STR: {
            WORD       Dexterity;
            const WORD wRequireDexterity = 646;
            Dexterity                    = CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity;
            if (Dexterity < wRequireDexterity)
            {
                unavailable = true;
            }
        }
        break;
    }

    if (skillType == AT_SKILL_TWISTING_SLASH || skillType == AT_SKILL_TWISTING_SLASH_STR ||
        skillType == AT_SKILL_TWISTING_SLASH_STR_MG || skillType == AT_SKILL_TWISTING_SLASH_MASTERY ||
        skillType == AT_SKILL_RAGEFUL_BLOW || skillType == AT_SKILL_RAGEFUL_BLOW_STR ||
        skillType == AT_SKILL_RAGEFUL_BLOW_MASTERY || skillType == AT_SKILL_DEATHSTAB ||
        skillType == AT_SKILL_DEATHSTAB_STR)
    {
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;

        const bool rightIsStaff = rightWeaponType >= ITEM_STAFF && rightWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        const bool leftIsStaff = leftWeaponType >= ITEM_STAFF && leftWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        if (rightWeaponType == -1 || rightIsStaff || leftIsStaff)
        {
            unavailable = true;
        }
    }
}

void CheckCastleRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (gMapManager.InChaosCastle() == true)
    {
        if (skillType == AT_SKILL_EARTHSHAKE || skillType == AT_SKILL_EARTHSHAKE_STR ||
            skillType == AT_SKILL_EARTHSHAKE_MASTERY || skillType == AT_SKILL_RIDER ||
            (static_cast<int>(skillType) >= static_cast<int>(AT_PET_COMMAND_DEFAULT) &&
             static_cast<int>(skillType) <= static_cast<int>(AT_PET_COMMAND_TARGET)))
        {
            unavailable = true;
        }
    }
    else
    {
        if (skillType == AT_SKILL_EARTHSHAKE || skillType == AT_SKILL_EARTHSHAKE_STR ||
            skillType == AT_SKILL_EARTHSHAKE_MASTERY)
        {
            BYTE byDarkHorseLife = 0;
            byDarkHorseLife      = CharacterMachine->Equipment[EQUIPMENT_HELPER].Durability;
            if (byDarkHorseLife == 0)
            {
                unavailable = true;
            }
        }
    }
}

void CheckRageFighterRestrictions(ActionSkillType skillType, bool& unavailable)
{
    if (!g_CMonkSystem.IsSwordformGlovesUseSkill(skillType))
    {
        unavailable = true;
    }
    if (g_CMonkSystem.IsRideNotUseSkill(skillType, Hero->Helper.Type))
    {
        unavailable = true;
    }

    ITEM* pLeftRing  = &CharacterMachine->Equipment[EQUIPMENT_RING_LEFT];
    ITEM* pRightRing = &CharacterMachine->Equipment[EQUIPMENT_RING_RIGHT];

    if (g_CMonkSystem.IsChangeringNotUseSkill(pLeftRing->Type, pRightRing->Type, pLeftRing->Level, pRightRing->Level) &&
        (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER))
    {
        unavailable = true;
    }
}

std::optional<SkillAtlasCell> FindCreatureSkillCell(ActionSkillType skillType, float width, float height)
{
    if (static_cast<int>(skillType) >= static_cast<int>(AT_PET_COMMAND_DEFAULT) &&
        static_cast<int>(skillType) <= static_cast<int>(AT_PET_COMMAND_END))
    {
        return SkillAtlasCell{((static_cast<int>(skillType) - AT_PET_COMMAND_DEFAULT) % 8) * width / kSkillAtlasSize,
                ((static_cast<int>(skillType) - AT_PET_COMMAND_DEFAULT) / 8) * height / kSkillAtlasSize,
                              SEASON3B::KOS_COMMAND};
    }
    if (skillType == AT_SKILL_PLASMA_STORM_FENRIR)
    {
        return SkillAtlasCell{4 * width / kSkillAtlasSize,
                0.f, SEASON3B::KOS_COMMAND};
    }
    if ((skillType >= AT_SKILL_ALICE_DRAINLIFE && skillType <= AT_SKILL_ALICE_THORNS))
    {
        return SkillAtlasCell{((skillType - AT_SKILL_ALICE_DRAINLIFE) % 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_ALICE_SLEEP && skillType <= AT_SKILL_ALICE_BLIND)
    {
        return SkillAtlasCell{((skillType - AT_SKILL_ALICE_SLEEP + 4) % 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_ALICE_BERSERKER)
    {
        return SkillAtlasCell{10 * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_ALICE_WEAKNESS && skillType <= AT_SKILL_ALICE_ENERVATION)
    {
        return SkillAtlasCell{(skillType - AT_SKILL_ALICE_WEAKNESS + 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_SUMMON_EXPLOSION && skillType <= AT_SKILL_SUMMON_REQUIEM)
    {
        return SkillAtlasCell{((skillType - AT_SKILL_SUMMON_EXPLOSION + 6) % 8) * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_SUMMON_POLLUTION)
    {
        return SkillAtlasCell{11 * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    return std::nullopt;
}

std::optional<SkillAtlasCell> FindSpecialClassSkillCell(
    ActionSkillType skillType, float width, float height, bool& unavailable)
{
    if (skillType == AT_SKILL_STRIKE_OF_DESTRUCTION)
    {
        return SkillAtlasCell{7 * width / kSkillAtlasSize,
                2 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_CHAOTIC_DISEIER)
    {
        return SkillAtlasCell{3 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_RECOVER)
    {
        return SkillAtlasCell{9 * width / kSkillAtlasSize,
                2 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_MULTI_SHOT)
    {
        if (gCharacterManager.GetEquipedBowType_Skill() == BOWTYPE_NONE)
        {
            unavailable = true;
        }

        return SkillAtlasCell{0 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_FLAME_STRIKE)
    {
        int leftWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT].Type;
        int rightWeaponType = CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT].Type;

        const bool rightIsStaff = rightWeaponType >= ITEM_STAFF && rightWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        const bool leftIsStaff = leftWeaponType >= ITEM_STAFF && leftWeaponType < ITEM_STAFF + MAX_ITEM_INDEX;
        if (rightWeaponType == -1 || rightIsStaff || leftIsStaff)
        {
            unavailable = true;
        }

        return SkillAtlasCell{1 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_GIGANTIC_STORM)
    {
        return SkillAtlasCell{2 * width / kSkillAtlasSize,
                8 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_LIGHTNING_SHOCK)
    {
        return SkillAtlasCell{2 * width / kSkillAtlasSize,
                3 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    if (skillType == AT_SKILL_EXPANSION_OF_WIZARDRY)
    {
        return SkillAtlasCell{8 * width / kSkillAtlasSize,
                2 * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    return std::nullopt;
}

SkillAtlasCell FindStandardSkillCell(
    ActionSkillType skillType, BYTE skillUseType, int iconIndex, float width, float height)
{
    if (skillUseType == 4)
    {
        return {(width / kSkillAtlasSize) * (iconIndex % 12),
                (height / kSkillAtlasSize) * ((iconIndex / 12) + 4), SEASON3B::KOS_SKILL2};
    }
    if (skillType >= AT_SKILL_KILLING_BLOW)
    {
        return {((skillType - AT_SKILL_KILLING_BLOW) % 12) * width / kSkillAtlasSize,
                ((skillType - AT_SKILL_KILLING_BLOW) / 12) * height / kSkillAtlasSize, SEASON3B::KOS_SKILL3};
    }
    if (skillType >= AT_SKILL_SPIRAL_SLASH)
    {
        return {((skillType - AT_SKILL_SPIRAL_SLASH) % 8) * width / kSkillAtlasSize,
                ((skillType - AT_SKILL_SPIRAL_SLASH) / 8) * height / kSkillAtlasSize, SEASON3B::KOS_SKILL2};
    }
    const auto cell = skillType - 1;
    return {(cell % 8) * width / kSkillAtlasSize, (cell / 8) * height / kSkillAtlasSize, SEASON3B::KOS_SKILL1};
}

SkillAtlasCell ResolveSkillAtlasCell(
    ActionSkillType skillType, BYTE skillUseType, int iconIndex, float width, float height, bool& unavailable)
{
    if (!g_csItemOption.IsNonWeaponSkillOrIsSkillEquipped(skillType))
        unavailable = true;

    if (const auto creature = FindCreatureSkillCell(skillType, width, height))
        return *creature;
    if (const auto special = FindSpecialClassSkillCell(skillType, width, height, unavailable))
        return *special;
    return FindStandardSkillCell(skillType, skillUseType, iconIndex, width, height);
}
}

void SEASON3B::CNewUISkillList::DrawSkillAtlasIcon(
    ActionSkillType skillType, int iconIndex, int atlasKind, float u, float v, float x, float y,
    float width, float height, bool unavailable)
{
    const SkillAtlasCell atlas{u, v, atlasKind};
    int texture = 0;
    switch (atlas.kind)
    {
        case KOS_COMMAND: {
            texture = IMAGE_COMMAND;
        }
        break;
        case KOS_SKILL1: {
            texture = IMAGE_SKILL1;
        }
        break;
        case KOS_SKILL2: {
            texture = IMAGE_SKILL2;
        }
        break;
        case KOS_SKILL3: {
            texture = IMAGE_SKILL3;
        }
        break;
    }

    const auto rect = HudLayout().Rect(x, y, width, height);
    const float drawX = rect.left;
    const float drawY = rect.top;
    const float drawW = rect.Width();
    const float drawH = rect.Height();

    if (skillType >= AT_SKILL_MASTER_BEGIN)
    {
        constexpr float atlasSize = 512.f;
        constexpr float iconWidth = 20.f / atlasSize;
        constexpr float iconHeight = 28.f / atlasSize;
        constexpr int iconsPerRow = 25;
        const int masterTexture = BITMAP_INTERFACE_MASTER_BEGIN + (unavailable ? 3 : 2);
        const float iconU = iconWidth * (iconIndex % iconsPerRow);
        const float iconV = iconHeight * (iconIndex / iconsPerRow);
        RenderImage(masterTexture, drawX, drawY, drawW, drawH, iconU, iconV, iconWidth, iconHeight);
        return;
    }

    if (unavailable == true)
    {
        texture += 6;
    }

    if (texture != 0)
        RenderBitmap(texture, drawX, drawY, drawW, drawH, atlas.u, atlas.v,
                     width / kSkillAtlasSize, height / kSkillAtlasSize);
}

void SEASON3B::CNewUISkillList::DrawSkillHotKeyLabel(int skillIndex, float x, float y)
{
    int hotKeyNumber = -1;
    for (int i = 0; i < SKILLHOTKEY_COUNT; ++i)
    {
        if (m_iHotKeySkillType[i] == skillIndex)
        {
            hotKeyNumber = i;
            break;
        }
    }

    if (hotKeyNumber != -1)
    {
        glColor3f(1.f, 0.9f, 0.8f);
        RenderHudNumber(x + 20.f, y + 20.f, hotKeyNumber);
        glColor3f(1.f, 1.f, 1.f);
    }
}


void SEASON3B::CNewUISkillList::RenderSkillIcon(int skillIndex, float x, float y, float width, float height)
{
    ActionSkillType skillType = AT_SKILL_UNDEFINED;
    if (skillIndex >= AT_PET_COMMAND_DEFAULT && skillIndex < AT_PET_COMMAND_END)
    {
        skillType = static_cast<ActionSkillType>(skillIndex);
    }
    else if (skillIndex >= 0 && skillIndex < MAX_MAGIC)
    {
        skillType = CharacterAttribute->Skill[skillIndex];
    }

    if (skillType <= 0 || skillType >= MAX_SKILLS)
    {
        return;
    }

    const BYTE skillUseType = SkillAttribute[skillType].SkillUseType;
    const int iconIndex = SkillAttribute[skillType].Magic_Icon;
    bool unavailable = false;
    CheckSkillAttributeAndMountRestrictions(skillType, skillUseType, unavailable);
    CheckPartyAndPetRestrictions(skillType, unavailable);
    CheckWeaponAndAttributeRestrictions(skillType, unavailable);
    CheckCastleRestrictions(skillType, unavailable);
    CheckRageFighterRestrictions(skillType, unavailable);

    const auto atlas = ResolveSkillAtlasCell(skillType, skillUseType, iconIndex, width, height, unavailable);
    DrawSkillAtlasIcon(skillType, iconIndex, atlas.kind, atlas.u, atlas.v, x, y, width, height, unavailable);
    DrawSkillHotKeyLabel(skillIndex, x, y);

    if ((skillType == AT_SKILL_CHAIN_DRIVE || skillType == AT_SKILL_CHAIN_DRIVE_STR ||
         skillType == AT_SKILL_DRAGON_KICK || skillType == AT_SKILL_DRAGON_ROAR ||
         skillType == AT_SKILL_DRAGON_ROAR_STR) &&
        (unavailable))
        return;

    if ((skillType != AT_SKILL_INFINITY_ARROW) && (skillType != AT_SKILL_INFINITY_ARROW_STR) &&
        (skillType != AT_SKILL_EXPANSION_OF_WIZARDRY) && (skillType != AT_SKILL_EXPANSION_OF_WIZARDRY_STR) &&
        (skillType != AT_SKILL_EXPANSION_OF_WIZARDRY_MASTERY))
    {
        const auto rect = HudLayout().Rect(x, y, width, height);
        RenderSkillDelay(skillIndex, rect.left, rect.top, rect.Width(), rect.Height());
    }
}

void SEASON3B::CNewUISkillList::RenderSkillDelay(int iIndex, float x, float y, float width, float height)
{
    int iSkillDelay = CharacterAttribute->SkillDelay[iIndex];
    if (iSkillDelay > 0)
    {
        int iSkillType = CharacterAttribute->Skill[iIndex];

        if (iSkillType == AT_SKILL_PLASMA_STORM_FENRIR)
        {
            if (!CheckAttack())
            {
                return;
            }
        }

        int iSkillMaxDelay = Network::SoloSheet::Delay(iSkillType, SkillAttribute[iSkillType].Delay);

        auto fPersent = (float)(iSkillDelay / (float)iSkillMaxDelay);

        EnableAlphaTest();
        glColor4f(1.f, 0.5f, 0.5f, 0.5f);
        float fdeltaH = height * fPersent;
        RenderColor(x, y + height - fdeltaH, width, fdeltaH);
        EndRenderColor();
    }
}

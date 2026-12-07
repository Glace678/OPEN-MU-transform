// Inventory equipment eligibility rules.
// Evaluate class, slot and character requirements independently.
// Keep map and pet restrictions separate from panel input.
// The public controller composes these checks in their original order.

#include "Network/Server/SoloBudgetSheet.h"
#include "stdafx.h"
#include "UI/NewUI/SidePanel.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/NewUI/NewUISystem.h"
#include "I18N/All.h"
extern bool SelectFlag;
#ifdef _EDITOR
#include "UI/Console/MuEditorConsoleUI.h"
#endif
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Engine/AI/GOBoid.h"
#include "Render/Effects/ZzzEffect.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Character/CSParts.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "GameLogic/Quests/CSQuest.h"
#include "Guild/UIGuildInfo.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Items/CSItemOption.h"
#include "World/MapInfra/MapManager.h"
#include "Network/Server/SocketSystem.h"
#include "World/MapInfra/PortalMgr.h"
#ifdef CSK_FIX_BLUELUCKYBAG_MOVECOMMAND
#include "GameLogic/Events/Event.h"
#endif  // CSK_FIX_BLUELUCKYBAG_MOVECOMMAND
#include "GameLogic/Items/ChangeRingManager.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzInterface.h"

using namespace SEASON3B;


namespace
{
bool HasEquipmentClass(const ITEM* pItem, const ITEM_ATTRIBUTE* pItemAttr)
{
    bool bEquipable = false;
    if (pItemAttr->RequireClass[gCharacterManager.GetBaseClass(Hero->Class)])
        bEquipable = true;

    else if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK && pItemAttr->RequireClass[CLASS_WIZARD] &&
             pItemAttr->RequireClass[CLASS_KNIGHT])
        bEquipable = true;

    const BYTE byFirstClass = gCharacterManager.GetBaseClass(Hero->Class);
    const BYTE byStepClass  = gCharacterManager.GetStepClass(Hero->Class);
    if (pItem->hasSoloQuote) bEquipable = pItem->soloQuote[9] != 0;
    if (!pItem->hasSoloQuote && pItemAttr->RequireClass[byFirstClass] > byStepClass)
    {
        return false;
    }

    return bEquipable;
}

bool FitsEquipmentSlot(int iIndex, const ITEM* pItem, const ITEM_ATTRIBUTE* pItemAttr)
{
    bool bEquipable = false;
    if (pItemAttr->m_byItemSlot == iIndex)
        bEquipable = true;

    else if (pItemAttr->m_byItemSlot == EQUIPMENT_WEAPON_RIGHT && iIndex == EQUIPMENT_WEAPON_LEFT)
    {
        if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_KNIGHT ||
            gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK ||
            gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER)
        {
            if (!pItemAttr->TwoHand)
                bEquipable = true;
#ifdef PBG_FIX_EQUIP_TWOHANDSWORD
            else
            {
                bEquipable = false;
                return false;
            }
#endif  //PBG_FIX_EQUIP_TWOHANDSWORD
        }
        else if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_SUMMONER &&
                 !(pItem->Type >= ITEM_STAFF && pItem->Type <= ITEM_STAFF + MAX_ITEM_INDEX))
            bEquipable = true;
    }
    else if (pItemAttr->m_byItemSlot == EQUIPMENT_RING_RIGHT && iIndex == EQUIPMENT_RING_LEFT)
        bEquipable = true;

    if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_ELF)
    {
        const ITEM* l = &CharacterMachine->Equipment[EQUIPMENT_WEAPON_LEFT];
        if (iIndex == EQUIPMENT_WEAPON_RIGHT && l->Type != ITEM_BOLT &&
            (l->Type >= ITEM_BOW && l->Type < ITEM_BOW + MAX_ITEM_INDEX))
        {
            if (pItem->Type != ITEM_ARROWS)
                bEquipable = false;
        }
    }

    if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER)
    {
        if (iIndex == EQUIPMENT_GLOVES)
            bEquipable = false;
        else if (pItemAttr->m_byItemSlot == EQUIPMENT_WEAPON_RIGHT)
            bEquipable = g_CMonkSystem.RageEquipmentWeapon(iIndex, pItem->Type);
    }

    return bEquipable;
}

bool MeetsEquipmentStats(ITEM* pItem)
{
    const auto& stats = Network::SoloSheet::HeroStats();
    const WORD wStrength = stats.Resolve(1, CharacterAttribute->Strength + CharacterAttribute->AddStrength);
    const WORD wDexterity = stats.Resolve(2, CharacterAttribute->Dexterity + CharacterAttribute->AddDexterity);
    const WORD wEnergy = stats.Resolve(4, CharacterAttribute->Energy + CharacterAttribute->AddEnergy);
    const WORD wVitality = stats.Resolve(3, CharacterAttribute->Vitality + CharacterAttribute->AddVitality);
    const WORD wCharisma = stats.Resolve(5, CharacterAttribute->Charisma + CharacterAttribute->AddCharisma);
    const WORD wLevel = stats.Resolve(0, CharacterAttribute->Level);

    const int iItemLevel = pItem->Level;

    int iDecNeedStrength = 0, iDecNeedDex = 0;

    if (iItemLevel >= pItem->Jewel_Of_Harmony_OptionLevel)
    {
        StrengthenCapability SC;
        g_pUIJewelHarmonyinfo->GetStrengthenCapability(&SC, pItem, 0);

        if (SC.SI_isNB)
        {
            iDecNeedStrength = SC.SI_NB.SI_force;
            iDecNeedDex      = SC.SI_NB.SI_activity;
        }
    }
    if (pItem->SocketCount > 0)
    {
        for (int i = 0; i < pItem->SocketCount; ++i)
        {
            if (pItem->SocketSeedID[i] == 38)
            {
                const int iReqStrengthDown = g_SocketItemMgr.GetSocketOptionValue(pItem, i);
                iDecNeedStrength += iReqStrengthDown;
            }
            else if (pItem->SocketSeedID[i] == 39)
            {
                const int iReqDexterityDown = g_SocketItemMgr.GetSocketOptionValue(pItem, i);
                iDecNeedDex += iReqDexterityDown;
            }
        }
    }

    if (pItem->hasSoloQuote)
    {
        iDecNeedStrength = 0;
        iDecNeedDex = 0;
    }
    if (pItem->RequireStrength - iDecNeedStrength > wStrength)
        return false;
    if (pItem->RequireDexterity - iDecNeedDex > wDexterity)
        return false;
    if (pItem->RequireEnergy > wEnergy)
        return false;
    if (pItem->RequireVitality > wVitality)
        return false;
    if (pItem->RequireCharisma > wCharisma)
        return false;
    if (pItem->RequireLevel > wLevel)
        return false;

    if (!pItem->hasSoloQuote && pItem->Type == ITEM_DARK_RAVEN_ITEM)
    {
        const auto pPetInfo = GetPetInfo(pItem);
        if (pPetInfo->m_dwPetType == PET_TYPE_NONE)
        {
            return false;
        }

        const auto requiredCharisma = (185 + (pPetInfo->m_wLevel * 15));
        if (requiredCharisma > wCharisma)
        {
            return false;
        }
    }

    return true;
}

bool CanEquipOnCurrentMap(const ITEM* pItem)
{
    if (gMapManager.WorldActive == WD_7ATLANSE &&
        (pItem->Type >= ITEM_HORN_OF_UNIRIA && pItem->Type <= ITEM_HORN_OF_DINORANT))
    {
        return false;
    }
    if (pItem->Type == ITEM_HORN_OF_UNIRIA && gMapManager.WorldActive == WD_10HEAVEN)
    {
        return false;
    }
    if (pItem->Type == ITEM_HORN_OF_UNIRIA && g_Direction.m_CKanturu.IsMayaScene())
    {
        return false;
    }
    if (gMapManager.InChaosCastle() ||
        (Get_State_Only_Elf() && g_isCharacterBuff((&Hero->Object), eBuff_CrywolfHeroContracted)))
    {
        if ((pItem->Type >= ITEM_HORN_OF_UNIRIA && pItem->Type <= ITEM_DARK_RAVEN_ITEM) ||
            pItem->Type == ITEM_HORN_OF_FENRIR)
            return false;
    }
    else if ((pItem->Type >= ITEM_HORN_OF_UNIRIA && pItem->Type <= ITEM_DARK_HORSE_ITEM ||
              pItem->Type == ITEM_HORN_OF_FENRIR) &&
             Hero->Object.CurrentAction >= PLAYER_SIT1 && Hero->Object.CurrentAction <= PLAYER_SIT_FEMALE2)
    {
        return false;
    }

    return true;
}
}

bool CNewUIMyInventory::IsEquipable(int iIndex, ITEM* pItem) const
{
    if (!pItem)
        return false;

    const auto* attributes = &ItemAttribute[pItem->Type];
    return HasEquipmentClass(pItem, attributes) && FitsEquipmentSlot(iIndex, pItem, attributes) &&
           MeetsEquipmentStats(pItem) && CanEquipOnCurrentMap(pItem);
}

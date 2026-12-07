// Equipment click routing for the main inventory panel.
// Separate equip, repair and unequip intent before sending packets.
// The controller preserves legacy event-consumption order.
// Equipment coordinates are supplied by the shared slot presentation.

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


bool CNewUIMyInventory::EquipmentWindowProcess()
{
    if (m_iPointedSlot == -1 || !IsRelease(VK_LBUTTON))
        return TryRightClickUnequip();

    if (auto* picked = CNewUIInventoryCtrl::GetPickedItem())
    {
        if (const auto handled = TryEquipPickedItem(*picked))
            return *handled;
    }
    else if (GetRepairMode() == REPAIR_MODE_ON)
    {
        RequestPointedEquipmentRepair();
        return true;
    }
    else
    {
        PickUpPointedEquipment();
    }
    return TryRightClickUnequip();
}

std::optional<bool> CNewUIMyInventory::TryEquipPickedItem(CNewUIPickedItem& picked)
{
    ITEM*     pItemObj     = picked.GetItem();
    const int iSourceIndex = picked.GetSourceLinealPos();
    const int iTargetIndex = m_iPointedSlot;
    if (!pItemObj)
        return std::nullopt;

    if (pItemObj->bPeriodItem && pItemObj->bExpiredPeriod)
    {
        g_pSystemLogBox->AddText(I18N::Game::CanTWearItem, SEASON3B::TYPE_ERROR_MESSAGE);
        CNewUIInventoryCtrl::BackupPickedItem();

        ResetMouseLButton();
        return false;
    }

    ITEM* pEquipmentItemSlot = &CharacterMachine->Equipment[iTargetIndex];
    if (pEquipmentItemSlot && pEquipmentItemSlot->Type != -1)
    {
        return true;
    }

    if (g_ChangeRingMgr->CheckChangeRing(picked.GetItem()->Type))
    {
        ITEM* pItemRingLeft  = &CharacterMachine->Equipment[EQUIPMENT_RING_LEFT];
        ITEM* pItemRingRight = &CharacterMachine->Equipment[EQUIPMENT_RING_RIGHT];

        if (g_ChangeRingMgr->CheckChangeRing(pItemRingLeft->Type) ||
            g_ChangeRingMgr->CheckChangeRing(pItemRingRight->Type))
        {
            g_pSystemLogBox->AddText(I18N::Game::CanTWearItem, TYPE_ERROR_MESSAGE);
            CNewUIInventoryCtrl::BackupPickedItem();

            ResetMouseLButton();
            return false;
        }
    }

    if (IsEquipable(iTargetIndex, pItemObj))
    {
        const STORAGE_TYPE sourceType = picked.GetSourceStorageType();

        if (sourceType == STORAGE_TYPE::INVENTORY && iSourceIndex == iTargetIndex)
        {
            CNewUIInventoryCtrl::BackupPickedItem();
        }
        else
        {
            SendRequestEquipmentItem(sourceType, iSourceIndex, pItemObj, STORAGE_TYPE::INVENTORY, iTargetIndex);
            return true;
        }
    }
    return std::nullopt;
}

void CNewUIMyInventory::RequestPointedEquipmentRepair()
{
    ITEM* pEquippedItem = &CharacterMachine->Equipment[m_iPointedSlot];

    if (!pEquippedItem || IsRepairBan(pEquippedItem))
        return;

    if (g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP) && g_pNPCShop->IsRepairShop())
    {
        SocketClient->ToGameServer()->SendRepairItemRequest(m_iPointedSlot, 0);
    }
    else if (m_bRepairEnableLevel == true)
    {
        SocketClient->ToGameServer()->SendRepairItemRequest(m_iPointedSlot, 1);
    }
}

void CNewUIMyInventory::PickUpPointedEquipment()
{
    ITEM* equipped = &CharacterMachine->Equipment[m_iPointedSlot];
    if (equipped->Type < 0 || !CanPickUpPointedEquipment())
        return;

    if (CNewUIInventoryCtrl::CreatePickedItem(nullptr, equipped))
        UnequipItem(m_iPointedSlot);
}

bool CNewUIMyInventory::CanPickUpPointedEquipment() const
{
    if (gMapManager.WorldActive != WD_10HEAVEN)
        return true;
    if (m_iPointedSlot == EQUIPMENT_HELPER)
        return gCharacterManager.IsEquipedWing();
    if (m_iPointedSlot != EQUIPMENT_WING)
        return true;

    const int equippedPet = CharacterMachine->Equipment[EQUIPMENT_HELPER].Type;
    return equippedPet == ITEM_HORN_OF_DINORANT || equippedPet == ITEM_DARK_HORSE_ITEM ||
           equippedPet == ITEM_HORN_OF_FENRIR;
}

bool CNewUIMyInventory::TryRightClickUnequip()
{
    const int source = m_iPointedSlot;
    if (!IsRelease(VK_RBUTTON) || GetRepairMode() == REPAIR_MODE_ON || EquipmentItem ||
        CNewUIInventoryCtrl::GetPickedItem() || source < 0 || source >= MAX_EQUIPMENT_INDEX ||
        !CharacterMachine || g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP))
    {
        return false;
    }
    ResetMouseRButton();

    ITEM* equipped = &CharacterMachine->Equipment[source];
    if (equipped->Type < 0)
        return false;
    const int target = FindEmptySlot(equipped);
    if (target == -1 || !CNewUIInventoryCtrl::CreatePickedItem(nullptr, equipped))
        return false;

    auto* picked = CNewUIInventoryCtrl::GetPickedItem();
    if (!picked || !picked->GetItem())
    {
        CNewUIInventoryCtrl::DeletePickedItem();
        return false;
    }
    UnequipItem(source);
    picked->HidePickedItem();
    SendRequestEquipmentItem(STORAGE_TYPE::INVENTORY, source, picked->GetItem(), STORAGE_TYPE::INVENTORY, target);
    return true;
}

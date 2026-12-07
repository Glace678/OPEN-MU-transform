// NewUIMyInventory.cpp: implementation of the CNewUIMyInventory class.
//////////////////////////////////////////////////////////////////////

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

bool CNewUIMyInventory::UpdateMouseEvent()
{
    if (m_pNewInventoryCtrl && !m_pNewInventoryCtrl->UpdateMouseEvent())
        return false;

    if (true == EquipmentWindowProcess())
        return false;
    if (true == InventoryProcess())
        return false;

    if (true == BtnProcess())
        return false;

    if (TryDropPickedItem())
        return false;

    g_csItemOption.SetViewOptionList(false);

    if (UI::Layout::SidePanel(m_Pos.x + INVENTORY_WIDTH).Hit(m_Pos.x, m_Pos.y + 20, INVENTORY_WIDTH * 0.5f, 15) == true)
    {
        g_csItemOption.SetViewOptionList(true);
    }

    if (UI::Layout::SidePanel(m_Pos.x + INVENTORY_WIDTH).Hit(m_Pos.x, m_Pos.y, INVENTORY_WIDTH, INVENTORY_HEIGHT))
    {
        if (IsPress(VK_RBUTTON))
        {
            ResetMouseRButton();
            return false;
        }

        if (IsNone(VK_LBUTTON) == false)
        {
            return false;
        }
    }

    return true;
}

bool CNewUIMyInventory::TryDropPickedItem()
{
    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();
    if (!pPickedItem || !IsPress(VK_LBUTTON) ||
        !CheckMouseIn(0, 0, GetScreenWidth(), REFERENCE_HEIGHT) ||
        CNewUIMainFrameWindow::IsMouseInHudBar(MouseX, MouseY))
    {
        return false;
    }
    ITEM* pItemObj = pPickedItem->GetItem();
    if (RejectWorldDrop(pItemObj))
        return true;

    RenderTerrain(true);
#ifdef _EDITOR
    {
        char dbg[256];
        sprintf_s(dbg,
                  "[DROP] SelectFlag=%d SelectXF=%.1f SelectYF=%.1f "
                  "CollisionPos=(%.0f,%.0f,%.0f)",
                  (int)SelectFlag, SelectXF, SelectYF, CollisionPosition[0], CollisionPosition[1],
                  CollisionPosition[2]);
        g_MuEditorConsoleUI.LogEditor(dbg);
    }
#endif
    if (SelectFlag)
    {
        const int iSourceIndex = pPickedItem->GetSourceLinealPos();
        const int tx           = (int)(CollisionPosition[0] / TERRAIN_SCALE);
        const int ty           = (int)(CollisionPosition[1] / TERRAIN_SCALE);
        if (pPickedItem->GetOwnerInventory() == m_pNewInventoryCtrl ||
            g_pMyInventoryExt->GetOwnerOf(pPickedItem) != nullptr)
        {
            if (Hero->Dead == 0)
            {
                SocketClient->ToGameServer()->SendDropItemRequest(tx, ty, iSourceIndex);
                SendDropItem = iSourceIndex;
            }
        }
        else if (pItemObj && pItemObj->ex_src_type == ITEM_EX_SRC_EQUIPMENT)
        {
            SocketClient->ToGameServer()->SendDropItemRequest(tx, ty, iSourceIndex);
            SendDropItem = iSourceIndex;
        }
        MouseUpdateTime    = 0;
        MouseUpdateTimeMax = 6;

        ResetMouseLButton();
        return true;
    }

    return false;
}

bool CNewUIMyInventory::RejectWorldDrop(ITEM* pItemObj)
{
    if (g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_TRADE) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_DEVILSQUARE) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_BLOODCASTLE) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_MIXINVENTORY) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_STORAGE) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_MYSHOP_INVENTORY) == true ||
        g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) == true ||
        g_pNewUISystem->IsVisible(INTERFACE_PURCHASESHOP_INVENTORY) == true)
    {
        ResetMouseLButton();
        return true;
    }

    if (pItemObj && pItemObj->Jewel_Of_Harmony_Option != 0)
    {
        g_pSystemLogBox->AddText(I18N::Game::ReinforcedItemCanTBeDropped, TYPE_ERROR_MESSAGE);

        ResetMouseLButton();
        return true;
    }
    if (pItemObj && IsHighValueItem(pItemObj) == true)
    {
        g_pSystemLogBox->AddText(I18N::Game::YouAreNotAllowedToDropThisExpensiveItem, TYPE_ERROR_MESSAGE);
        CNewUIInventoryCtrl::BackupPickedItem();

        ResetMouseLButton();
        return true;
    }
    if (pItemObj && IsDropBan(pItemObj))
    {
        g_pSystemLogBox->AddText(I18N::Game::ThisItemCannotBeDropped, TYPE_ERROR_MESSAGE);
        CNewUIInventoryCtrl::BackupPickedItem();

        ResetMouseLButton();
        return true;
    }
    if (pItemObj && pItemObj->Type == ITEM_LOST_MAP && gMapManager.IsCursedTemple() == true)
    {
        ResetMouseLButton();
        return true;
    }
    return false;
}

bool CNewUIMyInventory::UpdateKeyEvent()
{
    if (!g_pNewUISystem->IsVisible(INTERFACE_INVENTORY))
    {
        return true;
    }

    if (IsPress(VK_ESCAPE) == true)
    {
        if (g_pNPCShop->IsSellingItem() == false)
        {
            g_pNewUISystem->Hide(INTERFACE_INVENTORY);
            PlayBuffer(SOUND_CLICK01);
        }
        return false;
    }

    if (IsPress('L') == true)
    {
        if (m_bRepairEnableLevel == true && g_pNewUISystem->IsVisible(INTERFACE_NPCSHOP) == false &&
            g_pNewUISystem->IsVisible(INTERFACE_MIXINVENTORY) == false &&
            g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND) == false)
        {
            ToggleRepairMode();

            return false;
        }
    }

    if (CanOpenMyShopInterface() == true && IsPress('S'))
    {
        if (m_bMyShopOpen)
        {
            if (m_MyShopMode == MYSHOP_MODE_OPEN)
            {
                ChangeMyShopButtonStateClose();
            }
            else if (m_MyShopMode == MYSHOP_MODE_CLOSE)
            {
                ChangeMyShopButtonStateOpen();
            }
            g_pNewUISystem->Toggle(INTERFACE_MYSHOP_INVENTORY);
            PlayBuffer(SOUND_CLICK01);
        }
        return false;
    }

    if (IsPress('K'))
    {
        g_pNewUISystem->Toggle(INTERFACE_INVENTORY_EXT);
        PlayBuffer(SOUND_CLICK01);

        return false;
    }

    if (UI::Layout::SidePanel(m_Pos.x + INVENTORY_WIDTH).Hit(m_Pos.x, m_Pos.y, INVENTORY_WIDTH, INVENTORY_HEIGHT) == false)
    {
        return true;
    }

    return HandleItemHotkeyRegistration();
}

bool CNewUIMyInventory::HandleItemHotkeyRegistration()
{
    if (IsRepeat(VK_CONTROL))
    {
        int iHotKey = -1;
        if (IsPress('Q'))
        {
            iHotKey = HOTKEY_Q;
        }
        else if (IsPress('W'))
        {
            iHotKey = HOTKEY_W;
        }
        else if (IsPress('E'))
        {
            iHotKey = HOTKEY_E;
        }
        else if (IsPress('R'))
        {
            iHotKey = HOTKEY_R;
        }

        if (iHotKey != -1)
        {
            const ITEM* pItem = m_pNewInventoryCtrl->FindItemAtPt(MouseX, MouseY);
            if (pItem == nullptr)
            {
                return false;
            }

            if (CanRegisterItemHotKey(pItem->Type) == true)
            {
                const int iItemLevel = pItem->Level;
                g_pMainFrame->SetItemHotKey(iHotKey, pItem->Type, iItemLevel);
                return false;
            }
        }
    }

    return true;
}

void CNewUIMyInventory::CreateEquippingEffect(ITEM* pItem)
{
    SetCharacterClass(Hero);
    if (!gMapManager.InChaosCastle())
        CreateEquippedCompanionEffect(pItem, &Hero->Object);
    if (Hero->EtcPart <= 0 || Hero->EtcPart > 3)
    {
        if (pItem->Type == ITEM_WIZARDS_RING && pItem->Level == 3)
        {
            DeleteParts(Hero);
            Hero->EtcPart = PARTS_LION;
        }
    }
    if (pItem->Type == ITEM_WING_OF_RUIN || pItem->Type == ITEM_CAPE_OF_LORD || pItem->Type == ITEM_WING + 130 ||
        (pItem->Type >= ITEM_CAPE_OF_FIGHTER && pItem->Type <= ITEM_CAPE_OF_OVERRULE) ||
        (pItem->Type == ITEM_WING + 135) || pItem->Type == ITEM_CAPE_OF_EMPEROR)
    {
        DeleteCloth(Hero, &Hero->Object);
    }
}

void CNewUIMyInventory::CreateEquippedCompanionEffect(ITEM* pItem, OBJECT* pHeroObject)
{
    switch (pItem->Type)
    {
        case ITEM_HELPER:
            CreateMount(MODEL_HELPER, pHeroObject->Position, pHeroObject);
            break;
        case ITEM_HORN_OF_UNIRIA:
            CreateMount(MODEL_UNICON, pHeroObject->Position, pHeroObject);
            if (!Hero->SafeZone)
                CreateEffect(BITMAP_MAGIC + 1, pHeroObject->Position, pHeroObject->Angle, pHeroObject->Light, 1,
                             pHeroObject);
            break;
        case ITEM_HORN_OF_DINORANT:
            CreateMount(MODEL_PEGASUS, pHeroObject->Position, pHeroObject);
            if (!Hero->SafeZone)
                CreateEffect(BITMAP_MAGIC + 1, pHeroObject->Position, pHeroObject->Angle, pHeroObject->Light, 1,
                             pHeroObject);
            break;
        case ITEM_DARK_HORSE_ITEM:
            CreateMount(MODEL_DARK_HORSE, pHeroObject->Position, pHeroObject);
            if (!Hero->SafeZone)
                CreateEffect(BITMAP_MAGIC + 1, pHeroObject->Position, pHeroObject->Angle, pHeroObject->Light, 1,
                             pHeroObject);
            break;
        case ITEM_HORN_OF_FENRIR:
            Hero->Helper.ExcellentFlags = pItem->ExcellentFlags;
            if (pItem->ExcellentFlags == 0x01)
            {
                CreateMount(MODEL_FENRIR_BLACK, pHeroObject->Position, pHeroObject);
            }
            else if (pItem->ExcellentFlags == 0x02)
            {
                CreateMount(MODEL_FENRIR_BLUE, pHeroObject->Position, pHeroObject);
            }
            else if (pItem->ExcellentFlags == 0x04)
            {
                CreateMount(MODEL_FENRIR_GOLD, pHeroObject->Position, pHeroObject);
            }
            else
            {
                CreateMount(MODEL_FENRIR_RED, pHeroObject->Position, pHeroObject);
            }

            if (!Hero->SafeZone)
            {
                CreateEffect(BITMAP_MAGIC + 1, pHeroObject->Position, pHeroObject->Angle, pHeroObject->Light, 1,
                             pHeroObject);
            }
            break;
        case ITEM_DEMON:
            ThePetProcess().CreatePet(pItem->Type, MODEL_DEMON, pHeroObject->Position, Hero);
            break;
        case ITEM_SPIRIT_OF_GUARDIAN:
            ThePetProcess().CreatePet(pItem->Type, MODEL_SPIRIT_OF_GUARDIAN, pHeroObject->Position, Hero);
            break;
        case ITEM_PET_RUDOLF:
            ThePetProcess().CreatePet(pItem->Type, MODEL_PET_RUDOLF, pHeroObject->Position, Hero);
            break;
        case ITEM_PET_PANDA:
            ThePetProcess().CreatePet(pItem->Type, MODEL_PET_PANDA, pHeroObject->Position, Hero);
            break;
        case ITEM_PET_UNICORN:
            ThePetProcess().CreatePet(pItem->Type, MODEL_PET_UNICORN, pHeroObject->Position, Hero);
            break;
        case ITEM_PET_SKELETON:
            ThePetProcess().CreatePet(pItem->Type, MODEL_PET_SKELETON, pHeroObject->Position, Hero);
            break;
    }
}

#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
BOOL SEASON3B::CNewUIMyInventory::IsInvenItem(const short sType)
{
    BOOL bInvenItem = FALSE;

    if (FALSE
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
        || (sType == ITEM_HELPER + 128 || sType == ITEM_HELPER + 129 || sType == ITEM_HELPER + 134)
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
        || (sType >= ITEM_HELPER + 130 && sType <= ITEM_HELPER + 133)
#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
    )
        bInvenItem = TRUE;

    return bInvenItem;
}
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY

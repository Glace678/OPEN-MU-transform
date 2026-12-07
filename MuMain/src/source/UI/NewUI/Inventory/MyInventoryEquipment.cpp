// Purpose: Coordinate equipped items, slots, and their tooltips.
// Entry points: Equip and unequip, shared slot hit-testing, and equipped effects.
// Collaborators: The inventory window, item model, and panel geometry.
// Invariant: Input and draw ordering preserve the existing inventory contract.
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

bool CNewUIMyInventory::EquipItem(int iIndex, std::span<const BYTE> pbyItemPacket)
{
    if (iIndex < 0 || iIndex >= MAX_EQUIPMENT_INDEX || !g_pNewItemMng || !CharacterMachine)
    {
        return false;
    }

    ITEM* pTargetItemSlot = &CharacterMachine->Equipment[iIndex];
    if (pTargetItemSlot->Type != -1)
    {
        UnequipItem(iIndex);
    }

    ITEM* pTempItem = g_pNewItemMng->CreateItem(pbyItemPacket);

    if (nullptr == pTempItem)
    {
        return false;
    }

    if (pTempItem->Type == ITEM_DARK_HORSE_ITEM)
    {
        SocketClient->ToGameServer()->SendPetInfoRequest(PetType::DarkHorse, StorageType::Inventory, iIndex);
    }

    if (pTempItem->Type == ITEM_DARK_RAVEN_ITEM)
    {
        CreatePetDarkSpirit(Hero);
        SocketClient->ToGameServer()->SendPetInfoRequest(PetType::DarkRaven, StorageType::Inventory, iIndex);
    }

    pTempItem->lineal_pos  = iIndex;
    pTempItem->ex_src_type = ITEM_EX_SRC_EQUIPMENT;
    memcpy(pTargetItemSlot, pTempItem, sizeof(ITEM));
    g_pNewItemMng->DeleteItem(pTempItem);

    CreateEquippingEffect(pTargetItemSlot);

    return true;
}

void CNewUIMyInventory::UnequipItem(int iIndex)
{
    if (iIndex >= 0 && iIndex < MAX_EQUIPMENT_INDEX && g_pNewItemMng && CharacterMachine)
    {
        ITEM* pEquippedItem = &CharacterMachine->Equipment[iIndex];

        if (pEquippedItem && pEquippedItem->Type != -1)
        {
            if (pEquippedItem->Type == ITEM_DARK_HORSE_ITEM)
            {
                Hero->InitPetInfo(PET_TYPE_DARK_HORSE);
            }
            else if (pEquippedItem->Type == ITEM_DARK_RAVEN_ITEM)
            {
                DeletePet(Hero);
                Hero->InitPetInfo(PET_TYPE_DARK_SPIRIT);
            }

            if (pEquippedItem->Type != ITEM_DARK_RAVEN_ITEM)
                DeleteEquippingEffectBug(pEquippedItem);

            pEquippedItem->Type                 = -1;
            pEquippedItem->Level                = 0;
            pEquippedItem->Number               = -1;
            pEquippedItem->ExcellentFlags       = 0;
            pEquippedItem->Durability           = 0;
            pEquippedItem->AncientDiscriminator = 0;
            pEquippedItem->AncientBonusOption   = 0;
            pEquippedItem->SocketCount          = 0;
            for (int i = 0; i < MAX_SOCKETS; ++i)
            {
                pEquippedItem->SocketSeedID[i]   = SOCKET_EMPTY;
                pEquippedItem->SocketSphereLv[i] = 0;
            }
            pEquippedItem->SocketSeedSetOption = 0;
            DeleteEquippingEffect();
        }
    }
}

void CNewUIMyInventory::UnequipAllItems()
{
    if (CharacterMachine)
    {
        for (int i = 0; i < MAX_EQUIPMENT_INDEX; i++)
        {
            UnequipItem(i);
        }
    }
}

void CNewUIMyInventory::RenderSetOption()
{
    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    if (g_csItemOption.IsAncientSetEquipped())
    {
        g_pRenderText->SetTextColor(255, 204, 25, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(100, 100, 100, 255);
    }

    wchar_t strText[128];
    mu_swprintf(strText, L"[%ls]", I18N::Game::SetOption);
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    panel.Text(m_Pos.x + INVENTORY_WIDTH * 0.2f, m_Pos.y + 25, strText, INVENTORY_WIDTH * 0.3f, 13,
               RT3_SORT_CENTER_FIT);

    if (g_csItemOption.IsViewOptionList() == true)
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, -1, ITEM_SET_OPTION);
    }
}

void CNewUIMyInventory::RenderSocketOption()
{
    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetBgColor(0, 0, 0, 0);

    if (g_SocketItemMgr.IsSocketSetOptionEnabled())
    {
        g_pRenderText->SetTextColor(255, 204, 25, 255);
    }
    else
    {
        g_pRenderText->SetTextColor(100, 100, 100, 255);
    }

    wchar_t strText[128];
    mu_swprintf(strText, L"[%ls]", I18N::Game::SocketOption);
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    panel.Text(m_Pos.x + INVENTORY_WIDTH * 0.5f, m_Pos.y + 25, strText, INVENTORY_WIDTH * 0.3f, 13,
               RT3_SORT_CENTER_FIT);

    if (panel.Hit(m_Pos.x + INVENTORY_WIDTH * 0.5f, m_Pos.y + 20, INVENTORY_WIDTH * 0.5f, 15))
    {
        m_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, -1,
                                              ITEM_SOCKET_SET_OPTION);
    }
}

RECT CNewUIMyInventory::GetEquipmentSlotRect(int slot) const
{
    if (slot < 0 || slot >= MAX_EQUIPMENT_INDEX)
        return {};
    const auto& cell = m_EquipmentSlots[slot];
    const auto panel = UI::Layout::SidePanel(m_Pos.x + INVENTORY_WIDTH);
    return {panel.X(cell.x + 1), cell.y, panel.X(cell.x + cell.width - 3), cell.y + cell.height - 4};
}

int CNewUIMyInventory::GetEquipmentSlotAt(int mouseX, int mouseY) const
{
    for (int slot = 0; slot < MAX_EQUIPMENT_INDEX; ++slot)
    {
        const auto bounds = GetEquipmentSlotRect(slot);
        if (mouseX >= bounds.left && mouseX < bounds.right && mouseY >= bounds.top && mouseY < bounds.bottom)
            return slot;
    }
    return -1;
}

void CNewUIMyInventory::Render3D()
{
    for (int i = 0; i < MAX_EQUIPMENT_INDEX; i++)
    {
        const ITEM* pEquippedItem = &CharacterMachine->Equipment[i];
        if (pEquippedItem->Type >= 0)
        {
            const auto bounds = GetEquipmentSlotRect(i);
            const float y = bounds.top - (i == EQUIPMENT_ARMOR ? 10.f : 0.f);

            glColor4f(1.f, 1.f, 1.f, 1.f);
            RenderItem3D(bounds.left, y, bounds.right - bounds.left, bounds.bottom - bounds.top,
                         pEquippedItem->Type, pEquippedItem->Level, pEquippedItem->ExcellentFlags,
                         pEquippedItem->AncientDiscriminator, false);
        }
    }
}

void CNewUIMyInventory::UI2DEffectCallback(LPVOID pClass, DWORD dwParamA, DWORD dwParamB)
{
    if (pClass)
    {
        auto* pMyInventory = static_cast<CNewUIMyInventory*>(pClass);
        const auto& pos = pMyInventory->GetPos();
        const UI::Layout::SidePanel panel(pos.x + INVENTORY_WIDTH);
        const int panelX = panel.X(pos.x);

        if (dwParamB == ITEM_SET_OPTION)
        {
            g_csItemOption.RenderSetOptionList(panelX, pos.y);
        }
        else if (dwParamB == ITEM_SOCKET_SET_OPTION)
        {
            g_SocketItemMgr.RenderToolTipForSocketSetOption(panelX, pos.y);
        }
        else
        {
            pMyInventory->RenderItemToolTip(dwParamA);
        }
    }
}

void CNewUIMyInventory::DeleteEquippingEffectBug(ITEM* pItem)
{
    if (ThePetProcess().IsPet(pItem->Type) == true)
    {
        ThePetProcess().DeletePet(Hero, pItem->Type);
    }

    switch (pItem->Type)
    {
        case ITEM_CAPE_OF_LORD:
        case ITEM_WING_OF_RUIN:
        case ITEM_CAPE_OF_EMPEROR:
        case ITEM_WING + 130:
        case ITEM_CAPE_OF_FIGHTER:
        case ITEM_CAPE_OF_OVERRULE:
        case ITEM_WING + 135:
            DeleteCloth(Hero, &Hero->Object);
            return;
    }

    if (IsMount(pItem) == true)
    {
        DeleteMount(&Hero->Object);
    }
}

void CNewUIMyInventory::DeleteEquippingEffect()
{
    if (Hero->EtcPart < PARTS_ATTACK_TEAM_MARK)
    {
        DeleteParts(Hero);
        if (Hero->EtcPart > 3)
        {
            Hero->EtcPart = 0;
        }
    }

    SetCharacterClass(Hero);
}

void CNewUIMyInventory::SetEquipmentSlotInfo()
{
    m_EquipmentSlots[EQUIPMENT_HELPER].x         = m_Pos.x + 15;
    m_EquipmentSlots[EQUIPMENT_HELPER].y         = m_Pos.y + 44;
    m_EquipmentSlots[EQUIPMENT_HELPER].width     = 46;
    m_EquipmentSlots[EQUIPMENT_HELPER].height    = 46;
    m_EquipmentSlots[EQUIPMENT_HELPER].dwBgImage = IMAGE_INVENTORY_ITEM_FAIRY;

    m_EquipmentSlots[EQUIPMENT_HELM].x         = m_Pos.x + 75;
    m_EquipmentSlots[EQUIPMENT_HELM].y         = m_Pos.y + 44;
    m_EquipmentSlots[EQUIPMENT_HELM].width     = 46;
    m_EquipmentSlots[EQUIPMENT_HELM].height    = 46;
    m_EquipmentSlots[EQUIPMENT_HELM].dwBgImage = IMAGE_INVENTORY_ITEM_HELM;

    m_EquipmentSlots[EQUIPMENT_WING].x         = m_Pos.x + 120;
    m_EquipmentSlots[EQUIPMENT_WING].y         = m_Pos.y + 44;
    m_EquipmentSlots[EQUIPMENT_WING].width     = 61;
    m_EquipmentSlots[EQUIPMENT_WING].height    = 46;
    m_EquipmentSlots[EQUIPMENT_WING].dwBgImage = IMAGE_INVENTORY_ITEM_WING;

    m_EquipmentSlots[EQUIPMENT_WEAPON_LEFT].x         = m_Pos.x + 135;
    m_EquipmentSlots[EQUIPMENT_WEAPON_LEFT].y         = m_Pos.y + 87;
    m_EquipmentSlots[EQUIPMENT_WEAPON_LEFT].width     = 46;
    m_EquipmentSlots[EQUIPMENT_WEAPON_LEFT].height    = 66;
    m_EquipmentSlots[EQUIPMENT_WEAPON_LEFT].dwBgImage = IMAGE_INVENTORY_ITEM_LEFT;

    m_EquipmentSlots[EQUIPMENT_ARMOR].x         = m_Pos.x + 75;
    m_EquipmentSlots[EQUIPMENT_ARMOR].y         = m_Pos.y + 87;
    m_EquipmentSlots[EQUIPMENT_ARMOR].width     = 46;
    m_EquipmentSlots[EQUIPMENT_ARMOR].height    = 66;
    m_EquipmentSlots[EQUIPMENT_ARMOR].dwBgImage = IMAGE_INVENTORY_ITEM_ARMOR;

    m_EquipmentSlots[EQUIPMENT_WEAPON_RIGHT].x         = m_Pos.x + 15;
    m_EquipmentSlots[EQUIPMENT_WEAPON_RIGHT].y         = m_Pos.y + 87;
    m_EquipmentSlots[EQUIPMENT_WEAPON_RIGHT].width     = 46;
    m_EquipmentSlots[EQUIPMENT_WEAPON_RIGHT].height    = 66;
    m_EquipmentSlots[EQUIPMENT_WEAPON_RIGHT].dwBgImage = IMAGE_INVENTORY_ITEM_RIGHT;

    m_EquipmentSlots[EQUIPMENT_GLOVES].x         = m_Pos.x + 15;
    m_EquipmentSlots[EQUIPMENT_GLOVES].y         = m_Pos.y + 150;
    m_EquipmentSlots[EQUIPMENT_GLOVES].width     = 46;
    m_EquipmentSlots[EQUIPMENT_GLOVES].height    = 46;
    m_EquipmentSlots[EQUIPMENT_GLOVES].dwBgImage = IMAGE_INVENTORY_ITEM_GLOVES;

    m_EquipmentSlots[EQUIPMENT_PANTS].x         = m_Pos.x + 75;
    m_EquipmentSlots[EQUIPMENT_PANTS].y         = m_Pos.y + 150;
    m_EquipmentSlots[EQUIPMENT_PANTS].width     = 46;
    m_EquipmentSlots[EQUIPMENT_PANTS].height    = 46;
    m_EquipmentSlots[EQUIPMENT_PANTS].dwBgImage = IMAGE_INVENTORY_ITEM_PANTS;

    m_EquipmentSlots[EQUIPMENT_BOOTS].x         = m_Pos.x + 135;
    m_EquipmentSlots[EQUIPMENT_BOOTS].y         = m_Pos.y + 150;
    m_EquipmentSlots[EQUIPMENT_BOOTS].width     = 46;
    m_EquipmentSlots[EQUIPMENT_BOOTS].height    = 46;
    m_EquipmentSlots[EQUIPMENT_BOOTS].dwBgImage = IMAGE_INVENTORY_ITEM_BOOT;

    m_EquipmentSlots[EQUIPMENT_RING_LEFT].x         = m_Pos.x + 114;
    m_EquipmentSlots[EQUIPMENT_RING_LEFT].y         = m_Pos.y + 150;
    m_EquipmentSlots[EQUIPMENT_RING_LEFT].width     = 28;
    m_EquipmentSlots[EQUIPMENT_RING_LEFT].height    = 28;
    m_EquipmentSlots[EQUIPMENT_RING_LEFT].dwBgImage = IMAGE_INVENTORY_ITEM_RING;

    m_EquipmentSlots[EQUIPMENT_AMULET].x         = m_Pos.x + 54;
    m_EquipmentSlots[EQUIPMENT_AMULET].y         = m_Pos.y + 87;
    m_EquipmentSlots[EQUIPMENT_AMULET].width     = 28;
    m_EquipmentSlots[EQUIPMENT_AMULET].height    = 28;
    m_EquipmentSlots[EQUIPMENT_AMULET].dwBgImage = IMAGE_INVENTORY_ITEM_NECKLACE;

    m_EquipmentSlots[EQUIPMENT_RING_RIGHT].x         = m_Pos.x + 54;
    m_EquipmentSlots[EQUIPMENT_RING_RIGHT].y         = m_Pos.y + 150;
    m_EquipmentSlots[EQUIPMENT_RING_RIGHT].width     = 28;
    m_EquipmentSlots[EQUIPMENT_RING_RIGHT].height    = 28;
    m_EquipmentSlots[EQUIPMENT_RING_RIGHT].dwBgImage = IMAGE_INVENTORY_ITEM_RING;
}

void CNewUIMyInventory::RenderItemToolTip(int iSlotIndex) const
{
    if (m_iPointedSlot >= 0 && m_iPointedSlot < MAX_EQUIPMENT_INDEX && iSlotIndex >= 0 &&
        iSlotIndex < MAX_EQUIPMENT_INDEX && CharacterMachine != nullptr)
    {
        ITEM* pEquipmentItemSlot = &CharacterMachine->Equipment[iSlotIndex];
        if (pEquipmentItemSlot->Type != -1)
        {
            const int iTargetX = UI::Layout::SidePanel(m_Pos.x + INVENTORY_WIDTH)
                .X(m_EquipmentSlots[iSlotIndex].x + m_EquipmentSlots[iSlotIndex].width / 2);
            const int iTargetY = m_EquipmentSlots[iSlotIndex].y + m_EquipmentSlots[iSlotIndex].height / 2;

            pEquipmentItemSlot->bySelectedSlotIndex = iSlotIndex;

            if (m_RepairMode == REPAIR_MODE_OFF)
            {
                RenderItemInfo(iTargetX, iTargetY, pEquipmentItemSlot, false);
            }
            else
            {
                RenderRepairInfo(iTargetX, iTargetY, pEquipmentItemSlot, false);
            }
        }
    }
}

BYTE CNewUIMyInventory::GetDurabilityPointedItem() const
{
    const ITEM* pItem = nullptr;

    if (m_iPointedSlot >= 0 && m_iPointedSlot < MAX_EQUIPMENT_INDEX && CharacterMachine != nullptr)
    {
        pItem                   = &CharacterMachine->Equipment[m_iPointedSlot];
        const BYTE byDurability = pItem->Durability;

        return byDurability;
    }

    if (m_pNewInventoryCtrl == nullptr)
    {
        return 0;
    }

    pItem = m_pNewInventoryCtrl->FindItemPointedSquareIndex();
    if (pItem != nullptr)
    {
        const BYTE byDurability = pItem->Durability;
        return byDurability;
    }

    return 0;
}

void CNewUIMyInventory::RenderEquippedItem()
{
    const int baseClass = gCharacterManager.GetBaseClass(Hero->Class);
    for (int slot = 0; slot < MAX_EQUIPMENT_INDEX; ++slot)
        DrawEquippedSlot(slot, baseClass);
    if (m_iPointedSlot < 0 || m_iPointedSlot >= MAX_EQUIPMENT_INDEX)
        return;
    DrawPickedEquipmentWarning(baseClass);
    if (m_pNewUI3DRenderMng)
        m_pNewUI3DRenderMng->RenderUI2DEffect(INVENTORY_CAMERA_Z_ORDER, UI2DEffectCallback, this, m_iPointedSlot, 0);
}

void CNewUIMyInventory::DrawEquippedSlot(int slot, int baseClass)
{
    if ((slot == EQUIPMENT_HELM && baseClass == CLASS_DARK)
        || (slot == EQUIPMENT_GLOVES && baseClass == CLASS_RAGEFIGHTER))
        return;
    const auto& art = m_EquipmentSlots[slot];
    const auto bounds = GetEquipmentSlotRect(slot);
    const auto* image = Bitmaps.FindTexture(art.dwBgImage);
    EnableAlphaTest();
    if (image && image->Width > 0.f && image->Height > 0.f)
        RenderBitmap(art.dwBgImage, bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
                     .5f / image->Width, .5f / image->Height,
                     (art.width - 1.f) / image->Width, (art.height - 1.f) / image->Height);
    DisableAlphaBlend();

    auto& item = CharacterMachine->Equipment[slot];
    if (!ApplyEquipmentConditionTint(slot, item))
        return;
    const UI::Layout::SidePanel panel(m_Pos.x + INVENTORY_WIDTH);
    EnableAlphaTest();
    panel.Color(art.x + 1, art.y, art.width - 4, art.height - 4);
    EndRenderColor();
}

bool CNewUIMyInventory::ApplyEquipmentConditionTint(int slot, ITEM& item) const
{
    if (item.Type < 0 || item.Type >= MAX_ITEM || (item.bPeriodItem && !item.bExpiredPeriod))
        return false;
    const bool ring = slot == EQUIPMENT_RING_LEFT || slot == EQUIPMENT_RING_RIGHT;
    if (ring && ((item.Type == ITEM_WIZARDS_RING && item.Level == 1) || item.Level == 2))
        return false;
    const int maxDurability = CalcMaxDurability(&item, &ItemAttribute[item.Type], item.Level);
    if (item.Durability <= 0)
        glColor4f(1.f, 0.f, 0.f, 0.25f);
    else if (item.Durability <= maxDurability * .2f)
        glColor4f(1.f, .15f, 0.f, .25f);
    else if (item.Durability <= maxDurability * .3f)
        glColor4f(1.f, .5f, 0.f, .25f);
    else if (item.Durability <= maxDurability * .5f)
        glColor4f(1.f, 1.f, 0.f, .25f);
    else if (!IsEquipable(slot, &item))
        glColor4f(1.f, 0.f, 0.f, .25f);
    else
        return false;
    return true;
}

void CNewUIMyInventory::DrawPickedEquipmentWarning(int baseClass)
{
    const auto* picked = CNewUIInventoryCtrl::GetPickedItem();
    if (!picked || (baseClass == CLASS_RAGEFIGHTER && m_iPointedSlot == EQUIPMENT_GLOVES))
        return;
    auto* item = picked->GetItem();
    const auto& target = CharacterMachine->Equipment[m_iPointedSlot];
    if (!item || (target.Type == -1 && IsEquipable(m_iPointedSlot, item)))
        return;

    const auto& slot = m_EquipmentSlots[m_iPointedSlot];
    glColor4f(.9f, .1f, .1f, .4f);
    EnableAlphaTest();
    UI::Layout::SidePanel(m_Pos.x + INVENTORY_WIDTH).Color(slot.x + 1, slot.y, slot.width - 4, slot.height - 4);
    EndRenderColor();
}

// NewUIMixInventory.cpp: implementation of the CNewUIMixInventory class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/NewUI/Inventory/NewUIMixInventory.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "GameLogic/Items/MixMgr.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "Network/Server/SocketSystem.h"

using namespace SEASON3B;

bool CNewUIMixInventory::Update()
{
    if (m_pNewInventoryCtrl && !m_pNewInventoryCtrl->Update())
        return false;
    if (!IsVisible())
        return true;

    CheckMixInventory();
    const auto type = g_MixRecipeMgr.GetMixInventoryType();
    if (type == SEASON3A::MIXTYPE_ATTACH_SOCKET || type == SEASON3A::MIXTYPE_DETACH_SOCKET)
        UpdateSocketChooser();
    return true;
}

void CNewUIMixInventory::UpdateSocketChooser()
{
    if (m_SocketListBox.GetLineNum() == 0)
    {
        for (int i = 0; i < g_MixRecipeMgr.GetFirstItemSocketCount(); ++i)
            AddSocketChooserRow(i);
        m_SocketListBox.SLSetSelectLine(0);
    }
    else if (g_MixRecipeMgr.GetFirstItemSocketCount() == 0)
    {
        m_SocketListBox.Clear();
    }
    m_SocketListBox.DoAction();
}

void CNewUIMixInventory::AddSocketChooserRow(int index)
{
    wchar_t numberedLabel[64] = {};
    wchar_t label[64] = {};
    const BYTE slotSeedId = g_MixRecipeMgr.GetFirstItemSocketSeedID(index);
    if (slotSeedId == SOCKET_EMPTY)
        swprintf_s(label, _countof(label), L"%ls", I18N::Game::NoItemApplication);
    else
        g_SocketItemMgr.CreateSocketOptionText(label, slotSeedId, g_MixRecipeMgr.GetFirstItemSocketShpereLv(index));

    swprintf_s(numberedLabel, _countof(numberedLabel), L"%d: %ls", index + 1, label);
    m_SocketListBox.AddText(index, numberedLabel);
}

bool CNewUIMixInventory::Mix()
{
    PlayBuffer(SOUND_CLICK01);
    if (!CheckMixRequirements() || !PrepareMixSocket())
        return false;

#ifdef LJH_MOD_CANNOT_USE_CHARMITEM_AND_CHAOSCHARMITEM_SIMULTANEOUSLY
    if (g_MixRecipeMgr.GetTotalChaosCharmCount() > 0 && g_MixRecipeMgr.GetTotalCharmCount() > 0)
    {
        g_pSystemLogBox->AddText(I18N::Game::YouCannotUseTheTalismanOf, SEASON3B::TYPE_ERROR_MESSAGE);
        return FALSE;
    }
#endif  //LJH_MOD_CANNOT_USE_CHARMITEM_AND_CHAOSCHARMITEM_SIMULTANEOUSLY

    if (CNewUIInventoryCtrl::GetPickedItem() == NULL)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CMixCheckMsgBoxLayout));
        return true;
    }

    return false;
}

bool CNewUIMixInventory::CheckMixRequirements()
{
    DWORD dwGold  = CharacterMachine->Gold;
    int   nMixZen = g_MixRecipeMgr.GetReqiredZen();

    nMixZen = Rtn_MixRequireZen(nMixZen, g_nChaosTaxRate);

    if (nMixZen > (int)dwGold)
    {
        g_pSystemLogBox->AddText(I18N::Game::NotEnoughZenToCombineItems, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    if (!g_MixRecipeMgr.IsReadyToMix())
    {
        wchar_t szText[512] = {};
        swprintf_s(szText, _countof(szText), I18N::Game::YouAreLackOfSItems, I18N::Game::Combining);
        g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    int iLevel = CharacterAttribute->Level;
    if (iLevel < g_MixRecipeMgr.GetCurRecipe()->m_iRequiredLevel)
    {
        wchar_t szText[512]  = {};
        wchar_t szText2[256] = {};
        g_MixRecipeMgr.GetCurRecipeName(szText2, 1);
        swprintf_s(szText, _countof(szText), I18N::Game::FromAboveTheLevelDSEnabledAndOn,
                   g_MixRecipeMgr.GetCurRecipe()->m_iRequiredLevel, szText2);
        g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    if (g_MixRecipeMgr.GetCurRecipe()->m_iWidth != -1 &&
        g_pMyInventory->FindEmptySlot(g_MixRecipeMgr.GetCurRecipe()->m_iWidth,
                                      g_MixRecipeMgr.GetCurRecipe()->m_iHeight) == -1)
    {
        g_pSystemLogBox->AddText(I18N::Game::CombineItemsAfterOrganizingYourInventory, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    return true;
}

bool CNewUIMixInventory::PrepareMixSocket()
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
            return PrepareSocketAttachment();
        case SEASON3A::MIXTYPE_DETACH_SOCKET:
            return PrepareSocketRemoval();
        default:
            return true;
    }
}

bool CNewUIMixInventory::PrepareSocketAttachment()
{
    int iSelectedLine = m_SocketListBox.GetLineNum() - m_SocketListBox.SLGetSelectLineNum();

    for (int i = 0; i < m_SocketListBox.GetLineNum(); ++i)
    {
        BYTE bySocketSeedID = g_MixRecipeMgr.GetFirstItemSocketSeedID(i);
        if (bySocketSeedID != SOCKET_EMPTY && bySocketSeedID == g_MixRecipeMgr.GetSeedSphereID(0))
        {
            g_pSystemLogBox->AddText(I18N::Game::YouCannotApplyTheSameTypeOfSphere,
                                     SEASON3B::TYPE_ERROR_MESSAGE);
            return false;
        }
    }

    if (m_SocketListBox.SLGetSelectLineNum() == 0)
    {
        g_pSystemLogBox->AddText(I18N::Game::YouMustSelectTheSocket, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }
    else if (iSelectedLine < 0 || iSelectedLine >= g_MixRecipeMgr.GetFirstItemSocketCount() ||
             g_MixRecipeMgr.GetFirstItemSocketSeedID(iSelectedLine) != SOCKET_EMPTY)
    {
        g_pSystemLogBox->AddText(I18N::Game::ItSAlreadyAppliedOnTheCharacter, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    g_MixRecipeMgr.SetMixSubType(iSelectedLine);
    return true;
}

bool CNewUIMixInventory::PrepareSocketRemoval()
{
    int iSelectedLine = m_SocketListBox.GetLineNum() - m_SocketListBox.SLGetSelectLineNum();
    if (m_SocketListBox.SLGetSelectLineNum() == 0)
    {
        g_pSystemLogBox->AddText(I18N::Game::YouMustSelectTheDestructibleSocket, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }
    else if (iSelectedLine < 0 || iSelectedLine >= g_MixRecipeMgr.GetFirstItemSocketCount() ||
             g_MixRecipeMgr.GetFirstItemSocketSeedID(iSelectedLine) == SOCKET_EMPTY)
    {
        g_pSystemLogBox->AddText(I18N::Game::ThereAreNoDestructibleSeedSpheres, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }
    g_MixRecipeMgr.SetMixSubType(iSelectedLine);
    return true;
}

bool CNewUIMixInventory::InventoryProcess()
{
    auto* picked = CNewUIInventoryCtrl::GetPickedItem();
    if (!m_pNewInventoryCtrl || !picked || !picked->GetItem())
        return false;

    ITEM* item = picked->GetItem();
    const auto destStorage = g_MixRecipeMgr.GetMixInventoryEquipmentIndex();
    const auto* owner = picked->GetOwnerInventory();
    if (GetMixState() == MIX_READY && g_MixRecipeMgr.IsMixSource(item) &&
        owner == g_pMyInventory->GetInventoryCtrl())
    {
        return MovePickedToMixSlot(*picked, STORAGE_TYPE::INVENTORY, destStorage, true);
    }
    if (owner == m_pNewInventoryCtrl)
        return MovePickedToMixSlot(*picked, destStorage, destStorage, true);

    if (GetMixState() == MIX_READY && g_MixRecipeMgr.IsMixSource(item) && item->ex_src_type == ITEM_EX_SRC_EQUIPMENT)
        return MovePickedToMixSlot(*picked, STORAGE_TYPE::INVENTORY, destStorage, false);

    const auto& warning = m_fInventoryWarningColor;
    m_pNewInventoryCtrl->SetSquareColorNormal(warning[0], warning[1], warning[2]);
    return false;
}

bool CNewUIMixInventory::MovePickedToMixSlot(CNewUIPickedItem& picked, STORAGE_TYPE source, STORAGE_TYPE dest,
                                               bool requireAcceptedRequest)
{
    const auto& normal = m_fInventoryColor;
    m_pNewInventoryCtrl->SetSquareColorNormal(normal[0], normal[1], normal[2]);
    if (!IsPress(VK_LBUTTON))
        return false;

    const int target = picked.GetTargetLinealPos(m_pNewInventoryCtrl);
    ITEM* item = picked.GetItem();
    if (target == -1 || !m_pNewInventoryCtrl->CanMove(target, item))
        return false;

    const bool accepted = SendRequestEquipmentItem(source, picked.GetSourceLinealPos(), item, dest, target);
    return accepted || !requireAcceptedRequest;
}

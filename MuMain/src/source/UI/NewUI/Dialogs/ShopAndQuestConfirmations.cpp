// Purpose: Shop And Quest Confirmations behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
// NewUICommonMessageBox.cpp: implementation of the NewUICommonMessageBox class.
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "Guild/NewUIGuildMakeWindow.h"
#include "Guild/NewUIGuildInfoWindow.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/Legacy/UIControls.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Guild/UIGuildInfo.h"
#include "UI/Legacy/UIManager.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Quests/CSQuest.h"
#include "World/MapInfra/PortalMgr.h"
#include "GameLogic/Social/GambleSystem.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/Inventory/NewUILuckyItemWnd.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Engine/Object/ZzzInterface.h"
#include "I18N/All.h"

using namespace SEASON3B;

extern int DoBreakUpGuildAction_New(POPUP_RESULT Result);

extern int     DeleteGuildIndex;
extern wchar_t DeleteID[];
extern int     DeleteIndex, AppointStatus;
extern int     s_nTargetFireMemberIndex;
extern int     Button_Down;
extern int     BackUp_Key;
extern BYTE    m_AltarState[];

extern BYTE       Rank;
extern int        Exp;
extern BYTE       Ranking[5];
extern CLASS_TYPE HeroClass[5];
extern int        HeroScore[5];
extern wchar_t    HeroName[5][MAX_USERNAME_SIZE + 1];
extern char       View_Suc_Or_Fail;

extern int BuyCost;


#ifdef ASG_ADD_TIME_LIMIT_QUEST
bool SEASON3B::CQuestCountLimitMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::YouCannotAcceptAnyMoreQuest);
    pMsgBox->AddMsg(I18N::Game::YouCanProceedMaximum10Quests);
    pMsgBox->AddMsg(I18N::Game::AtTheSameTime);
    pMsgBox->AddMsg(I18N::Game::YouNeedToClearAtLeast1QuestTo);
    pMsgBox->AddMsg(I18N::Game::AcceptThisOne);

    pMsgBox->AddCallbackFunc(CQuestCountLimitMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);

    return true;
}

CALLBACK_RESULT SEASON3B::CQuestCountLimitMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                  const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}
#endif  // ASG_ADD_TIME_LIMIT_QUEST

bool SEASON3B::CCanNotUseWordMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::RestrictedWordsAre, RGBA(255, 255, 255, 255), MSGBOX_FONT_NORMAL);
    pMsgBox->AddMsg(I18N::Game::Included, RGBA(255, 255, 255, 255), MSGBOX_FONT_NORMAL);

    return true;
}

bool SEASON3B::CHighValueItemCheckMsgBoxLayout::SetLayout()
{
    CNewUI3DItemCommonMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();
    ITEM*             pItem       = NULL;
    if (pPickedItem)
    {
        pItem = pPickedItem->GetItem();
    }
    if (pItem)
    {
        pMsgBox->Set3DItem(pItem);
    }

    pMsgBox->AddMsg(I18N::Game::AnExpensiveItem, RGBA(255, 0, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::CheckTheItemPlease, RGBA(255, 178, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::AreYouSureYouWantToSellIt, RGBA(255, 178, 0, 255), MSGBOX_FONT_BOLD);

    pMsgBox->AddCallbackFunc(CHighValueItemCheckMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CHighValueItemCheckMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CHighValueItemCheckMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CHighValueItemCheckMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CHighValueItemCheckMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();

    int iSourceIndex = -1;

    if (pPickedItem)
    {
        if (pPickedItem->GetOwnerInventory() == g_pMyInventory->GetInventoryCtrl())
        {
            iSourceIndex = pPickedItem->GetSourceLinealPos();
        }
        else
        {
            iSourceIndex = pPickedItem->GetSourceLinealPos();
        }
    }

    if (iSourceIndex >= MAX_EQUIPMENT_INDEX && iSourceIndex < MAX_MY_INVENTORY_EX_INDEX)
    {
        SocketClient->ToGameServer()->SendSellItemToNpcRequest(iSourceIndex);
        g_pNPCShop->SetSellingItem(true);
        // Note: picked item will be cleaned up by ReceiveSell when server responds
    }
    else
    {
        // If no valid item, restore it
        CNewUIInventoryCtrl::BackupPickedItem();
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CHighValueItemCheckMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    CNewUIInventoryCtrl::BackupPickedItem();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUseFruitMsgBoxLayout::SetLayout()
{
    CNewUI3DItemCommonMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    ITEM* pItem = g_pMyInventory->GetStandbyItem();
    if (pItem == NULL)
    {
        return false;
    }

    pMsgBox->Set3DItem(pItem);

    wchar_t strName[50] = {
        0,
    };
    if (pItem->Type == ITEM_FRUITS)
    {
        switch (pItem->Level)
        {
            case 0:
                mu_swprintf(strName, L"%ls", I18N::Game::ENG);
                break;
            case 1:
                mu_swprintf(strName, L"%ls", I18N::Game::STA);
                break;
            case 2:
                mu_swprintf(strName, L"%ls", I18N::Game::AGI);
                break;
            case 3:
                mu_swprintf(strName, L"%ls", I18N::Game::STR);
                break;
            case 4:
                mu_swprintf(strName, L"%ls", I18N::Game::Command);
                break;
        }
    }

    pMsgBox->AddMsg(strName, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::DoYouWantToUseTheFruit, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddCallbackFunc(CUseFruitMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CUseFruitMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CUseFruitMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CUseFruitMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CUseFruitMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CUseFruitCheckMsgBoxLayout));

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUseFruitMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                               const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CUsePartChargeFruitMsgBoxLayout::SetLayout()
{
    CNewUI3DItemCommonMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    ITEM* pItem = g_pMyInventory->GetStandbyItem();
    if (pItem == NULL)
    {
        return false;
    }

    pMsgBox->Set3DItem(pItem);

    wchar_t strName[50] = {
        0,
    };

    if (pItem->Type == ITEM_HELPER + 54)
    {
        mu_swprintf(strName, L"%ls", I18N::Game::STR);
    }
    else if (pItem->Type == ITEM_HELPER + 55)
    {
        mu_swprintf(strName, L"%ls", I18N::Game::AGI);
    }
    else if (pItem->Type == ITEM_HELPER + 56)
    {
        mu_swprintf(strName, L"%ls", I18N::Game::STA);
    }
    else if (pItem->Type == ITEM_HELPER + 57)
    {
        mu_swprintf(strName, L"%ls", I18N::Game::ENG);
    }
    else if (pItem->Type == ITEM_HELPER + 58)
    {
        mu_swprintf(strName, L"%ls", I18N::Game::Command);
    }

    pMsgBox->AddMsg(strName, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::ThisIsMoreThanTheValueOfYourResettablePoints, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToReset, RGBA(255, 255, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddCallbackFunc(CUsePartChargeFruitMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CUsePartChargeFruitMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CUsePartChargeFruitMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CUsePartChargeFruitMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CUsePartChargeFruitMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                     const leaf::xstreambuf&     xParam)
{
    BYTE srcIndex = g_pMyInventory->GetStandbyItemIndex();
    SendManualRequestUse(srcIndex, 0);
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CUsePartChargeFruitMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                         const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

bool SEASON3B::CPersonalShopItemValueCheckMsgBoxLayout::SetLayout()
{
    CNewUI3DItemCommonMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();

    ITEM* pItemObj = NULL;
    if (g_pMyShopInventory->GetTargetIndex() == -1)
    {
        pItemObj = g_pMyShopInventory->FindItem(g_pMyShopInventory->GetSourceIndex());
    }
    else
    {
        if (pPickedItem)
        {
            pItemObj = pPickedItem->GetItem();
        }
    }

    if (pItemObj)
    {
        pMsgBox->Set3DItem(pItemObj);
    }

    pMsgBox->AddCallbackFunc(CPersonalShopItemValueCheckMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CPersonalShopItemValueCheckMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);

    pMsgBox->AddCallbackFunc(CPersonalShopItemValueCheckMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CPersonalShopItemValueCheckMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemValueCheckMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                             const leaf::xstreambuf&     xParam)
{
    auto* pMsgBox = dynamic_cast<CNewUI3DItemCommonMsgBox*>(pOwner);
    if (pMsgBox == nullptr)
    {
        return CALLBACK_CONTINUE;
    }

    if (g_pMyShopInventory->IsEnablePersonalShop() == true)
    {
        SocketClient->ToGameServer()->SendPlayerShopClose();
    }

    CNewUIPickedItem* pPickedItem = CNewUIInventoryCtrl::GetPickedItem();

    int iSourceIndex = -1, iTargetIndex = -1;

    if (pPickedItem)
    {
        ITEM* pItemObj = pPickedItem->GetItem();
        iSourceIndex   = pPickedItem->GetSourceLinealPos();
        iTargetIndex   = g_pMyShopInventory->GetTargetIndex();

        if (pPickedItem->GetOwnerInventory() == g_pMyInventory->GetInventoryCtrl())
        {
            int iItemPrice = pMsgBox->GetItemValue();
            SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iItemPrice);
            SendRequestEquipmentItem(STORAGE_TYPE::INVENTORY, iSourceIndex, pItemObj, STORAGE_TYPE::MYSHOP,
                                     iTargetIndex);
        }
        else if (pPickedItem->GetOwnerInventory() == NULL)
        {
            int  iItemPrice = pMsgBox->GetItemValue();
            BYTE byIndex    = iSourceIndex;
            SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iItemPrice);

            SendRequestEquipmentItem(STORAGE_TYPE::INVENTORY, iSourceIndex, pItemObj, STORAGE_TYPE::MYSHOP,
                                     iTargetIndex);
        }
        else if (pPickedItem->GetOwnerInventory() == g_pMyShopInventory->GetInventoryCtrl())
        {
            int  iItemPrice = pMsgBox->GetItemValue();
            BYTE byIndex    = MAX_MY_INVENTORY_EX_INDEX + iSourceIndex;
            SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iItemPrice);

            SendRequestEquipmentItem(STORAGE_TYPE::MYSHOP, iSourceIndex, pItemObj, STORAGE_TYPE::MYSHOP, iTargetIndex);
        }

        AddPersonalItemPrice(iTargetIndex, pMsgBox->GetItemValue(), g_IsPurchaseShop);
    }
    else
    {
        ITEM* pItem = g_pMyShopInventory->FindItem(g_pMyShopInventory->GetSourceIndex());
        if (pItem)
        {
            iSourceIndex = g_pMyShopInventory->GetItemInventoryIndex(pItem);
            if (iSourceIndex >= 0)
            {
                int iItemPrice = pMsgBox->GetItemValue();
                SocketClient->ToGameServer()->SendPlayerShopSetItemPrice(iSourceIndex, iItemPrice);
                AddPersonalItemPrice(iSourceIndex, iItemPrice, g_IsPurchaseShop);
            }
        }
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemValueCheckMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                                 const leaf::xstreambuf&     xParam)
{
    SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CPersonalShopItemBuyMsgBoxLayout::SetLayout()
{
    CNewUI3DItemCommonMsgBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    ITEM* pItem = g_pPurchaseShopInventory->FindItem(g_pPurchaseShopInventory->GetSourceIndex());
    if (pItem)
    {
        pMsgBox->Set3DItem(pItem);
    }

    pMsgBox->AddMsg(I18N::Game::DoYouWantToBuyAnItem);
    pMsgBox->AddCallbackFunc(CPersonalShopItemBuyMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CPersonalShopItemBuyMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CPersonalShopItemBuyMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    pMsgBox->AddCallbackFunc(CPersonalShopItemBuyMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    return true;
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemBuyMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                      const leaf::xstreambuf&     xParam)
{
    if (g_pPurchaseShopInventory != nullptr)
    {
        ITEM*     pItem     = g_pPurchaseShopInventory->FindItem(g_pPurchaseShopInventory->GetSourceIndex());
        const int shopIndex = g_pPurchaseShopInventory->GetShopCharacterIndex();
        if (pItem != nullptr && shopIndex >= 0 && shopIndex < MAX_CHARACTERS_CLIENT)
        {
            CHARACTER* pCha        = &CharactersClient[shopIndex];
            int        sourceIndex = g_pPurchaseShopInventory->GetItemInventoryIndex(pItem);
            if (sourceIndex >= 0)
            {
                SocketClient->ToGameServer()->SendPlayerShopItemBuyRequest(pCha->Key, pCha->ID, sourceIndex);
            }
        }
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CPersonalShopItemBuyMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                          const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::COsbourneMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::Warning2223, RGBA(255, 0, 0, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(L" ");
    pMsgBox->AddMsg(I18N::Game::RefineryHasStartedRefineryIsA, RGBA(223, 191, 103, 255), MSGBOX_FONT_BOLD);

    pMsgBox->AddCallbackFunc(COsbourneMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(COsbourneMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);

    return true;
}

CALLBACK_RESULT SEASON3B::COsbourneMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                           const leaf::xstreambuf&     xParam)
{
    g_MixRecipeMgr.SetMixType(SEASON3A::MIXTYPE_OSBOURNE);
    g_pNewUISystem->Show(SEASON3B::INTERFACE_MIXINVENTORY);

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CGuildOutPerson::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OK))
        return false;

    pMsgBox->AddMsg(I18N::Game::AllianceMasterCanTDisbandTheGuild, RGBA(255, 255, 255, 255), MSGBOX_FONT_BOLD);

    pMsgBox->AddCallbackFunc(CGuildOutPerson::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CGuildOutPerson::OkBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);

    return true;
}

CALLBACK_RESULT SEASON3B::CGuildOutPerson::OkBtnDown(class CNewUIMessageBoxBase* pOwner, const leaf::xstreambuf& xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CGuildBreakMsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    pMsgBox->AddMsg(I18N::Game::OnceYouDisbandTheGuild, RGBA(255, 255, 255, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::AllTheItemsAndZenInTheGuildVaultWillDisappear, RGBA(255, 255, 255, 255),
                    MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::AlsoTheGuildRankingInformationWillDisappear, RGBA(255, 255, 255, 255),
                    MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToDisbandTheGuild, RGBA(255, 255, 255, 255), MSGBOX_FONT_BOLD);

    pMsgBox->AddCallbackFunc(CGuildBreakMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CGuildBreakMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CGuildBreakMsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    pMsgBox->AddCallbackFunc(CGuildBreakMsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    return true;
}

CALLBACK_RESULT SEASON3B::CGuildBreakMsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                             const leaf::xstreambuf&     xParam)
{
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGuildBreakPasswordMsgBoxLayout));

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGuildBreakMsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                 const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

bool SEASON3B::CGuildPerson_Get_Out::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    if (DeleteIndex < 0 || DeleteIndex >= MAX_GUILDS)
        return false;

    wchar_t Buff[300] = {};
    swprintf_s(Buff, _countof(Buff), I18N::Game::CharacterS, GuildList[DeleteIndex].Name);
    pMsgBox->AddMsg(Buff, RGBA(255, 255, 255, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddMsg(I18N::Game::WouldYouLikeToRelease, RGBA(255, 255, 255, 255), MSGBOX_FONT_BOLD);
    pMsgBox->AddCallbackFunc(CGuildPerson_Get_Out::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CGuildPerson_Get_Out::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CGuildPerson_Get_Out::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    pMsgBox->AddCallbackFunc(CGuildPerson_Get_Out::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    return true;
}

CALLBACK_RESULT SEASON3B::CGuildPerson_Get_Out::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                          const leaf::xstreambuf&     xParam)
{
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CGuildBreakPasswordMsgBoxLayout));

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGuildPerson_Get_Out::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                              const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);
    return CALLBACK_BREAK;
}

bool SEASON3B::CGuildPerson_Cancel_Position_MsgBoxLayout::SetLayout()
{
    CNewUICommonMessageBox* pMsgBox = GetMsgBox();
    if (0 == pMsgBox)
        return false;
    if (false == pMsgBox->Create(MSGBOX_COMMON_TYPE_OKCANCEL))
        return false;

    pMsgBox->AddCallbackFunc(CGuildPerson_Cancel_Position_MsgBoxLayout::OkBtnDown, MSGBOX_EVENT_USER_COMMON_OK);
    pMsgBox->AddCallbackFunc(CGuildPerson_Cancel_Position_MsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_USER_COMMON_CANCEL);
    pMsgBox->AddCallbackFunc(CGuildPerson_Cancel_Position_MsgBoxLayout::CancelBtnDown, MSGBOX_EVENT_PRESSKEY_ESC);
    pMsgBox->AddCallbackFunc(CGuildPerson_Cancel_Position_MsgBoxLayout::OkBtnDown, MSGBOX_EVENT_PRESSKEY_RETURN);
    return true;
}

CALLBACK_RESULT SEASON3B::CGuildPerson_Cancel_Position_MsgBoxLayout::OkBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                               const leaf::xstreambuf&     xParam)
{
    if (DeleteIndex >= 0 && DeleteIndex < MAX_GUILDS)
    {
        SocketClient->ToGameServer()->SendGuildRoleAssignRequest(G_PERSON, GuildList[DeleteIndex].Name, 0x03);
    }

    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

CALLBACK_RESULT SEASON3B::CGuildPerson_Cancel_Position_MsgBoxLayout::CancelBtnDown(class CNewUIMessageBoxBase* pOwner,
                                                                                   const leaf::xstreambuf&     xParam)
{
    PlayBuffer(SOUND_CLICK01);
    g_MessageBox->SendEvent(pOwner, MSGBOX_EVENT_DESTROY);

    return CALLBACK_BREAK;
}

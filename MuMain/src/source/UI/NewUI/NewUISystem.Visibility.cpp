// Main-scene window visibility, layout hooks, and HUD placement.
// Show and Hide update related windows before committing the requested window.
// WindowHookResult::Blocked preserves close vetoes (including partial work).
// All coordinates are in 640-unit reference art unless explicitly named Px.
// Ordered group dispatch preserves support for optional UI feature macros.

#include "stdafx.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUIMessageBox.h"
#include "UI/Input/InterfaceInputPolicy.h"

#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "World/MapInfra/MapManager.h"

using namespace SEASON3B;

namespace
{
bool IsHeroPositionLayoutInterface(DWORD dwKey)
{
    switch (dwKey)
    {
        case INTERFACE_INVENTORY:
        case INTERFACE_INVENTORY_EXT:
        case INTERFACE_STORAGE:
        case INTERFACE_STORAGE_EXT:
        case INTERFACE_CHARACTER:
        case INTERFACE_NPCSHOP:
        case INTERFACE_MIXINVENTORY:
        case INTERFACE_TRADE:
        case INTERFACE_MYSHOP_INVENTORY:
        case INTERFACE_PURCHASESHOP_INVENTORY:
            return true;
        default:
            return false;
    }
}
}

void CNewUISystem::RepositionStatusWindows()
{
    const int screenWidthPx = GetScreenWidth();
    if (m_pNewItemEnduranceInfo)
        m_pNewItemEnduranceInfo->SetPos(screenWidthPx);
    if (m_pNewBuffWindow)
        m_pNewBuffWindow->SetPos(screenWidthPx);
    if (m_pNewPartyListWindow)
        m_pNewPartyListWindow->SetPos(screenWidthPx);
}

void CNewUISystem::Show(DWORD dwKey)
{
#ifdef PBG_ADD_INGAMESHOP_UI_ITEMSHOP
    if (g_pInGameShop->IsInGameShop())
        return;
#endif  //PBG_ADD_INGAMESHOP_UI_ITEMSHOP
    if (!m_pNewUIMng)
    {
        return;
    }

    if (PrepareWindowShow(dwKey) == WindowHookResult::Blocked)
        return;

    m_pNewUIMng->ShowInterface(dwKey);

    UpdateHeroPositionInfoVisibilityForLayoutChange(dwKey);

    RepositionStatusWindows();
}

CNewUISystem::WindowHookResult CNewUISystem::PrepareWindowShow(DWORD windowKey)
{
    using Hook = WindowHookResult (CNewUISystem::*)(DWORD);
    static constexpr Hook hooks[] = {
        &CNewUISystem::ShowFriendAndInventoryWindows,
        &CNewUISystem::ShowInventoryExtensionWindows,
        &CNewUISystem::ShowCharacterPetAndQuestWindows,
        &CNewUISystem::ShowStorageAndMixWindows,
        &CNewUISystem::ShowShopAndPartyWindows,
        &CNewUISystem::ShowEventsAndCommandsWindows,
        &CNewUISystem::ShowCastleAndMasterWindows,
        &CNewUISystem::ShowHelpAndMapWindows,
        &CNewUISystem::ShowStatusAndRewardsWindows,
        &CNewUISystem::ShowSpectatorAndShopWindows,
        &CNewUISystem::ShowQuestAndScenariosWindows,
        &CNewUISystem::ShowRankingAndHelperWindows,
    };
    for (auto apply : hooks)
    {
        const auto result = (this->*apply)(windowKey);
        if (result != WindowHookResult::Unhandled)
            return result;
    }
    return WindowHookResult::Ready;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowFriendAndInventoryWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_FRIEND)
    {
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_FRIEND, true);

        m_pNewFriendWindow->OpenMainWnd(640 - 250, 432 - 173);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_INVENTORY)
    {
        HideGroupBeforeOpenInterface();

        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);

        if (IsVisible(INTERFACE_CHARACTER))
        {
            g_pMyInventory->SetPos(PanelColumnX(2), 0);
        }
        if (IsVisible(INTERFACE_MYQUEST))
        {
            Hide(INTERFACE_MYQUEST);
        }
        g_pMyInventory->OpenningProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowInventoryExtensionWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_INVENTORY_EXT)
    {
        if (IsVisible(INTERFACE_STORAGE_EXT))
        {
            Hide(INTERFACE_STORAGE_EXT);
        }

        if (IsVisible(INTERFACE_STORAGE))
        {
            g_pStorageInventory->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
        }

        if (IsVisible(INTERFACE_MYSHOP_INVENTORY))
        {
            g_pMyShopInventory->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
            if (IsVisible(INTERFACE_MYQUEST))
            {
                Hide(INTERFACE_MYQUEST);
            }

            if (IsVisible(INTERFACE_CHARACTER))
            {
                Hide(INTERFACE_CHARACTER);
            }
        }
        if (IsVisible(INTERFACE_MYQUEST))
        {
            Hide(INTERFACE_MYQUEST);
        }
        if (IsVisible(INTERFACE_CHARACTER))
        {
            Hide(INTERFACE_CHARACTER);
        }
        if (IsVisible(INTERFACE_NPCSHOP))
        {
            g_pNPCShop->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
        }
        if (IsVisible(INTERFACE_MIXINVENTORY))
        {
            g_pMixInventory->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
        }
        if (IsVisible(INTERFACE_TRADE))
        {
            g_pTrade->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
        }
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowCharacterPetAndQuestWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_CHARACTER)
    {
        HideGroupBeforeOpenInterface();

        g_pMainFrame->SetBtnState(MAINFRAME_BTN_CHAINFO, true);

        if (IsVisible(INTERFACE_INVENTORY))
        {
            g_pMyInventory->SetPos(PanelColumnX(2), 0);
            if (IsVisible(INTERFACE_INVENTORY_EXT))
            {
                g_pMyInventory->SetPos(PanelColumnX(3), 0);
                Hide(INTERFACE_HERO_POSITION_INFO);
            }
        }
        else if (IsVisible(INTERFACE_MYQUEST))
        {
            g_pMyQuestInfoWindow->SetPos(PanelColumnX(2), 0);
        }
        g_pCharacterInfoWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_PET)
    {
        if (IsVisible(INTERFACE_INVENTORY))
        {
            Hide(INTERFACE_INVENTORY);
        }
        if (IsVisible(INTERFACE_MYQUEST))
        {
            Hide(INTERFACE_MYQUEST);
        }

        HideGroupBeforeOpenInterface();

        m_pNewUIMng->ShowInterface(INTERFACE_CHARACTER);
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_CHAINFO, true);
        m_pNewPetInfoWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MYQUEST)
    {
        HideGroupBeforeOpenInterface();

        if (IsVisible(INTERFACE_CHARACTER))
        {
            g_pMyQuestInfoWindow->SetPos(PanelColumnX(2), 0);
        }
        if (IsVisible(INTERFACE_INVENTORY))
        {
            Hide(INTERFACE_INVENTORY);
        }
        if (IsVisible(INTERFACE_PET))
        {
            Hide(INTERFACE_PET);
        }
        g_pMyQuestInfoWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowStorageAndMixWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_MIXINVENTORY)
    {
        HideAllGroupA();
        g_pMixInventory->OpeningProcess();
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY);
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPCSHOP)
    {
        HideAllGroupA();
        g_pNPCShop->OpenningProcess();
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY);
        g_pNPCShop->SetPos(PanelColumnX(2), 0);
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_STORAGE)
    {
        const bool isExtendedInventoryOpen = IsVisible(INTERFACE_INVENTORY_EXT);
        HideAllGroupA();
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY);
        if (isExtendedInventoryOpen)
        {
            Show(INTERFACE_INVENTORY_EXT);
            g_pStorageInventory->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
        }
        else
        {
            g_pStorageInventory->SetPos(PanelColumnX(2), 0);
            Show(INTERFACE_HERO_POSITION_INFO);
        }

        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_STORAGE_EXT)
    {
        if (IsVisible(INTERFACE_INVENTORY_EXT))
        {
            m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY_EXT, false);
        }

        Hide(INTERFACE_HERO_POSITION_INFO);
        g_pStorageInventory->SetPos(PanelColumnX(2), 0);
        g_pStorageInventoryExt->SetPos(PanelColumnX(3), 0);

        m_pNewUIMng->ShowInterface(INTERFACE_STORAGE_EXT);
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowShopAndPartyWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_MYSHOP_INVENTORY)
    {
        const bool isExtendedInventoryOpen = IsVisible(INTERFACE_INVENTORY_EXT);
        HideAllGroupA();
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY);
        if (isExtendedInventoryOpen)
        {
            Show(INTERFACE_INVENTORY_EXT);
            g_pMyShopInventory->SetPos(PanelColumnX(3), 0);
            Hide(INTERFACE_HERO_POSITION_INFO);
        }
        else
        {
            g_pMyShopInventory->SetPos(PanelColumnX(2), 0);
            Show(INTERFACE_HERO_POSITION_INFO);
        }

        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        if (gMapManager.IsCursedTemple() == true)
        {
            g_pMyShopInventory->OpenButtonLock();
        }
        else if (!g_pMyShopInventory->IsEnablePersonalShop())
        {
            g_pMyShopInventory->OpenButtonUnLock();
        }
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_PURCHASESHOP_INVENTORY)
    {
        HideAllGroupA();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_PARTY)
    {
        HideAllGroupA();
        m_pNewPartyInfoWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPCQUEST)
    {
        HideAllGroupA();
        g_pNPCQuest->ProcessOpening();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowEventsAndCommandsWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_TRADE)
    {
        HideAllGroupA();
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY);
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_BLOODCASTLE)
    {
        HideAllGroupA();
        g_pEnterBloodCastle->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DEVILSQUARE)
    {
        HideAllGroupA();
        g_pEnterDevilSquare->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CATAPULT)
    {
        HideAllGroupA();
        g_pCatapultWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_COMMAND)
    {
        HideAllGroupA();
        m_pNewCommandWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_COMMAND_LIST)
    {
        HideAllGroupA();
        m_pNewChatCommandWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GUILDINFO)
    {
        HideAllGroupA();
        g_pGuildInfoWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_WINDOW_MENU)
    {
        g_pWindowMenu->OpenningProcess();
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_WINDOW, true);
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowCastleAndMasterWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_SENATUS)
    {
        HideAllGroupA();
        g_pCastleWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GUARDSMAN)
    {
        HideAllGroupA();
        g_pGuardWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GATEKEEPER)
    {
        HideAllGroupA();
        g_pGatemanWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GATESWITCH)
    {
        HideAllGroupA();
        g_pGateSwitchWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPCGUILDMASTER)
    {
        HideAllGroupA();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MASTER_LEVEL)
    {
        HideAllGroupA();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_KANTURU2ND_ENTERNPC)
    {
        HideAllGroupB();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowHelpAndMapWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_HERO_POSITION_INFO)
    {
        m_pNewHeroPositionInfo->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CHAOSCASTLE_TIME)
    {
        if (IsVisible(INTERFACE_CHATINPUTBOX))
        {
            Hide(INTERFACE_CHATINPUTBOX);
        }
        m_pNewChaosCastleTime->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_BLOODCASTLE_TIME)
    {
        g_pBloodCastle->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_OPTION)
    {
        g_pOption->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_HELP)
    {
        Hide(INTERFACE_MOVEMAP);
        Hide(INTERFACE_ITEM_EXPLANATION);
        Hide(INTERFACE_SETITEM_EXPLANATION);
        g_pHelp->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_ITEM_EXPLANATION)
    {
        Hide(INTERFACE_MOVEMAP);
        Hide(INTERFACE_HELP);
        Hide(INTERFACE_SETITEM_EXPLANATION);
        g_pItemExplanation->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_SETITEM_EXPLANATION)
    {
        Hide(INTERFACE_MOVEMAP);
        Hide(INTERFACE_HELP);
        Hide(INTERFACE_ITEM_EXPLANATION);
        g_pSetItemExplanation->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_QUICK_COMMAND)
    {
        g_pQuickCommand->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MOVEMAP)
    {
        Hide(INTERFACE_HELP);
        Hide(INTERFACE_ITEM_EXPLANATION);
        Hide(INTERFACE_SETITEM_EXPLANATION);
        m_pNewMoveCommandWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowStatusAndRewardsWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_CHATINPUTBOX)
    {
        m_pNewChatInputBox->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_SIEGEWARFARE)
    {
        m_pNewSiegeWarfare->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_ITEM_ENDURANCE_INFO)
    {
        m_pNewItemEnduranceInfo->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_BUFF_WINDOW)
    {
        m_pNewBuffWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CRYWOLF)
    {
        m_pNewCryWolfInterface->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GOLD_BOWMAN)
    {
        m_pNewGoldBowman->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GOLD_BOWMAN_LENA)
    {
        m_pNewGoldBowmanLena->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_LUCKYCOIN_REGISTRATION)
    {
        HideAllGroupA();
        g_pLuckyCoinRegistration->OpeningProcess();
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY);
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, true);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_EXCHANGE_LUCKYCOIN)
    {
        HideAllGroupA();
        g_pExchangeLuckyCoinWindow->OpenningProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowSpectatorAndShopWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_DUELWATCH)
    {
        m_pNewDuelWatchWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DUELWATCH_MAINFRAME)
    {
        m_pNewDuelWatchMainFrameWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DUELWATCH_USERLIST)
    {
        m_pNewDuelWatchUserListWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (windowKey == INTERFACE_INGAMESHOP)
    {
        g_ConsoleDebug->Write(MCD_NORMAL, L"InGameShopStatue.Txt CallStack - CNewUISystem.Show()\r\n");
        HideAll();
        g_pInGameShop->OpeningProcess();
#ifndef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_PARTCHARGE, true);
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD
        return WindowHookResult::Ready;
    }
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowQuestAndScenariosWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_DOPPELGANGER_NPC)
    {
        m_pNewDoppelGangerWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DOPPELGANGER_FRAME)
    {
        m_pNewDoppelGangerFrame->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPC_DIALOGUE)
    {
        HideAllGroupA();
        g_pNPCDialogue->ProcessOpening();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_QUEST_PROGRESS)
    {
        HideAllGroupA();
        g_pQuestProgress->ProcessOpening();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_QUEST_PROGRESS_ETC)
    {
        if (IsVisible(INTERFACE_INVENTORY))
            Hide(INTERFACE_INVENTORY);
        if (IsVisible(INTERFACE_MYQUEST))
        {
            Hide(INTERFACE_MYQUEST);
            g_pQuestProgressByEtc->SetPos(PanelColumnX(1), 0);
        }
        if (IsVisible(INTERFACE_CHARACTER))
            g_pQuestProgressByEtc->SetPos(PanelColumnX(2), 0);
        g_pQuestProgressByEtc->ProcessOpening();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::ShowRankingAndHelperWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_EMPIREGUARDIAN_NPC)
    {
        m_pNewEmpireGuardianNPC->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_EMPIREGUARDIAN_TIMER)
    {
        m_pNewEmpireGuardianTimer->OpenningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MINI_MAP)
    {
        m_pNewMiniMap->OpenningProcess();
        return WindowHookResult::Ready;
    }
#ifdef PBG_ADD_GENSRANKING
    if (windowKey == INTERFACE_GENSRANKING)
    {
        HideAllGroupA();
        if (g_pNewUIGensRanking)
        {
            g_pNewUIGensRanking->OpenningProcess();
            g_pNewUIGensRanking->SetPos(PanelColumnX(1), 0);
        }
        return WindowHookResult::Ready;
    }
#endif  //PBG_ADD_GENSRANKING
    if (windowKey == INTERFACE_UNITEDMARKETPLACE_NPC_JULIA)
    {
        m_pNewUnitedMarketPlaceWindow->OpeningProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == SEASON3B::INTERFACE_LUCKYITEMWND)
    {
        HideAllGroupA();
        g_pLuckyItemWnd->OpeningProcess();
        m_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_INVENTORY);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MUHELPER)
    {
        HideAllGroupA();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

void CNewUISystem::Hide(DWORD dwKey)
{
    if (!m_pNewUIMng)
    {
        return;
    }

    if (PrepareWindowHide(dwKey) == WindowHookResult::Blocked)
        return;

    m_pNewUIMng->ShowInterface(dwKey, false);

    UpdateHeroPositionInfoVisibilityForLayoutChange(dwKey);

    RepositionStatusWindows();
}

CNewUISystem::WindowHookResult CNewUISystem::PrepareWindowHide(DWORD windowKey)
{
    using Hook = WindowHookResult (CNewUISystem::*)(DWORD);
    static constexpr Hook hooks[] = {
        &CNewUISystem::HideFriendAndCharacterWindows,
        &CNewUISystem::HideInventoryExtensionWindows,
        &CNewUISystem::HideInventoryWindows,
        &CNewUISystem::HideShopAndStorageWindows,
        &CNewUISystem::HidePetPartyAndQuestWindows,
        &CNewUISystem::HideCastleAndEventsWindows,
        &CNewUISystem::HideTradeAndCommandsWindows,
        &CNewUISystem::HideHelpAndMapWindows,
        &CNewUISystem::HideChatGuildAndStatusWindows,
        &CNewUISystem::HideActivitiesAndRewardsWindows,
        &CNewUISystem::HideSpectatorAndShopWindows,
        &CNewUISystem::HideQuestAndScenariosWindows,
        &CNewUISystem::HideRankingAndHelperWindows,
    };
    for (auto apply : hooks)
    {
        const auto result = (this->*apply)(windowKey);
        if (result != WindowHookResult::Unhandled)
            return result;
    }
    return WindowHookResult::Ready;
}

CNewUISystem::WindowHookResult CNewUISystem::HideFriendAndCharacterWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_FRIEND)
    {
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_FRIEND, false);
        m_pNewFriendWindow->HideAllWindow(TRUE, TRUE);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CHARACTER)
    {
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_CHAINFO, false);
        if (IsVisible(INTERFACE_MYQUEST))
        {
            g_pMyQuestInfoWindow->SetPos(PanelColumnX(1), 0);
        }
        if (IsVisible((INTERFACE_INVENTORY)))
        {
            g_pMyInventory->SetPos(PanelColumnX(1), 0);
        }
        if (IsVisible((INTERFACE_PET)))
        {
            Hide(INTERFACE_PET);
        }
        if (IsVisible((INTERFACE_QUEST_PROGRESS_ETC)))
        {
            g_pQuestProgressByEtc->SetPos(PanelColumnX(1), 0);
        }
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideInventoryExtensionWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_INVENTORY_EXT)
    {
        constexpr auto secondColumnX = PanelColumnX(2);
        if (IsVisible(INTERFACE_MYSHOP_INVENTORY))
        {
            g_pMyShopInventory->SetPos(secondColumnX, 0);
        }

        if (IsVisible(INTERFACE_TRADE))
        {
            g_pTrade->SetPos(secondColumnX, 0);
        }

        if (IsVisible(INTERFACE_STORAGE))
        {
            g_pStorageInventory->SetPos(secondColumnX, 0);
        }

        if (IsVisible(INTERFACE_NPCSHOP))
        {
            g_pNPCShop->SetPos(secondColumnX, 0);
        }

        if (IsVisible(INTERFACE_MIXINVENTORY))
        {
            g_pMixInventory->SetPos(secondColumnX, 0);
        }

        Show(INTERFACE_HERO_POSITION_INFO);
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideInventoryWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_INVENTORY)
    {
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, false);

        if (IsVisible(INTERFACE_INVENTORY_EXT))
        {
            Hide(INTERFACE_INVENTORY_EXT);
        }

        if (IsVisible(INTERFACE_MIXINVENTORY))
        {
            if (g_pMixInventory->ClosingProcess() == false)
                return WindowHookResult::Blocked;
            m_pNewUIMng->ShowInterface(INTERFACE_MIXINVENTORY, false);
        }
        if (IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND))
        {
            if (g_pLuckyItemWnd->ClosingProcess() == false)
                return WindowHookResult::Blocked;
            m_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_LUCKYITEMWND, false);
        }
        if (IsVisible(INTERFACE_NPCSHOP))
        {
            g_pNPCShop->ClosingProcess();
            m_pNewUIMng->ShowInterface(INTERFACE_NPCSHOP, false);
        }
        if (IsVisible(INTERFACE_MYSHOP_INVENTORY))
        {
            m_pNewUIMng->ShowInterface(INTERFACE_MYSHOP_INVENTORY, false);
        }
        if (IsVisible(INTERFACE_PURCHASESHOP_INVENTORY))
        {
            g_pPurchaseShopInventory->ClosingProcess();
            m_pNewUIMng->ShowInterface(INTERFACE_PURCHASESHOP_INVENTORY, false);
        }
        if (IsVisible(INTERFACE_STORAGE))
        {
            g_pStorageInventoryExt->ProcessClosing();
            if (!g_pStorageInventory->ProcessClosing())
                return WindowHookResult::Blocked;

            m_pNewUIMng->ShowInterface(INTERFACE_STORAGE_EXT, false);
            m_pNewUIMng->ShowInterface(INTERFACE_STORAGE, false);
        }
        if (IsVisible(INTERFACE_TRADE))
        {
            g_pTrade->ProcessCloseBtn();
            m_pNewUIMng->ShowInterface(INTERFACE_TRADE, false);
        }

        HideInventoryRewardWindows();

        g_pMyInventory->SetPos(PanelColumnX(1), 0);
        g_pMyInventory->ClosingProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

void CNewUISystem::HideInventoryRewardWindows()
{
    if (IsVisible(INTERFACE_LUCKYCOIN_REGISTRATION))
    {
        m_pNewLuckyCoinRegistration->ClosingProcess();
        m_pNewUIMng->ShowInterface(INTERFACE_LUCKYCOIN_REGISTRATION, false);
    }
    if (IsVisible(INTERFACE_EXCHANGE_LUCKYCOIN))
    {
        m_pNewExchangeLuckyCoinWindow->ClosingProcess();
        m_pNewUIMng->ShowInterface(INTERFACE_EXCHANGE_LUCKYCOIN, false);
    }

    if (IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND))
    {
        m_pNewUILuckyItemWnd->ClosingProcess();
        m_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_LUCKYITEMWND, false);
    }
}

CNewUISystem::WindowHookResult CNewUISystem::HideShopAndStorageWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_MIXINVENTORY)
    {
        if (g_pMixInventory->ClosingProcess() == false)
        {
            return WindowHookResult::Blocked;
        }
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, false);
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY, false);
        Show(INTERFACE_HERO_POSITION_INFO);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPCSHOP)
    {
        if (IsVisible(INTERFACE_INVENTORY_EXT))
        {
            Hide(INTERFACE_INVENTORY_EXT);
        }
        g_pNPCShop->ClosingProcess();
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, false);
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY, false);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MYSHOP_INVENTORY || windowKey == INTERFACE_PURCHASESHOP_INVENTORY)
    {
        if (windowKey == INTERFACE_MYSHOP_INVENTORY)
        {
            g_pMyShopInventory->ClosingProcess();
        }
        else if (windowKey == INTERFACE_PURCHASESHOP_INVENTORY)
        {
            g_pPurchaseShopInventory->ClosingProcess();
        }
        g_pMyInventory->SetPos(PanelColumnX(1), 0);
        Show(INTERFACE_HERO_POSITION_INFO);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_STORAGE)
    {
        g_pStorageInventoryExt->ProcessClosing();
        if (!g_pStorageInventory->ProcessClosing())
            return WindowHookResult::Blocked;
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, false);
        if (IsVisible(INTERFACE_INVENTORY_EXT))
        {
            Hide(INTERFACE_INVENTORY_EXT);
        }
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY, false);
        Show(INTERFACE_HERO_POSITION_INFO);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_STORAGE_EXT)
    {
        Show(INTERFACE_HERO_POSITION_INFO);
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HidePetPartyAndQuestWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_PET)
    {
        m_pNewPetInfoWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_PARTY)
    {
        m_pNewPartyInfoWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MYQUEST)
    {
        m_pNewMyQuestInfoWindow->ClosingProcess();

        m_pNewMyQuestInfoWindow->SetPos(PanelColumnX(1), 0);
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideCastleAndEventsWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_SENATUS)
    {
        m_pNewCastleWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GUARDSMAN)
    {
        m_pNewGuardWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GATEKEEPER)
    {
        m_pNewGatemanWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GATESWITCH)
    {
        m_pNewGateSwitchWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPCQUEST)
    {
        m_pNewNPCQuest->ProcessClosing();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_BLOODCASTLE)
    {
        g_pEnterBloodCastle->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DEVILSQUARE)
    {
        g_pEnterDevilSquare->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_BLOODCASTLE_TIME)
    {
        g_pBloodCastle->ClosingProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideTradeAndCommandsWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_TRADE)
    {
        if (IsVisible(INTERFACE_INVENTORY_EXT))
        {
            Hide(INTERFACE_INVENTORY_EXT);
        }
        g_pTrade->ProcessClosing();
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_MYINVEN, false);
        m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY, false);
        Show(INTERFACE_HERO_POSITION_INFO);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CATAPULT)
    {
        g_pCatapultWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CHAOSCASTLE_TIME)
    {
        m_pNewChaosCastleTime->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_COMMAND)
    {
        m_pNewCommandWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_COMMAND_LIST)
    {
        m_pNewChatCommandWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideHelpAndMapWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_WINDOW_MENU)
    {
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_WINDOW, false);
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_OPTION)
    {
        g_pOption->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_HERO_POSITION_INFO)
    {
        m_pNewHeroPositionInfo->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_HELP)
    {
        g_pHelp->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_ITEM_EXPLANATION)
    {
        g_pItemExplanation->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_SETITEM_EXPLANATION)
    {
        g_pSetItemExplanation->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_QUICK_COMMAND)
    {
        g_pQuickCommand->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MOVEMAP)
    {
        if (m_pNewMoveCommandWindow)
            m_pNewMoveCommandWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideChatGuildAndStatusWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_CHATINPUTBOX)
    {
        m_pNewChatInputBox->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GUILDINFO)
    {
        m_pNewGuildInfoWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPCGUILDMASTER)
    {
        m_pNewGuildMakeWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_SIEGEWARFARE)
    {
        m_pNewSiegeWarfare->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_ITEM_ENDURANCE_INFO)
    {
        m_pNewItemEnduranceInfo->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_BUFF_WINDOW)
    {
        m_pNewBuffWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideActivitiesAndRewardsWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_CURSEDTEMPLE_RESULT)
    {
        m_pNewCursedTempleResultWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_CRYWOLF)
    {
        m_pNewCryWolfInterface->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GOLD_BOWMAN)
    {
        m_pNewGoldBowman->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_GOLD_BOWMAN_LENA)
    {
        m_pNewGoldBowmanLena->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_LUCKYCOIN_REGISTRATION)
    {
        m_pNewLuckyCoinRegistration->ClosingProcess();

        if (IsVisible(INTERFACE_INVENTORY))
        {
            m_pNewMyInventory->ClosingProcess();
            m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY, false);
        }
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_EXCHANGE_LUCKYCOIN)
    {
        m_pNewExchangeLuckyCoinWindow->ClosingProcess();

        if (IsVisible(INTERFACE_INVENTORY))
        {
            m_pNewMyInventory->ClosingProcess();
            m_pNewUIMng->ShowInterface(INTERFACE_INVENTORY, false);
        }
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideSpectatorAndShopWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_DUELWATCH)
    {
        m_pNewDuelWatchWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DUELWATCH_MAINFRAME)
    {
        m_pNewDuelWatchMainFrameWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DUELWATCH_USERLIST)
    {
        m_pNewDuelWatchUserListWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (windowKey == INTERFACE_INGAMESHOP)
    {
        g_pInGameShop->ClosingProcess();
        g_pMainFrame->SetBtnState(MAINFRAME_BTN_PARTCHARGE, false);
        return WindowHookResult::Ready;
    }
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideQuestAndScenariosWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_DOPPELGANGER_NPC)
    {
        m_pNewDoppelGangerWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_DOPPELGANGER_FRAME)
    {
        m_pNewDoppelGangerFrame->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_NPC_DIALOGUE)
    {
        m_pNewNPCDialogue->ProcessClosing();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_QUEST_PROGRESS)
    {
        m_pNewQuestProgress->ProcessClosing();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_QUEST_PROGRESS_ETC)
    {
        m_pNewQuestProgressByEtc->ProcessClosing();
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

CNewUISystem::WindowHookResult CNewUISystem::HideRankingAndHelperWindows(DWORD windowKey)
{
    if (windowKey == INTERFACE_EMPIREGUARDIAN_NPC)
    {
        m_pNewEmpireGuardianNPC->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_EMPIREGUARDIAN_TIMER)
    {
        m_pNewEmpireGuardianTimer->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MINI_MAP)
    {
        m_pNewMiniMap->ClosingProcess();
        return WindowHookResult::Ready;
    }
#ifdef PBG_ADD_GENSRANKING
    if (windowKey == INTERFACE_GENSRANKING)
    {
        if (g_pNewUIGensRanking)
            g_pNewUIGensRanking->ClosingProcess();
        return WindowHookResult::Ready;
    }
#endif  //PBG_ADD_GENSRANKING
    if (windowKey == INTERFACE_UNITEDMARKETPLACE_NPC_JULIA)
    {
        m_pNewUnitedMarketPlaceWindow->ClosingProcess();
        return WindowHookResult::Ready;
    }
    if (windowKey == SEASON3B::INTERFACE_LUCKYITEMWND)
    {
        if (g_pLuckyItemWnd->ClosingProcess() == false)
            return WindowHookResult::Blocked;
        if (IsVisible(SEASON3B::INTERFACE_INVENTORY))
        {
            m_pNewMyInventory->ClosingProcess();
            m_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_INVENTORY, false);
        }
        return WindowHookResult::Ready;
    }
    if (windowKey == INTERFACE_MUHELPER)
    {
        m_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_MUHELPER_SKILL_LIST, false);
        m_pNewUIMng->ShowInterface(SEASON3B::INTERFACE_MUHELPER_EXT, false);
        return WindowHookResult::Ready;
    }
    return WindowHookResult::Unhandled;
}

void CNewUISystem::Toggle(DWORD dwKey)
{
    if (IsVisible(dwKey))
    {
        Hide(dwKey);
        return;
    }
    Show(dwKey);
}

void CNewUISystem::HideAll()
{
    if (!m_pNewUIMng)
        return;

    for (int windowKey = INTERFACE_BEGIN + 1; windowKey < INTERFACE_END; ++windowKey)
    {
        if (!IsImpossibleHideInterface(windowKey) && IsVisible(windowKey))
            Hide(windowKey);
    }
}

void CNewUISystem::HideAllGroupA()
{
    Hide(INTERFACE_INVENTORY);
    Hide(INTERFACE_CHARACTER);

    DWORD dwGroupA[] = {
        //SEASON3B::INTERFACE_INVENTORY,
        //SEASON3B::INTERFACE_CHARACTER,
        //SEASON3B::INTERFACE_WINDOW_MENU,
        INTERFACE_MUHELPER,
        INTERFACE_MUHELPER_EXT,
        INTERFACE_MUHELPER_SKILL_LIST,
        INTERFACE_MIXINVENTORY,
        INTERFACE_STORAGE,
        INTERFACE_NPCSHOP,
        INTERFACE_MYSHOP_INVENTORY,
        INTERFACE_PURCHASESHOP_INVENTORY,
        INTERFACE_PET,
        INTERFACE_MYQUEST,
        INTERFACE_NPCQUEST,
        INTERFACE_PARTY,
        INTERFACE_SENATUS,
        INTERFACE_GUARDSMAN,
        INTERFACE_COMMAND,
        INTERFACE_COMMAND_LIST,
        INTERFACE_GUILDINFO,
        INTERFACE_KANTURU2ND_ENTERNPC,
        INTERFACE_DUELWATCH,
        INTERFACE_DOPPELGANGER_NPC,
        //SEASON3B::INTERFACE_HELP,
        //SEASON3B::INTERFACE_ITEM_EXPLANATION,
        //SEASON3B::INTERFACE_SETITEM_EXPLANATION,
        INTERFACE_GOLD_BOWMAN,
        INTERFACE_GOLD_BOWMAN_LENA,
        INTERFACE_NPC_DIALOGUE,
        INTERFACE_QUEST_PROGRESS,
        INTERFACE_QUEST_PROGRESS_ETC,
        INTERFACE_EMPIREGUARDIAN_NPC,
#ifdef PBG_MOD_STAMINA_UI
        SEASON3B::INTERFACE_STAMINA_GAUGE,
#endif  //PBG_MOD_STAMINA_UI
#ifdef PBG_ADD_GENSRANKING
        INTERFACE_GENSRANKING,
#endif  //PBG_ADD_GENSRANKING
        INTERFACE_UNITEDMARKETPLACE_NPC_JULIA,

        SEASON3B::INTERFACE_LUCKYITEMWND,

        0,
    };

    if (m_pNewUIMng)
    {
        for (int i = 0; dwGroupA[i] != 0; i++)
        {
            m_pNewUIMng->ShowInterface(dwGroupA[i], false);
        }
    }
}

void CNewUISystem::HideAllGroupB()
{
    Hide(INTERFACE_FRIEND);
    Hide(INTERFACE_INVENTORY);
    Hide(INTERFACE_CHARACTER);

    DWORD dwGroupB[] = {
        //SEASON3B::INTERFACE_FRIEND,
        //SEASON3B::INTERFACE_INVENTORY,
        //SEASON3B::INTERFACE_CHARACTER,
        //SEASON3B::INTERFACE_WINDOW_MENU,

        INTERFACE_MIXINVENTORY,
        INTERFACE_STORAGE,
        INTERFACE_NPCSHOP,
        INTERFACE_MYSHOP_INVENTORY,
        INTERFACE_PURCHASESHOP_INVENTORY,
        INTERFACE_PET,
        INTERFACE_MYQUEST,
        INTERFACE_NPCQUEST,
        INTERFACE_PARTY,
        INTERFACE_SENATUS,
        INTERFACE_GUARDSMAN,
        INTERFACE_COMMAND,
        INTERFACE_COMMAND_LIST,
        INTERFACE_GUILDINFO,
        INTERFACE_KANTURU2ND_ENTERNPC,
        INTERFACE_CURSEDTEMPLE_NPC,
        INTERFACE_DUELWATCH,
        INTERFACE_DOPPELGANGER_NPC,
        //SEASON3B::INTERFACE_HELP,
        //SEASON3B::INTERFACE_ITEM_EXPLANATION,
        //SEASON3B::INTERFACE_SETITEM_EXPLANATION,
        INTERFACE_GOLD_BOWMAN,
        INTERFACE_GOLD_BOWMAN_LENA,
        INTERFACE_NPC_DIALOGUE,
        INTERFACE_QUEST_PROGRESS,
        INTERFACE_QUEST_PROGRESS_ETC,
        INTERFACE_EMPIREGUARDIAN_NPC,
#ifdef PBG_MOD_STAMINA_UI
        SEASON3B::INTERFACE_STAMINA_GAUGE,
#endif  //PBG_MOD_STAMINA_UI
#ifdef PBG_ADD_GENSRANKING
        INTERFACE_GENSRANKING,
#endif  //PBG_ADD_GENSRANKING
        INTERFACE_UNITEDMARKETPLACE_NPC_JULIA,
        SEASON3B::INTERFACE_LUCKYITEMWND,

        0,
    };

    if (m_pNewUIMng)
    {
        for (int i = 0; dwGroupB[i] != 0; i++)
        {
            m_pNewUIMng->ShowInterface(dwGroupB[i], false);
        }
    }
}
void CNewUISystem::HideGroupBeforeOpenInterface()
{
    DWORD dwGroupC[] = {
        INTERFACE_PARTY,
        INTERFACE_COMMAND,
        INTERFACE_COMMAND_LIST,
        INTERFACE_GUILDINFO,
        INTERFACE_GOLD_BOWMAN,
        INTERFACE_GOLD_BOWMAN_LENA,
        INTERFACE_GENSRANKING,
        INTERFACE_MUHELPER,
        INTERFACE_MUHELPER_EXT,
        INTERFACE_MUHELPER_SKILL_LIST,
        0,
    };

    if (m_pNewUIMng)
    {
        for (int i = 0; dwGroupC[i] != 0; i++)
        {
            m_pNewUIMng->ShowInterface(dwGroupC[i], false);
        }
    }
}

void CNewUISystem::UpdateHeroPositionInfoVisibilityForLayoutChange(DWORD dwKey)
{
    if (IsHeroPositionLayoutInterface(dwKey))
    {
        SyncHeroPositionInfoVisibility();
    }
}

void CNewUISystem::SyncHeroPositionInfoVisibility()
{
    if (!m_pNewUIMng)
    {
        return;
    }

    m_pNewUIMng->ShowInterface(INTERFACE_HERO_POSITION_INFO, !ShouldHideHeroPositionInfo());
}

bool CNewUISystem::ShouldHideHeroPositionInfo()
{
    if (!m_pNewUIMng)
    {
        return false;
    }

    if (IsVisible(INTERFACE_STORAGE_EXT))
    {
        return true;
    }

    if (!IsVisible(INTERFACE_INVENTORY_EXT))
    {
        return false;
    }

    return IsVisible(INTERFACE_CHARACTER) || IsVisible(INTERFACE_STORAGE) || IsVisible(INTERFACE_MYSHOP_INVENTORY) ||
           IsVisible(INTERFACE_NPCSHOP) || IsVisible(INTERFACE_MIXINVENTORY) || IsVisible(INTERFACE_TRADE);
}


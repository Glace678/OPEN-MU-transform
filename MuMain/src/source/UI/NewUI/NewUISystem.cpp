// NewUISystem owns the main-scene window lifecycle and registration order.
// Show and Hide apply each window's hooks before the common visibility update.
// A closing hook can veto a transition after doing its original partial work.
// Layout helpers place windows in the original 640-unit reference canvas.
// Main-scene load failures release the exact same owned windows as normal unload.

#include "stdafx.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUIMessageBox.h"
#include "UI/Input/InterfaceInputPolicy.h"

#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "World/MapInfra/MapManager.h"

using namespace SEASON3B;

CNewUISystem::CNewUISystem() = default;

CNewUISystem::~CNewUISystem()
{
    Release();
}

bool CNewUISystem::Create()
{
    m_pNewUIMng = new CNewUIManager;

    m_pNewUI3DRenderMng = new CNewUI3DRenderMng;
    if (false == m_pNewUI3DRenderMng->Create(m_pNewUIMng))
    {
        Release();
        return false;
    }

    m_pNewChatLogWindow = new CNewUIChatLogWindow;
    if (false == m_pNewChatLogWindow->Create(m_pNewUIMng, 0, 480 - 50 - 47, 6))
    {
        Release();
        return false;
    }

    m_pNewSystemLogWindow = new CNewUISystemLogWindow;
    if (false == m_pNewSystemLogWindow->Create(m_pNewUIMng, 0, 80))
    {
        Release();
        return false;
    }

    m_pNewOptionWindow = new CNewUIOptionWindow;
    if (m_pNewOptionWindow->Create(m_pNewUIMng, (640 - UI::Options::Width) / 2, (430 - UI::Options::Height) / 2) ==
        false)
    {
        Release();
        return false;
    }

    m_pNewSlideWindow = new CNewUISlideWindow;
    if (m_pNewSlideWindow->Create(m_pNewUIMng) == false)
    {
        Release();
        return false;
    }

    if (g_MessageBox->Create(m_pNewUIMng) == false)
    {
        Release();
        return false;
    }

    return true;
}

void CNewUISystem::Release()
{
    UnloadMainSceneInterface();

    SafeDelete(m_pNewSlideWindow);
    SafeDelete(m_pNewOptionWindow);
    SafeDelete(m_pNewChatLogWindow);
    SafeDelete(m_pNewSystemLogWindow);
    SafeDelete(m_pNewUI3DRenderMng);

    if (m_pNewUIMng)
        m_pNewUIMng->RemoveAllUIObjs();  // #MG-27: null-safe if Create failed

    SafeDelete(m_pNewUIMng);
}

bool CNewUISystem::LoadMainSceneInterface()
{
    if (!m_pNewUIMng || !m_pNewUI3DRenderMng || !m_pNewChatLogWindow || !m_pNewSystemLogWindow || !m_pNewSlideWindow)
    {
        return false;
    }

    auto failLoad = [this]() {
        UnloadMainSceneInterface();
        return false;
    };

    if (!LoadChatAndHudWindows())
        return failLoad();

    if (!LoadInventoryAndCastleWindows())
        return failLoad();

    if (!LoadStorageGuildAndShopWindows())
        return failLoad();

    if (!LoadQuestPartyAndTradeWindows())
        return failLoad();

    if (!LoadCombatAndMenuWindows())
        return failLoad();

    if (!LoadHelpAndTooltipWindows())
        return failLoad();

    if (!LoadOverlayAndTempleWindows())
        return failLoad();

    if (!LoadRewardAndSpectatorWindows())
        return failLoad();

    if (!LoadScenarioAndOptionalWindows())
        return failLoad();

    if (!LoadMarketAndHelperWindows())
        return failLoad();

    return true;
}

bool CNewUISystem::LoadChatAndHudWindows()
{
    g_MessageBox->Show(true);
    m_pNewChatLogWindow->Show(true);
    m_pNewSystemLogWindow->Show(true);
    m_pNewSlideWindow->Show(true);

    m_pNewItemMng = new CNewUIItemMng;

    m_pNewChatInputBox = new CNewUIChatInputBox;

    if (false == m_pNewChatInputBox->Create(m_pNewUIMng, m_pNewChatLogWindow, m_pNewSystemLogWindow, 0, 480 - 51 - 47))
    {
        return false;
    }

    SetFocus(g_hWnd);

    m_pNewUIHotKey = new CNewUIHotKey;
    if (false == m_pNewUIHotKey->Create(m_pNewUIMng))
        return false;

    m_pNewMainFrameWindow = new CNewUIMainFrameWindow;
    if (m_pNewMainFrameWindow->Create(m_pNewUIMng, m_pNewUI3DRenderMng) == false)
        return false;

    m_pNewSkillList = new CNewUISkillList;
    if (m_pNewSkillList->Create(m_pNewUIMng, m_pNewUI3DRenderMng) == false)
        return false;

    m_pNewFriendWindow = new CNewUIFriendWindow;
    if (m_pNewFriendWindow->Create(m_pNewUIMng) == false)
        return false;

    return true;
}

bool CNewUISystem::LoadInventoryAndCastleWindows()
{
    m_pNewMyInventory = new CNewUIMyInventory;
    if (false == m_pNewMyInventory->Create(m_pNewUIMng, m_pNewUI3DRenderMng, PanelColumnX(1), 0))
        return false;

    m_pNewMyInventoryExt = new CNewUIInventoryExtension;
    if (false == m_pNewMyInventoryExt->Create(m_pNewUIMng, PanelColumnX(2), 0))
        return false;

    m_pNewNPCShop = new CNewUINPCShop;
    if (false == m_pNewNPCShop->Create(m_pNewUIMng, CNewUINPCShop::NPCSHOP_POS_X, CNewUINPCShop::NPCSHOP_POS_Y))
        return false;

    m_pNewPetInfoWindow = new CNewUIPetInfoWindow;
    if (false == m_pNewPetInfoWindow->Create(m_pNewUIMng, PanelColumnX(2), 0))
        return false;

    m_pNewMixInventory = new CNewUIMixInventory;
    if (m_pNewMixInventory->Create(m_pNewUIMng, 260, 0) == false)
        return false;

    m_pNewCastleWindow = new CNewUICastleWindow;
    if (m_pNewCastleWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewGuardWindow = new CNewUIGuardWindow;
    if (m_pNewGuardWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewGatemanWindow = new CNewUIGatemanWindow;
    if (m_pNewGatemanWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewGateSwitchWindow = new CNewUIGateSwitchWindow;
    if (m_pNewGateSwitchWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    return true;
}

bool CNewUISystem::LoadStorageGuildAndShopWindows()
{
    m_pNewStorageInventory = new CNewUIStorageInventory;
    if (m_pNewStorageInventory->Create(m_pNewUIMng, 260, 0) == false)
        return false;

    m_pNewStorageInventoryExt = new CNewUIStorageInventoryExt;
    if (m_pNewStorageInventoryExt->Create(m_pNewUIMng, 260 - 190, 0) == false)
        return false;

    m_pNewGuildInfoWindow = new CNewUIGuildInfoWindow;
    if (m_pNewGuildInfoWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewGuildMakeWindow = new CNewUIGuildMakeWindow;
    if (m_pNewGuildMakeWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    CreatePersonalItemTable();

    m_pNewMyShopInventory = new CNewUIMyShopInventory;
    if (m_pNewMyShopInventory->Create(m_pNewUIMng, PanelColumnX(2), 0) == false)
        return false;

    m_pNewPurchaseShopInventory = new CNewUIPurchaseShopInventory;
    if (m_pNewPurchaseShopInventory->Create(m_pNewUIMng, PanelColumnX(2), 0) == false)
        return false;

    return true;
}

bool CNewUISystem::LoadQuestPartyAndTradeWindows()
{
    m_pNewCharacterInfoWindow = new CNewUICharacterInfoWindow;
    if (m_pNewCharacterInfoWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewMyQuestInfoWindow = new CNewUIMyQuestInfoWindow;
    if (m_pNewMyQuestInfoWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewPartyInfoWindow = new CNewUIPartyInfoWindow;
    if (m_pNewPartyInfoWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewPartyListWindow = new CNewUIPartyListWindow;
    if (m_pNewPartyListWindow->Create(m_pNewUIMng, 640 - 79, 14) == false)
        return false;

    m_pNewNPCQuest = new CNewUINPCQuest;
    if (m_pNewNPCQuest->Create(m_pNewUIMng, m_pNewUI3DRenderMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewEnterBloodCastle = new CNewUIEnterBloodCastle;
    if (m_pNewEnterBloodCastle->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewEnterDevilSquare = new CNewUIEnterDevilSquare;
    if (m_pNewEnterDevilSquare->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewBloodCastle = new CNewUIBloodCastle;
    if (m_pNewBloodCastle->Create(m_pNewUIMng, 640 - 127, 480 - 132) == false)
        return false;

    m_pNewTrade = new CNewUITrade;
    if (m_pNewTrade->Create(m_pNewUIMng, 260, 0) == false)
        return false;

    return true;
}

bool CNewUISystem::LoadCombatAndMenuWindows()
{
    m_pNewKanturu2ndEnterNpc = new CNewUIKanturu2ndEnterNpc;
    if (m_pNewKanturu2ndEnterNpc->Create(m_pNewUIMng, (640 / 2) - (230 / 2), 20) == false)
    {
        return false;
    }

    m_pNewKanturuInfoWindow = new CNewUIKanturuInfoWindow;
    if (m_pNewKanturuInfoWindow->Create(m_pNewUIMng, 541, 351) == false)
    {
        return false;
    }

    m_pNewChaosCastleTime = new CNewUIChaosCastleTime;
    if (m_pNewChaosCastleTime->Create(m_pNewUIMng, 640 - 127, 480 - 132) == false)
        return false;

    m_pNewBattleSoccerScore = new CNewUIBattleSoccerScore;
    if (m_pNewBattleSoccerScore->Create(m_pNewUIMng, 509, 359) == false)
        return false;

    m_pNewCommandWindow = new CNewUICommandWindow;
    if (m_pNewCommandWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewCatapultWindow = new CNewUICatapultWindow;
    if (m_pNewCatapultWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
    {
        return false;
    }

    m_pNewWindowMenu = new CNewUIWindowMenu;
    if (m_pNewWindowMenu->Create(m_pNewUIMng, 640 - 112, 480 - 171) == false)
    {
        return false;
    }

    m_pNewHeroPositionInfo = new CNewUIHeroPositionInfo;
    if (m_pNewHeroPositionInfo->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }

    return true;
}

bool CNewUISystem::LoadHelpAndTooltipWindows()
{
    m_pNewChatCommandWindow = new CNewUIChatCommandWindow;
    if (m_pNewChatCommandWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
    {
        return false;
    }

    m_pNewHelpWindow = new CNewUIHelpWindow;
    if (m_pNewHelpWindow->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }

    m_pNewItemExplanationWindow = new CNewUIItemExplanationWindow;
    if (m_pNewItemExplanationWindow->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }

    m_pNewSetItemExplanation = new CNewUISetItemExplanation;
    if (m_pNewSetItemExplanation->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }

    m_pNewQuickCommandWindow = new CNewUIQuickCommandWindow;
    if (m_pNewQuickCommandWindow->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }

    return true;
}

bool CNewUISystem::LoadOverlayAndTempleWindows()
{
    m_pNewMoveCommandWindow = new CNewUIMoveCommandWindow;

    if (m_pNewMoveCommandWindow->Create(m_pNewUIMng, 1, 1) == false)
        return false;

    m_pNewDuelWindow = new CNewUIDuelWindow;
    if (m_pNewDuelWindow->Create(m_pNewUIMng, 509, 359) == false)
    {
        return false;
    }

    m_pNewNameWindow = new CNewUINameWindow;
    if (m_pNewNameWindow->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }

    m_pNewSiegeWarfare = new CNewUISiegeWarfare;
    if (m_pNewSiegeWarfare->Create(m_pNewUIMng, 486, 234) == false)
        return false;

    m_pNewItemEnduranceInfo = new CNewUIItemEnduranceInfo;
    if (m_pNewItemEnduranceInfo->Create(m_pNewUIMng, 2, 26) == false)
    {
        return false;
    }

    m_pNewBuffWindow = new CNewUIBuffWindow;
    if (m_pNewBuffWindow->Create(m_pNewUIMng, 220, 15) == false)
    {
        return false;
    }

    m_pNewCursedTempleEnterWindow = new CNewUICursedTempleEnter;
    if (m_pNewCursedTempleEnterWindow->Create(m_pNewUIMng, 640 / 2 - 230 / 2, 80) == false)
    {
        return false;
    }
    m_pNewCursedTempleWindow = new CNewUICursedTempleSystem;
    if (m_pNewCursedTempleWindow->Create(m_pNewUIMng, 0, 0) == false)
    {
        return false;
    }
    m_pNewCursedTempleResultWindow = new CNewUICursedTempleResult;
    if (m_pNewCursedTempleResultWindow->Create(m_pNewUIMng, 640 / 2 - 230 / 2, 120) == false)
    {
        return false;
    }

    return true;
}

bool CNewUISystem::LoadRewardAndSpectatorWindows()
{
    m_pNewCryWolfInterface = new CNewUICryWolf;
    if (m_pNewCryWolfInterface->Create(m_pNewUIMng, 0, 0) == false)
        return false;

    m_pNewMaster_Level_Interface = new CNewUIMasterLevel;
    if (m_pNewMaster_Level_Interface->Create(m_pNewUIMng) == false)
        return false;

    m_pNewMiniMap = new CNewUIMiniMap;
    if (m_pNewMiniMap->Create(m_pNewUIMng, 0, 0) == false)
        return false;

    m_pNewGoldBowman = new CNewUIGoldBowmanWindow;
    if (m_pNewGoldBowman->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewGoldBowmanLena = new CNewUIGoldBowmanLena;
    if (m_pNewGoldBowmanLena->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewLuckyCoinRegistration = new CNewUIRegistrationLuckyCoin;
    if (m_pNewLuckyCoinRegistration->Create(m_pNewUIMng, PanelColumnX(2), 0) == false)
        return false;

    m_pNewExchangeLuckyCoinWindow = new CNewUIExchangeLuckyCoin;
    if (m_pNewExchangeLuckyCoinWindow->Create(m_pNewUIMng, PanelColumnX(2), 0) == false)
        return false;

    m_pNewDuelWatchWindow = new CNewUIDuelWatchWindow;
    if (m_pNewDuelWatchWindow->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewDuelWatchMainFrameWindow = new CNewUIDuelWatchMainFrameWindow;
    if (m_pNewDuelWatchMainFrameWindow->Create(m_pNewUIMng, m_pNewUI3DRenderMng) == false)
        return false;

    m_pNewDuelWatchUserListWindow = new CNewUIDuelWatchUserListWindow;
    if (m_pNewDuelWatchUserListWindow->Create(m_pNewUIMng, 640 - 57, 480 - 51) == false)
        return false;

    return true;
}

bool CNewUISystem::LoadScenarioAndOptionalWindows()
{
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    m_pNewInGameShop = new CNewUIInGameShop;
    if (m_pNewInGameShop->Create(m_pNewUIMng, 0, 0) == false)
        return false;
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

    m_pNewDoppelGangerWindow = new CNewUIDoppelGangerWindow;
    if (m_pNewDoppelGangerWindow->Create(m_pNewUIMng, m_pNewUI3DRenderMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewDoppelGangerFrame = new CNewUIDoppelGangerFrame;
    if (m_pNewDoppelGangerFrame->Create(m_pNewUIMng, 640 - 227, 480 - 51 - 87) == false)
        return false;

    m_pNewNPCDialogue = new CNewUINPCDialogue;
    if (m_pNewNPCDialogue->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewQuestProgress = new CNewUIQuestProgress;
    if (m_pNewQuestProgress->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewQuestProgressByEtc = new CNewUIQuestProgressByEtc;
    if (m_pNewQuestProgressByEtc->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewEmpireGuardianNPC = new CNewUIEmpireGuardianNPC;
    if (m_pNewEmpireGuardianNPC->Create(m_pNewUIMng, m_pNewUI3DRenderMng, 450, 0) == false)
        return false;

    m_pNewEmpireGuardianTimer = new CNewUIEmpireGuardianTimer;
    if (m_pNewEmpireGuardianTimer->Create(m_pNewUIMng, 507, 342) == false)
        return false;

#ifdef PBG_MOD_STAMINA_UI
    m_pNewUIStamina = new CNewUIStamina;
    if (m_pNewUIStamina->Create(m_pNewUIMng, 640, 480) == false)
        return false;
#endif  //PBG_MOD_STAMINA_UI

#ifdef PBG_ADD_GENSRANKING
    m_pNewGensRanking = new CNewUIGensRanking;
    if (m_pNewGensRanking->Create(m_pNewUIMng, 640, 480) == false)
        return false;
#endif  //PBG_ADD_GENSRANKING

    return true;
}

bool CNewUISystem::LoadMarketAndHelperWindows()
{
    m_pNewUnitedMarketPlaceWindow = new CNewUIUnitedMarketPlaceWindow;
    if (m_pNewUnitedMarketPlaceWindow->Create(m_pNewUIMng, m_pNewUI3DRenderMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewUILuckyItemWnd = new CNewUILuckyItemWnd;
    if (m_pNewUILuckyItemWnd->Create(m_pNewUIMng, 260, 0) == false)
        return false;

    m_pNewUIMuHelper = new CNewUIMuHelper;
    if (m_pNewUIMuHelper->Create(m_pNewUIMng, PanelColumnX(1), 0) == false)
        return false;

    m_pNewUIMuHelperExt = new CNewUIMuHelperExt;
    if (m_pNewUIMuHelperExt->Create(m_pNewUIMng, PanelColumnX(2), 0) == false)
        return false;

    m_pNewUIMuHelperSkillList = new CNewUIMuHelperSkillList;
    if (m_pNewUIMuHelperSkillList->Create(m_pNewUIMng, m_pNewUI3DRenderMng) == false)
        return false;

    return true;
}

void CNewUISystem::UnloadMainSceneInterface()
{
    if (g_pNewUIMng)
    {
        g_pNewUIMng->ShowAllInterfaces(false);
    }

    SafeDelete(m_pNewHelpWindow);
    SafeDelete(m_pNewChatCommandWindow);
    SafeDelete(m_pNewItemExplanationWindow);
    SafeDelete(m_pNewSetItemExplanation);
    SafeDelete(m_pNewQuickCommandWindow);
    SafeDelete(m_pNewWindowMenu);
    SafeDelete(m_pNewBattleSoccerScore);
    SafeDelete(m_pNewCatapultWindow);
    SafeDelete(m_pNewKanturu2ndEnterNpc);
    SafeDelete(m_pNewKanturuInfoWindow);
    SafeDelete(m_pNewTrade);
    SafeDelete(m_pNewNPCQuest);
    SafeDelete(m_pNewMyQuestInfoWindow);
    SafeDelete(m_pNewCharacterInfoWindow);
    SafeDelete(m_pNewPurchaseShopInventory);
    SafeDelete(m_pNewMyShopInventory);
    SafeDelete(m_pNewGuildMakeWindow);
    SafeDelete(m_pNewGuildInfoWindow);
    SafeDelete(m_pNewStorageInventory);
    SafeDelete(m_pNewStorageInventoryExt);  // #MG-26: was leaked on unload
    SafeDelete(m_pNewMixInventory);
    SafeDelete(m_pNewCastleWindow);
    SafeDelete(m_pNewGuardWindow);
    SafeDelete(m_pNewGatemanWindow);
    SafeDelete(m_pNewGateSwitchWindow);
    SafeDelete(m_pNewNPCShop);
    SafeDelete(m_pNewPetInfoWindow);
    SafeDelete(m_pNewMyInventoryExt);
    SafeDelete(m_pNewMyInventory);
    SafeDelete(m_pNewFriendWindow);
    SafeDelete(m_pNewChatInputBox);
    SafeDelete(m_pNewNameWindow);
    SafeDelete(m_pNewSkillList);
    SafeDelete(m_pNewMainFrameWindow);
    SafeDelete(m_pNewPartyInfoWindow);
    SafeDelete(m_pNewPartyListWindow);
    SafeDelete(m_pNewEnterBloodCastle);
    SafeDelete(m_pNewEnterDevilSquare);
    SafeDelete(m_pNewBloodCastle);
    SafeDelete(m_pNewChaosCastleTime);
    SafeDelete(m_pNewCommandWindow);
    SafeDelete(m_pNewHeroPositionInfo);
    SafeDelete(m_pNewMoveCommandWindow);
    SafeDelete(m_pNewUIHotKey);
    SafeDelete(m_pNewSiegeWarfare);
    SafeDelete(m_pNewItemEnduranceInfo);
    SafeDelete(m_pNewBuffWindow);
    UnloadActivityWindows();
}

void CNewUISystem::UnloadActivityWindows()
{
    SafeDelete(m_pNewCursedTempleResultWindow);
    SafeDelete(m_pNewCursedTempleWindow);
    SafeDelete(m_pNewCursedTempleEnterWindow);
    SafeDelete(m_pNewCryWolfInterface);
    SafeDelete(m_pNewMaster_Level_Interface);
    SafeDelete(m_pNewGoldBowman);
    SafeDelete(m_pNewGoldBowmanLena);
    SafeDelete(m_pNewLuckyCoinRegistration);
    SafeDelete(m_pNewExchangeLuckyCoinWindow);
    SafeDelete(m_pNewDuelWatchWindow);
    SafeDelete(m_pNewDuelWindow);
    SafeDelete(m_pNewDuelWatchMainFrameWindow);
    SafeDelete(m_pNewDuelWatchUserListWindow);
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    SafeDelete(m_pNewInGameShop);
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
    SafeDelete(m_pNewDoppelGangerWindow);
    SafeDelete(m_pNewDoppelGangerFrame);
    SafeDelete(m_pNewNPCDialogue);
    SafeDelete(m_pNewQuestProgress);
    SafeDelete(m_pNewQuestProgressByEtc);
    SafeDelete(m_pNewEmpireGuardianNPC);
    SafeDelete(m_pNewEmpireGuardianTimer);
    SafeDelete(m_pNewMiniMap);
#ifdef PBG_MOD_STAMINA_UI
    SafeDelete(m_pNewUIStamina);
#endif  //PBG_MOD_STAMINA_UI
#ifdef PBG_ADD_GENSRANKING
    SafeDelete(m_pNewGensRanking);
#endif  //PBG_ADD_GENSRANKING
    SafeDelete(m_pNewUnitedMarketPlaceWindow);
    SafeDelete(m_pNewUILuckyItemWnd);
    SafeDelete(m_pNewUIMuHelperSkillList);
    SafeDelete(m_pNewUIMuHelperExt);
    SafeDelete(m_pNewUIMuHelper);
    SafeDelete(m_pNewItemMng);

    ReleasePersonalItemTable();
}

bool CNewUISystem::IsVisible(DWORD dwKey)
{
    if (m_pNewUIMng)
    {
        return m_pNewUIMng->IsInterfaceVisible(dwKey);
    }

    return false;
}

bool CNewUISystem::HasVisibleGamepadInterface()
{
    if (!m_pNewUIMng)
    {
        return false;
    }

    const UI::Input::LayerState layerState{g_MessageBox && !g_MessageBox->IsEmpty(),
                                           m_pNewSkillList && m_pNewSkillList->IsSelectionOpen(), PartyNumber > 0,
                                           gMapManager.InBattleCastle()};
    for (int key = INTERFACE_BEGIN + 1; key < INTERFACE_END; ++key)
        if (IsVisible(key) && UI::Input::BlocksWorldInput(key, layerState))
            return true;

    return false;
}

void CNewUISystem::Enable(DWORD dwKey)
{
    if (m_pNewUIMng)
    {
        m_pNewUIMng->EnableInterface(dwKey);
    }
}

void CNewUISystem::Disable(DWORD dwKey)
{
    if (m_pNewUIMng)
    {
        m_pNewUIMng->EnableInterface(dwKey, false);
    }
}

bool CNewUISystem::CheckMouseUse()
{
    if (m_pNewUIMng)
    {
        if (m_pNewUIMng->GetActiveMouseUIObj())
            return true;
    }
    return false;
}

bool CNewUISystem::CheckKeyUse()
{
    if (m_pNewUIMng)
    {
        if (m_pNewUIMng->GetActiveKeyUIObj())
            return true;
    }
    return false;
}

bool CNewUISystem::HandleFrameCornerClose(const POINT& winPos, DWORD dwKey)
{
    // Box of the corner glyph in the shared 190-wide frame. Matches the MU Helper
    // close "X" exactly (13x12 anchored at +169,+7) — the same hit-box the
    // per-window copies used originally, so the click feel is identical across
    // every window. One place to tune for every window that uses this frame.
    constexpr int X_OFFSET = 169, Y_OFFSET = 7, WIDTH = 13, HEIGHT = 12;

    return HandleFrameCornerClose(winPos.x + X_OFFSET, winPos.y + Y_OFFSET, WIDTH, HEIGHT, dwKey);
}

bool CNewUISystem::HandleFrameCornerClose(int x, int y, int width, int height, DWORD dwKey)
{
    if (IsPress(VK_LBUTTON) && CheckMouseIn(x, y, width, height))
    {
        Hide(dwKey);
        // Clear the raw button state: world movement reads MouseLButtonPush
        // directly (not the UI consume result), so without this the click falls
        // through and walks the character.
        MouseLButton     = false;
        MouseLButtonPop  = false;
        MouseLButtonPush = false;
        return true;
    }
    return false;
}

bool CNewUISystem::Update()
{
    if (m_pNewItemMng)
    {
        m_pNewItemMng->Update();
    }

    if (m_pNewUIMng)
    {
        m_pNewUIMng->UpdateMouseEvent();
        m_pNewUIMng->UpdateKeyEvent();
        return m_pNewUIMng->Update();
    }
    return false;
}

bool CNewUISystem::Render()
{
    bool bResult = false;

    BeginBitmap();
    if (m_pNewUIMng)
        bResult = m_pNewUIMng->Render();
    EndBitmap();

    return bResult;
}

CNewUIManager* CNewUISystem::GetNewUIManager() const
{
    return m_pNewUIMng;
}

CNewUI3DRenderMng* CNewUISystem::GetNewUI3DRenderMng() const
{
    return m_pNewUI3DRenderMng;
}

CNewUIHotKey* CNewUISystem::GetNewUIHotKey() const
{
    return m_pNewUIHotKey;
}

bool CNewUISystem::IsImpossibleSendMoveInterface()
{
    if (IsVisible(INTERFACE_MIXINVENTORY) || IsVisible(INTERFACE_KANTURU2ND_ENTERNPC) ||
        IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND))
    {
        return true;
    }

    return false;
}

bool CNewUISystem::IsImpossibleTradeInterface()
{
    if (IsVisible(INTERFACE_MIXINVENTORY) || IsVisible(INTERFACE_KANTURU2ND_ENTERNPC) || IsVisible(INTERFACE_STORAGE) ||
        IsVisible(INTERFACE_INGAMESHOP)
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
        || IsVisible(INTERFACE_INGAMESHOP)
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
        || IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND))
    {
        return true;
    }

    return false;
}

bool CNewUISystem::IsImpossibleDuelInterface()
{
    if (IsVisible(INTERFACE_MIXINVENTORY) || IsVisible(INTERFACE_KANTURU2ND_ENTERNPC) || IsVisible(INTERFACE_STORAGE) ||
        IsVisible(INTERFACE_INGAMESHOP)
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
        || IsVisible(INTERFACE_INGAMESHOP)
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
        || IsVisible(SEASON3B::INTERFACE_LUCKYITEMWND))
    {
        return true;
    }

    return false;
}

bool CNewUISystem::IsImpossibleHideInterface(DWORD dwKey)
{
    if (dwKey == INTERFACE_MAINFRAME || dwKey == INTERFACE_SKILL_LIST || dwKey == INTERFACE_SLIDEWINDOW ||
        dwKey == INTERFACE_MESSAGEBOX || dwKey == INTERFACE_CHATLOGWINDOW || dwKey == INTERFACE_SYSTEMLOGWINDOW ||
        dwKey == INTERFACE_PARTY_INFO_WINDOW || dwKey == INTERFACE_KANTURU_INFO ||
        dwKey == INTERFACE_BLOODCASTLE_TIME || dwKey == INTERFACE_CHAOSCASTLE_TIME ||
        dwKey == INTERFACE_BATTLE_SOCCER_SCORE || dwKey == INTERFACE_DUEL_WINDOW || dwKey == INTERFACE_CRYWOLF ||
        dwKey == INTERFACE_HERO_POSITION_INFO || dwKey == INTERFACE_NAME_WINDOW || dwKey == INTERFACE_SIEGEWARFARE ||
        dwKey == INTERFACE_ITEM_TOOLTIP || dwKey == INTERFACE_HOTKEY || dwKey == INTERFACE_CURSEDTEMPLE_GAMESYSTEM ||
        dwKey == INTERFACE_ITEM_ENDURANCE_INFO || dwKey == INTERFACE_BUFF_WINDOW ||
        (dwKey >= INTERFACE_3DRENDERING_CAMERA_BEGIN && dwKey <= INTERFACE_3DRENDERING_CAMERA_END) ||
        dwKey == INTERFACE_DUELWATCH_MAINFRAME || dwKey == INTERFACE_DUELWATCH_USERLIST ||
        dwKey == INTERFACE_DOPPELGANGER_FRAME || dwKey == INTERFACE_GOLD_BOWMAN ||
        dwKey == INTERFACE_GOLD_BOWMAN_LENA || dwKey == INTERFACE_EMPIREGUARDIAN_TIMER)
    {
        return true;
    }

    return false;
}

//---------------------------------------------------------------------------------------------

void CNewUISystem::UpdateSendMoveInterface()
{
    if (IsVisible(INTERFACE_TRADE))
    {
        SocketClient->ToGameServer()->SendTradeCancel();
        Hide(INTERFACE_TRADE);
    }
    // Earlier closes may affect later visibility checks, so preserve order.
    static constexpr DWORD windowsToClose[] = {
        INTERFACE_STORAGE_EXT,
        INTERFACE_STORAGE,
        INTERFACE_NPCGUILDMASTER,
        INTERFACE_MYQUEST,
        INTERFACE_NPCQUEST,
        INTERFACE_NPCSHOP,
        INTERFACE_GUARDSMAN,
        INTERFACE_GUARDSMAN,
        INTERFACE_DEVILSQUARE,
        INTERFACE_BLOODCASTLE,
        INTERFACE_CURSEDTEMPLE_NPC,
        INTERFACE_MYSHOP_INVENTORY,
        INTERFACE_PURCHASESHOP_INVENTORY,
        INTERFACE_DUELWATCH,
        INTERFACE_DOPPELGANGER_NPC,
        INTERFACE_NPC_DIALOGUE,
        INTERFACE_QUEST_PROGRESS,
        INTERFACE_QUEST_PROGRESS_ETC,
        INTERFACE_EMPIREGUARDIAN_NPC,
        INTERFACE_LUCKYCOIN_REGISTRATION,
        INTERFACE_EXCHANGE_LUCKYCOIN,
        INTERFACE_UNITEDMARKETPLACE_NPC_JULIA,
    };
    for (const auto windowKey : windowsToClose)
    {
        if (IsVisible(windowKey))
            Hide(windowKey);
    }
}

// GetInstance()
CNewUISystem* CNewUISystem::GetInstance()
{
    static CNewUISystem s_NewUISystem;
    return &s_NewUISystem;
}

CNewUIChatLogWindow* CNewUISystem::GetUI_NewChatLogWindow() const
{
    return m_pNewChatLogWindow;
}

CNewUISystemLogWindow* CNewUISystem::GetUI_NewSystemLogWindow() const
{
    return m_pNewSystemLogWindow;
}

CNewUISlideWindow* CNewUISystem::GetUI_NewSlideWindow() const
{
    return m_pNewSlideWindow;
}

CNewUIFriendWindow* CNewUISystem::GetUI_NewFriendWindow() const
{
    return m_pNewFriendWindow;
}

CNewUIMainFrameWindow* CNewUISystem::GetUI_NewMainFrameWindow() const
{
    return m_pNewMainFrameWindow;
}

CNewUISkillList* CNewUISystem::GetUI_NewSkillList() const
{
    return m_pNewSkillList;
}

CNewUIChatInputBox* CNewUISystem::GetUI_NewChatInputBox() const
{
    return m_pNewChatInputBox;
}

CNewUIItemMng* CNewUISystem::GetUI_NewItemMng() const
{
    return m_pNewItemMng;
}

CNewUIMyInventory* CNewUISystem::GetUI_NewMyInventory() const
{
    return m_pNewMyInventory;
}

CNewUIInventoryExtension* CNewUISystem::GetUI_NewMyInventoryExt() const
{
    return m_pNewMyInventoryExt;
}

CNewUINPCShop* CNewUISystem::GetUI_NewNpcShop() const
{
    return m_pNewNPCShop;
}

CNewUIPetInfoWindow* CNewUISystem::GetUI_NewPetInfoWindow() const
{
    return m_pNewPetInfoWindow;
}

CNewUIMixInventory* CNewUISystem::GetUI_NewMixInventory() const
{
    return m_pNewMixInventory;
}

CNewUICastleWindow* CNewUISystem::GetUI_NewCastleWindow() const
{
    return m_pNewCastleWindow;
}

CNewUIGuardWindow* CNewUISystem::GetUI_NewGuardWindow() const
{
    return m_pNewGuardWindow;
}

CNewUIGatemanWindow* CNewUISystem::GetUI_NewGatemanWindow() const
{
    return m_pNewGatemanWindow;
}

CNewUIGateSwitchWindow* CNewUISystem::GetUI_NewGateSwitchWindow() const
{
    return m_pNewGateSwitchWindow;
}

CNewUIStorageInventory* CNewUISystem::GetUI_NewStorageInventory() const
{
    return m_pNewStorageInventory;
}

CNewUIStorageInventoryExt* CNewUISystem::GetUI_NewStorageInventoryExt() const
{
    return m_pNewStorageInventoryExt;
}

CNewUIGuildMakeWindow* CNewUISystem::GetUI_NewGuildMakeWindow() const
{
    return m_pNewGuildMakeWindow;
}

CNewUIGuildInfoWindow* CNewUISystem::GetUI_NewGuildInfoWindow() const
{
    return m_pNewGuildInfoWindow;
}

CNewUICryWolf* CNewUISystem::GetUI_NewCryWolfInterface() const
{
    return m_pNewCryWolfInterface;
}

CNewUIMasterLevel* CNewUISystem::GetUI_NewMasterLevelInterface() const
{
    return m_pNewMaster_Level_Interface;
}

CNewUIMyShopInventory* CNewUISystem::GetUI_NewMyShopInventory() const
{
    return m_pNewMyShopInventory;
}

CNewUIPurchaseShopInventory* CNewUISystem::GetUI_NewPurchaseShopInventory() const
{
    return m_pNewPurchaseShopInventory;
}

CNewUICharacterInfoWindow* CNewUISystem::GetUI_NewCharacterInfoWindow() const
{
    return m_pNewCharacterInfoWindow;
}

CNewUIMyQuestInfoWindow* CNewUISystem::GetUI_NewMyQuestInfoWindow() const
{
    return m_pNewMyQuestInfoWindow;
}

CNewUIPartyInfoWindow* CNewUISystem::GetUI_NewPartyInfoWindow() const
{
    return m_pNewPartyInfoWindow;
}

CNewUIPartyListWindow* CNewUISystem::GetUI_NewPartyListWindow() const
{
    return m_pNewPartyListWindow;
}

CNewUINPCQuest* CNewUISystem::GetUI_NewNPCQuest() const
{
    return m_pNewNPCQuest;
}

CNewUIEnterBloodCastle* CNewUISystem::GetUI_NewEnterBloodCastle() const
{
    return m_pNewEnterBloodCastle;
}

CNewUIEnterDevilSquare* CNewUISystem::GetUI_NewEnterDevilSquare() const
{
    return m_pNewEnterDevilSquare;
}

CNewUIBloodCastle* CNewUISystem::GetUI_NewBloodCastle() const
{
    return m_pNewBloodCastle;
}

CNewUITrade* CNewUISystem::GetUI_NewTrade() const
{
    return m_pNewTrade;
}

CNewUIKanturu2ndEnterNpc* CNewUISystem::GetUI_NewKanturu2ndEnterNpc() const
{
    return m_pNewKanturu2ndEnterNpc;
}

CNewUIKanturuInfoWindow* CNewUISystem::GetUI_NewKanturuInfoWindow() const
{
    return m_pNewKanturuInfoWindow;
}

CNewUICatapultWindow* CNewUISystem::GetUI_NewCatapultWindow() const
{
    return m_pNewCatapultWindow;
}

CNewUIChaosCastleTime* CNewUISystem::GetUI_NewChaosCastleTime() const
{
    return m_pNewChaosCastleTime;
}

CNewUICommandWindow* CNewUISystem::GetUI_NewCommandWindow() const
{
    return m_pNewCommandWindow;
}

CNewUIWindowMenu* CNewUISystem::GetUI_NewWindowMenu() const
{
    return m_pNewWindowMenu;
}

CNewUIOptionWindow* CNewUISystem::GetUI_NewOptionWindow() const
{
    return m_pNewOptionWindow;
}

CNewUIHeroPositionInfo* CNewUISystem::GetUI_NewHeroPositionInfo() const
{
    return m_pNewHeroPositionInfo;
}

CNewUIHelpWindow* CNewUISystem::GetUI_NewHelpWindow() const
{
    return m_pNewHelpWindow;
}

CNewUIChatCommandWindow* CNewUISystem::GetUI_NewChatCommandWindow() const
{
    return m_pNewChatCommandWindow;
}

CNewUIItemExplanationWindow* CNewUISystem::GetUI_NewItemExplanationWindow() const
{
    return m_pNewItemExplanationWindow;
}

CNewUISetItemExplanation* CNewUISystem::GetUI_NewSetItemExplanation() const
{
    return m_pNewSetItemExplanation;
}

CNewUIQuickCommandWindow* CNewUISystem::GetUI_NewQuickCommandWindow() const
{
    return m_pNewQuickCommandWindow;
}

CNewUIMoveCommandWindow* CNewUISystem::GetUI_NewMoveCommandWindow() const
{
    return m_pNewMoveCommandWindow;
}

CNewUIBattleSoccerScore* CNewUISystem::GetUI_NewBattleSoccerScore() const
{
    return m_pNewBattleSoccerScore;
}

CNewUIDuelWindow* CNewUISystem::GetUI_NewDuelWindow() const
{
    return m_pNewDuelWindow;
}

CNewUISiegeWarfare* CNewUISystem::GetUI_NewSiegeWarfare() const
{
    return m_pNewSiegeWarfare;
}

CNewUIItemEnduranceInfo* CNewUISystem::GetUI_NewItemEnduranceInfo() const
{
    return m_pNewItemEnduranceInfo;
}

CNewUIBuffWindow* CNewUISystem::GetUI_NewBuffWindow() const
{
    return m_pNewBuffWindow;
}

CNewUICursedTempleEnter* CNewUISystem::GetUI_NewCursedTempleEnterWindow() const
{
    return m_pNewCursedTempleEnterWindow;
}

CNewUICursedTempleSystem* CNewUISystem::GetUI_NewCursedTempleWindow() const
{
    return m_pNewCursedTempleWindow;
}

CNewUICursedTempleResult* CNewUISystem::GetUI_NewCursedTempleResultWindow() const
{
    return m_pNewCursedTempleResultWindow;
}

CNewUIGoldBowmanWindow* CNewUISystem::GetUI_pNewGoldBowman() const
{
    return m_pNewGoldBowman;
}

CNewUIGoldBowmanLena* CNewUISystem::GetUI_pNewGoldBowmanLena() const
{
    return m_pNewGoldBowmanLena;
}

CNewUIRegistrationLuckyCoin* CNewUISystem::GetUI_pNewLuckyCoinRegistration() const
{
    return m_pNewLuckyCoinRegistration;
}

CNewUIExchangeLuckyCoin* CNewUISystem::GetUI_pNewExchangeLuckyCoin() const
{
    return m_pNewExchangeLuckyCoinWindow;
}

CNewUIMiniMap* CNewUISystem::GetUI_pNewUIMiniMap() const
{
    return m_pNewMiniMap;
}

CNewUIDuelWatchWindow* CNewUISystem::GetUI_pNewDuelWatch() const
{
    return m_pNewDuelWatchWindow;
}

CNewUIDuelWatchMainFrameWindow* CNewUISystem::GetUI_pNewDuelWatchMainFrame() const
{
    return m_pNewDuelWatchMainFrameWindow;
}

CNewUIDuelWatchUserListWindow* CNewUISystem::GetUI_pNewDuelWatchUserList() const
{
    return m_pNewDuelWatchUserListWindow;
}

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
CNewUIInGameShop* CNewUISystem::GetUI_pNewInGameShop() const
{
    return m_pNewInGameShop;
}
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME

CNewUIDoppelGangerWindow* CNewUISystem::GetUI_pNewDoppelGangerWindow() const
{
    return m_pNewDoppelGangerWindow;
}

CNewUIDoppelGangerFrame* CNewUISystem::GetUI_pNewDoppelGangerFrame() const
{
    return m_pNewDoppelGangerFrame;
}

CNewUINPCDialogue* CNewUISystem::GetUI_NewNPCDialogue() const
{
    return m_pNewNPCDialogue;
}

CNewUIQuestProgress* CNewUISystem::GetUI_NewQuestProgress() const
{
    return m_pNewQuestProgress;
}

CNewUIQuestProgressByEtc* CNewUISystem::GetUI_NewQuestProgressByEtc() const
{
    return m_pNewQuestProgressByEtc;
}

CNewUIEmpireGuardianNPC* CNewUISystem::GetUI_pNewEmpireGuardianNPC() const
{
    return m_pNewEmpireGuardianNPC;
}

CNewUIEmpireGuardianTimer* CNewUISystem::GetUI_pNewEmpireGuardianTimer() const
{
    return m_pNewEmpireGuardianTimer;
}

#ifdef PBG_MOD_STAMINA_UI
CNewUIStamina* SEASON3B::CNewUISystem::GetUI_pNewUIStamina() const
{
    return m_pNewUIStamina;
}
#endif  //PBG_MOD_STAMINA_UI

#ifdef PBG_ADD_GENSRANKING
CNewUIGensRanking* CNewUISystem::GetUI_NewGensRanking() const
{
    return m_pNewGensRanking;
}
#endif  //PBG_ADD_GENSRANKING

CNewUIUnitedMarketPlaceWindow* CNewUISystem::GetUI_pNewUnitedMarketPlaceWindow() const
{
    return m_pNewUnitedMarketPlaceWindow;
}

CNewUILuckyItemWnd* SEASON3B::CNewUISystem::Get_pNewUILuckyItemWnd() const
{
    return m_pNewUILuckyItemWnd;
}

CNewUIMuHelper* CNewUISystem::Get_pNewUIMuHelper() const
{
    return m_pNewUIMuHelper;
}

CNewUIMuHelperExt* CNewUISystem::Get_pNewUIMuHelperExt() const
{
    return m_pNewUIMuHelperExt;
}

CNewUIMuHelperSkillList* CNewUISystem::Get_pNewUIMuHelperSkillList() const
{
    return m_pNewUIMuHelperSkillList;
}

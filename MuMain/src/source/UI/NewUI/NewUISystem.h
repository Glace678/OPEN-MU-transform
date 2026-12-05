// NewUI lifecycle and visibility interface.
// LoadMainSceneInterface acquires owned windows; unload tolerates partial construction.
// Visibility transitions preserve game-facing hooks, including blocked closes.
// Create the dependency windows before main-scene windows that use them.
// Member pointers are null until the owning scene initializes them.

#ifndef _NEWUISYSTEM_H_
#define _NEWUISYSTEM_H_

#pragma once

#include "UI/NewUI/NewUIManager.h"
#include "UI/NewUI/NewUI3DRenderMng.h"
#include "UI/NewUI/HUD/NewUIHotKey.h"
#include "UI/NewUI/HUD/NewUIChatLogWindow.h"
#include "UI/NewUI/Widgets/NewUISlideWindow.h"
#include "Guild/NewUIGuildMakeWindow.h"
#include "UI/NewUI/Party/NewUIFriendWindow.h"
#include "UI/NewUI/HUD/NewUIMainFrameWindow.h"
#include "UI/NewUI/Widgets/NewUIChatInputBox.h"
#include "UI/NewUI/Inventory/NewUIItemMng.h"
#include "UI/NewUI/Inventory/NewUIMyInventory.h"
#include "UI/NewUI/NPCs/NewUINPCShop.h"
#include "UI/NewUI/Character/NewUIPetInfoWindow.h"
#include "UI/NewUI/Inventory/NewUIMixInventory.h"
#include "UI/NewUI/Combat/NewUICastleWindow.h"
#include "UI/NewUI/Combat/NewUIGuardWindow.h"
#include "UI/NewUI/NPCs/NewUIGatemanWindow.h"
#include "UI/NewUI/Events/NewUIGateSwitchWindow.h"
#include "UI/NewUI/Inventory/NewUIStorageInventory.h"
#include "UI/NewUI/Inventory/NewUIStorageInventoryExt.h"
#include "Guild/NewUIGuildInfoWindow.h"
#include "UI/NewUI/Inventory/NewUIMyShopInventory.h"
#include "UI/NewUI/Inventory/NewUIPurchaseShopInventory.h"
#include "UI/NewUI/Character/NewUICharacterInfoWindow.h"
#include "UI/NewUI/Quests/NewUIMyQuestInfoWindow.h"
#include "UI/NewUI/Party/NewUIPartyInfoWindow.h"
#include "UI/NewUI/Party/NewUIPartyListWindow.h"
#include "UI/NewUI/Quests/NewUINPCQuest.h"
#include "UI/NewUI/Events/NewUIEnterDevilSquare.h"
#include "UI/NewUI/Events/NewUIBloodCastleEnter.h"
#include "UI/NewUI/Events/NewUIBloodCastleTime.h"
#include "UI/NewUI/Inventory/NewUITrade.h"
#include "UI/NewUI/Events/NewUIKanturuEvent.h"
#include "UI/NewUI/Events/NewUICatapultWindow.h"
#include "UI/NewUI/Events/NewUIChaosCastleTime.h"
#include "UI/NewUI/Events/NewUIBattleSoccerScore.h"
#include "UI/NewUI/HUD/NewUICommandWindow.h"
#include "UI/NewUI/Dialogs/NewUIWindowMenu.h"
#include "UI/NewUI/Options/NewUIOptionWindow.h"
#include "UI/NewUI/HUD/NewUIHeroPositionInfo.h"
#include "UI/NewUI/Dialogs/NewUIHelpWindow.h"
#include "UI/NewUI/Dialogs/NewUIChatCommandWindow.h"
#include "UI/NewUI/Inventory/NewUIItemExplanationWindow.h"
#include "UI/NewUI/Inventory/NewUISetItemExplanation.h"
#include "UI/NewUI/HUD/NewUIQuickCommandWindow.h"
#include "UI/NewUI/HUD/NewUIMoveCommandWindow.h"
#include "UI/NewUI/Combat/NewUIDuelWindow.h"
#include "UI/NewUI/Combat/NewUISeigeWarfare.h"
#include "UI/NewUI/Character/NewUINameWindow.h"
#include "UI/NewUI/Inventory/NewUIItemEnduranceInfo.h"
#include "UI/NewUI/HUD/NewUIBuffWindow.h"
#include "UI/NewUI/Events/NewUICursedTempleEnter.h"
#include "UI/NewUI/Events/NewUICursedTempleSystem.h"
#include "UI/NewUI/Events/NewUICursedTempleResult.h"
#include "UI/NewUI/Events/NewUICryWolf.h"
#include "UI/NewUI/HUD/NewUIMasterLevel.h"
#include "UI/NewUI/Events/NewUIGoldBowmanWindow.h"
#include "UI/NewUI/Events/NewUIGoldBowmanLena.h"
#include "UI/NewUI/Events/NewUIRegistrationLuckyCoin.h"
#include "UI/NewUI/Events/NewUIExchangeLuckyCoin.h"
#include "UI/NewUI/Combat/NewUIDuelWatchWindow.h"
#include "UI/NewUI/Combat/NewUIDuelWatchMainFrameWindow.h"
#include "UI/NewUI/Combat/NewUIDuelWatchUserListWindow.h"
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "GameShop/NewUIInGameShop.h"
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
#include "UI/NewUI/Events/NewUIDoppelGangerWindow.h"
#include "UI/NewUI/Events/NewUIDoppelGangerFrame.h"
#include "UI/NewUI/Quests/NewUIQuestProgress.h"
#include "UI/NewUI/Quests/NewUIQuestProgressByEtc.h"
#include "UI/NewUI/NPCs/NewUIEmpireGuardianNPC.h"
#include "UI/NewUI/NPCs/NewUIEmpireGuardianTimer.h"
#include "UI/NewUI/NPCs/NewUINPCDialogue.h"
#include "UI/NewUI/Inventory/NewUIInventoryExtension.h"
#include "UI/NewUI/HUD/NewUIMiniMap.h"
#include "UI/NewUI/HUD/NewUIGensRanking.h"
#include "UI/NewUI/Inventory/NewUIUnitedMarketPlaceWindow.h"

#include "UI/NewUI/Inventory/NewUILuckyItemWnd.h"
#include "UI/NewUI/NewUIMuHelper.h"

namespace SEASON3B
{
#ifdef PBG_MOD_STAMINA_UI
class CNewUIStamina;
#endif  //PBG_MOD_STAMINA_UI

class CNewUISystem
{
    CNewUIManager*     m_pNewUIMng = nullptr;
    CNewUI3DRenderMng* m_pNewUI3DRenderMng = nullptr;
    CNewUIHotKey*      m_pNewUIHotKey = nullptr;

public:
    ~CNewUISystem();

    bool Create();
    void Release();

    bool LoadMainSceneInterface();
    void UnloadMainSceneInterface();

    bool IsVisible(DWORD dwKey);
    bool HasVisibleGamepadInterface();
    void Show(DWORD dwKey);
    void Hide(DWORD dwKey);
    void Toggle(DWORD dwKey);  //. Show <-> Hide
    void HideAll();

    // Shared handler for the top-right "X" close glyph baked into the common
    // item-frame (newui_item_back04.tga). Hides `dwKey` when the corner is
    // left-clicked and swallows the mouse so the click can't fall through to
    // the world (which would walk the character). Returns true if handled.
    // Replaces the ptExitBtn1 block that was copy-pasted across the windows.
    bool HandleFrameCornerClose(const POINT& winPos, DWORD dwKey);
    bool HandleFrameCornerClose(int x, int y, int width, int height, DWORD dwKey);

    void Enable(DWORD dwKey);
    void Disable(DWORD dwKey);

    bool CheckMouseUse();
    bool CheckKeyUse();

    bool Update();
    bool Render();

    CNewUIManager*     GetNewUIManager() const;
    CNewUI3DRenderMng* GetNewUI3DRenderMng() const;
    CNewUIHotKey*      GetNewUIHotKey() const;

    bool IsImpossibleSendMoveInterface();
    void UpdateSendMoveInterface();
    bool IsImpossibleTradeInterface();
    bool IsImpossibleDuelInterface();
    bool IsImpossibleHideInterface(DWORD dwKey);

    static CNewUISystem* GetInstance();

protected:
    CNewUISystem();  //. ban to create instance

    void HideAllGroupA();
    void HideAllGroupB();
    void HideGroupBeforeOpenInterface();
    void UpdateHeroPositionInfoVisibilityForLayoutChange(DWORD dwKey);
    void SyncHeroPositionInfoVisibility();
    bool ShouldHideHeroPositionInfo();

    /* Interface classes */
private:
    static constexpr int PanelColumnX(int columns)
    {
        constexpr int panelRightX = 640;
        constexpr int panelWidth = 190;
        return panelRightX - panelWidth * columns;
    }

    bool LoadChatAndHudWindows();
    bool LoadInventoryAndCastleWindows();
    bool LoadStorageGuildAndShopWindows();
    bool LoadQuestPartyAndTradeWindows();
    bool LoadCombatAndMenuWindows();
    bool LoadHelpAndTooltipWindows();
    bool LoadOverlayAndTempleWindows();
    bool LoadRewardAndSpectatorWindows();
    bool LoadScenarioAndOptionalWindows();
    bool LoadMarketAndHelperWindows();
    void UnloadActivityWindows();
    enum class WindowHookResult { Unhandled, Ready, Blocked };
    WindowHookResult PrepareWindowShow(DWORD windowKey);
    WindowHookResult ShowFriendAndInventoryWindows(DWORD windowKey);
    WindowHookResult ShowInventoryExtensionWindows(DWORD windowKey);
    WindowHookResult ShowCharacterPetAndQuestWindows(DWORD windowKey);
    WindowHookResult ShowStorageAndMixWindows(DWORD windowKey);
    WindowHookResult ShowShopAndPartyWindows(DWORD windowKey);
    WindowHookResult ShowEventsAndCommandsWindows(DWORD windowKey);
    WindowHookResult ShowCastleAndMasterWindows(DWORD windowKey);
    WindowHookResult ShowHelpAndMapWindows(DWORD windowKey);
    WindowHookResult ShowStatusAndRewardsWindows(DWORD windowKey);
    WindowHookResult ShowSpectatorAndShopWindows(DWORD windowKey);
    WindowHookResult ShowQuestAndScenariosWindows(DWORD windowKey);
    WindowHookResult ShowRankingAndHelperWindows(DWORD windowKey);
    WindowHookResult PrepareWindowHide(DWORD windowKey);
    WindowHookResult HideFriendAndCharacterWindows(DWORD windowKey);
    WindowHookResult HideInventoryExtensionWindows(DWORD windowKey);
    void HideInventoryRewardWindows();
    WindowHookResult HideInventoryWindows(DWORD windowKey);
    WindowHookResult HideShopAndStorageWindows(DWORD windowKey);
    WindowHookResult HidePetPartyAndQuestWindows(DWORD windowKey);
    WindowHookResult HideCastleAndEventsWindows(DWORD windowKey);
    WindowHookResult HideTradeAndCommandsWindows(DWORD windowKey);
    WindowHookResult HideHelpAndMapWindows(DWORD windowKey);
    WindowHookResult HideChatGuildAndStatusWindows(DWORD windowKey);
    WindowHookResult HideActivitiesAndRewardsWindows(DWORD windowKey);
    WindowHookResult HideSpectatorAndShopWindows(DWORD windowKey);
    WindowHookResult HideQuestAndScenariosWindows(DWORD windowKey);
    WindowHookResult HideRankingAndHelperWindows(DWORD windowKey);
    void RepositionStatusWindows();

    CNewUIChatInputBox*             m_pNewChatInputBox = nullptr;
    CNewUIChatLogWindow*            m_pNewChatLogWindow = nullptr;
    CNewUISystemLogWindow*          m_pNewSystemLogWindow = nullptr;
    CNewUISlideWindow*              m_pNewSlideWindow = nullptr;
    CNewUIFriendWindow*             m_pNewFriendWindow = nullptr;
    CNewUIMainFrameWindow*          m_pNewMainFrameWindow = nullptr;
    CNewUISkillList*                m_pNewSkillList = nullptr;
    CNewUIItemMng*                  m_pNewItemMng = nullptr;
    CNewUIMyInventory*              m_pNewMyInventory = nullptr;
    CNewUIInventoryExtension*       m_pNewMyInventoryExt = nullptr;
    CNewUINPCShop*                  m_pNewNPCShop = nullptr;
    CNewUIPetInfoWindow*            m_pNewPetInfoWindow = nullptr;
    CNewUIMixInventory*             m_pNewMixInventory = nullptr;
    CNewUICastleWindow*             m_pNewCastleWindow = nullptr;
    CNewUIGuardWindow*              m_pNewGuardWindow = nullptr;
    CNewUIGatemanWindow*            m_pNewGatemanWindow = nullptr;
    CNewUIGateSwitchWindow*         m_pNewGateSwitchWindow = nullptr;
    CNewUIStorageInventory*         m_pNewStorageInventory = nullptr;
    CNewUIStorageInventoryExt*      m_pNewStorageInventoryExt = nullptr;
    CNewUIGuildMakeWindow*          m_pNewGuildMakeWindow = nullptr;
    CNewUIGuildInfoWindow*          m_pNewGuildInfoWindow = nullptr;
    CNewUIMyShopInventory*          m_pNewMyShopInventory = nullptr;
    CNewUIPurchaseShopInventory*    m_pNewPurchaseShopInventory = nullptr;
    CNewUICharacterInfoWindow*      m_pNewCharacterInfoWindow = nullptr;
    CNewUIMyQuestInfoWindow*        m_pNewMyQuestInfoWindow = nullptr;
    CNewUIPartyInfoWindow*          m_pNewPartyInfoWindow = nullptr;
    CNewUIPartyListWindow*          m_pNewPartyListWindow = nullptr;
    CNewUINPCQuest*                 m_pNewNPCQuest = nullptr;
    CNewUIEnterBloodCastle*         m_pNewEnterBloodCastle = nullptr;
    CNewUIEnterDevilSquare*         m_pNewEnterDevilSquare = nullptr;
    CNewUIBloodCastle*              m_pNewBloodCastle = nullptr;
    CNewUITrade*                    m_pNewTrade = nullptr;
    CNewUIKanturu2ndEnterNpc*       m_pNewKanturu2ndEnterNpc = nullptr;
    CNewUIKanturuInfoWindow*        m_pNewKanturuInfoWindow = nullptr;
    CNewUICatapultWindow*           m_pNewCatapultWindow = nullptr;
    CNewUIChaosCastleTime*          m_pNewChaosCastleTime = nullptr;
    CNewUIBattleSoccerScore*        m_pNewBattleSoccerScore = nullptr;
    CNewUICommandWindow*            m_pNewCommandWindow = nullptr;
    CNewUIHeroPositionInfo*         m_pNewHeroPositionInfo = nullptr;
    CNewUIWindowMenu*               m_pNewWindowMenu = nullptr;
    CNewUIOptionWindow*             m_pNewOptionWindow = nullptr;
    CNewUIHelpWindow*               m_pNewHelpWindow = nullptr;
    CNewUIChatCommandWindow*        m_pNewChatCommandWindow = nullptr;
    CNewUIItemExplanationWindow*    m_pNewItemExplanationWindow = nullptr;
    CNewUISetItemExplanation*       m_pNewSetItemExplanation = nullptr;
    CNewUIQuickCommandWindow*       m_pNewQuickCommandWindow = nullptr;
    CNewUIMoveCommandWindow*        m_pNewMoveCommandWindow = nullptr;
    CNewUIDuelWindow*               m_pNewDuelWindow = nullptr;
    CNewUINameWindow*               m_pNewNameWindow = nullptr;
    CNewUISiegeWarfare*             m_pNewSiegeWarfare = nullptr;
    CNewUIItemEnduranceInfo*        m_pNewItemEnduranceInfo = nullptr;
    CNewUIBuffWindow*               m_pNewBuffWindow = nullptr;
    CNewUICursedTempleEnter*        m_pNewCursedTempleEnterWindow = nullptr;
    CNewUICursedTempleSystem*       m_pNewCursedTempleWindow = nullptr;
    CNewUICursedTempleResult*       m_pNewCursedTempleResultWindow = nullptr;
    CNewUICryWolf*                  m_pNewCryWolfInterface = nullptr;
    CNewUIMasterLevel*              m_pNewMaster_Level_Interface = nullptr;
    CNewUIGoldBowmanWindow*         m_pNewGoldBowman = nullptr;
    CNewUIGoldBowmanLena*           m_pNewGoldBowmanLena = nullptr;
    CNewUIRegistrationLuckyCoin*    m_pNewLuckyCoinRegistration = nullptr;
    CNewUIExchangeLuckyCoin*        m_pNewExchangeLuckyCoinWindow = nullptr;
    CNewUIDuelWatchWindow*          m_pNewDuelWatchWindow = nullptr;
    CNewUIDuelWatchMainFrameWindow* m_pNewDuelWatchMainFrameWindow = nullptr;
    CNewUIDuelWatchUserListWindow*  m_pNewDuelWatchUserListWindow = nullptr;
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    CNewUIInGameShop* m_pNewInGameShop = nullptr;
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
    CNewUIDoppelGangerWindow*      m_pNewDoppelGangerWindow = nullptr;
    CNewUIDoppelGangerFrame*       m_pNewDoppelGangerFrame = nullptr;
    CNewUINPCDialogue*             m_pNewNPCDialogue = nullptr;
    CNewUIQuestProgress*           m_pNewQuestProgress = nullptr;
    CNewUIQuestProgressByEtc*      m_pNewQuestProgressByEtc = nullptr;
    CNewUIEmpireGuardianNPC*       m_pNewEmpireGuardianNPC = nullptr;
    CNewUIEmpireGuardianTimer*     m_pNewEmpireGuardianTimer = nullptr;
    CNewUIMiniMap*                 m_pNewMiniMap = nullptr;
#ifdef PBG_MOD_STAMINA_UI
    CNewUIStamina* m_pNewUIStamina = nullptr;
#endif  //PBG_MOD_STAMINA_UI
#ifdef PBG_ADD_GENSRANKING
    CNewUIGensRanking* m_pNewGensRanking = nullptr;
#endif  //PBG_ADD_GENSRANKING
    CNewUIUnitedMarketPlaceWindow* m_pNewUnitedMarketPlaceWindow = nullptr;
    CNewUILuckyItemWnd*            m_pNewUILuckyItemWnd = nullptr;
    CNewUIMuHelper*                m_pNewUIMuHelper = nullptr;
    CNewUIMuHelperExt*             m_pNewUIMuHelperExt = nullptr;
    CNewUIMuHelperSkillList*       m_pNewUIMuHelperSkillList = nullptr;

public:
    CNewUIChatInputBox*             GetUI_NewChatInputBox() const;
    CNewUIChatLogWindow*            GetUI_NewChatLogWindow() const;
    CNewUISystemLogWindow*          GetUI_NewSystemLogWindow() const;
    CNewUISlideWindow*              GetUI_NewSlideWindow() const;
    CNewUIGuildMakeWindow*          GetUI_NewGuildMakeWindow() const;
    CNewUIFriendWindow*             GetUI_NewFriendWindow() const;
    CNewUIMainFrameWindow*          GetUI_NewMainFrameWindow() const;
    CNewUISkillList*                GetUI_NewSkillList() const;
    CNewUIItemMng*                  GetUI_NewItemMng() const;
    CNewUIMyInventory*              GetUI_NewMyInventory() const;
    CNewUIInventoryExtension*       GetUI_NewMyInventoryExt() const;
    CNewUINPCShop*                  GetUI_NewNpcShop() const;
    CNewUIPetInfoWindow*            GetUI_NewPetInfoWindow() const;
    CNewUIMixInventory*             GetUI_NewMixInventory() const;
    CNewUICastleWindow*             GetUI_NewCastleWindow() const;
    CNewUIGuardWindow*              GetUI_NewGuardWindow() const;
    CNewUIGatemanWindow*            GetUI_NewGatemanWindow() const;
    CNewUIGateSwitchWindow*         GetUI_NewGateSwitchWindow() const;
    CNewUIStorageInventory*         GetUI_NewStorageInventory() const;
    CNewUIStorageInventoryExt*      GetUI_NewStorageInventoryExt() const;
    CNewUIGuildInfoWindow*          GetUI_NewGuildInfoWindow() const;
    CNewUIMyShopInventory*          GetUI_NewMyShopInventory() const;
    CNewUIPurchaseShopInventory*    GetUI_NewPurchaseShopInventory() const;
    CNewUICharacterInfoWindow*      GetUI_NewCharacterInfoWindow() const;
    CNewUIMyQuestInfoWindow*        GetUI_NewMyQuestInfoWindow() const;
    CNewUIPartyInfoWindow*          GetUI_NewPartyInfoWindow() const;
    CNewUIPartyListWindow*          GetUI_NewPartyListWindow() const;
    CNewUINPCQuest*                 GetUI_NewNPCQuest() const;
    CNewUIEnterBloodCastle*         GetUI_NewEnterBloodCastle() const;
    CNewUIEnterDevilSquare*         GetUI_NewEnterDevilSquare() const;
    CNewUIBloodCastle*              GetUI_NewBloodCastle() const;
    CNewUITrade*                    GetUI_NewTrade() const;
    CNewUIKanturu2ndEnterNpc*       GetUI_NewKanturu2ndEnterNpc() const;
    CNewUIKanturuInfoWindow*        GetUI_NewKanturuInfoWindow() const;
    CNewUICatapultWindow*           GetUI_NewCatapultWindow() const;
    CNewUIChaosCastleTime*          GetUI_NewChaosCastleTime() const;
    CNewUIBattleSoccerScore*        GetUI_NewBattleSoccerScore() const;
    CNewUICommandWindow*            GetUI_NewCommandWindow() const;
    CNewUIHeroPositionInfo*         GetUI_NewHeroPositionInfo() const;
    CNewUIWindowMenu*               GetUI_NewWindowMenu() const;
    CNewUIOptionWindow*             GetUI_NewOptionWindow() const;
    CNewUIHelpWindow*               GetUI_NewHelpWindow() const;
    CNewUIChatCommandWindow*        GetUI_NewChatCommandWindow() const;
    CNewUIItemExplanationWindow*    GetUI_NewItemExplanationWindow() const;
    CNewUISetItemExplanation*       GetUI_NewSetItemExplanation() const;
    CNewUIQuickCommandWindow*       GetUI_NewQuickCommandWindow() const;
    CNewUIMoveCommandWindow*        GetUI_NewMoveCommandWindow() const;
    CNewUIDuelWindow*               GetUI_NewDuelWindow() const;
    CNewUISiegeWarfare*             GetUI_NewSiegeWarfare() const;
    CNewUIItemEnduranceInfo*        GetUI_NewItemEnduranceInfo() const;
    CNewUIBuffWindow*               GetUI_NewBuffWindow() const;
    CNewUICursedTempleEnter*        GetUI_NewCursedTempleEnterWindow() const;
    CNewUICursedTempleSystem*       GetUI_NewCursedTempleWindow() const;
    CNewUICursedTempleResult*       GetUI_NewCursedTempleResultWindow() const;
    CNewUICryWolf*                  GetUI_NewCryWolfInterface() const;
    CNewUIMasterLevel*              GetUI_NewMasterLevelInterface() const;
    CNewUIGoldBowmanWindow*         GetUI_pNewGoldBowman() const;
    CNewUIGoldBowmanLena*           GetUI_pNewGoldBowmanLena() const;
    CNewUIRegistrationLuckyCoin*    GetUI_pNewLuckyCoinRegistration() const;
    CNewUIExchangeLuckyCoin*        GetUI_pNewExchangeLuckyCoin() const;
    CNewUIDuelWatchWindow*          GetUI_pNewDuelWatch() const;
    CNewUIDuelWatchMainFrameWindow* GetUI_pNewDuelWatchMainFrame() const;
    CNewUIDuelWatchUserListWindow*  GetUI_pNewDuelWatchUserList() const;
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    CNewUIInGameShop* GetUI_pNewInGameShop() const;
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
    CNewUIDoppelGangerWindow*      GetUI_pNewDoppelGangerWindow() const;
    CNewUIDoppelGangerFrame*       GetUI_pNewDoppelGangerFrame() const;
    CNewUINPCDialogue*             GetUI_NewNPCDialogue() const;
    CNewUIQuestProgress*           GetUI_NewQuestProgress() const;
    CNewUIQuestProgressByEtc*      GetUI_NewQuestProgressByEtc() const;
    CNewUIEmpireGuardianNPC*       GetUI_pNewEmpireGuardianNPC() const;
    CNewUIEmpireGuardianTimer*     GetUI_pNewEmpireGuardianTimer() const;
    CNewUIMiniMap*                 GetUI_pNewUIMiniMap() const;
#ifdef PBG_MOD_STAMINA_UI
    CNewUIStamina* GetUI_pNewUIStamina() const;
#endif  //PBG_MOD_STAMINA_UI
#ifdef PBG_ADD_GENSRANKING
    CNewUIGensRanking* GetUI_NewGensRanking() const;
#endif  //PBG_ADD_GENSRANKING
    CNewUIUnitedMarketPlaceWindow* GetUI_pNewUnitedMarketPlaceWindow() const;
    //CNewUIUnitedMarketPlaceWindow*	GetUI_pNewUnitedMarketPlaceFrame() const;
    CNewUILuckyItemWnd*      Get_pNewUILuckyItemWnd() const;
    CNewUIMuHelper*          Get_pNewUIMuHelper() const;
    CNewUIMuHelperExt*       Get_pNewUIMuHelperExt() const;
    CNewUIMuHelperSkillList* Get_pNewUIMuHelperSkillList() const;
};
}

#define g_pNewUISystem              SEASON3B::CNewUISystem::GetInstance()
#define g_pNewUIMng                 SEASON3B::CNewUISystem::GetInstance()->GetNewUIManager()
#define g_pNewUI3DRenderMng         SEASON3B::CNewUISystem::GetInstance()->GetNewUI3DRenderMng()
#define g_pNewUIHotKey              SEASON3B::CNewUISystem::GetInstance()->GetNewUIHotKey()
#define g_pNewItemMng               SEASON3B::CNewUISystem::GetInstance()->GetUI_NewItemMng()
#define g_pChatInputBox             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewChatInputBox()
#define g_pChatListBox              SEASON3B::CNewUISystem::GetInstance()->GetUI_NewChatLogWindow()
#define g_pSystemLogBox             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewSystemLogWindow()
#define g_pSlideHelpMgr             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewSlideWindow()
#define g_pWindowMgr                SEASON3B::CNewUISystem::GetInstance()->GetUI_NewFriendWindow()
#define g_pMainFrame                SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMainFrameWindow()
#define g_pSkillList                SEASON3B::CNewUISystem::GetInstance()->GetUI_NewSkillList()
#define g_pMyInventory              SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMyInventory()
#define g_pMyInventoryExt           SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMyInventoryExt()
#define g_pNPCShop                  SEASON3B::CNewUISystem::GetInstance()->GetUI_NewNpcShop()
#define g_pPetInfoWindow            SEASON3B::CNewUISystem::GetInstance()->GetUI_NewPetInfoWindow()
#define g_pMixInventory             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMixInventory()
#define g_pCastleWindow             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCastleWindow()
#define g_pGuardWindow              SEASON3B::CNewUISystem::GetInstance()->GetUI_NewGuardWindow()
#define g_pGatemanWindow            SEASON3B::CNewUISystem::GetInstance()->GetUI_NewGatemanWindow()
#define g_pGateSwitchWindow         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewGateSwitchWindow()
#define g_pStorageInventory         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewStorageInventory()
#define g_pStorageInventoryExt      SEASON3B::CNewUISystem::GetInstance()->GetUI_NewStorageInventoryExt()
#define g_pGuildMakeWindow          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewGuildMakeWindow()
#define g_pGuildInfoWindow          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewGuildInfoWindow()
#define g_pMyShopInventory          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMyShopInventory()
#define g_pPurchaseShopInventory    SEASON3B::CNewUISystem::GetInstance()->GetUI_NewPurchaseShopInventory()
#define g_pCharacterInfoWindow      SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCharacterInfoWindow()
#define g_pMyQuestInfoWindow        SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMyQuestInfoWindow()
#define g_pPartyInfoWindow          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewPartyInfoWindow()
#define g_pPartyListWindow          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewPartyListWindow()
#define g_pNPCQuest                 SEASON3B::CNewUISystem::GetInstance()->GetUI_NewNPCQuest()
#define g_pEnterBloodCastle         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewEnterBloodCastle()
#define g_pEnterDevilSquare         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewEnterDevilSquare()
#define g_pBloodCastle              SEASON3B::CNewUISystem::GetInstance()->GetUI_NewBloodCastle()
#define g_pTrade                    SEASON3B::CNewUISystem::GetInstance()->GetUI_NewTrade()
#define g_pKanturu2ndEnterNpc       SEASON3B::CNewUISystem::GetInstance()->GetUI_NewKanturu2ndEnterNpc()
#define g_pKanturuInfoWindow        SEASON3B::CNewUISystem::GetInstance()->GetUI_NewKanturuInfoWindow()
#define g_pCatapultWindow           SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCatapultWindow()
#define g_pChaosCastleTime          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewChaosCastleTime()
#define g_pBattleSoccerScore        SEASON3B::CNewUISystem::GetInstance()->GetUI_NewBattleSoccerScore()
#define g_pChatCommandWindow        SEASON3B::CNewUISystem::GetInstance()->GetUI_NewChatCommandWindow()
#define g_pCommandWindow            SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCommandWindow()
#define g_pWindowMenu               SEASON3B::CNewUISystem::GetInstance()->GetUI_NewWindowMenu()
#define g_pOption                   SEASON3B::CNewUISystem::GetInstance()->GetUI_NewOptionWindow()
#define g_pHeroPositionInfo         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewHeroPositionInfo()
#define g_pHelp                     SEASON3B::CNewUISystem::GetInstance()->GetUI_NewHelpWindow()
#define g_pItemExplanation          SEASON3B::CNewUISystem::GetInstance()->GetUI_NewItemExplanationWindow()
#define g_pSetItemExplanation       SEASON3B::CNewUISystem::GetInstance()->GetUI_NewSetItemExplanation()
#define g_pQuickCommand             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewQuickCommandWindow()
#define g_pMoveCommandWindow        SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMoveCommandWindow()
#define g_pDuelWindow               SEASON3B::CNewUISystem::GetInstance()->GetUI_NewDuelWindow()
#define g_pSiegeWarfare             SEASON3B::CNewUISystem::GetInstance()->GetUI_NewSiegeWarfare()
#define g_pItemEnduranceInfo        SEASON3B::CNewUISystem::GetInstance()->GetUI_NewItemEnduranceInfo()
#define g_pBuffWindow               SEASON3B::CNewUISystem::GetInstance()->GetUI_NewBuffWindow()
#define g_pCursedTempleEnterWindow  SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCursedTempleEnterWindow()
#define g_pCursedTempleWindow       SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCursedTempleWindow()
#define g_pCursedTempleResultWindow SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCursedTempleResultWindow()
#define g_pCryWolfInterface         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewCryWolfInterface()
#define g_pMasterLevelInterface     SEASON3B::CNewUISystem::GetInstance()->GetUI_NewMasterLevelInterface()
#define g_pGoldBowmanInterface      SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewGoldBowman()
#define g_pGoldBowmanLenaInterface  SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewGoldBowmanLena()
#define g_pLuckyCoinRegistration    SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewLuckyCoinRegistration()
#define g_pExchangeLuckyCoinWindow  SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewExchangeLuckyCoin()
#define g_pDuelWatchWindow          SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewDuelWatch()
#define g_pDuelWatchMainFrameWindow SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewDuelWatchMainFrame()
#define g_pDuelWatchUserList        SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewDuelWatchUserList()
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
#define g_pInGameShop SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewInGameShop()
#endif  //PBG_ADD_INGAMESHOP_UI_MAINFRAME
#define g_pDoppelGangerWindow  SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewDoppelGangerWindow()
#define g_pDoppelGangerFrame   SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewDoppelGangerFrame()
#define g_pNPCDialogue         SEASON3B::CNewUISystem::GetInstance()->GetUI_NewNPCDialogue()
#define g_pQuestProgress       SEASON3B::CNewUISystem::GetInstance()->GetUI_NewQuestProgress()
#define g_pQuestProgressByEtc  SEASON3B::CNewUISystem::GetInstance()->GetUI_NewQuestProgressByEtc()
#define g_pEmpireGuardianNPC   SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewEmpireGuardianNPC()
#define g_pEmpireGuardianTimer SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewEmpireGuardianTimer()
#define g_pNewUIMiniMap        SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewUIMiniMap()
#ifdef PBG_MOD_STAMINA_UI
#define g_pNewUIStamina SEASON3B::CNewUISystem::GetInstance()->GetUI_pNewUIStamina()
#endif  //PBG_MOD_STAMINA_UI
#ifdef PBG_ADD_GENSRANKING
#define g_pNewUIGensRanking SEASON3B::CNewUISystem::GetInstance()->GetUI_NewGensRanking()
#endif  //PBG_ADD_GENSRANKING
#define g_pLuckyItemWnd           SEASON3B::CNewUISystem::GetInstance()->Get_pNewUILuckyItemWnd()
#define g_pNewUIMuHelper          SEASON3B::CNewUISystem::GetInstance()->Get_pNewUIMuHelper()
#define g_pNewUIMuHelperExt       SEASON3B::CNewUISystem::GetInstance()->Get_pNewUIMuHelperExt()
#define g_pNewUIMuHelperSkillList SEASON3B::CNewUISystem::GetInstance()->Get_pNewUIMuHelperSkillList()
#endif  // _NEWUISYSTEM_H_

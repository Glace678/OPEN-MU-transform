// Purpose: Control menu buttons and opening of their target windows.
// Entry points: Button drawing, mouse dispatch, and selected-state skins.
// Collaborators: The main HUD and shared layout bridge.
// Invariant: Button behavior and order do not depend on the display scale.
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

void SEASON3B::CNewUIMainFrameWindow::RenderButtons()
{
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    m_BtnCShop.Render();
#endif  //defined PBG_ADD_INGAMESHOP_UI_MAINFRAME

    RenderCharInfoButton();
    m_BtnMyInven.Render();

    RenderFriendButton();

    m_BtnWindow.Render();
}

void SEASON3B::CNewUIMainFrameWindow::RenderCharInfoButton()
{
    m_BtnChaInfo.Render();

    if (g_QuestMng.IsQuestIndexByEtcListEmpty())
        return;

    if (g_Time.GetTimeCheck(5, 500))
        m_bButtonBlink = !m_bButtonBlink;

    if (m_bButtonBlink)
    {
        if (!(g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC) ||
              g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER)))
            RenderHudImageSub(IMAGE_MENU_BTN_CHAINFO, 489 + 30, REFERENCE_HEIGHT - 51, 30, 41, 0.0f, 41.f);
    }
}

void SEASON3B::CNewUIMainFrameWindow::RenderFriendButton()
{
    m_BtnFriend.Render();

    int  iBlinkTemp   = g_pFriendMenu->GetBlinkTemp();
    BOOL bIsAlertTime = (iBlinkTemp % 24 < 12);

    if (g_pFriendMenu->IsNewChatAlert() && bIsAlertTime)
    {
        RenderFriendButtonState();
    }
    if (g_pFriendMenu->IsNewMailAlert())
    {
        if (bIsAlertTime)
        {
            RenderFriendButtonState();

            if (iBlinkTemp % 24 == 11)
            {
                g_pFriendMenu->IncreaseLetterBlink();
            }
        }
    }
    else if (g_pLetterList->CheckNoReadLetter())
    {
        RenderFriendButtonState();
    }

    g_pFriendMenu->IncreaseBlinkTemp();
}

void SEASON3B::CNewUIMainFrameWindow::RenderFriendButtonState()
{
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_FRIEND) == true)
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 489 + (30 * 3), REFERENCE_HEIGHT - 51, 30, 41, 0.0f, 123.f);
    }
    else
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 489 + (30 * 3), REFERENCE_HEIGHT - 51, 30, 41, 0.0f, 41.f);
    }
#else   //defined PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_FRIEND) == true)
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 488 + 76, REFERENCE_HEIGHT - 51, 38, 42, 0.0f, 126.f);
    }
    else
    {
        RenderHudImageSub(IMAGE_MENU_BTN_FRIEND, 488 + 76, REFERENCE_HEIGHT - 51, 38, 42, 0.0f, 42.f);
    }
#endif  //defined PBG_ADD_INGAMESHOP_UI_MAINFRAME
}

bool SEASON3B::CNewUIMainFrameWindow::UpdateMouseEvent()
{
    if (g_pNewUIHotKey->IsStateGameOver() == true)
    {
        return true;
    }

    UpdateButtonPositions();

    if (BtnProcess() == true)
    {
        return false;
    }

    return true;
}

bool SEASON3B::CNewUIMainFrameWindow::BtnProcess()
{
    if (g_pNewUIHotKey->CanUpdateKeyEventRelatedMyInventory())
        return UpdateInventoryButton();

    if (!g_pNewUIHotKey->CanUpdateKeyEvent())
        return false;

    if (UpdateInventoryButton())
        return true;
    if (m_BtnChaInfo.UpdateMouseEvent())
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_CHARACTER);
        PlayBuffer(SOUND_CLICK01);
        if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CHARACTER))
            g_QuestMng.SendQuestIndexByEtcSelection();
        return true;
    }
    if (m_BtnFriend.UpdateMouseEvent())
    {
        OpenFriendWindowFromButton();
        return true;
    }
    if (m_BtnWindow.UpdateMouseEvent())
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_WINDOW_MENU);
        PlayBuffer(SOUND_CLICK01);
        return true;
    }
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
    if (m_BtnCShop.UpdateMouseEvent())
        return UpdateCashShopButton();
#endif
    return false;
}

bool SEASON3B::CNewUIMainFrameWindow::UpdateInventoryButton()
{
    if (!m_BtnMyInven.UpdateMouseEvent())
        return false;

    g_pNewUISystem->Toggle(SEASON3B::INTERFACE_INVENTORY);
    PlayBuffer(SOUND_CLICK01);
    return true;
}

void SEASON3B::CNewUIMainFrameWindow::OpenFriendWindowFromButton()
{
    constexpr int minFriendLevel = 6;
    if (gMapManager.InChaosCastle())
    {
        PlayBuffer(SOUND_CLICK01);
        return;
    }

    if (CharacterAttribute->Level >= minFriendLevel)
    {
        g_pNewUISystem->Toggle(SEASON3B::INTERFACE_FRIEND);
    }
    else
    {
        const auto message = I18N::Game::YouMustBeAtLeastLevel6ToUseTheMyFriendFunction;
        if (g_pSystemLogBox->CheckChatRedundancy(message) == FALSE)
            g_pSystemLogBox->AddText(message, SEASON3B::TYPE_SYSTEM_MESSAGE);
    }
    PlayBuffer(SOUND_CLICK01);
}

#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
bool SEASON3B::CNewUIMainFrameWindow::UpdateCashShopButton()
{
    if (g_pInGameShop->IsInGameShopOpen() == false)
        return false;

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
    if (g_InGameShopSystem->IsScriptDownload() == true)
    {
        if (g_InGameShopSystem->ScriptDownload() == false)
            return false;
    }

    if (g_InGameShopSystem->IsBannerDownload() == true)
    {
        g_InGameShopSystem->BannerDownload();
    }
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_INGAMESHOP) == false)
    {
        if (g_InGameShopSystem->GetIsRequestShopOpenning() == false)
        {
            SocketClient->ToGameServer()->SendCashShopOpenState(0);
            g_InGameShopSystem->SetIsRequestShopOpenning(true);

#ifdef KJH_MOD_SHOP_SCRIPT_DOWNLOAD
            g_pMainFrame->SetBtnState(MAINFRAME_BTN_PARTCHARGE, true);
#endif  // KJH_MOD_SHOP_SCRIPT_DOWNLOAD
        }
    }
    else
    {
        SocketClient->ToGameServer()->SendCashShopOpenState(1);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_INGAMESHOP);
    }

    return true;
}
#endif

namespace
{
enum class HudButtonSelection { Closed, Open };

void RegisterMenuButtonFrames(SEASON3B::CNewUIButton& button, int texture, HudButtonSelection selection)
{
    const int upFrame = selection == HudButtonSelection::Open ? 2 : 0;
    const int hoverFrame = upFrame + 1;
    constexpr int pressedFrame = 2;
    button.UnRegisterButtonState();
    button.RegisterButtonState(SEASON3B::BUTTON_STATE_UP, texture, upFrame);
    button.RegisterButtonState(SEASON3B::BUTTON_STATE_OVER, texture, hoverFrame);
    button.RegisterButtonState(SEASON3B::BUTTON_STATE_DOWN, texture, pressedFrame);
    button.ChangeImgIndex(texture, upFrame);
}
}

void SEASON3B::CNewUIMainFrameWindow::SetBtnState(int button, bool stateDown)
{
    const auto selection = stateDown ? HudButtonSelection::Open : HudButtonSelection::Closed;
    switch (button)
    {
#ifdef PBG_ADD_INGAMESHOP_UI_MAINFRAME
        case MAINFRAME_BTN_PARTCHARGE:
            RegisterMenuButtonFrames(m_BtnCShop, IMAGE_MENU_BTN_CSHOP, selection);
            break;
#endif
        case MAINFRAME_BTN_CHAINFO:
            RegisterMenuButtonFrames(m_BtnChaInfo, IMAGE_MENU_BTN_CHAINFO, selection);
            break;
        case MAINFRAME_BTN_MYINVEN:
            RegisterMenuButtonFrames(m_BtnMyInven, IMAGE_MENU_BTN_MYINVEN, selection);
            break;
        case MAINFRAME_BTN_FRIEND:
            RegisterMenuButtonFrames(m_BtnFriend, IMAGE_MENU_BTN_FRIEND, selection);
            break;
        case MAINFRAME_BTN_WINDOW:
            RegisterMenuButtonFrames(m_BtnWindow, IMAGE_MENU_BTN_WINDOW, selection);
            break;
    }
}

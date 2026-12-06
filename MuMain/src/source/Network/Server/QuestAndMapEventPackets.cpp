// 职责：任务、跨图和地图事件。
// 契约：只在主线程消费已校验的消息，保持既有处理顺序。
#include "stdafx.h"
#include "Network/Server/PacketFeedback.h"
#include "Network/Server/CastleSiegePackets.h"
#include "Network/Server/GuildPackets.h"
#include "Network/Server/PacketText.h"
#include "UI/Chat/Chat.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include "UI/Legacy/UIManager.h"
#include "Guild/GuildCache.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "UI/Chat/Whisper.h"
#include "Core/Input/ImeInput.h"
#include "Core/Input/GamepadService.h"
#include "Core/Haptics/ClientCombatFeedback.h"
#include "Core/Haptics/CombatFeedback.h"
#include "Network/Server/WSclient.h"
#include "UI/NewUI/HUD/Notices.h"
#include "UI/NewUI/HUD/ServerNoticeLocalization.h"
#include "Engine/Object/ZzzInventory.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Pathing/ZzzPath.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Scenes/SceneCore.h"
#include "Network/Reconnect/ReconnectManager.h"
#include "Network/Login/LocalAutoLogin.h"
#include "Network/Login/LocalLoginCredentials.h"
#include "Network/Server/PacketBoundsGuards.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"

#include "GameLogic/Events/MatchEvent.h"
#include "Engine/AI/GOBoid.h"
#include "GameLogic/Quests/CSQuest.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "GameLogic/NPCs/npcBreeder.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "GameLogic/Pets/w_PetProcess.h"
#include "Network/Server/CSMapServer.h"
#include "Network/Server/ServerResultHapticPolicy.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/GameplayCueTypes.h"
#include "Core/Platform/PlatformDetect.h"
#include "Network/Server/SoloCashShopPackets.h"
#include "Network/Server/MerchantPricePackets.h"
#include "Network/Server/TravelQuoteCache.h"
#include "Network/Server/SoloBudgetSheet.h"
#include "Network/Server/ChronicleReader.h"
#include "Network/Server/SoloItemSheet.h"
#include "Network/Server/ItemWireLayout.h"
#include "Network/Server/PacketDispatchPolicy.h"
#include "Data/GameConfig/GameConfig.h"
#include "GameLogic/NPCs/npcGateSwitch.h"
#include "GameLogic/Items/CComGem.h"
#include "GameLogic/Items/InventoryUtils.h"
#include "UI/Legacy/UIMapName.h"  // rozy
#include "GameLogic/Commands/ChatCommandCatalog.h"
#include "UI/Legacy/UIMng.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Character/CSParts.h"
#include "Engine/Physics/PhysicsManager.h"
#include "GameLogic/Events/Event.h"
#include "GameLogic/Items/MixMgr.h"
#include "World/MapInfra/MapManager.h"
#include "UI/Legacy/UIGuardsMan.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICommonMessageBox.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "UI/NewUI/Inventory/NewUIInventoryCtrl.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "GameLogic/Skills/SkillManager.h"

#include "Character/CharacterManager.h"

#ifdef KJH_ADD_INGAMESHOP_UI_SYSTEM
#include "GameShop/InGameShopSystem.h"
#include "GameShop/MsgBoxIGSCommon.h"
#endif  // KJH_ADD_INGAMESHOP_UI_SYSTEM

#include "World/MapInfra/w_MapHeaders.h"

#include "World/MapInfra/PortalMgr.h"
#include "GameLogic/Combat/DuelMgr.h"

#include "GameLogic/Social/GambleSystem.h"
#include "GameLogic/Quests/QuestMng.h"
#include "Scenes/SceneCommon.h"
#ifdef PBG_ADD_SECRETBUFF
#include "FatigueTimeSystem.h"
#endif  //PBG_ADD_SECRETBUFF
#include <codecvt>
#include <cwchar>
#include <limits>

#include "ServerListManager.h"
#include "GameLogic/Social/MonkSystem.h"

#include "Dotnet/Connection.h"

#include "MUHelper/MuHelper.h"
#include "PacketDomainHandlers.h"

void ReceiveWeather(const BYTE* ReceiveBuffer)
{
    auto Data    = (LPPHEADER_DEFAULT)ReceiveBuffer;
    int  Weather = (Data->Value >> 4);
    if (Weather == 0)
        RainTarget = 0;
    else if (Weather == 1)
        RainTarget = (Data->Value & 15) * 6;
}

void ReceiveEvent(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_EVENT)ReceiveBuffer;

    switch (Data->m_byNumber)
    {
        case 1:
            if (Data->m_byValue)
                EnableEvent = 1;
            else
                EnableEvent = 0;
            break;
        case 3:
            if (Data->m_byValue)
                EnableEvent = 3;
            else
                EnableEvent = 0;
            break;
    }
    DeleteBoids();
}

void ReceiveSummonLife(const BYTE* ReceiveBuffer)
{
    auto Data  = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    SummonLife = Data->Value;
}
void ReceiveServerCommand(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_SERVER_COMMAND)ReceiveBuffer;
    if (!ApplyEnvironmentServerCommand(Data) &&
        !ApplyBattleServerCommand(Data))
    {
        (void)ApplyNpcEventServerCommand(Data);
    }

}

void ReceiveMoveToDevilSquareResult(const BYTE* ReceiveBuffer)
{
    g_pNewUISystem->Hide(SEASON3B::INTERFACE_DEVILSQUARE);

    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    switch (Data->Value)
    {
        case 0:
            break;
        case 1:
            SEASON3B::CreateOkMessageBox(I18N::Game::BringTheDevilSInvitationToEnter);
            break;

        case 2:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouVeComeTooLateToEnterTheDevilSquare);
            break;

        case 3:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouReUnderestimatingYourselfChooseAnotherSquare);
            break;

        case 4:
            SEASON3B::CreateOkMessageBox(I18N::Game::IfYouWishToStayAliveChooseAnotherSquare);
            break;

        case 5:
            SEASON3B::CreateOkMessageBox(I18N::Game::DevilSquareIsFull);
            break;

        case 6: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::KillersAreRestrictedToEnterS, I18N::Game::DevilSquare);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
    }
}

void ReceiveDevilSquareOpenTime(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    if (0 == Data->Value)
    {
        SEASON3B::CreateOkMessageBox(I18N::Game::YouCanEnterDevilSquareNow);
    }
    else
    {
        wchar_t strText[128];
        mu_swprintf(strText, I18N::Game::DevilSquareWillOpenInDMinutes, (int)Data->Value);
        SEASON3B::CreateOkMessageBox(strText);
    }
}

void ReceiveDevilSquareCountDown(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;

    if (gMapManager.IsCursedTemple())
    {
        if (Data->Value == TYPE_MATCH_CURSEDTEMPLE_ENTER_CLOSE || Data->Value == TYPE_MATCH_CURSEDTEMPLE_GAME_START)
        {
            g_CursedTemple->SetInterfaceState(false, 0);
            matchEvent::StartMatchCountDown(Data->Value + 1);
        }
    }
    else if (gMapManager.WorldActive >= WD_65DOPPLEGANGER1 && gMapManager.WorldActive <= WD_68DOPPLEGANGER4)
    {
        if (((BYTE)(Data->Value + 1) >= TYPE_MATCH_DOPPELGANGER_ENTER_CLOSE &&
             (BYTE)(Data->Value + 1) <= TYPE_MATCH_DOPPELGANGER_CLOSE) ||
            (BYTE)(Data->Value + 1) == TYPE_MATCH_NONE)
        {
            matchEvent::StartMatchCountDown((BYTE)(Data->Value + 1));
        }
    }
    else
    {
        matchEvent::StartMatchCountDown(Data->Value + 1);
    }
}

void ReceiveDevilSquareRank(std::span<const BYTE> ReceiveBuffer)
{
    constexpr size_t baseOffset = offsetof(PDEVILRANK, m_byRank);
    if (ReceiveBuffer.size() < baseOffset)
    {
        return;
    }
    auto         Data        = reinterpret_cast<const PDEVILRANK*>(ReceiveBuffer.data());
    const size_t maxByPacket = (ReceiveBuffer.size() - baseOffset) / sizeof(MatchResult);
    const int    count       = static_cast<int>(std::min<size_t>(Data->m_Count, maxByPacket));
    if (count <= 0)
    {
        return;
    }
    matchEvent::SetMatchResult(count, Data->m_MyRank, reinterpret_cast<const MatchResult*>(&Data->m_byRank),
                               Data->m_MyRank);
}

void ReceiveMoveToEventMatchResult(const BYTE* ReceiveBuffer)
{
    g_pNewUISystem->HideAll();

    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;
    switch (Data->Value)
    {
        case 0:
            break;
        case 1:
            SEASON3B::CreateOkMessageBox(I18N::Game::TheLevelOfTheCloakOfInvisibilityIsIncorrect);
            break;

        case 2: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::TheTimeToEnterSHasPassed, I18N::Game::BloodCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;

        case 3:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouReUnderestimatingYourselfChooseAnotherSquare);
            break;

        case 4:
            SEASON3B::CreateOkMessageBox(I18N::Game::IfYouWishToStayAliveChooseAnotherSquare);
            break;

        case 5: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::TheMaximumCapacityOfSHasBeenReachedTheMaxNumberAllowedIsD,
                        I18N::Game::BloodCastle, MAX_BLOOD_CASTLE_MEN);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;

        case 6: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::YouAreNotAllowedToEnterMoreThanDTimesInOneDay, 6);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
        case 7: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::KillersAreRestrictedToEnterS, I18N::Game::BloodCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
        case 8: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::TheTimeToEnterSHasPassed, I18N::Game::ChaosCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;

        case 9: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::TheMaximumCapacityOfSHasBeenReachedTheMaxNumberAllowedIsD,
                        I18N::Game::ChaosCastle, MAX_CHAOS_CASTLE_MEN);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
    }
}

static void ShowChaosCastleEntryTime(LPPHEADER_MATCH_OPEN_VALUE Data)
{
    WORD time = MAKEWORD(Data->KeyL, Data->KeyH);

    if (0 == time)
    {
        wchar_t szOpenTime1[256] = {
            0,
        };
        wchar_t szOpenTime2[256] = {
            0,
        };

        mu_swprintf(szOpenTime1, I18N::Game::YouCanEnterSNow, I18N::Game::ChaosCastle);
        mu_swprintf(szOpenTime2, I18N::Game::InSCurrentlyDDEntered, I18N::Game::ChaosCastle, Data->KeyM, 100);

        SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CChaosCastleTimeCheckMsgBoxLayout), &pMsgBox);
        if (pMsgBox)
        {
            pMsgBox->AddMsg(szOpenTime1);
            pMsgBox->AddMsg(szOpenTime2);
        }
    }
    else
    {
        wchar_t Text[256];
        auto    Hour = (int)(time / 60);
        int     Mini = (int)(time) - (Hour * 60);

        wchar_t szOpenTime[256] = {
            0,
        };

        mu_swprintf_trunc(szOpenTime, I18N::Game::WhenD, Hour);
        mu_swprintf_trunc(Text, I18N::Game::AfterDMinutesYouMayEnterS, Mini, I18N::Game::ChaosCastle);
        AppendWideTrunc(szOpenTime, Text);

        SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CChaosCastleTimeCheckMsgBoxLayout), &pMsgBox);
        if (pMsgBox)
        {
            pMsgBox->AddMsg(szOpenTime);
        }
    }
}

void ReceiveEventZoneOpenTime(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_MATCH_OPEN_VALUE)ReceiveBuffer;
    if (Data->Value == 1)
    {
        if (0 == Data->KeyH)
        {
            SEASON3B::CreateOkMessageBox(I18N::Game::YouCanEnterDevilSquareNow);
        }
        else
        {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::DevilSquareWillOpenInDMinutes, (int)Data->KeyH);
            SEASON3B::CreateOkMessageBox(strText);
        }
    }
    else if (Data->Value == 2)
    {
        wchar_t strText[256];
        if (0 == Data->KeyH)
        {
            mu_swprintf(strText, I18N::Game::YouCanEnterSNow, I18N::Game::BloodCastle);
        }
        else
        {
            mu_swprintf(strText, I18N::Game::AfterDMinutesYouMayEnterS, (int)Data->KeyH, I18N::Game::BloodCastle);
        }
        SEASON3B::CreateOkMessageBox(strText);
    }
    else if (Data->Value == 4)
    {
        ShowChaosCastleEntryTime(Data);
    }
    else if (Data->Value == 5)
    {
        wchar_t strText[256];
        if (0 == Data->KeyH)
        {
            mu_swprintf(strText, I18N::Game::YouCanEnterSNow, I18N::Game::IllusionTemple);
        }
        else
        {
            mu_swprintf(strText, I18N::Game::AfterDMinutesYouMayEnterS, (int)Data->KeyH, I18N::Game::IllusionTemple);
        }
        SEASON3B::CreateOkMessageBox(strText);
    }
}

void ReceiveMoveToEventMatchResult2(const BYTE* ReceiveBuffer)
{
    g_pNewUISystem->HideAll();

    auto Data = (LPPWHEADER_DEFAULT_WORD)ReceiveBuffer;
    switch (Data->Value)
    {
        case 0:
            break;
        case 1:
            SEASON3B::CreateOkMessageBox(I18N::Game::TheLevelOfTheCloakOfInvisibilityIsIncorrect);
            break;

        case 2: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::TheTimeToEnterSHasPassed, I18N::Game::ChaosCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;

        case 3:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouReUnderestimatingYourselfChooseAnotherSquare);
            break;

        case 4:
            SEASON3B::CreateOkMessageBox(I18N::Game::IfYouWishToStayAliveChooseAnotherSquare);
            break;

        case 5: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::TheMaximumCapacityOfSHasBeenReachedTheMaxNumberAllowedIsD,
                        I18N::Game::ChaosCastle, MAX_CHAOS_CASTLE_MEN);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;

        case 6: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::YouAreNotAllowedToEnterMoreThanDTimesInOneDay, 6);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;

        case 7:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouAreShortOfZen);
            break;

        case 8: {
            wchar_t strText[128];
            mu_swprintf(strText, I18N::Game::KillersAreRestrictedToEnterS, I18N::Game::ChaosCastle);
            SEASON3B::CreateOkMessageBox(strText);
        }
        break;
    }
}

void ReceiveSetAttribute(std::span<const BYTE> packet)
{
    constexpr std::size_t headerSize = offsetof(PRECEIVE_SET_MAPATTRIBUTE, m_vAttribute);
    if (packet.size() < headerSize)
        return;

    const auto* Data = reinterpret_cast<const PRECEIVE_SET_MAPATTRIBUTE*>(packet.data());
    const std::size_t pointCount = Data->m_byCount * (Data->m_byType == 0 ? 2u : 1u);
    if (pointCount > (packet.size() - headerSize) / sizeof(PRECEIVE_MAP_ATTRIBUTE))
        return;

    g_ErrorReport.Write(L"Type:%d \r\n", Data->m_byType);

    switch (Data->m_byType)
    {
        case 0: {
            if (gMapManager.InBloodCastle() && Data->m_byMapAttr == TW_NOGROUND)
            {
                SetActionObject(gMapManager.WorldActive, 36, 0, 1.f);
            }

            for (int k = 0; k < Data->m_byCount; k++)
            {
                int dx = Data->m_vAttribute[(k * 2) + 1].m_byX - Data->m_vAttribute[(k * 2)].m_byX + 1;
                int dy = Data->m_vAttribute[(k * 2) + 1].m_byY - Data->m_vAttribute[(k * 2)].m_byY + 1;

                g_ErrorReport.Write(L"count:%d, x:%d, y:%d \r\n", Data->m_byCount, dx, dy);

                AddTerrainAttributeRange(Data->m_vAttribute[(k * 2)].m_byX, Data->m_vAttribute[(k * 2)].m_byY, dx, dy,
                                         Data->m_byMapAttr, 1 - Data->m_byMapSetType);
            }
        }
        break;

        case 1:
            for (int i = 0; i < Data->m_byCount; ++i)
            {
                if (Data->m_byMapSetType)
                {
                    g_ErrorReport.Write(L"SubTerrainAttribute - count:%d, x:%d, y:%d \r\n", Data->m_byCount,
                                        Data->m_vAttribute[i].m_byX, Data->m_vAttribute[i].m_byY);
                    SubTerrainAttribute(Data->m_vAttribute[i].m_byX, Data->m_vAttribute[i].m_byY, Data->m_byMapAttr);
                }
                else
                {
                    g_ErrorReport.Write(L"AddTerrainAttribute - count:%d, x:%d, y:%d \r\n", Data->m_byCount,
                                        Data->m_vAttribute[i].m_byX, Data->m_vAttribute[i].m_byY);
                    AddTerrainAttribute(Data->m_vAttribute[i].m_byX, Data->m_vAttribute[i].m_byY, Data->m_byMapAttr);
                }
            }
            break;
    }
}

void ReceiveMatchGameCommand(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_MATCH_GAME_STATE)ReceiveBuffer;

    matchEvent::SetMatchGameCommand(Data);
}

void ReceiveDuelRequest(const BYTE* ReceiveBuffer)
{
    if (g_MessageBox->IsEmpty() == false)
    {
        return;
    }

    auto    Data = (LPPMSG_REQ_DUEL_ANSWER)ReceiveBuffer;
    wchar_t playerName[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(playerName, Data->szID, MAX_USERNAME_SIZE);

    auto enemyCharacter = FindCharacterByID(playerName);
    if (enemyCharacter == nullptr)
    {
        return;
    }
    short enemyKey = enemyCharacter->Key;

    g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, enemyKey, playerName);

    if (g_pNewUISystem->IsImpossibleDuelInterface() == true)
    {
        g_DuelMgr.SendDuelRequestAnswer(DUEL_ENEMY, FALSE);
        return;
    }

    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDuelMsgBoxLayout));
    PlayBuffer(SOUND_OPEN_DUELWINDOW);
}

void ReceiveDuelStart(const BYTE* ReceiveBuffer)
{
    auto    Data = (LPPMSG_ANS_DUEL_INVITE)ReceiveBuffer;
    wchar_t szMessage[256];
    wchar_t playerName[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(playerName, Data->szID, MAX_USERNAME_SIZE);
    if (Data->nResult == 0)
    {
        g_DuelMgr.EnableDuel(TRUE);
        g_DuelMgr.SetHeroAsDuelPlayer(DUEL_HERO);
        g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, MAKEWORD(Data->bIndexL, Data->bIndexH), playerName);
        mu_swprintf(szMessage, I18N::Game::SHasAcceptedYourChallenge, g_DuelMgr.GetDuelPlayerID(DUEL_ENEMY));
        g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_ERROR_MESSAGE);

        g_pNewUISystem->Show(SEASON3B::INTERFACE_DUEL_WINDOW);
        PlayBuffer(SOUND_START_DUEL);
    }
    else if (Data->nResult == 15)
    {
        g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, MAKEWORD(Data->bIndexL, Data->bIndexH), playerName);
        mu_swprintf(szMessage, I18N::Game::SHasDeclinedYourChallenge, g_DuelMgr.GetDuelPlayerID(DUEL_ENEMY));
        g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_ERROR_MESSAGE);
    }
    else if (Data->nResult == 16)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDuelCreateErrorMsgBoxLayout));
    }
    else if (Data->nResult == 28)
    {
        g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, MAKEWORD(Data->bIndexL, Data->bIndexH), playerName);
        mu_swprintf(szMessage, I18N::Game::OpenOnlyForLevelDOrHigher, 30);
        g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_ERROR_MESSAGE);
    }
    else if (Data->nResult == 30)
    {
        g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, MAKEWORD(Data->bIndexL, Data->bIndexH), playerName);
        mu_swprintf(szMessage, I18N::Game::ZenIsInsufficient);
        g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_ERROR_MESSAGE);
    }
}

void ReceiveDuelEnd(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_DUEL_EXIT)ReceiveBuffer;

    if (Data->nResult == 0)
    {
        wchar_t playerName[MAX_USERNAME_SIZE + 1]{};
        CMultiLanguage::ConvertFromUtf8(playerName, Data->szID, MAX_USERNAME_SIZE);
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_DUEL_WINDOW);
        g_DuelMgr.EnableDuel(FALSE);
        g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, MAKEWORD(Data->bIndexL, Data->bIndexH), playerName);

        g_pSystemLogBox->AddText(I18N::Game::TheDuelHasBeenCanceled, SEASON3B::TYPE_ERROR_MESSAGE);

        if (g_wtMatchTimeLeft.m_Type == 2)
            g_wtMatchTimeLeft.m_Time = 0;
        g_DuelMgr.EnablePetDuel(FALSE);
    }
    else
    {
    }
}

void ReceiveDuelScore(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DUEL_SCORE_BROADCAST)ReceiveBuffer;

    if (g_DuelMgr.IsDuelPlayer(MAKEWORD(Data->bIndexL1, Data->bIndexH1), DUEL_HERO))
    {
        g_DuelMgr.SetScore(DUEL_HERO, Data->btDuelScore1);
        g_DuelMgr.SetScore(DUEL_ENEMY, Data->btDuelScore2);
    }
    else if (g_DuelMgr.IsDuelPlayer(MAKEWORD(Data->bIndexL2, Data->bIndexH2), DUEL_HERO))
    {
        g_DuelMgr.SetScore(DUEL_HERO, Data->btDuelScore2);
        g_DuelMgr.SetScore(DUEL_ENEMY, Data->btDuelScore1);
    }
}

void ReceiveDuelHP(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DUEL_HP_BROADCAST)ReceiveBuffer;

    if (g_DuelMgr.IsDuelPlayer(MAKEWORD(Data->bIndexL1, Data->bIndexH1), DUEL_HERO))
    {
        g_DuelMgr.SetHP(DUEL_HERO, Data->btHP1);
        g_DuelMgr.SetHP(DUEL_ENEMY, Data->btHP2);
        g_DuelMgr.SetSD(DUEL_HERO, Data->btShield1);
        g_DuelMgr.SetSD(DUEL_ENEMY, Data->btShield2);
    }
    else if (g_DuelMgr.IsDuelPlayer(MAKEWORD(Data->bIndexL2, Data->bIndexH2), DUEL_HERO))
    {
        g_DuelMgr.SetHP(DUEL_HERO, Data->btHP2);
        g_DuelMgr.SetHP(DUEL_ENEMY, Data->btHP1);
        g_DuelMgr.SetSD(DUEL_HERO, Data->btShield2);
        g_DuelMgr.SetSD(DUEL_ENEMY, Data->btShield1);
    }
}

void ReceiveDuelChannelList(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_DUEL_CHANNELLIST)ReceiveBuffer;
    for (int i = 0; i < 4; ++i)
    {
        wchar_t name1[MAX_USERNAME_SIZE + 1]{};
        wchar_t name2[MAX_USERNAME_SIZE + 1]{};

        CMultiLanguage::ConvertFromUtf8(name1, Data->channel[i].szID1, MAX_USERNAME_SIZE);
        CMultiLanguage::ConvertFromUtf8(name2, Data->channel[i].szID2, MAX_USERNAME_SIZE);
        g_DuelMgr.SetDuelChannel(i, Data->channel[i].bStart, Data->channel[i].bWatch, name1, name2);
    }
}

void ReceiveDuelWatchRequestReply(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_DUEL_JOINCNANNEL)ReceiveBuffer;
    if (Data->nResult == 0)
    {
        wchar_t name1[MAX_USERNAME_SIZE + 1]{};
        wchar_t name2[MAX_USERNAME_SIZE + 1]{};

        CMultiLanguage::ConvertFromUtf8(name1, Data->szID1, MAX_USERNAME_SIZE);
        CMultiLanguage::ConvertFromUtf8(name2, Data->szID2, MAX_USERNAME_SIZE);

        g_pNewUISystem->Hide(SEASON3B::INTERFACE_DUELWATCH);

        g_DuelMgr.SetCurrentChannel(Data->nChannelId);
        g_DuelMgr.SetDuelPlayer(DUEL_HERO, MAKEWORD(Data->bIndexL1, Data->bIndexH1), name1);
        g_DuelMgr.SetDuelPlayer(DUEL_ENEMY, MAKEWORD(Data->bIndexL2, Data->bIndexH2), name2);
    }
    else if (Data->nResult == 16)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDuelCreateErrorMsgBoxLayout));
    }
    else if (Data->nResult == 27)
    {
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDuelWatchErrorMsgBoxLayout));
    }
    else
    {
    }
}

void ReceiveDuelWatcherJoin(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DUEL_JOINCNANNEL_BROADCAST)ReceiveBuffer;

    wchar_t name[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(name, Data->szID, MAX_USERNAME_SIZE);
    g_DuelMgr.AddDuelWatchUser(name);
}

void ReceiveDuelWatchEnd(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_DUEL_LEAVECNANNEL)ReceiveBuffer;
    if (Data->nResult == 0)
    {
        g_DuelMgr.RemoveAllDuelWatchUser();
    }
    else
    {
    }
}

void ReceiveDuelWatcherQuit(const BYTE* ReceiveBuffer)
{
    auto    Data = (LPPMSG_DUEL_LEAVECNANNEL_BROADCAST)ReceiveBuffer;
    wchar_t name[MAX_USERNAME_SIZE + 1]{};
    CMultiLanguage::ConvertFromUtf8(name, Data->szID, MAX_USERNAME_SIZE);
    g_DuelMgr.RemoveDuelWatchUser(name);
}

void ReceiveDuelWatcherList(const BYTE* ReceiveBuffer)
{
    g_DuelMgr.RemoveAllDuelWatchUser();

    auto      Data  = (LPPMSG_DUEL_OBSERVERLIST_BROADCAST)ReceiveBuffer;
    const int count = std::min<int>(Data->nCount, static_cast<int>(std::size(Data->user)));
    for (int i = 0; i < count; ++i)
    {
        wchar_t name[MAX_USERNAME_SIZE + 1]{};
        CMultiLanguage::ConvertFromUtf8(name, Data->user[i].szID, MAX_USERNAME_SIZE);
        g_DuelMgr.AddDuelWatchUser(name);
    }
}

void ReceiveDuelResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DUEL_RESULT_BROADCAST)ReceiveBuffer;

    wchar_t szMessage[256]{};
    mu_swprintf_trunc(szMessage, I18N::Game::DuelFinishedYouWillBeWarpedBackToTheViallageInDSeconds, 10);
    g_pSystemLogBox->AddText(szMessage, SEASON3B::TYPE_SYSTEM_MESSAGE);

    SEASON3B::CDuelResultMsgBox* lpMsgBox = nullptr;
    SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDuelResultMsgBoxLayout), &lpMsgBox);
    if (lpMsgBox)
    {
        wchar_t winnerName[MAX_USERNAME_SIZE + 1]{};
        wchar_t loserName[MAX_USERNAME_SIZE + 1]{};
        CMultiLanguage::ConvertFromUtf8(winnerName, Data->szWinner, MAX_USERNAME_SIZE);
        CMultiLanguage::ConvertFromUtf8(loserName, Data->szLoser, MAX_USERNAME_SIZE);
        lpMsgBox->SetIDs(winnerName, loserName);
    }
    PlayBuffer(SOUND_OPEN_DUELWINDOW);
}

void ReceiveDuelRound(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DUEL_ROUNDSTART_BROADCAST)ReceiveBuffer;

    if (Data->nFlag == 0)
    {
        g_DuelMgr.SetHP(DUEL_HERO, 100);
        g_DuelMgr.SetHP(DUEL_ENEMY, 100);
        g_DuelMgr.SetSD(DUEL_HERO, 100);
        g_DuelMgr.SetSD(DUEL_ENEMY, 100);
        g_DuelMgr.SetFighterRegenerated(TRUE);
    }
    else if (Data->nFlag == 1)
    {
    }
}

void ReceiveDisplayEffectViewport(const BYTE* ReceiveBuffer)
{
    auto Header = (LPDISPLAYEREFFECT_NOTIFYINFO)ReceiveBuffer;

    int key   = MAKEWORD(Header->byIndexL, Header->byIndexH);
    int index = FindCharacterIndex(key);
    if (index < 0 || index >= MAX_CHARACTERS_CLIENT)
        return;
    auto* pPlayer = &CharactersClient[index];
    auto* o = &pPlayer->Object;
    if (o->Kind != KIND_PLAYER)
        return;

    switch (Header->byType)
    {
        case 0x01:  //. HP up
        {
#ifdef ENABLE_POTION_EFFECT
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 5, o);
#endif  // ENABLE_POTION_EFFECT
        }
        break;
        case 0x02:  //. MP up
        {
        }
        break;
        case 0x10:  //. Level up
        {
            if (gCharacterManager.IsMasterLevel(pPlayer->Class) == true)
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 45, o, 80, 2);
                for (int i = 0; i < 19; ++i)
                {
                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 46, o, 80, 2);
                }
            }
            else
            {
                for (int i = 0; i < 15; ++i)
                {
                    CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o, 40, 2);
                }
                CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 0, o);
            }
            PlayBuffer(SOUND_LEVEL_UP);
        }
        break;
        case 0x03: {
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 5, o);
        }
        break;

        case 0x11: {
            if (!gMapManager.InChaosCastle())
            {
                CreateEffect(MODEL_SHIELD_CRASH, o->Position, o->Angle, o->Light, 0, o);
                PlayBuffer(SOUND_SHIELDCLASH);
            }
        }
        break;
    }
}

void ReceiveOption(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_OPTION)ReceiveBuffer;

    g_pMainFrame->ResetSkillHotKey();

    int iHotKey;
    for (int i = 0; i < 10; ++i)
    {
        int iIndex = i * 2;
        iHotKey    = MAKEWORD(Data->HotKey[iIndex + 1], Data->HotKey[iIndex]);

        if (iHotKey == 0xffff)
            continue;

        for (int skillIndex = 0; skillIndex < MAX_SKILLS; ++skillIndex)
        {
            if (iHotKey != CharacterAttribute->Skill[skillIndex])
                continue;

            g_pMainFrame->SetSkillHotKey(i, skillIndex);
            break;
        }
    }

    if ((Data->GameOption & AUTOATTACK_ON) == AUTOATTACK_ON)
    {
        g_pOption->SetAutoAttack(true);
    }
    else
    {
        g_pOption->SetAutoAttack(false);
    }

    if ((Data->GameOption & WHISPER_SOUND_ON) == WHISPER_SOUND_ON)
    {
        g_pOption->SetWhisperSound(true);
    }
    else
    {
        g_pOption->SetWhisperSound(false);
    }

    if ((Data->GameOption & SLIDE_HELP_OFF) == SLIDE_HELP_OFF)
    {
        g_pOption->SetSlideHelp(false);
    }
    else
    {
        g_pOption->SetSlideHelp(true);
    }

    BYTE byQLevel, byWLevel, byELevel, byRLevel;
    byQLevel = (Data->QWERLevel & 0xFF000000) >> 24;
    byWLevel = (Data->QWERLevel & 0x00FF0000) >> 16;
    byELevel = (Data->QWERLevel & 0x0000FF00) >> 8;
    byRLevel = Data->QWERLevel & 0x000000FF;

    g_pMainFrame->SetItemHotKey(SEASON3B::HOTKEY_Q, Data->KeyQWE[0] + ITEM_POTION, byQLevel);
    g_pMainFrame->SetItemHotKey(SEASON3B::HOTKEY_W, Data->KeyQWE[1] + ITEM_POTION, byWLevel);
    g_pMainFrame->SetItemHotKey(SEASON3B::HOTKEY_E, Data->KeyQWE[2] + ITEM_POTION, byELevel);

    BYTE wChatListBoxSize      = (Data->ChatLogBox >> 4) * 3;
    BYTE wChatListBoxBackAlpha = Data->ChatLogBox & 0x0F;

    g_pMainFrame->SetItemHotKey(SEASON3B::HOTKEY_R, Data->KeyR + ITEM_POTION, byRLevel);
}

void ReceiveEventChipInfomation(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_EVENT_CHIP_INFO)ReceiveBuffer;

    g_pNewUISystem->HideAll();
    g_bEventChipDialogEnable = Data->m_byType + 1;
    g_shEventChipCount       = Data->m_nChipCount;

    if (g_bEventChipDialogEnable == EVENT_SCRATCH_TICKET)
    {
        g_pNewUISystem->Show(SEASON3B::INTERFACE_GOLD_BOWMAN);
        g_bEventChipDialogEnable = 0;

        ZeroMemory(g_strGiftName, sizeof(g_strGiftName));

        ClearInput(FALSE);
        InputTextMax[0]  = 12;
        InputNumber      = 1;
        InputEnable      = false;
        GoldInputEnable  = false;
        InputGold        = 0;
        StorageGoldFlag  = 0;
        g_bScratchTicket = true;
    }

    if (g_bEventChipDialogEnable == EVENT_LENA)
    {
        g_pNewUISystem->Show(SEASON3B::INTERFACE_GOLD_BOWMAN_LENA);
        g_bEventChipDialogEnable = 0;

        if (Data->m_shMutoNum[0] != -1 && Data->m_shMutoNum[1] != -1 && Data->m_shMutoNum[2] != -1)
        {
            memcpy(g_shMutoNumber, Data->m_shMutoNum, sizeof(short) * 3);
        }
    }
}

void ReceiveEventChip(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_EVENT_CHIP)ReceiveBuffer;
    if (Data->m_unChipCount != 0xFFFFFFFF)
        g_shEventChipCount = Data->m_unChipCount;
}

void ReceiveBuffState(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ITEMEFFECTCANCEL)ReceiveBuffer;

    auto bufftype = static_cast<eBuffState>(Data->byBuffType);

    if (bufftype == eBuffNone || bufftype >= eBuff_Count)
        return;

    if (Data->byEffectOption == 0)
    {
        RegisterBuff(bufftype, (&Hero->Object), Data->wEffectTime);

        if (bufftype == eBuff_HelpNpc)
        {
            g_pSystemLogBox->AddText(I18N::Game::DamageAndDefenseIncreasedWithABlessing, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }
    }
    else
    {
        UnRegisterBuff(bufftype, (&Hero->Object));
    }
}

void ReceiveMutoNumber(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_MUTONUMBER)ReceiveBuffer;

    if (Data->m_shMutoNum[0] != -1 && Data->m_shMutoNum[1] != -1 && Data->m_shMutoNum[2] != -1)
    {
        memcpy(g_shMutoNumber, Data->m_shMutoNum, sizeof(short) * 3);
    }
}

void ReceiveServerImmigration(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;

    switch (Data->Value)
    {
        case 0:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CServerImmigrationErrorMsgBoxLayout));
            break;
        case 1:
            SEASON3B::CreateOkMessageBox(L"ReceiveServerImmigration");
            break;
    }
}

void ReceiveScratchResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_SCRATCH_TICKET_EVENT)ReceiveBuffer;

    switch (Data->m_byIsRegistered)
    {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
            SEASON3B::CreateOkMessageBox(I18N::Game::Lookup(886 + Data->m_byIsRegistered));
            break;

        case 5:
            SEASON3B::CreateOkMessageBox(I18N::Game::YouHaveAlreadyRegistered);
            break;
    }

    memset(g_strGiftName, 0, sizeof(g_strGiftName));
    CMultiLanguage::ConvertFromUtf8(g_strGiftName, Data->m_strGiftName, sizeof Data->m_strGiftName);
}

void ReceivePlaySoundEffect(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_PLAY_SOUND_EFFECT)ReceiveBuffer;

    switch (Data->wEffectNum)
    {
        case 0:
            PlayBuffer(SOUND_RING_EVENT_READY);
            break;
        case 1:
            PlayBuffer(SOUND_RING_EVENT_START);
            break;
        case 2:
            PlayBuffer(SOUND_RING_EVENT_END);
            break;
        default:
            break;
    }
}

void ReceiveEventCount(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_EVENT_COUNT)ReceiveBuffer;

    g_csQuest.SetEventCount(Data->m_wEventType, Data->m_wLeftEnterCount);
}

void ReceiveQuestHistory(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_QUEST_HISTORY)ReceiveBuffer;

    g_csQuest.setQuestLists(Data->m_byQuest, Data->m_byCount, Hero->Class);
}

void ReceiveQuestState(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_QUEST_STATE)ReceiveBuffer;

    g_csQuest.setQuestList(Data->m_byQuestIndex, Data->m_byState);
    g_pNewUISystem->HideAll();
    g_pNewUISystem->Show(SEASON3B::INTERFACE_NPCQUEST);
}

void ReceiveQuestResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_QUEST_RESULT)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::LegacyQuest, Data->m_byResult));

    if (Data->m_byResult == 0)
    {
        g_csQuest.setQuestList(Data->m_byQuestIndex, Data->m_byState);
        g_pNewUISystem->HideAll();
        g_pNewUISystem->Show(SEASON3B::INTERFACE_NPCQUEST);
    }
}

static bool ApplyQuestJobAndSkillPrize(LPPRECEIVE_QUEST_REPARATION Data, int Index)
{
    switch (Data->m_byReparation)
    {
        case 200: {
            CHARACTER* c = &CharactersClient[Index];

            if (c == Hero)
            {
                CharacterAttribute->LevelUpPoint += Data->m_byNumber;
            }

            OBJECT* o = &c->Object;

            vec3_t Position;
            VectorCopy(o->Position, Position);
            for (int i = 0; i < 15; ++i)
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o, 40, 2);
            }
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 0, o);
            PlayBuffer(SOUND_CHANGE_UP);
        }
        return true;

        case 201: {
            // Evolution from 1st to 2nd class
            CHARACTER* c = &CharactersClient[Index];
            OBJECT*    o = &c->Object;
            vec3_t     Position;

            auto byClass = gCharacterManager.ChangeServerClassTypeToClientClassType(
                static_cast<SERVER_CLASS_TYPE>((Data->m_byNumber >> 3)));
            if (2 != gCharacterManager.GetStepClass(byClass))
                break;

            c->Class     = byClass;
            c->SkinIndex = gCharacterManager.GetSkinModelIndex(c->Class);

            if (Hero == c)
            {
                CharacterAttribute->Class = c->Class;
            }

            VectorCopy(o->Position, Position);
            Position[2] += 200.f;
            for (int i = 0; i < 15; ++i)
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o, 40, 2);
                CreateJoint(BITMAP_FLARE, Position, Position, o->Angle, 10, o, 40, 2);
            }
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 0, o);

            SetChangeClass(c);
            SetAction(o, PLAYER_SALUTE1);

            PlayBuffer(SOUND_CHANGE_UP);
        }
        return true;
    }
    return false;
}

static bool ApplyQuestStatPrize(LPPRECEIVE_QUEST_REPARATION Data, int Index)
{
    switch (Data->m_byReparation)
    {
        case 202: {
            CHARACTER* c = &CharactersClient[Index];
            OBJECT*    o = &c->Object;
            vec3_t     Position;

            if (Hero == c)
            {
                CharacterAttribute->LevelUpPoint += Data->m_byNumber;
            }

            VectorCopy(o->Position, Position);
            Position[2] += 200.f;
            for (int i = 0; i < 15; ++i)
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o, 40, 2);
                CreateJoint(BITMAP_FLARE, Position, Position, o->Angle, 10, o, 40, 2);
            }
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 0, o);

            SetChangeClass(c);
            SetAction(o, PLAYER_SALUTE1);
            PlayBuffer(SOUND_CHANGE_UP);
        }
        return true;

        case 203: {
            CHARACTER* c = &CharactersClient[Index];
            OBJECT*    o = &c->Object;
            vec3_t     Position;

            VectorCopy(o->Position, Position);
            Position[2] += 200.f;
            for (int i = 0; i < 15; ++i)
            {
                CreateJoint(BITMAP_FLARE, o->Position, o->Position, o->Angle, 0, o, 40, 2);
                CreateJoint(BITMAP_FLARE, Position, Position, o->Angle, 10, o, 40, 2);
            }
            CreateEffect(BITMAP_MAGIC + 1, o->Position, o->Angle, o->Light, 0, o);

            SetChangeClass(c);
            SetAction(o, PLAYER_SALUTE1);

            PlayBuffer(SOUND_CHANGE_UP);
        }
        return true;
    }
    return false;
}

static bool ApplyQuestMasterPrize(LPPRECEIVE_QUEST_REPARATION Data, int Index)
{
    switch (Data->m_byReparation)
    {
        case 204: {
            // Evolution from 2nd to 3rd class
            CHARACTER* c = &CharactersClient[Index];

            auto byClass = gCharacterManager.ChangeServerClassTypeToClientClassType(
                static_cast<SERVER_CLASS_TYPE>((Data->m_byNumber >> 3)));
            if (3 != gCharacterManager.GetStepClass(byClass))
                break;

            c->Class     = byClass;
            c->SkinIndex = gCharacterManager.GetSkinModelIndex(c->Class);

            if (Hero == c)
            {
                CharacterAttribute->Class = c->Class;
            }

            CreateEffect(MODEL_CHANGE_UP_EFF, c->Object.Position, c->Object.Angle, c->Object.Light, 0, &c->Object);
            CreateEffect(MODEL_CHANGE_UP_NASA, c->Object.Position, c->Object.Angle, c->Object.Light, 0, &c->Object);
            CreateEffect(MODEL_CHANGE_UP_CYLINDER, c->Object.Position, c->Object.Angle, c->Object.Light, 0, &c->Object);
            CreateEffect(MODEL_INFINITY_ARROW3, c->Object.Position, c->Object.Angle, c->Object.Light, 1, &c->Object);

            SetChangeClass(c);
            SetAction(&c->Object, PLAYER_CHANGE_UP);
            PlayBuffer(SOUND_CHANGE_UP);
        }
        return true;

        default:
            return true;
    }
    return false;
}

void ReceiveQuestPrize(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_QUEST_REPARATION)ReceiveBuffer;

    WORD Key = ((WORD)(Data->m_byKeyH) << 8) + Data->m_byKeyL;
    Key &= 0x7FFF;
    int Index = FindCharacterIndex(Key);
    if (Index < 0 || Index >= MAX_CHARACTERS_CLIENT)
    {
        return;
    }

    if (!ApplyQuestJobAndSkillPrize(Data, Index) &&
        !ApplyQuestStatPrize(Data, Index))
    {
        (void)ApplyQuestMasterPrize(Data, Index);
    }

}

void ReceiveQuestMonKillInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_QUEST_MONKILL_INFO)ReceiveBuffer;

    g_csQuest.SetKillMobInfo(pData->anKillCountInfo);
}

#ifdef ASG_ADD_TIME_LIMIT_QUEST

void ReceiveQuestLimitResult(const BYTE* ReceiveBuffer)
{
    LPPMSG_ANS_QUESTEXP_RESULT pData = (LPPMSG_ANS_QUESTEXP_RESULT)ReceiveBuffer;

    g_pNewUISystem->HideAll();

    switch (pData->m_byResult)
    {
        case QUEST_RESULT_CNT_LIMIT:
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CQuestCountLimitMsgBoxLayout));
            break;
    }
}

void ReceiveQuestByItemUseEP(std::span<const BYTE> ReceiveBuffer)
{
    if (ReceiveBuffer.size() < sizeof(PMSG_NPCTALK_QUESTLIST) + sizeof(DWORD))
    {
        return;
    }

    DWORD dwQuestIndex = 0;
    std::memcpy(&dwQuestIndex, ReceiveBuffer.data() + sizeof(PMSG_NPCTALK_QUESTLIST), sizeof(DWORD));
    SendQuestSelection(dwQuestIndex, 0);
}
#endif  // ASG_ADD_TIME_LIMIT_QUEST

void ReceiveQuestByEtcEPList(std::span<const BYTE> ReceiveBuffer)
{
    if (ReceiveBuffer.size() < sizeof(PMSG_NPCTALK_QUESTLIST))
    {
        return;
    }

    const auto*  pData    = reinterpret_cast<const PMSG_NPCTALK_QUESTLIST*>(ReceiveBuffer.data());
    const size_t maxCount = (ReceiveBuffer.size() - sizeof(PMSG_NPCTALK_QUESTLIST)) / sizeof(DWORD);
    const size_t count    = std::min<size_t>(pData->m_wQuestCount, maxCount);

    std::vector<DWORD> questIndices(count);
    if (count > 0)
    {
        std::memcpy(questIndices.data(), ReceiveBuffer.data() + sizeof(PMSG_NPCTALK_QUESTLIST), count * sizeof(DWORD));
    }

    g_QuestMng.SetQuestIndexByEtcList(count > 0 ? questIndices.data() : nullptr, static_cast<int>(count));
}

void ReceiveQuestByNPCEPList(std::span<const BYTE> ReceiveBuffer)
{
    if (ReceiveBuffer.size() < sizeof(PMSG_NPCTALK_QUESTLIST))
    {
        return;
    }

    const auto*  pData    = reinterpret_cast<const PMSG_NPCTALK_QUESTLIST*>(ReceiveBuffer.data());
    const size_t maxCount = (ReceiveBuffer.size() - sizeof(PMSG_NPCTALK_QUESTLIST)) / sizeof(DWORD);
    const size_t count    = std::min<size_t>(pData->m_wQuestCount, maxCount);

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE))
    {
        std::vector<DWORD> questIndices(count);
        if (count > 0)
        {
            std::memcpy(questIndices.data(), ReceiveBuffer.data() + sizeof(PMSG_NPCTALK_QUESTLIST),
                        count * sizeof(DWORD));
        }

        g_pNPCDialogue->ProcessQuestListReceive(count > 0 ? questIndices.data() : nullptr, static_cast<int>(count));
    }
}

void ReceiveQuestQSSelSentence(const BYTE* ReceiveBuffer)
{
    auto        pData        = (LPPMSG_QUEST_STEP_INFO)ReceiveBuffer;
    const DWORD dwQuestIndex = (static_cast<DWORD>(pData->m_wQuestGroup) << 16) | pData->m_wQuestStepNumber;

    g_QuestMng.SetCurQuestProgress(dwQuestIndex);
}

void ReceiveQuestQSRequestReward(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NPC_QUESTEXP_INFO)ReceiveBuffer;
    g_QuestMng.SetQuestRequestReward(ReceiveBuffer);
    g_QuestMng.SetCurQuestProgress(pData->m_dwQuestIndex);
    g_QuestMng.SetEPRequestRewardState(pData->m_dwQuestIndex, true);
}

void ReceiveQuestCompleteResult(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_QUESTEXP_COMPLETE)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::QuestComplete, pData->m_byResult));

    switch (pData->m_byResult)
    {
        case 0:
            break;
        case 1:
            if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS))
                g_pNewUISystem->Hide(SEASON3B::INTERFACE_QUEST_PROGRESS);
            if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC))
                g_pNewUISystem->Hide(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC);

            g_QuestMng.SetEPRequestRewardState(pData->m_dwQuestIndex, false);
            g_QuestMng.RemoveCurQuestIndexList(pData->m_dwQuestIndex);
            break;

        case 2:
            if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS))
                g_pQuestProgress->EnableCompleteBtn(false);
            else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC))
                g_pQuestProgressByEtc->EnableCompleteBtn(false);
            g_pSystemLogBox->AddText(I18N::Game::YouHaveReachedYourZenLimit, SEASON3B::TYPE_ERROR_MESSAGE);
            break;

        case 3:
            if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS))
                g_pQuestProgress->EnableCompleteBtn(false);
            else if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_QUEST_PROGRESS_ETC))
                g_pQuestProgressByEtc->EnableCompleteBtn(false);
            g_pSystemLogBox->AddText(I18N::Game::InventoryIsFull, SEASON3B::TYPE_ERROR_MESSAGE);
            g_pSystemLogBox->AddText(I18N::Game::TheSameItemThatYouWantToTrade, SEASON3B::TYPE_ERROR_MESSAGE);
            break;
    }
}

void ReceiveQuestGiveUp(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_QUESTEXP_GIVEUP)ReceiveBuffer;
    // This packet has no result field; receiving it is the server acknowledgement.
    PublishHaptic(Core::Haptics::HapticEvent::Confirmed);
    g_QuestMng.RemoveCurQuestIndexList(pData->m_dwQuestGiveUpIndex);
}

void ReceiveProgressQuestList(std::span<const BYTE> ReceiveBuffer)
{
    if (ReceiveBuffer.size() < sizeof(PMSG_ANS_QUESTEXP_PROGRESS_LIST))
    {
        return;
    }

    const auto*  pData    = reinterpret_cast<const PMSG_ANS_QUESTEXP_PROGRESS_LIST*>(ReceiveBuffer.data());
    const size_t maxCount = (ReceiveBuffer.size() - sizeof(PMSG_ANS_QUESTEXP_PROGRESS_LIST)) / sizeof(DWORD);
    const size_t count    = std::min<size_t>(pData->m_byQuestCount, maxCount);

    std::vector<DWORD> questIndices(count);
    if (count > 0)
    {
        std::memcpy(questIndices.data(), ReceiveBuffer.data() + sizeof(PMSG_ANS_QUESTEXP_PROGRESS_LIST),
                    count * sizeof(DWORD));
    }

    g_QuestMng.SetCurQuestIndexList(count > 0 ? questIndices.data() : nullptr, static_cast<int>(count));
}

void ReceiveProgressQuestRequestReward(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NPC_QUESTEXP_INFO)ReceiveBuffer;
    g_QuestMng.SetQuestRequestReward(ReceiveBuffer);
    g_QuestMng.SetEPRequestRewardState(pData->m_dwQuestIndex, true);
    g_pMyQuestInfoWindow->SetSelQuestRequestReward();
}

void ReceiveProgressQuestListReady(const BYTE* ReceiveBuffer)
{
    g_QuestMng.SetQuestIndexByEtcList(nullptr, 0);
    SocketClient->ToGameServer()->SendActiveQuestListRequest();
    SocketClient->ToGameServer()->SendEventQuestStateListRequest();
}

void ReceiveGensJoining(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_REG_GENS_MEMBER)ReceiveBuffer;
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE))
        g_pNPCDialogue->ProcessGensJoiningReceive(pData->m_byResult, pData->m_byInfluence);
}

void ReceiveGensSecession(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_SECEDE_GENS_MEMBER)ReceiveBuffer;
    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE))
        g_pNPCDialogue->ProcessGensSecessionReceive(pData->m_byResult);
}

void ReceivePlayerGensInfluence(const BYTE* ReceiveBuffer)
{
    auto pData              = (LPPMSG_MSG_SEND_GENS_INFO)ReceiveBuffer;
    Hero->m_byGensInfluence = pData->m_byInfluence;
    Hero->GensRanking       = pData->m_nGensClass;
    g_pNewUIGensRanking->SetContribution(pData->m_nContributionPoint);
    g_pNewUIGensRanking->SetRanking(pData->m_nRanking);
    g_pNewUIGensRanking->SetNextContribution(pData->m_nNextContributionPoint);
}

void ReceiveOtherPlayerGensInfluenceViewport(std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PMSG_SEND_GENS_MEMBER_VIEWPORT>(ReceiveBuffer, "ReceiveOtherPlayerGensInfluenceViewport");
    if (Data == nullptr)
    {
        return;
    }

    size_t nOffset = sizeof(PMSG_SEND_GENS_MEMBER_VIEWPORT);
    for (int i = 0; i < Data->m_byCount; ++i)
    {
        if (nOffset + sizeof(PMSG_GENS_MEMBER_VIEWPORT_INFO) > ReceiveBuffer.size())
        {
            break;
        }

        const auto* Data2 = reinterpret_cast<const PMSG_GENS_MEMBER_VIEWPORT_INFO*>(ReceiveBuffer.data() + nOffset);
        nOffset += sizeof(PMSG_GENS_MEMBER_VIEWPORT_INFO);

        int nKey   = ((int)(Data2->m_byNumberH & 0x7f) << 8) + Data2->m_byNumberL;
        int nIndex = FindCharacterIndex(nKey);
        if (nIndex < 0 || nIndex >= MAX_CHARACTERS_CLIENT)
        {
            continue;
        }

        CHARACTER* c = &CharactersClient[nIndex];

        c->m_byGensInfluence      = Data2->m_byInfluence;
        c->GensRanking            = Data2->m_nGensClass;
        c->GensContributionPoints = Data2->m_nContributionPoint;
        if (::IsStrifeMap(gMapManager.WorldActive) && Hero != nullptr)
        {
            vec3_t vTemp = {0.f, 0.f, 0.f};
            if (Hero->m_byGensInfluence == c->m_byGensInfluence)
                CreateEffect(BITMAP_OUR_INFLUENCE_GROUND, c->Object.Position, vTemp, vTemp, 0, &c->Object);
            else
                CreateEffect(BITMAP_ENEMY_INFLUENCE_GROUND, c->Object.Position, vTemp, vTemp, 0, &c->Object);
        }
    }
}

void ReceiveNPCDlgUIStart(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_NPC_CLICK)ReceiveBuffer;
    if (!g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE))
    {
        g_QuestMng.SetNPC(pData->m_wNPCIndex);
        g_pNPCDialogue->SetContributePoint(pData->m_dwContributePoint);
        g_pNewUISystem->Show(SEASON3B::INTERFACE_NPC_DIALOGUE);
    }
}

#ifdef PBG_ADD_GENSRANKING
void ReceiveReward(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_GENS_REWARD_CODE)ReceiveBuffer;

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_NPC_DIALOGUE))
        g_pNPCDialogue->ProcessGensRewardReceive(pData->m_byRewardResult);
}
#endif  //PBG_ADD_GENSRANKING

void ReceiveWTTimeLeft(const BYTE* ReceiveBuffer)
{
    auto Data                = (LPPMSG_MATCH_TIMEVIEW)ReceiveBuffer;
    g_wtMatchTimeLeft.m_Time = Data->m_Time;
    g_wtMatchTimeLeft.m_Type = Data->m_Type;
}

void ReceiveWTMatchResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_MATCH_RESULT)ReceiveBuffer;
    if (Data->m_Type >= 0 && Data->m_Type < 3)
    {
        g_wtMatchResult.m_Type   = Data->m_Type;
        g_wtMatchResult.m_Score1 = Data->m_Score1;
        g_wtMatchResult.m_Score2 = Data->m_Score2;
        CMultiLanguage::ConvertFromUtf8(g_wtMatchResult.m_MatchTeamName1, Data->m_MatchTeamName1, MAX_USERNAME_SIZE);
        CMultiLanguage::ConvertFromUtf8(g_wtMatchResult.m_MatchTeamName2, Data->m_MatchTeamName2, MAX_USERNAME_SIZE);
    }
}

void ReceiveWTBattleSoccerGoalIn(const BYTE* ReceiveBuffer)
{
    /*	LPPMSG_SOCCER_GOALIN Data = (LPPMSG_SOCCER_GOALIN)ReceiveBuffer;

      vec3_t Position, Angle, Light;
      Position[0]  = (float)(Data->m_x+0.5f)*TERRAIN_SCALE;
      Position[1]  = (float)(Data->m_y+0.5f)*TERRAIN_SCALE;
      Position[2] = RequestTerrainHeight(Position[0],Position[1]);
      ZeroMemory( Angle, sizeof ( Angle));
      Light[0] = Light[1] = Light[2] = 1.0f;
        CreateEffect(BITMAP_FIRECRACKERRISE,Position,Angle,Light);*/
}

void ReceiveChangeMapServerInfo(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_MAP_CHANGESERVER_INFO)ReceiveBuffer;

    if (0 == Data->m_vSvrInfo.m_wMapSvrPort)
    {
        LoadingWorld = 0;
        return;
    }

    g_PortalMgr.Reset();

    g_csMapServer.ConnectChangeMapServer(Data->m_vSvrInfo);
}

void ReceiveChangeMapServerResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT)ReceiveBuffer;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0xB1 [ReceiveChangeMapServerResult]");
}

static void ApplyPlayerPreviewObject(const PRECEIVE_PREVIEW_PORT_EXTENDED* pData2, WORD Key,
                               std::span<const BYTE> buffBytes)
{
    CHARACTER* c = CreateCharacter(Key, MODEL_PLAYER, pData2->m_byPosX, pData2->m_byPosY, 0);
    if (c == nullptr)
    {
        return;
    }
    OBJECT* o = &c->Object;

    c->Class =
        gCharacterManager.ChangeServerClassTypeToClientClassType((SERVER_CLASS_TYPE)pData2->m_byTypeH);
    c->SkinIndex = gCharacterManager.GetSkinModelIndex(c->Class);
    c->Skin      = 0;
    c->PK        = 0;
    o->Kind      = KIND_TMP;

    for (size_t j = 0; j < buffBytes.size(); ++j)
    {
        const auto buffState = static_cast<eBuffState>(buffBytes[j]);
        if (buffState > eBuffNone && buffState < eBuff_Count)
        {
            RegisterBuff(buffState, o);
        }
    }

    c->PositionX       = pData2->m_byPosX;
    c->PositionY       = pData2->m_byPosY;
    c->TargetX         = pData2->m_byPosX;
    c->TargetY         = pData2->m_byPosY;
    c->Object.Angle[2] = rand() % 360;

    c->m_iDeleteTime = 150;

    const int charIdx = FindCharacterIndex(Key);
    if (charIdx >= 0 && charIdx < MAX_CHARACTERS_CLIENT)
    {
        BYTE equipment[sizeof(pData2->m_byEquipment)]{};
        std::memcpy(equipment, pData2->m_byEquipment, sizeof(equipment));
        ChangeCharacterExt(charIdx, equipment);
    }

    CopyWideTrunc(c->ID, L"   ");
    c->ID[MAX_USERNAME_SIZE] = 0;
}

static void ApplyMonsterPreviewObject(const PRECEIVE_PREVIEW_PORT_EXTENDED* pData2, WORD Key,
                               std::span<const BYTE> buffBytes)
{
    auto       Type = (EMonsterType)(((WORD)(pData2->m_byTypeH) << 8) + pData2->m_byTypeL);
    CHARACTER* c    = CreateMonster(Type, pData2->m_byPosX, pData2->m_byPosY, Key);
    if (c == nullptr)
        return;
    OBJECT* o = &c->Object;

    for (size_t j = 0; j < buffBytes.size(); ++j)
    {
        const auto buffState = static_cast<eBuffState>(buffBytes[j]);
        if (buffState > eBuffNone && buffState < eBuff_Count)
        {
            RegisterBuff(buffState, o);
        }
    }

    c->PositionX       = pData2->m_byPosX;
    c->PositionY       = pData2->m_byPosY;
    c->TargetX         = pData2->m_byPosX;
    c->TargetY         = pData2->m_byPosY;
    c->Object.Angle[2] = rand() % 360;

    c->m_iDeleteTime = 150;

    if (gMapManager.InBattleCastle() && c->MonsterIndex == MONSTER_CASTLE_GATE1)
    {
        //  State
        if (g_isCharacterBuff((&c->Object), eBuff_CastleGateIsOpen))
        {
            SetAction(&c->Object, 1);
            battleCastle::SetCastleGate_Attribute(pData2->m_byPosX, pData2->m_byPosY, 0);
        }
        else if (g_isNotCharacterBuff((&c->Object)))
        {
            SetAction(&c->Object, 0);
            battleCastle::SetCastleGate_Attribute(pData2->m_byPosX, pData2->m_byPosY, 1);
        }
    }
}

void ReceivePreviewPort(std::span<const BYTE> ReceiveBuffer)
{
    auto pData = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer, "ReceivePreviewPort");
    if (pData == nullptr)
    {
        return;
    }

    constexpr size_t baseEntrySize = offsetof(PRECEIVE_PREVIEW_PORT_EXTENDED, s_BuffEffectState);
    size_t           Offset        = sizeof(PWHEADER_DEFAULT_WORD);

    for (int i = 0; i < pData->Value; i++)
    {
        if (Offset + baseEntrySize > ReceiveBuffer.size())
        {
            break;
        }

        const auto*  pData2    = reinterpret_cast<const PRECEIVE_PREVIEW_PORT_EXTENDED*>(ReceiveBuffer.data() + Offset);
        const size_t buffCount = pData2->s_BuffCount;
        if (buffCount > MAX_BUFF_SLOT_INDEX || Offset + baseEntrySize + buffCount > ReceiveBuffer.size())
        {
            break;
        }

        const auto buffBytes = ReceiveBuffer.subspan(Offset + baseEntrySize, buffCount);
        Offset += baseEntrySize + buffCount;

        WORD Key = ((WORD)(pData2->m_byKeyH) << 8) + pData2->m_byKeyL;
        Key &= 0x7FFF;

        switch (pData2->m_byObjType)
        {
            case 1:
                ApplyPlayerPreviewObject(pData2, Key, buffBytes);
                break;
            case 2:
            case 3:
                ApplyMonsterPreviewObject(pData2, Key, buffBytes);
                break;
        }
    }
}

void ReceiveMapInfoResult(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPRECEIVE_MAP_INFO_RESULT)ReceiveBuffer;
}

void ReceiveGuildCommand(const BYTE* ReceiveBuffer)
{
    auto           pData = (LPPRECEIVE_GUILD_COMMAND)ReceiveBuffer;
    GuildCommander GCmd  = {pData->m_byTeam, pData->m_byX, pData->m_byY, pData->m_byCmd};

    if (g_pSiegeWarfare)
    {
        g_pSiegeWarfare->SetMapInfo(GCmd);
    }
}

void ReceiveGuildMemberLocation(std::span<const BYTE> ReceiveBuffer)
{
    if (!g_pSiegeWarfare || g_pSiegeWarfare->GetCurSiegeWarType() != TYPE_GUILD_COMMANDER)
        return;

    auto pData = safe_cast<PWHEADER_DEFAULT_WORD2>(ReceiveBuffer, "ReceiveGuildMemberLocation");
    if (pData == nullptr)
    {
        return;
    }

    g_pSiegeWarfare->ClearGuildMemberLocation();

    size_t Offset = sizeof(PWHEADER_DEFAULT_WORD2);

    for (int i = 0; i < pData->Value; i++)
    {
        if (Offset + sizeof(PRECEIVE_MEMBER_LOCATION) > ReceiveBuffer.size())
        {
            break;
        }

        const auto* pData2 = reinterpret_cast<const PRECEIVE_MEMBER_LOCATION*>(ReceiveBuffer.data() + Offset);

        g_pSiegeWarfare->SetGuildMemberLocation(0, pData2->m_byX, pData2->m_byY);

        Offset += sizeof(PRECEIVE_MEMBER_LOCATION);
    }
}

void ReceiveGuildNpcLocation(std::span<const BYTE> ReceiveBuffer)
{
    if (!g_pSiegeWarfare || g_pSiegeWarfare->GetCurSiegeWarType() != TYPE_GUILD_COMMANDER)
        return;

    auto pData = safe_cast<PWHEADER_DEFAULT_WORD>(ReceiveBuffer, "ReceiveGuildNpcLocation");
    if (pData == nullptr)
    {
        return;
    }

    size_t Offset = sizeof(PWHEADER_DEFAULT_WORD);

    for (int i = 0; i < pData->Value; i++)
    {
        if (Offset + sizeof(PRECEIVE_NPC_LOCATION) > ReceiveBuffer.size())
        {
            break;
        }

        const auto* pData2 = reinterpret_cast<const PRECEIVE_NPC_LOCATION*>(ReceiveBuffer.data() + Offset);
        if (pData2->m_byType < 2)
        {
            g_pSiegeWarfare->SetGuildMemberLocation(static_cast<BYTE>(pData2->m_byType + 1), pData2->m_byX,
                                                    pData2->m_byY);
        }

        Offset += sizeof(PRECEIVE_NPC_LOCATION);
    }
}

void ReceiveMatchTimer(std::span<const BYTE> ReceiveBuffer)
{
    if (!g_pSiegeWarfare)
    {
        // The siege UI is created lazily while entering the map; messages can arrive before it.
        return;
    }

    if (ReceiveBuffer.size() < sizeof(PRECEIVE_MATCH_TIMER))
    {
        g_ErrorReport.Write(L"Rejected match timer packet shorter than %d bytes.\r\n",
                            static_cast<int>(sizeof(PRECEIVE_MATCH_TIMER)));
        return;
    }

    const auto* pData = reinterpret_cast<const PRECEIVE_MATCH_TIMER*>(ReceiveBuffer.data());
    g_pSiegeWarfare->SetTime(pData->m_byHour, pData->m_byMinute);
}

void ReceiveCrywolfInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_CRYWOLF_INFO)ReceiveBuffer;

    M34CryWolf1st::CheckCryWolf1stMVP(pData->btOccupationState, pData->btCrywolfState);
    g_Direction.m_CMVP.GetCryWolfState(pData->btCrywolfState);
}

void ReceiveCrywolStateAltarfInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_CRYWOLF_STATE_ALTAR_INFO)ReceiveBuffer;

    M34CryWolf1st::CheckCryWolf1stMVPAltarfInfo(pData->iCrywolfStatueHP, pData->btAltarState1, pData->btAltarState2,
                                                pData->btAltarState3, pData->btAltarState4, pData->btAltarState5);
}

void ReceiveCrywolfAltarContract(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPPMSG_ANS_CRYWOLF_ALTAR_CONTRACT)ReceiveBuffer;

    int Key = ((int)(pData->btObjIndexH) << 8) + pData->btObjIndexL;

    if (pData->bResult == 0)
    {
        g_CharacterUnRegisterBuff((&Hero->Object), eBuff_CrywolfHeroContracted);

        int level = CharacterAttribute->Level;
        if (level < 260)
        {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCry_Wolf_Dont_Set_Temple1));
            //			M34CryWolf1st::Set_Message_Box(54,0,0);
            //			M34CryWolf1st::Set_Message_Box(55,1,0);
        }
        else
        {
            //			M34CryWolf1st::Set_Message_Box(58,0,0);
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCry_Wolf_Wat_Set_Temple1));
        }
    }
    else if (pData->bResult == 1)
    {
        //		M34CryWolf1st::Set_Message_Box(3,0,0);
        //		M34CryWolf1st::Set_Message_Box(4,1,0);
        SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CCry_Wolf_Set_Temple));

        M34CryWolf1st::Check_AltarState(Key - 316, pData->btAltarState);

        g_CharacterRegisterBuff((&Hero->Object), eBuff_CrywolfHeroContracted);

        SetAction(&Hero->Object, PLAYER_HEALING_FEMALE1);
        SendRequestAction(Hero->Object, AT_HEALING1);
    }
}

void ReceiveCrywolfLifeTime(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPPMSG_ANS_CRYWOLF_LEFTTIME)ReceiveBuffer;

    M34CryWolf1st::SetTime(pData->btHour, pData->btMinute);
    g_pCryWolfInterface->SetTime((int)(pData->btHour), (int)(pData->btMinute));
}

void ReceiveCrywolfTankerHit(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NOTIFY_REGION_MONSTER_ATTACK)ReceiveBuffer;

    M34CryWolf1st::DoTankerFireFixStartPosition(pData->btSourceX, pData->btSourceY, pData->btPointX, pData->btPointY);
}

void ReceiveCrywolfBenefitPlusChaosRate(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_CRYWOLF_BENEFIT_PLUS_CHAOSRATE)ReceiveBuffer;

    g_MixRecipeMgr.SetPlusChaosRate(pData->btPlusChaosRate);
}

void ReceiveCrywolfBossMonsterInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_CRYWOLF_BOSSMONSTER_INFO)ReceiveBuffer;

    M34CryWolf1st::Set_BossMonster(pData->btBossHP, pData->btMonster2);
}

void ReceiveCrywolfPersonalRank(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_CRYWOLF_PERSONAL_RANK)ReceiveBuffer;

    M34CryWolf1st::Set_MyRank(pData->btRank, pData->iGettingExp);
}

void ReceiveCrywolfHeroList(std::span<const BYTE> ReceiveBuffer)
{
    auto pData = safe_cast<PMSG_ANS_CRYWOLF_HERO_LIST_INFO_COUNT>(ReceiveBuffer, "ReceiveCrywolfHeroList");
    if (pData == nullptr)
    {
        return;
    }

    size_t Offset = sizeof(PMSG_ANS_CRYWOLF_HERO_LIST_INFO_COUNT);
    for (int i = 0; i < pData->btCount; i++)
    {
        if (Offset + sizeof(PMSG_ANS_CRYWOLF_HERO_LIST_INFO) > ReceiveBuffer.size())
        {
            break;
        }

        const auto* pData2 = reinterpret_cast<const PMSG_ANS_CRYWOLF_HERO_LIST_INFO*>(ReceiveBuffer.data() + Offset);
        Offset += sizeof(PMSG_ANS_CRYWOLF_HERO_LIST_INFO);

        if (pData2->iRank < 0 || pData2->iRank >= 5)
        {
            continue;
        }

        wchar_t playerName[MAX_USERNAME_SIZE + 1]{};
        CMultiLanguage::ConvertFromUtf8(playerName, pData2->szHeroName, MAX_USERNAME_SIZE);
        auto heroClass = gCharacterManager.ChangeServerClassTypeToClientClassType(pData2->btHeroClass);
        M34CryWolf1st::Set_WorldRank(static_cast<BYTE>(pData2->iRank), heroClass, pData2->iHeroScore, playerName);
    }
}

void ReceiveKanturu3rdStateInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_KANTURU_STATE_INFO)ReceiveBuffer;

    g_pKanturu2ndEnterNpc->ReceiveKanturu3rdInfo(pData->btState, pData->btDetailState, pData->btEnter,
                                                 pData->btUserCount, pData->iRemainTime);
}

void ReceiveKanturu3rdEnterBossMap(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_ENTER_KANTURU_BOSS_MAP)ReceiveBuffer;
    g_pKanturu2ndEnterNpc->ReceiveKanturu3rdEnter(pData->btResult);
}

void ReceiveKanturu3rdCurrentState(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_KANTURU_CURRENT_STATE)ReceiveBuffer;
    M39Kanturu3rd::Kanturu3rdState(pData->btCurrentState, pData->btCurrentDetailState);
    M39Kanturu3rd::CheckSuccessBattle(pData->btCurrentState, pData->btCurrentDetailState);
}

void ReceiveKanturu3rdState(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_KANTURU_STATE_CHANGE)ReceiveBuffer;

    if (M39Kanturu3rd::IsInKanturu3rd())
    {
        if ((pData->btState == KANTURU_STATE_MAYA_BATTLE && (pData->btDetailState == KANTURU_MAYA_DIRECTION_MONSTER1 ||
                                                             pData->btDetailState == KANTURU_MAYA_DIRECTION_MAYA1 ||
                                                             pData->btDetailState == KANTURU_MAYA_DIRECTION_MONSTER2 ||
                                                             pData->btDetailState == KANTURU_MAYA_DIRECTION_MAYA2 ||
                                                             pData->btDetailState == KANTURU_MAYA_DIRECTION_MONSTER3 ||
                                                             pData->btDetailState == KANTURU_MAYA_DIRECTION_MAYA3)) ||
            (pData->btState == KANTURU_STATE_NIGHTMARE_BATTLE &&
             (pData->btDetailState == KANTURU_NIGHTMARE_DIRECTION_BATTLE)))
        {
            if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_KANTURU_INFO) == false)
            {
                g_pNewUISystem->Show(SEASON3B::INTERFACE_KANTURU_INFO);
            }
        }
        else
        {
            if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_KANTURU_INFO) == true)
            {
                g_pNewUISystem->Hide(SEASON3B::INTERFACE_KANTURU_INFO);
            }
        }
        M39Kanturu3rd::Kanturu3rdState(pData->btState, pData->btDetailState);
        M39Kanturu3rd::CheckSuccessBattle(pData->btState, pData->btDetailState);
    }
}

void ReceiveKanturu3rdResult(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_KANTURU_BATTLE_RESULT)ReceiveBuffer;
    M39Kanturu3rd::Kanturu3rdResult(pData->btResult);
}

void ReceiveKanturu3rdTimer(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_KANTURU_BATTLE_SCENE_TIMELIMIT)ReceiveBuffer;
    g_pKanturuInfoWindow->SetTime(pData->btTimeLimit);
}

void RecevieKanturu3rdMayaSKill(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NOTIFY_KANTURU_WIDE_AREA_ATTACK)ReceiveBuffer;
    M39Kanturu3rd::MayaSceneMayaAction(pData->btType);
}

void RecevieKanturu3rdLeftUserandMonsterCount(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NOTIFY_KANTURU_USER_MONSTER_COUNT)ReceiveBuffer;
    M39Kanturu3rd::Kanturu3rdUserandMonsterCount(pData->bMonsterCount, pData->btUserCount);
}

void ReceiveCursedTempleEnterInfo(const BYTE* ReceiveBuffer)
{
    auto data = (LPPMSG_CURSED_TEMPLE_USER_COUNT)ReceiveBuffer;

    g_pCursedTempleEnterWindow->ReceiveCursedTempleEnterInfo(ReceiveBuffer);
}

void ReceiveCursedTempleEnterResult(const BYTE* ReceiveBuffer)
{
    auto data = (LPPMSG_RESULT_ENTER_CURSED_TEMPLE)ReceiveBuffer;

    if (data->Result == 0)
    {
        g_pNewUISystem->HideAll();
    }
    g_CursedTemple->UpdateTempleSystemMsg(data->Result);
}

void ReceiveCursedTempleInfo(const BYTE* ReceiveBuffer)
{
    g_pCursedTempleWindow->ReceiveCursedTempleInfo(ReceiveBuffer);
    g_CursedTemple->ReceiveCursedTempleInfo(ReceiveBuffer);
}

void ReceiveCursedTempMagicResult(const BYTE* ReceiveBuffer, int Size)
{
    if (Size < static_cast<int>(sizeof(PMSG_CURSED_TEMPLE_USE_MAGIC_RESULT)))
        return;
    auto Data = (LPPMSG_CURSED_TEMPLE_USE_MAGIC_RESULT)ReceiveBuffer;
    const unsigned skill = (static_cast<unsigned>(Data->MagicH) << 8) | Data->MagicL;
    ConfirmLocalSkill(Data->wSourceObjIndex, skill, Data->wTargetObjIndex, Cue::SkillCast, Data->MagicResult != 0);
    g_pCursedTempleWindow->ReceiveCursedTempRegisterSkill(ReceiveBuffer);
}

void ReceiveCursedTempSkillEnd(const BYTE* ReceiveBuffer)
{
    g_pCursedTempleWindow->ReceiveCursedTempUnRegisterSkill(ReceiveBuffer);
}

void ReceiveCursedTempSkillPoint(const BYTE* ReceiveBuffer)
{
    g_pCursedTempleWindow->ReceiveCursedTempSkillPoint(ReceiveBuffer);
}

void ReceiveCursedTempleHolyItemRelics(const BYTE* ReceiveBuffer)
{
    g_pCursedTempleWindow->ReceiveCursedTempleHolyItemRelics(ReceiveBuffer);
}

void ReceiveCursedTempleGameResult(const BYTE* ReceiveBuffer)
{
    g_pNewUISystem->HideAll();

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_CURSEDTEMPLE_GAMESYSTEM))
    {
        g_pCursedTempleResultWindow->ResetGameResultInfo();
        g_pCursedTempleResultWindow->SetMyTeam(g_pCursedTempleWindow->GetMyTeam());

        g_pNewUISystem->Hide(SEASON3B::INTERFACE_CURSEDTEMPLE_GAMESYSTEM);
    }

    PlayBuffer(SOUND_CURSEDTEMPLE_GAMESYSTEM5);

    g_pNewUISystem->Show(SEASON3B::INTERFACE_CURSEDTEMPLE_RESULT);

    g_pCursedTempleResultWindow->ReceiveCursedTempleGameResult(ReceiveBuffer);
}

void ReceiveCursedTempleState(const BYTE* ReceiveBuffer)
{
    auto data = (LPPMSG_ILLUSION_TEMPLE_STATE)ReceiveBuffer;

    // 0: wait, 1: wait->ready, 2: ready->play, 3: play->end
    auto cursedtemple = static_cast<SEASON3A::eCursedTempleState>(data->btIllusionTempleState + 1);

    if (cursedtemple == SEASON3A::eCursedTempleState_Ready)
    {
        g_pNewUISystem->HideAll();

        g_pCursedTempleWindow->ResetCursedTempleSystemInfo();
        g_pCursedTempleWindow->StartTutorialStep();

        PlayBuffer(SOUND_CURSEDTEMPLE_GAMESYSTEM1);

        g_pNewUISystem->Show(SEASON3B::INTERFACE_CURSEDTEMPLE_GAMESYSTEM);
    }

    g_CursedTemple->ReceiveCursedTempleState(cursedtemple);
}

void ReceiveRaklionStateInfo(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_RAKLION_STATE_INFO)ReceiveBuffer;
    g_Raklion.SetState(pData->btState, pData->btDetailState);
}

void ReceiveRaklionCurrentState(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_RAKLION_CURRENT_STATE)ReceiveBuffer;
    g_Raklion.SetState(pData->btCurrentState, pData->btCurrentDetailState);
}

void RecevieRaklionStateChange(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_RAKLION_STATE_CHANGE)ReceiveBuffer;
    g_Raklion.SetState(pData->btState, pData->btDetailState);
}

void RecevieRaklionBattleResult(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_ANS_RAKLION_BATTLE_RESULT)ReceiveBuffer;
}

void RecevieRaklionWideAreaAttack(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NOTIFY_RAKLION_WIDE_AREA_ATTACK)ReceiveBuffer;
}

void RecevieRaklionUserMonsterCount(const BYTE* ReceiveBuffer)
{
    auto pData = (LPPMSG_NOTIFY_RAKLION_USER_MONSTER_COUNT)ReceiveBuffer;
}

void ReceiveCheckSumRequest(const BYTE* ReceiveBuffer)
{
    auto  Data       = (LPPHEADER_DEFAULT_WORD)ReceiveBuffer;
    DWORD dwCheckSum = GetCheckSum(Data->Value);
    SocketClient->ToGameServer()->SendChecksumResponse(dwCheckSum);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x03 [ReceiveCheckSumRequest]");
}

extern int TimeRemain;

bool ReceiveRegistedLuckyCoin(const BYTE* ReceiveBuffer)
{
    auto _pData = (LPPMSG_ANS_GET_COIN_COUNT)ReceiveBuffer;

    if (_pData->nCoinCnt >= 0)
    {
        g_pLuckyCoinRegistration->SetRegistCount(_pData->nCoinCnt);
        return true;
    }
    return false;
}

bool ReceiveRegistLuckyCoin(const BYTE* ReceiveBuffer)
{
    auto _pData = (LPPMSG_ANS_REGEIST_COIN)ReceiveBuffer;

    g_pLuckyCoinRegistration->UnLockLuckyCoinRegBtn();

    switch (_pData->btResult)
    {
        case 0: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CUseRegistLuckyCoinMsgBoxLayout));
        }
        break;
        case 1: {
            g_pLuckyCoinRegistration->SetRegistCount(_pData->nCurCoinCnt);
        }
        break;
        case 100: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CRegistOverLuckyCoinMsgBoxLayout));
        }
        break;
        default:
            return false;
    }

    return true;
}

bool ReceiveRequestExChangeLuckyCoin(const BYTE* ReceiveBuffer)
{
    auto _pData = (LPPMSG_ANS_TREADE_COIN)ReceiveBuffer;

    g_pExchangeLuckyCoinWindow->UnLockExchangeBtn();

    switch (_pData->btResult)
    {
        case 0: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CExchangeLuckyCoinMsgBoxLayout));
        }
        break;
        case 1: {
            //g_pNewUISystem->Hide(SEASON3B::INTERFACE_EXCHANGE_LUCKYCOIN);
            g_pSystemLogBox->AddText(I18N::Game::ExchangeHasBeenMade, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }
        break;
        case 2: {
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CExchangeLuckyCoinInvenErrMsgBoxLayout));
        }
        break;
        default:
            return false;
    }

    return true;
}

bool ReceiveEnterDoppelGangerEvent(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_RESULT_ENTER_DOPPELGANGER)ReceiveBuffer;

    wchar_t szText[256] = {
        0,
    };

    switch (Data->btResult)
    {
        case 0:
            break;
        case 1:
            g_pDoppelGangerWindow->LockEnterButton(TRUE);
            break;
        case 2:
            CopyWideTrunc(szText, I18N::Game::BattleHasAlreadyCommencedYouCannotEnter);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            g_pDoppelGangerWindow->LockEnterButton(TRUE);
            break;
        case 3:
            CopyWideTrunc(szText, I18N::Game::YouCannotEnterIfYouAreA1stStageOutlaw);
            g_pSystemLogBox->AddText(szText, SEASON3B::TYPE_ERROR_MESSAGE);
            g_pDoppelGangerWindow->LockEnterButton(TRUE);
            break;
        case 4:
            g_pDoppelGangerWindow->LockEnterButton(FALSE);
            break;
        default:
            return false;
    }

    return true;
}

bool ReceiveDoppelGangerMonsterPosition(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DOPPELGANGER_MONSTER_POSITION)ReceiveBuffer;
    g_pDoppelGangerFrame->SetMonsterGauge((float)Data->btPosIndex / 22.0f);
    return true;
}

bool ReceiveDoppelGangerState(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DOPPELGANGER_STATE)ReceiveBuffer;

    switch (Data->btDoppelgangerState)
    {
        case 0:
            break;
        case 1:  // wait->ready
            break;
        case 2:  // ready->play
        {
            g_pNewUISystem->Show(SEASON3B::INTERFACE_DOPPELGANGER_FRAME);

            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDoppelGangerMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::_3MonstersReachingTheMagicCircle, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(L" ");
                pMsgBox->AddMsg(I18N::Game::TheCharacterDyingTheServerDisconnectingOrUsingTheWarpCommand,
                                RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(L" ");
                pMsgBox->AddMsg(I18N::Game::WillResultInDoppelgangerDefenseFailure, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 3:  // play->end
            break;
    }

    return true;
}

bool ReceiveDoppelGangerIcewalkerState(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DOPPELGANGER_ICEWORKER_STATE)ReceiveBuffer;

    switch (Data->btIceworkerState)
    {
        case 0:
            g_pDoppelGangerFrame->SetIceWalkerMap(TRUE, (float)(22 - Data->btPosIndex) / 22.0f);
            break;
        case 1:
            g_pDoppelGangerFrame->SetIceWalkerMap(FALSE, 0);
            break;
    }

    return true;
}

bool ReceiveDoppelGangerTimePartyState(std::span<const BYTE> ReceiveBuffer)
{
    constexpr size_t headerSize = offsetof(PMSG_DOPPELGANGER_PLAY_INFO, UserPosData);
    if (ReceiveBuffer.size() < headerSize)
    {
        return false;
    }

    const auto* Data = reinterpret_cast<const PMSG_DOPPELGANGER_PLAY_INFO*>(ReceiveBuffer.data());

    g_pDoppelGangerFrame->SetRemainTime(Data->wRemainSec);
    g_pDoppelGangerFrame->SetPartyMemberRcvd();

    const size_t maxUsers  = (ReceiveBuffer.size() - headerSize) / sizeof(PMSG_DOPPELGANGER_USER_POS);
    const size_t userCount = std::min<size_t>(Data->btUserCount, maxUsers);
    for (size_t i = 0; i < userCount; ++i)
    {
        PMSG_DOPPELGANGER_USER_POS userPos{};
        std::memcpy(&userPos, ReceiveBuffer.data() + headerSize + (i * sizeof(PMSG_DOPPELGANGER_USER_POS)),
                    sizeof(PMSG_DOPPELGANGER_USER_POS));
        g_pDoppelGangerFrame->SetPartyMemberInfo(userPos.wUserIndex, (float)(22 - userPos.btPosIndex) / 22.0f);
    }

    return true;
}

bool ReceiveDoppelGangerResult(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DOPPELGANGER_RESULT)ReceiveBuffer;

    PlayBuffer(SOUND_CHAOS_END);

    g_pDoppelGangerFrame->StopTimer(TRUE);
    g_pDoppelGangerFrame->EnabledDoppelGangerEvent(FALSE);

    switch (Data->btResult)
    {
        case 0: {
            ControllerCue(Cue::MajorEvent);
            g_pDoppelGangerFrame->SetRemainTime(0);

            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDoppelGangerMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::Congratulations, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(L" ");
                pMsgBox->AddMsg(I18N::Game::YouVeSuccessfullyDefendedDoppelganger, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 1: {
            ControllerCue(Cue::EncounterLost);
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDoppelGangerMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::DoppelgangerDefenseFailed, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 2: {
            ControllerCue(Cue::EncounterLost);
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CDoppelGangerMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::YouFailedToFendOffMonstersAnd, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(L" ");
                pMsgBox->AddMsg(I18N::Game::AllowedThemToReachThePointLine, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
    }

    return true;
}

bool ReceiveDoppelGangerMonsterGoal(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_DOPPELGANGER_MONSTER_GOAL)ReceiveBuffer;

    g_pDoppelGangerFrame->SetMaxMonsters(Data->btMaxGoalCnt);
    g_pDoppelGangerFrame->SetEnteredMonsters(Data->btGoalCnt);

    return true;
}

bool ReceiveMoveMapChecksum(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_MAPMOVE_CHECKSUM)ReceiveBuffer;

    g_pMoveCommandWindow->SetMoveCommandKey(Data->dwKeyValue);

    return true;
}

bool ReceiveRequestMoveMap(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_ANS_MAPMOVE)ReceiveBuffer;

    if (Data->btResult == 0)
    {
    }
    else
    {
    }

    // 	MAPMOVE_SUCCESS
    // 	MAPMOVE_FAILED,
    // 	MAPMOVE_FAILED_TELEPORT,
    // 	MAPMOVE_FAILED_PSHOP_OPEN,
    // 	MAPMOVE_FAILED_RECALLED,
    // 	MAPMOVE_FAILED_NOT_ENOUGH_EQUIP,
    // 	MAPMOVE_FAILED_WEARING_EQUIP,
    // 	MAPMOVE_FAILED_MURDERER,
    // 	MAPMOVE_FAILED_NOT_ENOUGH_LEVEL,
    // 	MAPMOVE_FAILED_NOT_ENOUGH_ZEN,
    // 	MAPMOVE_FORCED_EVENT_END		= 20,
    // 	MAPMOVE_FORCED_GM

    return true;
}

bool ReceiveEnterEmpireGuardianEvent(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_RESULT_ENTER_EMPIREGUARDIAN)ReceiveBuffer;

    switch (Data->Result)
    {
        case 0: {
            g_pEmpireGuardianTimer->SetDay((int)Data->Day);
            g_pEmpireGuardianTimer->SetZone((int)Data->Zone);
            g_pEmpireGuardianTimer->SetRemainTime(Data->RemainTick);

            g_EmpireGuardian1.SetWeather((int)Data->Wheather);
        }
        break;
        case 1: {
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::EntryTime2798, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(L" ");
                wchar_t szText[256] = {};
                mu_swprintf_trunc(szText, I18N::Game::EnterAfterDMinutes, (Data->RemainTick / 60000));
                pMsgBox->AddMsg(szText, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 2: {
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::QuestItemMissing, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 3: {
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::CapacityExceeded, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 4: {
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::ThereIsStillTimeRemainingInThisZone, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 5: {
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::YouCanOnlyEnterAsAMemberOfAParty, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;

        default:
            return false;
    }

    return true;
}

bool ReceiveRemainTickEmpireGuardian(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_REMAINTICK_EMPIREGUARDIAN)ReceiveBuffer;

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_EMPIREGUARDIAN_TIMER) == false)
    {
        g_pNewUISystem->Show(SEASON3B::INTERFACE_EMPIREGUARDIAN_TIMER);
    }

    g_pEmpireGuardianTimer->SetType((int)Data->Type);
    g_pEmpireGuardianTimer->SetRemainTime((int)Data->RemainTick);
    g_pEmpireGuardianTimer->SetMonsterCount((int)Data->MonsterCount);

    return true;
}

bool ReceiveResultEmpireGuardian(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPMSG_CLEAR_RESULT_EMPIREGUARDIAN)ReceiveBuffer;

    switch (Data->Result)
    {
        case 0: {
            ControllerCue(Cue::EncounterLost);
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                pMsgBox->AddMsg(I18N::Game::YouHaveFailedToConquerThe, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(I18N::Game::FortressOfEmpireGuardians, RGBA(255, 255, 255, 255),
                                SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 1: {
            ControllerCue(Cue::MajorEvent);
            int                               day     = g_pEmpireGuardianTimer->GetDay();
            int                               zone    = g_pEmpireGuardianTimer->GetZone();
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                wchar_t szText[256] = {};
                mu_swprintf_trunc(szText, I18N::Game::FortressOfEmpireGuardiansRoundD, day);
                pMsgBox->AddMsg(szText, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
                mu_swprintf_trunc(szText, L"%d%ls", zone, I18N::Game::ZoneCleared);
                pMsgBox->AddMsg(szText, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
        case 2: {
            ControllerCue(Cue::MajorEvent);
            int                               day     = g_pEmpireGuardianTimer->GetDay();
            SEASON3B::CNewUICommonMessageBox* pMsgBox = nullptr;
            SEASON3B::CreateMessageBox(MSGBOX_LAYOUT_CLASS(SEASON3B::CEmpireGuardianMsgBoxLayout), &pMsgBox);
            if (pMsgBox)
            {
                wchar_t szText[256] = {};
                mu_swprintf_trunc(szText, I18N::Game::FortressOfEmpireGuardiansRoundD, day);
                pMsgBox->AddMsg(szText, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
                pMsgBox->AddMsg(I18N::Game::HasBeenCleared, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
                mu_swprintf_trunc(szText, I18N::Game::RewardedExpD, Data->Exp);
                pMsgBox->AddMsg(szText, RGBA(255, 255, 255, 255), SEASON3B::MSGBOX_FONT_NORMAL);
            }
        }
        break;
    }

    if (g_pNewUISystem->IsVisible(SEASON3B::INTERFACE_EMPIREGUARDIAN_TIMER) == true)
    {
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_EMPIREGUARDIAN_TIMER);
    }

    return true;
}

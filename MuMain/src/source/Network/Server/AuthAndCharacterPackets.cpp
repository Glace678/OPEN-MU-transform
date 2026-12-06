// 职责：登录、选角、进图及复活。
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

BOOL Util_CheckOption(std::wstring lpszCommandLine, wchar_t cOption, std::wstring& lpszString);

static bool TrySelectLocalServer()
{
    auto&       automaticLogin         = Network::Login::LocalAutoLogin::Instance();
    const auto& config                 = GameConfig::GetInstance();
    const char* enabled                = std::getenv(Network::Login::LocalAutoLoginEnvironment);
    const char* mobileEnabled          = std::getenv(Network::Login::MobileLocalAutoLoginEnvironment);
    const bool  isMobileAutomaticLogin = mobileEnabled != nullptr && std::string_view(mobileEnabled) == "1";
    const bool  hasSavedCredentials    = config.GetRememberMe() && config.GetSavePassword() &&
                                     !config.GetEncryptedUsername().empty() && !config.GetEncryptedPassword().empty();
    const bool hasLocalCredentials = Network::Login::LocalLoginCredentials::FromEnvironment().IsValid();
    const bool hasAutomaticCredentials =
        isMobileAutomaticLogin ? hasLocalCredentials : hasSavedCredentials || hasLocalCredentials;
    automaticLogin.Initialize(enabled != nullptr && std::string_view(enabled) == "1", szServerIpAddress,
                              hasAutomaticCredentials, isMobileAutomaticLogin);
    if (!automaticLogin.CanSelectServer() || ReconnectManager::Instance().IsActive())
    {
        return false;
    }

    for (const auto& entry : g_ServerListManager->m_mapServerGroup)
    {
        CServerGroup* group = entry.second;
        for (CServerInfo* server : group->m_listServerInfo)
        {
            constexpr int FullServerPercent = 100;
            if (server->m_iPercent >= FullServerPercent)
            {
                continue;
            }

            automaticLogin.ServerSelected();
            g_ServerListManager->SetSelectServerInfo(group->m_szName, server->m_iIndex, server->m_byNonPvP);
            CUIMng::Instance().HideWin(&CUIMng::Instance().m_ServerSelWin);
            SocketClient->ToConnectServer()->SendConnectionInfoRequest(static_cast<uint16_t>(server->m_iConnectIndex));
            g_ErrorReport.Write(L"> Local automatic server selection.\r\n");
            return true;
        }
    }

    automaticLogin.Cancel();
    return false;
}

void ReceiveServerList(const BYTE* ReceiveBuffer, int32_t Size)
{
    auto Data   = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
    int  Offset = sizeof(PHEADER_DEFAULT_SUBCODE_WORD);
    if (Offset >= Size)
    {
        return;
    }

    BYTE Value2 = *(ReceiveBuffer + Offset++);

    g_ServerListManager->Release();

    const int     totalServer              = MAKEWORD(Value2, Data->Value);
    constexpr int MaximumServerListEntries = 200;
    if (totalServer > MaximumServerListEntries)
    {
        g_ErrorReport.Write(L"Rejected server list with implausible count %d.\r\n", totalServer);
        return;
    }

    g_ServerListManager->SetTotalServer(totalServer);

    for (int i = 0; i < totalServer; i++)
    {
        if (Offset + static_cast<int>(sizeof(PRECEIVE_SERVER_LIST)) > Size)
        {
            g_ErrorReport.Write(L"Server list truncated at entry %d of %d.\r\n", i, totalServer);
            break;
        }

        auto Data2 = (LPPRECEIVE_SERVER_LIST)(ReceiveBuffer + Offset);

        g_ServerListManager->InsertServerGroup(Data2->Index, Data2->Percent);

        g_ConsoleDebug->Write(MCD_RECEIVE, L"0xF4 [ReceiveServerList(%d %d %d)]", i, Data2->Index, Data2->Percent);

        Offset += sizeof(PRECEIVE_SERVER_LIST);
    }

    CUIMng& rUIMng = CUIMng::Instance();
    if (!rUIMng.m_CreditWin.IsShow())
    {
        if (!TrySelectLocalServer())
        {
            rUIMng.ShowWin(&rUIMng.m_ServerSelWin);
            rUIMng.m_ServerSelWin.UpdateDisplay();
        }
        rUIMng.ShowWin(&rUIMng.m_LoginMainWin);
    }

    g_ErrorReport.Write(L"Success Receive Server List.\r\n");

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0xF4 [ReceiveServerList]");
}
void ReceiveServerConnect(const BYTE* ReceiveBuffer)
{
    auto    Data = (LPPRECEIVE_SERVER_ADDRESS)ReceiveBuffer;
    wchar_t IP[17]{};
    CMultiLanguage::ConvertFromUtf8(IP, reinterpret_cast<const char*>(ReceiveBuffer + 4), 16);
    Network::Login::LocalAutoLogin::Instance().ServerAddressReceived(IP);

    g_ErrorReport.Write(L"[ReceiveServerConnect]");
    if (SocketClient != nullptr)
    {
        SocketClient->Close();
    }

    if (CreateSocket(IP, Data->Port))
    {
        g_bGameServerConnected = TRUE;
    }
    else
    {
        Network::Login::LocalAutoLogin::Instance().Cancel();
    }

    wchar_t Text[100]{};
    mu_swprintf_trunc(Text, I18N::Game::YouAreConnectedToTheServer, IP, Data->Port);
    g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
}

void ReceiveServerConnectBusy(const BYTE* ReceiveBuffer)
{
    Network::Login::LocalAutoLogin::Instance().Cancel();
    auto Data = (LPPRECEIVE_SERVER_BUSY)ReceiveBuffer;
    SocketClient->ToConnectServer()->SendServerListRequest();
}

static bool IsJoinServerVersionSupported(const BYTE* serverVersion)
{
    u_int64 received = 0;
    u_int64 actual   = 0;
    for (int i = 0; i < SIZE_PROTOCOLVERSION; ++i)
    {
        received |= serverVersion[i];
        received <<= 8;
        actual |= Version[i];
        actual <<= 8;
    }
    return actual >= received;
}

void ReceiveJoinServer(const BYTE* ReceiveBuffer)
{
    auto Data2 = (LPPRECEIVE_JOIN_SERVER)ReceiveBuffer;

    if (LogIn != 0)
    {
        HeroKey = ((int)(Data2->NumberH) << 8) + Data2->NumberL;
        g_csMapServer.SendChangeMapServer();
    }
    else
    {
        bool accepted =
            Network::Server::IsSuccessfulResult(Network::Server::ResultOperation::JoinServer, Data2->Result);
        CUIMng& rUIMng = CUIMng::Instance();

        switch (Data2->Result)
        {
            case 0x01:
                HeroKey              = ((int)(Data2->NumberH) << 8) + Data2->NumberL;
                CurrentProtocolState = RECEIVE_JOIN_SERVER_SUCCESS;
                break;

            default:
                g_ErrorReport.Write(L"Connecting error. ");
                g_ErrorReport.WriteCurrentTime();
                rUIMng.PopUpMsgWin(MESSAGE_SERVER_LOST);
                break;
        }

        if (!IsJoinServerVersionSupported(Data2->Version))
        {
            accepted = false;
            rUIMng.HideWin(&rUIMng.m_LoginWin);
            rUIMng.PopUpMsgWin(MESSAGE_VERSION);
            g_ErrorReport.Write(L"Version dismatch - Join server.\r\n");
        }

        auto& automaticLogin = Network::Login::LocalAutoLogin::Instance();
        if (!accepted)
        {
            automaticLogin.Cancel();
        }
        else if (!ReconnectManager::Instance().IsActive())
        {
            if (automaticLogin.TryBeginLogin() && rUIMng.m_LoginWin.RequestAutomaticLogin())
            {
                g_ErrorReport.Write(L"> Local automatic login requested.\r\n");
            }
            else
            {
                rUIMng.ShowWin(&rUIMng.m_LoginWin);
            }
        }

        PublishHaptic(accepted ? Core::Haptics::HapticEvent::Confirmed : Core::Haptics::HapticEvent::OperationFailed);
    }

    g_GuildCache.Reset();

    //#if defined _DEBUG || defined FOR_WORK
    //    if (Data2->Result == 0x01)
    //    {
    //        wchar_t lpszTemp[256];
    //        if (Util_CheckOption(GetCommandLineW(), L'i', lpszTemp))
    //        {
    //            g_ErrorReport.Write(L"> Try to Login \"%ls\"\r\n", m_ID);
    //            SendRequestLogIn(m_ID, lpszTemp);
    //        }
    //    }
    //#endif
}

void ReceiveConfirmPassword(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_CONFIRM_PASSWORD)ReceiveBuffer;
    switch (Data->Result)
    {
        case 0:
            CurrentProtocolState = RECEIVE_CONFIRM_PASSWORD_FAIL_ID;
            break;
        case 1:
            BuxConvert((BYTE*)Data->Question, sizeof(Data->Question));
            CMultiLanguage::ConvertFromUtf8(Question, Data->Question, sizeof Data->Question);
            CurrentProtocolState = RECEIVE_CONFIRM_PASSWORD_SUCCESS;
            break;
    }
}

void ReceiveConfirmPassword2(const std::span<const BYTE> ReceiveBuffer)
{
    auto Data = safe_cast<PRECEIVE_CONFIRM_PASSWORD2>(ReceiveBuffer);
    if (Data == nullptr)
    {
        assert(false);
        return;
    }

    switch (Data->Result)
    {
        case 1:
            BuxConvert((BYTE*)Data->Password, sizeof(Data->Password));
            CMultiLanguage::ConvertFromUtf8(Password, Data->Password, sizeof Data->Password);
            CurrentProtocolState = RECEIVE_CONFIRM_PASSWORD2_SUCCESS;
            break;
        case 0:
            CurrentProtocolState = RECEIVE_CONFIRM_PASSWORD2_FAIL_ID;
            break;
        case 2:
            CurrentProtocolState = RECEIVE_CONFIRM_PASSWORD2_FAIL_ANSWER;
            break;
        case 3:
            CurrentProtocolState = RECEIVE_CONFIRM_PASSWORD2_FAIL_RESIDENT;
            break;
    }
}

void ReceiveChangePassword(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    switch (Data->Value)
    {
        case 1:
            CurrentProtocolState = RECEIVE_CHANGE_PASSWORD_SUCCESS;
            break;
        case 0:
            CurrentProtocolState = RECEIVE_CHANGE_PASSWORD_FAIL_ID;
            break;
        case 2:
            CurrentProtocolState = RECEIVE_CHANGE_PASSWORD_FAIL_RESIDENT;
            break;
        case 3:
            CurrentProtocolState = RECEIVE_CHANGE_PASSWORD_FAIL_PASSWORD;
            break;
    }
}

static bool UpsertCharacterSelectionEntry(LPPRECEIVE_CHARACTER_LIST_EXTENDED Data2)
{
    auto  iClass = gCharacterManager.ChangeServerClassTypeToClientClassType(Data2->Class);
    float fPos[2], fAngle = 0.0f;

    switch (Data2->Index)
    {
        case 0:
            fPos[0] = 8008.0f;
            fPos[1] = 18885.0f;
            fAngle  = 115.0f;
            break;
        case 1:
            fPos[0] = 7986.0f;
            fPos[1] = 19145.0f;
            fAngle  = 90.0f;
            break;
        case 2:
            fPos[0] = 8046.0f;
            fPos[1] = 19400.0f;
            fAngle  = 75.0f;
            break;
        case 3:
            fPos[0] = 8133.0f;
            fPos[1] = 19645.0f;
            fAngle  = 60.0f;
            break;
        case 4:
            fPos[0] = 8282.0f;
            fPos[1] = 19845.0f;
            fAngle  = 35.0f;
            break;
        default:
            return false;
    }

    CHARACTER* c = CreateHero(Data2->Index, iClass, 0, fPos[0], fPos[1], fAngle);

    c->Level   = Data2->Level;
    c->CtlCode = Data2->CtlCode;

    memset(c->ID, 0, sizeof(c->ID));

    CMultiLanguage::ConvertFromUtf8(c->ID, Data2->ID, MAX_USERNAME_SIZE);

    ReadEquipmentExtended(Data2->Index, Data2->Flags, Data2->Equipment);

    c->GuildStatus = Data2->byGuildStatus;
    return true;
}

void ReceiveCharacterListExtended(const std::span<const BYTE> Packet)
{
    Network::Chronicle::Journal().Reset();
    Network::SoloSheet::Skills().Reset();
    Network::SoloSheet::Items().Reset();
    Network::SoloSheet::HeroStats().Reset();
    if (Packet.size() < sizeof(PHEADER_DEFAULT_CHARACTER_LIST))
    {
        g_ErrorReport.Write(L"Rejected truncated character list header (%zu bytes).\r\n", Packet.size());
        return;
    }

    InitGuildWar();

    auto Data = (LPPHEADER_DEFAULT_CHARACTER_LIST)Packet.data();

    int           Offset                  = sizeof(PHEADER_DEFAULT_CHARACTER_LIST);
    const int     PacketSize              = static_cast<int>(Packet.size());
    const int     CharacterCount          = Data->CharacterCount;
    constexpr int MaximumCharacterEntries = 10;
    if (CharacterCount > MaximumCharacterEntries)
    {
        g_ErrorReport.Write(L"Rejected character list with implausible count %d.\r\n", CharacterCount);
        return;
    }

#ifdef _DEBUG
    g_ConsoleDebug->Write(MCD_RECEIVE, L"[ReceiveList Count %d Max class %d]", CharacterCount, Data->MaxClass);
#else
    g_ErrorReport.Write(L"[ReceiveList Count %d Max class %d]", CharacterCount, Data->MaxClass);
#endif

    CharacterAttribute->IsVaultExtended = Data->IsVaultExtended;
    for (int i = 0; i < CharacterCount; i++)
    {
        if (Offset + static_cast<int>(sizeof(PRECEIVE_CHARACTER_LIST_EXTENDED)) > PacketSize)
        {
            g_ErrorReport.Write(L"Character list truncated at entry %d of %d.\r\n", i, CharacterCount);
            break;
        }

        auto Data2 = (LPPRECEIVE_CHARACTER_LIST_EXTENDED)(Packet.data() + Offset);

        if (!UpsertCharacterSelectionEntry(Data2))
            return;
        Offset += sizeof(PRECEIVE_CHARACTER_LIST_EXTENDED);
    }

    CurrentProtocolState = RECEIVE_CHARACTERS_LIST;
}

CHARACTER_ENABLE g_CharCardEnable;

void ReceiveCharacterCard_New(const BYTE* ReceiveBuffer)
{
    auto Data                            = (LPPHEADER_CHARACTERCARD)ReceiveBuffer;
    g_CharCardEnable.bCharacterEnable[0] = false;
    g_CharCardEnable.bCharacterEnable[1] = false;
    g_CharCardEnable.bCharacterEnable[2] = false;

    if ((Data->CharacterCard & CLASS_DARK_CARD) == CLASS_DARK_CARD)
        g_CharCardEnable.bCharacterEnable[0] = true;

    if ((Data->CharacterCard & CLASS_DARK_LORD_CARD) == CLASS_DARK_LORD_CARD)
        g_CharCardEnable.bCharacterEnable[1] = true;

    if ((Data->CharacterCard & CLASS_SUMMONER_CARD) == CLASS_SUMMONER_CARD)
        g_CharCardEnable.bCharacterEnable[2] = true;

    g_ConsoleDebug->Write(MCD_NORMAL, L"[BOTH MESSAGE] CharacterCard Recv %d = %d %d %d", Data->CharacterCard,
                          g_CharCardEnable.bCharacterEnable[0], g_CharCardEnable.bCharacterEnable[1],
                          g_CharCardEnable.bCharacterEnable[2]);
}

void ReceiveCreateCharacter(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPRECEIVE_CREATE_CHARACTER)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::CreateCharacter, Data->Result));
    if (Data->Result == 1)
    {
        float fPos[2] = {0.0f, 0.0f}, fAngle = 0.0f;

        switch (Data->Index)
        {
            case 0:
                fPos[0] = 8008.0f;
                fPos[1] = 18885.0f;
                fAngle  = 115.0f;
                break;
            case 1:
                fPos[0] = 7986.0f;
                fPos[1] = 19145.0f;
                fAngle  = 90.0f;
                break;
            case 2:
                fPos[0] = 8046.0f;
                fPos[1] = 19400.0f;
                fAngle  = 75.0f;
                break;
            case 3:
                fPos[0] = 8133.0f;
                fPos[1] = 19645.0f;
                fAngle  = 60.0f;
                break;
            case 4:
                fPos[0] = 8282.0f;
                fPos[1] = 19845.0f;
                fAngle  = 35.0f;
                break;
            default:
                return;
        }

        INT iCharacterKey;
        iCharacterKey = Data->Index;
        DeleteCharacter(iCharacterKey);

        CreateHero(Data->Index, CharacterView.Class, CharacterView.Skin, fPos[0], fPos[1], fAngle);
        CharactersClient[Data->Index].Level = Data->Level;
        auto serverClass                    = (SERVER_CLASS_TYPE)(Data->Class >> 3);
        auto iClass                         = gCharacterManager.ChangeServerClassTypeToClientClassType(serverClass);

        CharactersClient[Data->Index].Class     = iClass;
        CharactersClient[Data->Index].SkinIndex = gCharacterManager.GetSkinModelIndex(iClass);
        CMultiLanguage::ConvertFromUtf8(CharactersClient[Data->Index].ID, Data->ID, MAX_USERNAME_SIZE);
        CharactersClient[Data->Index].ID[MAX_USERNAME_SIZE] = L'\0';
        CurrentProtocolState                                = RECEIVE_CREATE_CHARACTER_SUCCESS;
        CUIMng& rUIMng                                      = CUIMng::Instance();
        rUIMng.CloseMsgWin();
        rUIMng.m_CharSelMainWin.UpdateDisplay();
        rUIMng.m_CharInfoBalloonMng.UpdateDisplay();
    }
    else if (Data->Result == 0)
        CUIMng::Instance().PopUpMsgWin(RECEIVE_CREATE_CHARACTER_FAIL);
    else if (Data->Result == 2)
        CUIMng::Instance().PopUpMsgWin(RECEIVE_CREATE_CHARACTER_FAIL2);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x01 [ReceiveCreateCharacter]");
}

void ReceiveDeleteCharacter(const BYTE* ReceiveBuffer)
{
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    PublishHaptic(Network::Server::HapticForResult(Network::Server::ResultOperation::DeleteCharacter, Data->Value));
    switch (Data->Value)
    {
        case 1:
            if (SelectedHero >= 0 && SelectedHero < MAX_CHARACTERS_CLIENT)
            {
                INT iKey = CharactersClient[SelectedHero].Key;
                DeleteCharacter(iKey);
                SelectedHero = -1;
            }
            CUIMng::Instance().PopUpMsgWin(MESSAGE_DELETE_CHARACTER_SUCCESS);
            break;
        case 0:
            CUIMng::Instance().PopUpMsgWin(MESSAGE_DELETE_CHARACTER_GUILDWARNING);
            break;
        case 3:
            CUIMng::Instance().PopUpMsgWin(MESSAGE_DELETE_CHARACTER_ITEM_BLOCK);
            break;
        case 2:
        default:
            CUIMng::Instance().PopUpMsgWin(MESSAGE_STORAGE_RESIDENTWRONG);
            break;
    }
}

int SummonLife = 0;

extern void StopMusic();

static void ResetGameSessionCaches()
{
    Network::Chronicle::Journal().Reset();
    Network::MerchantPrices::Cache().Reset();
    Network::TravelQuotes::Cache().Reset();
    Network::SoloSheet::Skills().Reset();
    Network::SoloSheet::Items().Reset();
    Network::SoloSheet::HeroStats().Reset();
}

void InitGame()
{
    ResetGameSessionCaches();
    EnableUse      = 0;
    SendGetItem    = -1;
    SummonLife     = 0;
    SoccerTime     = 0;
    SoccerObserver = false;

    g_wtMatchResult.Clear();
    g_wtMatchTimeLeft.m_Time = 0;
    g_iGoalEffect            = 0;

    g_shCameraLevel = 0;

    SelectedNpc       = -1;
    SelectedOperate   = -1;
    SelectedCharacter = -1;
    SelectedItem      = -1;

    Attacking = -1;
    g_pOption->SetAutoAttack(true);
    g_pOption->SetWhisperSound(false);

    CheckInventory = nullptr;

    SocketClient->ToGameServer()->SendCloseNpcRequest();

    g_iFollowCharacter = -1;

    LockInputStatus = false;

    RepairEnable = 0;
    CheckSkill   = -1;

    UI::Notices::Clear();

    CharacterAttribute->InventoryExtensions = 0;
    CharacterAttribute->Ability             = 0;
    CharacterAttribute->AbilityTime[0]      = 0;
    CharacterAttribute->AbilityTime[1]      = 0;
    CharacterAttribute->AbilityTime[2]      = 0;

    CharacterMachine->StorageGold = 0;
    CharacterMachine->Gold        = 0;

    g_shEventChipCount = 0;
    g_shMutoNumber[0]  = -1;
    g_shMutoNumber[1]  = -1;
    g_shMutoNumber[2]  = -1;

    UI::Chat::Whisper::Clear();

    matchEvent::ClearMatchInfo();

    InitPartyList();

    g_csQuest.clearQuest();

    g_DuelMgr.Reset();
    g_pNewUISystem->Hide(SEASON3B::INTERFACE_DUEL_WINDOW);

    if (g_pUIManager)
        g_pUIManager->Init();

    if (g_pSiegeWarfare)
        g_pSiegeWarfare->InitMiniMapUI();

    g_Direction.Init();
    g_Direction.DeleteMonster();

    RemoveAllPerosnalItemPrice(PSHOPWNDTYPE_SALE);
    RemoveAllPerosnalItemPrice(PSHOPWNDTYPE_PURCHASE);

    g_pNewUIHotKey->SetStateGameOver(false);
    g_pMyShopInventory->ResetSubject();
    g_pChatListBox->ResetFilter();

    g_pGuildInfoWindow->NoticeClear();
}

BOOL ReceiveLogOut(const BYTE* ReceiveBuffer, BOOL bEncrypted)
{
    LogOut    = false;
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    switch (Data->Value)
    {
        case 0:
            g_GuildCache.Reset();
            memset(GuildMark[MARK_EDIT].Mark, 0, sizeof(GuildMark[MARK_EDIT].Mark));
            memset(GuildMark[MARK_EDIT].GuildName, 0, sizeof(GuildMark[MARK_EDIT].GuildName));
            SelectMarkColor = 0;
            PostMessage(g_hWnd, WM_DESTROY, 0, 0);
            break;
        case 1:
            StopMusic();
            AllStopSound();

            SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();

            ReleaseMainData();
            CryWolfMVPInit();

            g_sceneInit.ResetForDisconnect();
            InitGame();

            SceneFlag            = CHARACTER_SCENE;
            CurrentProtocolState = REQUEST_CHARACTERS_LIST;
            SocketClient->ToGameServer()->SendRequestCharacterList(g_pMultiLanguage->GetLanguage());
            break;
        case 2:
            if (SceneFlag == MAIN_SCENE)
            {
                CryWolfMVPInit();
                StopMusic();
                AllStopSound();
                SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
                ReleaseMainData();
            }

            g_GuildCache.Reset();
            memset(GuildMark[MARK_EDIT].Mark, 0, sizeof(GuildMark[MARK_EDIT].Mark));
            memset(GuildMark[MARK_EDIT].GuildName, 0, sizeof(GuildMark[MARK_EDIT].GuildName));
            SelectMarkColor = 0;
            g_ErrorReport.Write(L"[ReceiveLogOut]");
            if (SocketClient != nullptr)
            {
                SocketClient->Close();
                g_bGameServerConnected = false;
            }

            ReleaseCharacterSceneData();
            SceneFlag = LOG_IN_SCENE;

            g_sceneInit.ResetForDisconnect();
            CurrentProtocolState = REQUEST_JOIN_SERVER;

            LogIn = 0;
            g_csMapServer.Init();
            InitGame();
            break;
    }

    g_pWindowMgr->Reset();
    g_pFriendList->ClearFriendList();
    g_pLetterList->ClearLetterList();

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x02 [ReceiveServerList(%d)]", Data->Value);

    return (TRUE);
}

void ResetClientToLoginScene()
{
    // Mirror of the in-game logout path (see ReceiveLogOut, case 2): release the
    // active game session and return to a clean login scene. The auto-reconnect
    // flow always runs this from MAIN_SCENE, so the teardown is unconditional.
    CryWolfMVPInit();
    StopMusic();
    AllStopSound();
    SEASON3B::CNewUIInventoryCtrl::BackupPickedItem();
    ReleaseMainData();

    g_GuildCache.Reset();
    memset(GuildMark[MARK_EDIT].Mark, 0, sizeof(GuildMark[MARK_EDIT].Mark));
    memset(GuildMark[MARK_EDIT].GuildName, 0, sizeof(GuildMark[MARK_EDIT].GuildName));
    SelectMarkColor = 0;

    if (SocketClient != nullptr)
    {
        // Close but do NOT null the pointer: lots of code (and queued packet
        // handlers) dereference SocketClient unconditionally, and Send/Close
        // safely no-op on a closed connection. Nulling it here crashes them.
        // The reconnect's Waiting phase calls DeleteSocket() before reconnecting.
        SocketClient->Close();
        g_bGameServerConnected = false;
    }

    ReleaseCharacterSceneData();
    SceneFlag = LOG_IN_SCENE;
    g_sceneInit.ResetForDisconnect();
    CurrentProtocolState = REQUEST_JOIN_SERVER;
    LogIn                = 0;
    g_csMapServer.Init();
    InitGame();

    g_pWindowMgr->Reset();
    g_pFriendList->ClearFriendList();
    g_pLetterList->ClearLetterList();
}

int HeroIndex;

void LogSafeCastSizeMismatch(const char* packet_type, std::size_t received, std::size_t expected)
{
    // %u + cast (instead of %zu) keeps the format compatible with older msvcrt
    // builds where vswprintf does not recognise C99 length modifiers. Packet
    // sizes always fit in 32 bits.
    g_ConsoleDebug->Write(MCD_ERROR, L"safe_cast<%.64hs>: received %u bytes, expected at least %u -- packet dropped",
                          packet_type ? packet_type : "?", static_cast<unsigned>(received),
                          static_cast<unsigned>(expected));
}

void StopChaosCastleAmbienceOutsideEvent()
{
    if (gMapManager.InChaosCastle())
        return;

    StopBuffer(SOUND_CHAOSCASTLE, true);
    StopBuffer(SOUND_CHAOS_ENVIR, true);
}

void StopEmpireGuardianAmbienceOutsideEvent()
{
    if (gMapManager.IsEmpireGuardian1() || gMapManager.IsEmpireGuardian2() ||
        gMapManager.IsEmpireGuardian3() || gMapManager.IsEmpireGuardian4())
        return;

    StopBuffer(SOUND_EMPIREGUARDIAN_WEATHER_RAIN, true);
    StopBuffer(SOUND_EMPIREGUARDIAN_WEATHER_FOG, true);
    StopBuffer(SOUND_EMPIREGUARDIAN_WEATHER_STORM, true);
    StopBuffer(SOUND_EMPIREGUARDIAN_INDOOR_SOUND, true);
}

void HideInactiveEventOverlays()
{
    if (gMapManager.WorldActive < WD_65DOPPLEGANGER1 || gMapManager.WorldActive > WD_68DOPPLEGANGER4)
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_DOPPELGANGER_FRAME);

    if (gMapManager.WorldActive < WD_69EMPIREGUARDIAN1 || WD_72EMPIREGUARDIAN4 < gMapManager.WorldActive)
        g_pNewUISystem->Hide(SEASON3B::INTERFACE_EMPIREGUARDIAN_TIMER);
}

void ShowMapWelcomeOutsideDoppelganger()
{
    if (gMapManager.WorldActive >= WD_65DOPPLEGANGER1 && gMapManager.WorldActive <= WD_68DOPPLEGANGER4)
        return;

    wchar_t greeting[256];
    mu_swprintf(greeting, I18N::Game::WelcomeTo, gMapManager.GetMapName(gMapManager.WorldActive));
    g_pSystemLogBox->AddText(greeting, SEASON3B::TYPE_SYSTEM_MESSAGE);
}

void ClearMapInteractionTargets()
{
    SelectedItem = -1;
    SelectedNpc = -1;
    SelectedCharacter = -1;
    SelectedOperate = -1;
    Attacking = -1;
    RepairEnable = 0;
}

void UpdateMapEntryHeight(CHARACTER* character, OBJECT* object)
{
    const int world = gMapManager.WorldActive;
    const float terrainHeight = RequestTerrainHeight(object->Position[0], object->Position[1]);
    if (world == -1 || character->Helper.Type != MODEL_HORN_OF_DINORANT || character->SafeZone)
    {
        object->Position[2] = terrainHeight;
        return;
    }

    constexpr float highMountHeight = 90.f;
    constexpr float regularMountHeight = 30.f;
    const float mountHeight = world == WD_8TARKAN || world == WD_10HEAVEN ? highMountHeight : regularMountHeight;
    object->Position[2] = terrainHeight + mountHeight;
}

void CloseCursedTempleOnMapExit(int targetMap)
{
    const int oldWorld = gMapManager.WorldActive;
    if (oldWorld < WD_45CURSEDTEMPLE_LV1 || oldWorld > WD_45CURSEDTEMPLE_LV6)
        return;
    if (targetMap >= WD_45CURSEDTEMPLE_LV1 && targetMap <= WD_45CURSEDTEMPLE_LV6)
        return;

    g_CursedTemple->ResetCursedTemple();
    g_pNewUISystem->Hide(SEASON3B::INTERFACE_CURSEDTEMPLE_GAMESYSTEM);
}

static void ApplyJoinedCharacterStats(const PRECEIVE_JOIN_MAP_SERVER_EXTENDED* Data)
{
    CharacterAttribute->Experience          = ntoh64(Data->CurrentExperience);
    CharacterAttribute->NextExperience      = ntoh64(Data->ExperienceForNextLevel);
    CharacterAttribute->LevelUpPoint        = Data->LevelUpPoint;
    CharacterAttribute->Strength            = Data->Strength;
    CharacterAttribute->Dexterity           = Data->Dexterity;
    CharacterAttribute->Vitality            = Data->Vitality;
    CharacterAttribute->Energy              = Data->Energy;
    CharacterAttribute->Charisma            = Data->Charisma;
    CharacterAttribute->Life                = Data->Life;
    CharacterAttribute->LifeMax             = Data->LifeMax;
    CharacterAttribute->Mana                = Data->Mana;
    CharacterAttribute->ManaMax             = Data->ManaMax;
    CharacterAttribute->SkillMana           = Data->SkillMana;
    CharacterAttribute->SkillManaMax        = Data->SkillManaMax;
    CharacterAttribute->Shield              = Data->Shield;
    CharacterAttribute->ShieldMax           = Data->ShieldMax;
    CharacterAttribute->AddPoint            = Data->AddPoint;
    CharacterAttribute->MaxAddPoint         = Data->MaxAddPoint;
    CharacterAttribute->wMinusPoint         = Data->wMinusPoint;
    CharacterAttribute->wMaxMinusPoint      = Data->wMaxMinusPoint;
    CharacterAttribute->InventoryExtensions = Data->InventoryExtensions;
    CharacterAttribute->Resets              = Data->Resets;
    CharacterAttribute->AttackSpeed         = Data->AttackSpeed;
    CharacterAttribute->MagicSpeed          = Data->MagicSpeed;
    CharacterAttribute->MaxAttackSpeed      = Data->MaxAttackSpeed;
    CharacterMachine->Gold                  = Data->Gold;
}

static void ActivateJoinedHero(CHARACTER* c, const PRECEIVE_JOIN_MAP_SERVER_EXTENDED* Data)
{
    OBJECT* o    = &c->Object;
    c->Class     = CharacterAttribute->Class;
    c->SkinIndex = gCharacterManager.GetSkinModelIndex(c->Class);
    c->Skin      = 0;
    c->PK        = Data->PK;
    c->CtlCode   = Data->CtlCode;

    o->Kind = KIND_PLAYER;
    SetCharacterClass(c);

    Hero = c;

    memset(c->ID, 0, sizeof c->ID);
    wcscpy(c->ID, CharacterAttribute->Name);

    for (auto& i : CharacterMachine->Equipment)
    {
        i.Type           = -1;
        i.Level          = 0;
        i.ExcellentFlags = 0;
    }

    CreateEffect(BITMAP_MAGIC + 2, o->Position, o->Angle, o->Light, 0, o);
    CurrentProtocolState = RECEIVE_JOIN_MAP_SERVER;

    LockInputStatus = false;
    Input::IME::CheckStatus(true, 0);

    LoadingWorld       = 30;
    MouseUpdateTime    = 0;
    MouseUpdateTimeMax = 6;

    CreatePetDarkSpirit_Now(Hero);

    CreateEffect(BITMAP_MAGIC + 2, o->Position, o->Angle, o->Light, 0, o);
    o->Alpha = 0.f;

    g_pNewUISystem->HideAll();

    ClearMapInteractionTargets();

    Hero->Movement = false;
    SetPlayerStop(Hero);
}

static void FinishJoinedMapUi()
{
    if (gMapManager.InBloodCastle() == false)
    {
        StopBuffer(SOUND_BLOODCASTLE, true);
    }

    StopChaosCastleAmbienceOutsideEvent();

    StopEmpireGuardianAmbienceOutsideEvent();

    g_pUIMapName->ShowMapName();

    CreateMyGensInfluenceGroundEffect();

    ShowMapWelcomeOutsideDoppelganger();

    if (gMapManager.WorldActive == WD_30BATTLECASTLE)
    {
        if (g_pSiegeWarfare)
            g_pSiegeWarfare->CreateMiniMapUI();
    }

    HideInactiveEventOverlays();

    // Initialize skill requirements cache on character login
    gSkillManager.InitializeSkillAttributeRequirementsCache();

    // The commands belong to the character which just entered, so forget the
    // ones of a previous character before asking for them again.
    GameLogic::Commands::Catalog().Reset();
    GameLogic::Commands::Catalog().RequestOnce();

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x03 [ReceiveJoinMapServer]");

    // First time entering the world on this install: run the onboarding once.
    if (!GameConfig::GetInstance().HasCompletedTutorial())
    {
        if (auto* help = g_pNewUISystem->GetUI_NewHelpWindow())
        {
            help->StartTutorial();
            g_pNewUISystem->Show(SEASON3B::INTERFACE_HELP);
        }
    }
}

BOOL ReceiveJoinMapServer(std::span<const BYTE> ReceiveBuffer)
{
    MouseLButton = false;
    HeroIndex    = rand() % MAX_CHARACTERS_CLIENT;
    CHARACTER* c = &CharactersClient[HeroIndex];

    CharacterAttribute->Ability        = 0;
    CharacterAttribute->AbilityTime[0] = 0;
    CharacterAttribute->AbilityTime[1] = 0;
    CharacterAttribute->AbilityTime[2] = 0;

    auto const Data = safe_cast<PRECEIVE_JOIN_MAP_SERVER_EXTENDED>(ReceiveBuffer, "PRECEIVE_JOIN_MAP_SERVER_EXTENDED");
    if (Data == nullptr)
    {
        assert(false);
        return false;
    }

    ApplyJoinedCharacterStats(Data);

    gMapManager.WorldActive = Data->Map;
    gMapManager.LoadWorld(gMapManager.WorldActive);

    if (gMapManager.WorldActive == WD_34CRYWOLF_1ST)
    {
        SocketClient->ToGameServer()->SendCrywolfInfoRequest();
    }

    matchEvent::CreateEventMatch(gMapManager.WorldActive);

    CreateCharacterPointer(c, MODEL_PLAYER, Data->PositionX, Data->PositionY, ((float)Data->Angle - 1.f) * 45.f);
    c->Key = HeroKey;

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x03 [ReceiveJoinMapServer] Key: %d Map: %d X: %d Y:%d", c->Key,
                          gMapManager.WorldActive, Data->PositionX, Data->PositionY);
    ActivateJoinedHero(c, Data);

    FinishJoinedMapUi();

    return (TRUE);
}

static void ApplyRevivalExperience(LPPRECEIVE_REVIVAL_EXTENDED Data)
{
    if (gCharacterManager.IsMasterExperienceActive(CharacterAttribute->Class, CharacterAttribute->Level) == true)
    {
        const auto lowerBound               = GetMasterLowerBound(Master_Level_Data.nMLevel);
        const auto upperBound               = Master_Level_Data.lNext_MasterLevel_Experince;
        const auto currentExperience        = Master_Level_Data.lMasterLevel_Experince;
        const auto rawRevivalExperience     = Data->CurrentExperience;
        const auto swappedRevivalExperience = ntoh64(Data->CurrentExperience);

        constexpr auto MaxSignedExperience = static_cast<uint64_t>((std::numeric_limits<int64_t>::max)());
        const bool rawConvertible     = rawRevivalExperience <= MaxSignedExperience;
        const bool swappedConvertible = swappedRevivalExperience <= MaxSignedExperience;
        const auto rawCandidate       = rawConvertible ? static_cast<int64_t>(rawRevivalExperience) : currentExperience;
        const auto swappedCandidate =
            swappedConvertible ? static_cast<int64_t>(swappedRevivalExperience) : currentExperience;

        const bool isRawPlausible = rawConvertible && (rawCandidate >= lowerBound && rawCandidate <= upperBound);
        const bool isSwappedPlausible =
            swappedConvertible && (swappedCandidate >= lowerBound && swappedCandidate <= upperBound);

        int64_t selectedExperience = currentExperience;
        if (isRawPlausible != isSwappedPlausible)
        {
            selectedExperience = isRawPlausible ? rawCandidate : swappedCandidate;
        }
        else if (isRawPlausible && isSwappedPlausible)
        {
            selectedExperience = rawCandidate;
        }

        Master_Level_Data.lMasterLevel_Experince = ClampToInterval(selectedExperience, lowerBound, upperBound);
    }
    else
    {
        const auto lowerBound               = GetNormalLowerBound(CharacterAttribute->Level);
        const auto upperBound               = CharacterAttribute->NextExperience;
        const auto currentExperience        = CharacterAttribute->Experience;
        const auto rawRevivalExperience     = Data->CurrentExperience;
        const auto swappedRevivalExperience = ntoh64(Data->CurrentExperience);

        const bool isRawPlausible = rawRevivalExperience >= lowerBound && rawRevivalExperience <= upperBound;
        const bool isSwappedPlausible =
            swappedRevivalExperience >= lowerBound && swappedRevivalExperience <= upperBound;

        uint64_t selectedExperience = currentExperience;
        if (isRawPlausible != isSwappedPlausible)
        {
            selectedExperience = isRawPlausible ? rawRevivalExperience : swappedRevivalExperience;
        }
        else if (isRawPlausible && isSwappedPlausible)
        {
            selectedExperience = rawRevivalExperience;
        }

        CharacterAttribute->Experience = ClampToInterval(selectedExperience, lowerBound, upperBound);
    }
}

static void MoveRevivedHeroToMap(LPPRECEIVE_REVIVAL_EXTENDED Data, CHARACTER* c, OBJECT* o)
{
    if (gMapManager.WorldActive != Data->Map)
    {
        int OldWorld = gMapManager.WorldActive;

        gMapManager.WorldActive = Data->Map;
        gMapManager.LoadWorld(gMapManager.WorldActive);

        if ((gMapManager.InChaosCastle(OldWorld) == true && OldWorld != gMapManager.WorldActive) ||
            gMapManager.InChaosCastle() == true)
        {
            SetCharacterClass(Hero);
        }

        StopChaosCastleAmbienceOutsideEvent();

        StopEmpireGuardianAmbienceOutsideEvent();

        UpdateMapEntryHeight(c, o);
    }
}

void ReceiveRevival(const BYTE* ReceiveBuffer)
{
    MouseLButton          = false;
    Hero->Object.Teleport = false;
    Hero->Object.Live     = false;
    auto Data             = (LPPRECEIVE_REVIVAL_EXTENDED)ReceiveBuffer;

    CharacterAttribute->Life      = Data->Life;
    CharacterAttribute->Mana      = Data->Mana;
    CharacterAttribute->Shield    = Data->Shield;
    CharacterAttribute->SkillMana = Data->SkillMana;

    ApplyRevivalExperience(Data);

    CharacterMachine->Gold = Data->Gold;
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* c   = &CharactersClient[i];
        c->Object.Live = false;
    }

    BYTE Temp      = Hero->PK;
    int  TempGuild = Hero->GuildMarkIndex;

    CHARACTER* c = &CharactersClient[HeroIndex];

    BYTE BackUpGuildStatus       = c->GuildStatus;
    BYTE BackUpGuildType         = c->GuildType;
    BYTE BackUpGuildRelationShip = c->GuildRelationShip;
    BYTE byBackupEtcPart         = c->EtcPart;

    CreateCharacterPointer(c, MODEL_PLAYER, Data->PositionX, Data->PositionY, ((float)Data->Angle - 1.f) * 45.f);
    c->Key               = HeroKey;
    c->GuildStatus       = BackUpGuildStatus;
    c->GuildType         = BackUpGuildType;
    c->GuildRelationShip = BackUpGuildRelationShip;
    c->EtcPart           = byBackupEtcPart;

    OBJECT* o         = &c->Object;
    c->Class          = CharacterAttribute->Class;
    c->Skin           = 0;
    c->PK             = Temp;
    o->Kind           = KIND_PLAYER;
    c->GuildMarkIndex = TempGuild;
    c->SafeZone       = true;
    SetCharacterClass(c);
    SetPlayerStop(c);
    CreateEffect(BITMAP_MAGIC + 2, o->Position, o->Angle, o->Light, 0, o);
    ClearItems();
    ClearCharacters(HeroKey);
    RemoveAllShopTitleExceptHero();

    CloseCursedTempleOnMapExit(Data->Map);

    MoveRevivedHeroToMap(Data, c, o);

    CreatePetDarkSpirit_Now(c);
    SummonLife = 0;
    GuildTeam(c);

    g_pUIMapName->ShowMapName();

    CreateMyGensInfluenceGroundEffect();

    HideInactiveEventOverlays();

    g_pNewUISystem->HideAll();

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x04 [ReceiveRevival]");
}

static bool ApplyCharacterSkillEntries(const PHEADER_MAGIC_LIST_COUNT* Data, std::span<const BYTE> packet)
{
    size_t Offset = sizeof(PHEADER_MAGIC_LIST_COUNT);
    const BYTE* raw = packet.data();
    const size_t total = packet.size();
    if (Data->Value == 0xFF)
    {
        if (Offset + sizeof(PRECEIVE_MAGIC_LIST) > total)
            return false;
        auto Data2 = reinterpret_cast<const PRECEIVE_MAGIC_LIST*>(raw + Offset);
        if (Data2->Index < MAX_SKILLS)
        {
            CharacterAttribute->Skill[Data2->Index]      = AT_SKILL_UNDEFINED;
            CharacterAttribute->SkillLevel[Data2->Index] = 0;
        }
    }
    else if (Data->Value == 0xFE)
    {
        if (Offset + sizeof(PRECEIVE_MAGIC_LIST) > total)
            return false;
        auto Data2 = reinterpret_cast<const PRECEIVE_MAGIC_LIST*>(raw + Offset);
        if (Data2->Index < MAX_SKILLS)
        {
            CharacterAttribute->Skill[Data2->Index]      = (ActionSkillType)Data2->Type;
            CharacterAttribute->SkillLevel[Data2->Index] = Data2->Level;
        }
    }
    else if (Data->ListType == 0x02)
    {
        for (int i = 0; i < Data->Value; ++i)
        {
            if (Offset + sizeof(PRECEIVE_MAGIC_LIST) > total)
                break;
            auto Data2 = reinterpret_cast<const PRECEIVE_MAGIC_LIST*>(raw + Offset);
            if (Data2->Index < MAX_SKILLS)
            {
                CharacterAttribute->Skill[Data2->Index]      = AT_SKILL_UNDEFINED;
                CharacterAttribute->SkillLevel[Data2->Index] = 0;
            }
            Offset += sizeof(PRECEIVE_MAGIC_LIST);
        }
    }
    else
    {
        if (Data->ListType == 0x00)
        {
            ZeroMemory(CharacterAttribute->Skill, MAX_SKILLS * sizeof(WORD));
            ZeroMemory(CharacterAttribute->SkillLevel, MAX_SKILLS * sizeof(BYTE));
        }
        for (int i = 0; i < Data->Value; i++)
        {
            if (Offset + sizeof(PRECEIVE_MAGIC_LIST) > total)
                break;
            auto Data2 = reinterpret_cast<const PRECEIVE_MAGIC_LIST*>(raw + Offset);
            if (Data2->Index < MAX_SKILLS)
            {
                CharacterAttribute->Skill[Data2->Index]      = (ActionSkillType)Data2->Type;
                CharacterAttribute->SkillLevel[Data2->Index] = Data2->Level;
            }
            Offset += sizeof(PRECEIVE_MAGIC_LIST);
        }

        if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK_LORD)
        {
            for (int i = 0; i < PET_CMD_END; ++i)
            {
                CharacterAttribute->Skill[AT_PET_COMMAND_DEFAULT + i] = (ActionSkillType)(AT_PET_COMMAND_DEFAULT + i);
            }
        }
    }
    return true;
}

static void RecountCharacterSkillList()
{
    CharacterAttribute->SkillNumber = 0;
    CharacterAttribute->SkillMasterNumber = 0;
    for (const auto skillType : CharacterAttribute->Skill)
    {
        if (skillType == 0)
            continue;

        ++CharacterAttribute->SkillNumber;
        if (skillType <= 0 || skillType >= MAX_SKILLS || SkillAttribute == nullptr)
            continue;

        if (SkillAttribute[skillType].SkillUseType == SKILL_USE_TYPE_MASTER)
            ++CharacterAttribute->SkillMasterNumber;
    }
}

static void RestoreSelectedCharacterSkill()
{
    int Master_Skill_Bool = -1;
    int Skill_Bool = -1;
    if (Hero->CurrentSkill < 0 || Hero->CurrentSkill >= MAX_SKILLS ||
        Hero->CurrentSkill >= CharacterAttribute->SkillNumber)
        Hero->CurrentSkill = 0;
    if (CharacterAttribute->SkillNumber == 1)
        Hero->CurrentSkill = 0;
    if (Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_SKILLS &&
        CharacterAttribute->Skill[Hero->CurrentSkill] == AT_SKILL_UNDEFINED)
        Hero->CurrentSkill = 0;
    auto Skill = AT_SKILL_UNDEFINED;

    for (int i = 0; i < MAX_SKILLS && Hero->CurrentSkill >= 0 && Hero->CurrentSkill < MAX_SKILLS; i++)
    {
        Skill = CharacterAttribute->Skill[Hero->CurrentSkill];
        if (Skill >= AT_SKILL_STUN && Skill <= AT_SKILL_REMOVAL_BUFF)
        {
            if (Hero->CurrentSkill + 1 < MAX_SKILLS)
                Hero->CurrentSkill++;
            else
                break;
        }
        else
            break;
    }

    for (int i = 0; i < MAX_SKILLS; i++)
    {
        Skill = CharacterAttribute->Skill[i];
        if (AT_SKILL_POWER_SLASH_STR == Skill || AT_SKILL_TRIPLE_SHOT_STR == Skill ||
            AT_SKILL_TRIPLE_SHOT_MASTERY == Skill)
        {
            Master_Skill_Bool = i;
        }
        if (AT_SKILL_POWER_SLASH == Skill || Skill == AT_SKILL_TRIPLE_SHOT)
        {
            Skill_Bool = i;
        }
    }

    if (Master_Skill_Bool > -1 && Skill_Bool > -1)
        CharacterAttribute->Skill[Skill_Bool] = AT_SKILL_UNDEFINED;
}

void ReceiveMagicList(std::span<const BYTE> ReceiveBuffer)
{
    if (ReceiveBuffer.size() < sizeof(PHEADER_MAGIC_LIST_COUNT) || !CharacterAttribute || !Hero)
        return;

    const auto data = reinterpret_cast<const PHEADER_MAGIC_LIST_COUNT*>(ReceiveBuffer.data());
    if (!ApplyCharacterSkillEntries(data, ReceiveBuffer))
        return;

    RecountCharacterSkillList();
    RestoreSelectedCharacterSkill();
    gSkillManager.InvalidateSkillAttributeRequirementsCache();
    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x11 [ReceiveMagicList]");
}

void Receive_Master_SetSkillList(std::span<const BYTE> ReceiveBuffer)
{
    if (ReceiveBuffer.size() < sizeof(PMSG_MASTER_SKILL_LIST_SEND) || Hero == nullptr || CharacterAttribute == nullptr)
        return;

    auto interface = CNewUISystem::GetInstance()->GetUI_NewMasterLevelInterface();
    if (interface == nullptr)
        return;

    auto lpMsg = reinterpret_cast<const PMSG_MASTER_SKILL_LIST_SEND*>(ReceiveBuffer.data());

    interface->SetMasterType(Hero->Class);
    interface->InitMasterSkillPoint();

    memset(CharacterAttribute->MasterSkillInfo, 0, sizeof(CharacterAttribute->MasterSkillInfo));

    const size_t maxEntries =
        (ReceiveBuffer.size() - sizeof(PMSG_MASTER_SKILL_LIST_SEND)) / sizeof(PMSG_MASTER_SKILL_LIST);
    const size_t entryCount = std::min<size_t>(lpMsg->count, maxEntries);

    for (size_t n = 0; n < entryCount; n++)
    {
        auto lpInfo = reinterpret_cast<const PMSG_MASTER_SKILL_LIST*>(
            ReceiveBuffer.data() + sizeof(PMSG_MASTER_SKILL_LIST_SEND) + (sizeof(PMSG_MASTER_SKILL_LIST) * n));
        interface->SetMasterSkillTreeInfo(lpInfo->SkillIndex, lpInfo->SkillLevel, lpInfo->MainValue, lpInfo->NextValue);
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x53 [Receive_Master_SetSkillList]");
}

void ReceiveMuHelperConfigurationData(std::span<const BYTE> ReceiveBuffer)
{
    auto pMuHelperData = safe_cast<PRECEIVE_MUHELPER_DATA>(ReceiveBuffer.subspan(4));
    if (pMuHelperData == nullptr)
    {
        assert(false);
        return;
    }

    MUHelper::ConfigData config;
    MUHelper::ConfigDataSerDe::Deserialize(*pMuHelperData, config);
    g_pNewUIMuHelper->LoadSavedConfig(config);

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0xAE [ReceiveMuHelperConfigurationData]");
}

void ReceiveMuHelperStatusUpdate(std::span<const BYTE> ReceiveBuffer)
{
    auto pMuHelperStatus = safe_cast<PRECEIVE_MUHELPER_STATUS>(ReceiveBuffer.subspan(4));
    if (pMuHelperStatus == nullptr)
    {
        assert(false);
        return;
    }

    if (pMuHelperStatus->Pause)
    {
        MUHelper::g_MuHelper.Stop();
    }
    else
    {
        MUHelper::g_MuHelper.Start();

        if (pMuHelperStatus->Money > 0 && pMuHelperStatus->ConsumeMoney)
        {
            MUHelper::g_MuHelper.AddCost(pMuHelperStatus->Money);
            int iTotalCost = MUHelper::g_MuHelper.GetTotalCost();

            wchar_t Text[100];
            mu_swprintf(Text, I18N::Game::DZenSHaveBeenSpentInImplementingOfficialMUHelper, iTotalCost);
            g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_SYSTEM_MESSAGE);
        }
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"0x51 [ReceiveMuHelperStatusUpdate]");
}

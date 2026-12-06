// 职责：连接会话、分派表与帧边界校验。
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

MASTER_LEVEL_VALUE Master_Level_Data;

//BYTE Version[SIZE_PROTOCOLVERSION] = {'1'+1, '0'+2, '4'+3, '0'+4, '5'+5};
//BYTE Serial[SIZE_PROTOCOLSERIAL+1] = {"TbYehR2hFUPBKgZj"};

BYTE        Version[SIZE_PROTOCOLVERSION]   = {'2', '0', '4', '0', '4'};
BYTE        Serial[SIZE_PROTOCOLSERIAL + 1] = {"k1Pk2jcET48mxL3b"};
Connection* SocketClient                    = nullptr;
bool        EnableSocket                    = false;

BOOL g_bGameServerConnected = FALSE;

MATCH_RESULT        g_wtMatchResult;
PMSG_MATCH_TIMEVIEW g_wtMatchTimeLeft;
int                 g_iGoalEffect = 0;


int HeroKey;
int CurrentProtocolState;

int DirTable[16] = {-1, -1, 0, -1, 1, -1, 1, 0, 1, 1, 0, 1, -1, 1, -1, 0};

wchar_t Password[MAX_USERNAME_SIZE + 1];
wchar_t QuestionID[MAX_USERNAME_SIZE + 1];
wchar_t Question[31];


void AddDebugText(const unsigned char* Buffer, int Size)
{
    if (Buffer == nullptr || Size <= 0)
        return;

    if (DebugTextCount < 0)
        DebugTextCount = 0;

    if (DebugTextCount > MAX_DEBUG_MAX - 1)
    {
        DebugTextCount = MAX_DEBUG_MAX - 1;
        for (int i = 1; i < MAX_DEBUG_MAX; i++)
        {
            const int copyLen = std::clamp(DebugTextLength[i], 0, 256);
            memcpy(DebugText[i - 1], DebugText[i], copyLen);
            DebugTextLength[i - 1] = copyLen;
        }
    }
    if (Size <= 256)
    {
        memcpy(DebugText[DebugTextCount], Buffer, Size);
        DebugTextLength[DebugTextCount] = Size;
        DebugTextCount++;
    }
}

// Forward declaration

static void ReportConnectionFailure()
{
    g_ErrorReport.Write(L"Failed to connect. ");
    g_ErrorReport.WriteCurrentTime();
    if (!ReconnectManager::Instance().IsActive())
    {
        CUIMng::Instance().PopUpMsgWin(MESSAGE_SERVER_LOST);
    }
}

BOOL CreateSocket(const wchar_t* IpAddr, unsigned short Port)
{
    DeleteSocket();
    BOOL bResult = TRUE;
    g_ConsoleDebug->Write(MCD_NORMAL, L"[Connect to Server] ip address = %ls, port = %d", IpAddr, Port);

    // todo: generally, it's a bad idea to assume a specific port number (range).
    const bool isEncrypted = Port > 0xADFF || Port < 0xAD00;
    SocketClient           = new Connection(IpAddr, Port, isEncrypted, Connection::GameInbox{});
    if (!SocketClient->IsConnected())
    {
        bResult = FALSE;
        delete SocketClient;
        SocketClient = nullptr;
        ReportConnectionFailure();
    }
    else if (isEncrypted)
    {
        g_bGameServerConnected = TRUE;
        // Remember the address we actually connected to so auto-reconnect can
        // probe it directly. Only cache game-server endpoints: a reconnect
        // re-runs the login/character/join sequence, which the connect server
        // can't answer. The connect server is the only unencrypted endpoint
        // (see the port heuristic above), so caching when isEncrypted captures
        // both the redirected game server (ReceiveServerConnect), a map-server
        // change, and a direct game-server connection (where ReceiveServerConnect
        // never runs), while skipping the connect server that would otherwise
        // poison the cache and break reconnection (issue #68).
        ReconnectManager::Instance().CacheServer(IpAddr, Port);
    }

    return bResult;
}

void DeleteSocket()
{
    // Returning to the connect server must stop game-only heartbeat packets.
    g_bGameServerConnected = FALSE;
    Network::Chronicle::Journal().Reset();
    if (Connection* conn = SocketClient)
    {
        SocketClient = nullptr;
        conn->Close();
        delete conn;
    }
}

int     LogIn                          = 0;
wchar_t LogInID[MAX_USERNAME_SIZE + 1] = {
    0,
};

bool First     = false;
int  FirstTime = 0;

bool LogOut = false;

wchar_t ChatWhisperID[MAX_USERNAME_SIZE + 1];

int MoveCount = 0;

int CurrentSkill = 0;

int BuyCost = 0;

int EnableUse =
    0;  // todo: get rid of this, it may cause the stuck client bug, so that players can't use items anymore.

int SendGetItem =
    -1;  // todo: get rid of this, it may cause the stuck client bug, so that players can't pick up anything anymore.
int SendDropItem =
    -1;  // todo: get rid of this, it may cause the stuck client bug, so that players can't drop anything anymore.

namespace
{
// Created only after the dispatch gate and minimum-payload check pass.
struct PacketDispatchContext
{
    const BYTE* bytes;
    std::span<const BYTE> view;
    int32_t size;
    BOOL encrypted;
    BOOL shortHeader;
    BYTE code;
};

static void ApplyLoginReply(BYTE result)
{
    switch (result)
    {
        case 0x20:
            CurrentProtocolState = RECEIVE_LOG_IN_SUCCESS;
            LogIn                = 2;
            CheckHack();
            break;
        case 0x00:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_PASSWORD);
            break;
        case 0x01:
            CurrentProtocolState = RECEIVE_LOG_IN_SUCCESS;
            LogIn                = 2;
            CheckHack();
            break;
        case 0x02:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_ID);
            break;
        case 0x03:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_ID_CONNECTED);
            break;
        case 0x04:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_SERVER_BUSY);
            break;
        case 0x05:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_ID_BLOCK);
            break;
        case 0x06:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_VERSION);
            g_ErrorReport.Write(L"Version dismatch. - Login\r\n");
            break;
        case 0x07:
        default:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_CONNECT);
            break;
        case 0x08:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_ERROR);
            break;
        case 0x09:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_NO_PAYMENT_INFO);
            break;
        case 0x0a:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_USER_TIME1);
            break;
        case 0x0b:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_USER_TIME2);
            break;
        case 0x0c:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_PC_TIME1);
            break;
        case 0x0d:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_PC_TIME2);
            break;
        case 0x11:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_ONLY_OVER_15);
            break;
        case 0x40:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_CHARGED_CHANNEL);
            break;
        case 0xc0:
        case 0xd0:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_POINT_DATE);
            break;
        case 0xc1:
        case 0xd1:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_POINT_HOUR);
            break;
        case 0xc2:
        case 0xd2:
            CUIMng::Instance().PopUpMsgWin(RECEIVE_LOG_IN_FAIL_INVALID_IP);
            break;
    }
}

static void DispatchAccountReply(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    const auto bEncrypted = packet.encrypted;
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    switch (Data->SubCode)
    {
        case 0x00:  //receive join server
            ReceiveJoinServer(ReceiveBuffer);
            break;
        case 0x01:  //receive log in
            //AddDebugText(ReceiveBuffer,Size);
            ApplyLoginReply(Data->Value);
            break;
        case 0x02:
            if (!ReceiveLogOut(ReceiveBuffer, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
        case 0x12:  //0x02 receive create account
            switch (Data->Value)
            {
                case 0x00:
                    CurrentProtocolState = RECEIVE_CREATE_ACCOUNT_FAIL_ID;
                    break;
                case 0x01:
                    CurrentProtocolState = RECEIVE_CREATE_ACCOUNT_SUCCESS;
                    break;
                case 0x02:
                    CurrentProtocolState = RECEIVE_CREATE_ACCOUNT_FAIL_RESIDENT;
                    break;
            }
            break;
        case 0x03:  //receive confirm password
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveConfirmPassword(ReceiveBuffer);
            break;
        case 0x04:  //receive confirm password
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveConfirmPassword2(received_span);
            break;
        case 0x05:  //receive change password
            ReceiveChangePassword(ReceiveBuffer);
            break;
    }
}

static void DispatchCharacterSelectionAndMap(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x00:  //receive characters list
            ReceiveCharacterListExtended(packet.view);
            break;
        case 0x01:  //receive create character
            ReceiveCreateCharacter(packet.bytes);
            break;
        case 0x02:  //receive delete character
            ReceiveDeleteCharacter(packet.bytes);
            break;
        case 0x03:  //receive join map server
            if (!ReceiveJoinMapServer(packet.view))
            {
                // safe_cast logged the size mismatch; reiterate the user-visible
                // symptom so the cause is obvious in the console.
                g_ConsoleDebug->Write(
                    MCD_ERROR,
                    L"[ReceiveJoinMapServer] dropped -- protocol state stays REQUEST_JOIN_MAP_SERVER, "
                    L"main render will not be enabled (loading screen will appear frozen).");
                //return ( FALSE);
            }
            break;
        case 0x04:  //receive revival
            ReceiveRevival(packet.bytes);
            break;
        case 0x10:  //receive inventory
            ReceiveInventoryExtended(packet.view);
            break;
        case 0x05:  //receive level up
            ReceiveLevelUp(packet.bytes, packet.size);
            break;
        case 0x06:  //receive Add Point
            if (packet.size >= sizeof(PRECEIVE_ADD_POINT_EXTENDED))
            {
                ReceiveAddPointExtended(packet.bytes);
            }
            else
            {
                ReceiveAddPoint(packet.bytes);
            }

            break;
    }
}

static void DispatchCharacterStatsAndEvents(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x07:  //receive damage
            ReceiveDamage(packet.bytes);
            break;
        case 0x08:
            ReceivePK(packet.bytes);
            break;
        case 0x11:
            ReceiveMagicList(packet.view);
            break;
        case 0x13:
            // not really in use in OpenMU
            ReceiveEquipment(packet.view);
            break;
        case 0x14:
            ReceiveModifyItemExtended(packet.view);
            break;
        case 0x20:
            ReceiveSummonLife(packet.bytes);
            break;
        case 0x22:
            ReceiveWTTimeLeft(packet.bytes);
            break;

        case 0x24:
            ReceiveWTMatchResult(packet.bytes);
            break;

        case 0x25:
            ReceiveWTBattleSoccerGoalIn(packet.bytes);
            break;
        case 0x23:
            ReceiveSoccerScore(packet.bytes);
            break;
    }
}

static void DispatchMasterProgressAndOptions(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x30:
            ReceiveOption(packet.bytes);
            break;
        case 0x32:
            ReceiveSetPointsExtended(packet.bytes);
            break;
        case 0x40:
            ReceiveServerCommand(packet.bytes);
            break;
        case 0x50:
            Receive_Master_Level_Exp(packet.bytes, packet.size);
            break;
        case 0x51:
            Receive_Master_LevelUp(packet.bytes, packet.size);
            break;
        case 0x52:
            Receive_Master_LevelGetSkill(packet.bytes);
            break;
        case 0x53:
            Receive_Master_SetSkillList(packet.view);
            break;
    }
}

static void DispatchCharacterState(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }

    g_ConsoleDebug->Write(MCD_RECEIVE, L"Recv [0xF3][0x%02x]", subcode);

    DispatchCharacterSelectionAndMap(packet, subcode);
    DispatchCharacterStatsAndEvents(packet, subcode);
    DispatchMasterProgressAndOptions(packet, subcode);
}

static void DispatchMapTransfer(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto Size = packet.size;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    switch (subcode)
    {
        case 0x06:
            ReceiveServerList(ReceiveBuffer, Size);
            break;
        case 0x03:
            ReceiveServerConnect(ReceiveBuffer);
            break;
        case 0x05:
            ReceiveServerConnectBusy(ReceiveBuffer);
            break;
    }
}

static void DispatchChatAndAnnouncements(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    switch (packet.code)
    {
        case 0x00:  //chat
            ReceiveChat(received_span);
            break;
        case 0x01:  //chat
            ReceiveChatKey(received_span);
            break;
        case 0x02:  //chat whisper
            ReceiveChatWhisper(received_span);
            break;
        case 0x03:
            ReceiveCheckSumRequest(ReceiveBuffer);
            break;
        case 0x0B:
            AddDebugText(ReceiveBuffer, Size);
            ReceiveEvent(ReceiveBuffer);
            break;
        case 0x0C:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveChatWhisperResult(ReceiveBuffer);
            break;
        case 0x0D:  //notice
            ReceiveNotice(received_span);
            break;
        case 0x0f:
            ReceiveWeather(ReceiveBuffer);
            break;
    }
}

static void DispatchViewportMovement(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    switch (packet.code)
    {
        case PACKET_MOVE:  //move character
            ReceiveMoveCharacter(received_span);
            break;
        case PACKET_POSITION:  //move position
            ReceiveMovePosition(ReceiveBuffer);
            break;
        case 0x12:  //create characters
            AddDebugText(ReceiveBuffer, Size);
            ReceiveCreatePlayerViewportExtended(received_span);
            break;
        case 0x13:  //create monsters
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveCreateMonsterViewport(received_span);
            break;
        case 0x1F:  //create monsters
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveCreateSummonViewport(received_span);
            break;
        case 0x45:  //create monsters
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveCreateTransformViewport(received_span);
            break;
        case 0x14:  //delete characters & monsters
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveDeleteCharacterViewport(received_span);
            break;
    }
}

static void DispatchItemsAndEquipment(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    switch (packet.code)
    {
        case 0x20:  //create item
            ReceiveCreateItemViewportExtended(received_span);
            break;
        case 0x2F:
            ReceiveCreateMoney(received_span);
            break;
        case 0x21:  //delete item
            ReceiveDeleteItemViewport(received_span);
            break;
        case 0x22:  //get item
            ReceiveGetItem(received_span);
            break;
        case 0x23:  //drop item
            ReceiveDropItem(ReceiveBuffer);
            break;
        case 0x24:  //equipment item
            AddDebugText(ReceiveBuffer, Size);
            ReceiveEquipmentItemExtended(received_span);
            break;
        case 0x25:  //change character
            ReceiveChangePlayer(received_span);
            break;
    }
}

static void DispatchCombat(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto Size = packet.size;
    const auto bEncrypted = packet.encrypted;
    switch (packet.code)
    {
        case PACKET_ATTACK:  //attack character
            ReceiveAttackDamageExtended(ReceiveBuffer, Size);
            break;
        case 0x18:  //action character
            ReceiveAction(ReceiveBuffer, Size);
            break;
        case 0x19:  //magic
            if (!ReceiveMagic(ReceiveBuffer, Size, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
        case 0x69:
            if (!ReceiveMonsterSkill(ReceiveBuffer, Size, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
        case 0x1A:  //magic
            ReceiveMagicPosition(ReceiveBuffer, Size);
            break;
        case 0x1E:  //magic
            if (!ReceiveMagicContinue(ReceiveBuffer, Size, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
        case 0x1B:  //magic
            ReceiveMagicFinish(ReceiveBuffer);
            break;
        case 0x07:  //setmagicstatus
            ReceiveSkillStatus(ReceiveBuffer);
            break;
        //case 0x16://die character(exp)
        //    if (!ReceiveDieExp(ReceiveBuffer, bEncrypted))
        //    {
        //        //return ( FALSE);
        //    }
        //    break;
    }
}

static void DispatchDeathAndCharacterVitals(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    const auto bEncrypted = packet.encrypted;
    switch (packet.code)
    {
        case 0x16:  //die character(exp)
            if (Size >= sizeof(PRECEIVE_EXP_EXTENDED))
            {
                ReceiveDieExpLarge(ReceiveBuffer, bEncrypted);
            }
            else
            {
                ReceiveDieExp(ReceiveBuffer, bEncrypted);
            }
            break;
        case 0x17:  //die character
            ReceiveDie(ReceiveBuffer, Size);
            break;
        case 0x2A:
            AddDebugText(ReceiveBuffer, Size);
            ReceiveDurability(ReceiveBuffer);
            break;
        case 0x26:
            ReceiveStatsExtended(received_span);
            break;
        case 0x28:
            ReceiveDeleteInventory(ReceiveBuffer);
            break;
        case 0x29:
            //AddDebugText(ReceiveBuffer,Size);
            if (!ReceiveHelperItem(ReceiveBuffer, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
        case 0x2c:
            ReceiveUseStateItem(ReceiveBuffer);
            break;
        case 0x30:
            if (!ReceiveTalk(ReceiveBuffer, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
    }
}

static void DispatchQuotesAndInventory(const PacketDispatchContext& packet)
{
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case Network::MerchantPrices::QuoteCache::PacketCode:
            if (received_span.size() > 4 && received_span[4] == 4)
            {
                if (Network::SoloSheet::HeroStats().Receive(received_span))
                    gSkillManager.InvalidateSkillAttributeRequirementsCache();
            }
            else if (received_span.size() > 4 && received_span[4] == 3)
                (void)Network::SoloSheet::Items().Receive(received_span);
            else if (received_span.size() > 4 && received_span[4] == 2)
            {
                if (Network::SoloSheet::Skills().Receive(received_span))
                    gSkillManager.InvalidateSkillAttributeRequirementsCache();
            }
            else if (received_span.size() > 4 && received_span[4] == Network::TravelQuotes::QuoteCache::Subtype)
                (void)Network::TravelQuotes::Cache().Receive(received_span);
            else
                Network::MerchantPrices::Cache().Receive(received_span);
            break;
    }
}

static void DispatchNpcCommerceAndTrade(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    const auto bEncrypted = packet.encrypted;
    switch (packet.code)
    {
        case 0x31:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeInventoryExtended(received_span);
            break;
        case 0x32:
            ReceiveBuyExtended(received_span);
            break;
        case 0x33:
            ReceiveSell(ReceiveBuffer);
            break;
        case 0x34:
            ReceiveRepair(ReceiveBuffer);
            break;
        case 0x36:
            if (!ReceiveTrade(ReceiveBuffer, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
        case 0x37:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeResult(ReceiveBuffer);
            break;
        case 0x38:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeYourInventoryDelete(ReceiveBuffer);
            break;
        case 0x39:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeYourInventoryExtended(received_span);
            break;
        case 0x3A:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeMyGold(ReceiveBuffer);
            break;
        case 0x3B:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeYourGold(ReceiveBuffer);
            break;
        case 0x3C:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeYourResult(ReceiveBuffer);
            break;
        case 0x3D:
            //AddDebugText(ReceiveBuffer,Size);
            ReceiveTradeExit(ReceiveBuffer);
            break;
        case 0x1C:
            AddDebugText(ReceiveBuffer, Size);
            if (!ReceiveTeleport(ReceiveBuffer, bEncrypted))
            {
                //return ( FALSE);
            }
            break;
    }
}

static void DispatchPartyAndDuel(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case 0x40:
            ReceiveParty(ReceiveBuffer);
            break;
        case 0x41:
            ReceivePartyResult(ReceiveBuffer);
            break;
        case 0x42:
            ReceivePartyList(received_span);
            break;
        case 0x43:
            ReceivePartyLeave(ReceiveBuffer);
            break;
        case 0x44:
            ReceivePartyInfo(received_span);
            break;
        case 0x46:
            ReceiveSetAttribute(received_span);
            break;
        case 0x47:
            ReceivePartyGetItem(ReceiveBuffer);
            break;
        case 0x48:
            ReceiveDisplayEffectViewport(ReceiveBuffer);
            break;
    }
}

static void DispatchGuildMembership(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case 0x50:
            ReceiveGuild(ReceiveBuffer);
            break;
        case 0x51:
            ReceiveGuildResult(ReceiveBuffer);
            break;
        case 0x52:
            ReceiveGuildList(received_span);
            break;
        case 0x53:
            ReceiveGuildLeave(ReceiveBuffer);
            break;
        case 0x54:
            ReceiveCreateGuildInterface(ReceiveBuffer);
            break;
        case 0x55:
            ReceiveCreateGuildMasterInterface(ReceiveBuffer);
            break;
        case 0x56:
            ReceiveCreateGuildResult(ReceiveBuffer);
            break;
        case 0x65:
            ReceiveGuildIDViewport(received_span);
            break;
        case 0x66:
            ReceiveGuildInfo(ReceiveBuffer);
            break;
        case 0x5D:
            ReceiveDeleteGuildViewport(ReceiveBuffer);
            break;
    }
}

static void DispatchGuildWarAndAlliances(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case 0x60:
            ReceiveDeclareWarResult(ReceiveBuffer);
            break;
        case 0x61:
            ReceiveDeclareWar(ReceiveBuffer);
            break;
        case 0x62:
            ReceiveGuildBeginWar(ReceiveBuffer);
            break;
        case 0x63:
            ReceiveGuildEndWar(ReceiveBuffer);
            break;
        case 0x64:
            ReceiveGuildWarScore(ReceiveBuffer);
            break;
        case 0xE1:
            ReceiveGuildAssign(ReceiveBuffer);
            break;
        case 0xE5:
            ReceiveGuildRelationShip(ReceiveBuffer);
            break;
        case 0xE6:
            ReceiveGuildRelationShipResult(ReceiveBuffer);
            break;
        case 0xEB: {
            auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
            switch (Data->SubCode)
            {
                case 0x01:
                    ReceiveBanUnionGuildResult(ReceiveBuffer);
                    break;
            }
        }
        break;
        case 0x67:
            ReceiveUnionViewportNotify(received_span);
            break;
        case 0xE9:
            ReceiveUnionList(received_span);
            break;
    }
}

static void DispatchGemStorageAndMix(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case 0xBC: {
            auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
            switch (Data->SubCode)
            {
                case 0x00:
                    ReceiveGemMixResult(ReceiveBuffer);
                    break;
                case 0x01:
                    ReceiveGemUnMixResult(ReceiveBuffer);
                    break;
            }
        }
        break;
        case 0x68:
            ReceivePreviewPort(received_span);
            break;

        case 0x71:
            ReceivePing(ReceiveBuffer);
            break;
        case 0x81:
            ReceiveStorageGold(ReceiveBuffer);
            break;
        case 0x82:
            ReceiveStorageExit(ReceiveBuffer);
            break;
        case 0x83:
            ReceiveStorageStatus(ReceiveBuffer);
            break;
        case 0x86:
            ReceiveMixExtended(received_span);
            break;
        case 0x87:
            ReceiveMixExit(ReceiveBuffer);
            break;
    }
}

static void DispatchEventsAndPet(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case 0x8E: {
            auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
            switch (Data->SubCode)
            {
                case 0x01:
                    ReceiveMoveMapChecksum(ReceiveBuffer);
                    break;
                case 0x03:
                    ReceiveRequestMoveMap(ReceiveBuffer);
                    break;
            }
        }
        break;
        case 0x90:
            ReceiveMoveToDevilSquareResult(ReceiveBuffer);
            break;
        case 0x91:
            ReceiveEventZoneOpenTime(ReceiveBuffer);
            break;
        case 0x92:
            ReceiveDevilSquareCountDown(ReceiveBuffer);
            break;
        case 0x93:
            ReceiveDevilSquareRank(received_span);
            break;
        case 0x9A:
            ReceiveMoveToEventMatchResult(ReceiveBuffer);
            break;
        case 0x9B:
            ReceiveMatchGameCommand(ReceiveBuffer);
            break;
    }
}

static void DispatchEventStatusAndPetCommands(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    switch (packet.code)
    {
        case 0x94:
            ReceiveEventChipInfomation(ReceiveBuffer);
            break;
        case 0x95:
            ReceiveEventChip(ReceiveBuffer);
            break;
        case 0x96:
            ReceiveMutoNumber(ReceiveBuffer);
            break;
        case 0x99:
            ReceiveServerImmigration(ReceiveBuffer);
            break;
        case 0x9D:
            ReceiveScratchResult(ReceiveBuffer);
            break;
        case 0x9E:
            ReceivePlaySoundEffect(ReceiveBuffer);
            break;
        case 0x9F:
            ReceiveEventCount(ReceiveBuffer);
            break;
        case 0xA0:
            ReceiveQuestHistory(ReceiveBuffer);
            break;
        case 0xA1:
            ReceiveQuestState(ReceiveBuffer);
            break;
        case 0xA2:
            ReceiveQuestResult(ReceiveBuffer);
            break;
        case 0xA3:
            ReceiveQuestPrize(ReceiveBuffer);
            break;
        case 0xA4:
            ReceiveQuestMonKillInfo(ReceiveBuffer);
            break;
    }
}

static void DispatchMasterAndQuest(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto Size = packet.size;
    const auto bIsC1C3 = packet.shortHeader;
    // The chat commands which are available to this player. It's only sent
    // by servers which know the request, so an unknown sub code is no error.
    const auto subcode = bIsC1C3 ? ReceiveBuffer[3] : ReceiveBuffer[4];
    if (subcode == 0x01)
    {
        GameLogic::Commands::Catalog().AddFromPacket(ReceiveBuffer, Size);
    }
    else
    {
        g_ConsoleDebug->Write(MCD_RECEIVE, L"Recv [0xF5][0x%02x] (unknown)", subcode);
    }
}

static void DispatchQuests(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto bIsC1C3 = packet.shortHeader;
    BYTE bySubcode;

    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        bySubcode = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        bySubcode = Data->SubCode;
    }

    switch (bySubcode)
    {
#ifdef ASG_ADD_TIME_LIMIT_QUEST
        case 0x00:
            ReceiveQuestLimitResult(ReceiveBuffer);
            break;
#endif  // ASG_ADD_TIME_LIMIT_QUEST
        case 0x03:
            ReceiveQuestByEtcEPList(received_span);
            break;
#ifdef ASG_ADD_TIME_LIMIT_QUEST
        case 0x04:
            ReceiveQuestByItemUseEP(received_span);
            break;
#endif  // ASG_ADD_TIME_LIMIT_QUEST
        case 0x0A:
            ReceiveQuestByNPCEPList(received_span);
            break;
        case 0x0B:
            ReceiveQuestQSSelSentence(ReceiveBuffer);
            break;
        case 0x0C:
            ReceiveQuestQSRequestReward(ReceiveBuffer);
            break;
        case 0x0D:
            ReceiveQuestCompleteResult(ReceiveBuffer);
            break;
        case 0x0F:
            ReceiveQuestGiveUp(ReceiveBuffer);
            break;
        case 0x1A:
            ReceiveProgressQuestList(received_span);
            break;
        case 0x1B:
            ReceiveProgressQuestRequestReward(ReceiveBuffer);
            break;
        case 0x20:
            ReceiveProgressQuestListReady(ReceiveBuffer);
            break;
    }
}

#ifdef ASG_ADD_GENS_SYSTEM
static void DispatchGensSystem(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto bIsC1C3 = packet.shortHeader;
    BYTE bySubcode;

    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        bySubcode = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        bySubcode = Data->SubCode;
    }

    switch (bySubcode)
    {
        case 0x02:
            ReceiveGensJoining(ReceiveBuffer);
            break;
        case 0x04:
            ReceiveGensSecession(ReceiveBuffer);
            break;
        case 0x07:
            ReceivePlayerGensInfluence(ReceiveBuffer);
            break;
        case 0x05:
            ReceiveOtherPlayerGensInfluenceViewport(received_span);
            break;
#ifdef PBG_ADD_GENSRANKING
        case 0x0A:
            ReceiveReward(ReceiveBuffer);
            break;
#endif  //PBG_ADD_GENSRANKING
    }
}
#endif  // ASG_ADD_GENS_SYSTEM

static void DispatchGensAndEvents(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto Size = packet.size;
    switch (packet.code)
    {
        case 0xF9: {
            auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
            switch (Data->SubCode)
            {
                case 0x01:
                    ReceiveNPCDlgUIStart(ReceiveBuffer);
                    break;
            }
        }
        break;

        case 0xA7:
            ReceivePetCommand(ReceiveBuffer);
            break;
        case 0xA8:
            ReceivePetAttack(ReceiveBuffer, Size);
            break;
        case 0xA9:
            ReceivePetInfo(ReceiveBuffer);
            break;
    }
}

static void DispatchPlayerShop(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    switch (Data->SubCode)
    {
        case 0x01:
            ReceiveDuelStart(ReceiveBuffer);
            break;
        case 0x02:
            ReceiveDuelRequest(ReceiveBuffer);
            break;
        case 0x03:
            ReceiveDuelEnd(ReceiveBuffer);
            break;
        case 0x04:
            ReceiveDuelScore(ReceiveBuffer);
            break;
        case 0x05:
            ReceiveDuelHP(ReceiveBuffer);
            break;
        case 0x06:
            ReceiveDuelChannelList(ReceiveBuffer);
            break;
        case 0x07:
            ReceiveDuelWatchRequestReply(ReceiveBuffer);
            break;
        case 0x08:
            ReceiveDuelWatcherJoin(ReceiveBuffer);
            break;
        case 0x09:
            ReceiveDuelWatchEnd(ReceiveBuffer);
            break;
        case 0x0A:
            ReceiveDuelWatcherQuit(ReceiveBuffer);
            break;
        case 0x0B:
            ReceiveDuelWatcherList(ReceiveBuffer);
            break;
        case 0x0C:
            ReceiveDuelResult(ReceiveBuffer);
            break;
        case 0x0D:
            ReceiveDuelRound(ReceiveBuffer);
            break;
    }
}

static void DispatchEnterEventAndExpansion(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
    switch (Data->SubCode)
    {
        case 0x02:
            ReceiveEnterEmpireGuardianEvent(ReceiveBuffer);
            break;

        case 0x04:
            ReceiveRemainTickEmpireGuardian(ReceiveBuffer);
            break;

        case 0x06:
            ReceiveResultEmpireGuardian(ReceiveBuffer);
            break;
    }
}

static void DispatchPersonalShop(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    switch (subcode)
    {
        case 0x00:
            ReceiveCreateShopTitleViewport(received_span);
            break;
        case 0x01:
            ReceiveSetPriceResult(ReceiveBuffer);
            break;
        case 0x02:
            ReceiveCreatePersonalShop(ReceiveBuffer);
            break;
        case 0x03:
            ReceiveDestroyPersonalShop(ReceiveBuffer);
            break;
        case 0x05:
            ReceivePersonalShopItemList(received_span);
            break;
        case 0x06:
            ReceivePurchaseItem(received_span);
            break;
        case 0x08:
            NotifySoldItem(ReceiveBuffer);
            break;
        case 0x10:
            ReceiveShopTitleChange(ReceiveBuffer);
            break;
        case 0x12:
            NotifyClosePersonalShop(ReceiveBuffer);
            break;
        case 0x13:
            ReceiveRefreshItemList(received_span);
            break;
    }
}

static void DispatchWorldEventInformation(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto bIsC1C3 = packet.shortHeader;
    switch (packet.code)
    {
        case 0xAF: {
            auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
            switch (Data->SubCode)
            {
                case 0x01:
                    ReceiveMoveToEventMatchResult2(ReceiveBuffer);
                    break;
            }
        }
        break;
        case 0xB1: {
            int subcode;
            if (bIsC1C3)
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            else
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            switch (subcode)
            {
                case 0x00:
                    ReceiveChangeMapServerInfo(ReceiveBuffer);
                    break;

                case 0x01:
                    ReceiveChangeMapServerResult(ReceiveBuffer);
                    break;
            }
        }
        break;
    }
}

static void DispatchCastleRegistrationAndTaxes(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x00:
            ReceiveBCStatus(packet.bytes);
            break;
        case 0x01:
            ReceiveBCReg(packet.bytes);
            break;
        case 0x02:
            ReceiveBCGiveUp(packet.bytes);
            break;
        case 0x03:
            ReceiveBCRegInfo(packet.bytes);
            break;
        case 0x04:
            ReceiveBCRegMark(packet.bytes);
            break;
        case 0x05:
            ReceiveBCNPCBuy(packet.bytes);
            break;
        case 0x06:
            ReceiveBCNPCRepair(packet.bytes);
            break;
        case 0x07:
            ReceiveBCNPCUpgrade(packet.bytes);
            break;
        case 0x08:
            ReceiveBCGetTaxInfo(packet.bytes);
            break;
        case 0x09:
            ReceiveBCChangeTaxRate(packet.bytes);
            break;
        case 0x10:
            ReceiveBCWithdraw(packet.bytes);
            break;
        case 0x1A:
            ReceiveTaxInfo(packet.bytes);
            break;
        case 0x1F:
            ReceiveHuntZoneEnter(packet.bytes);
            break;
    }
}

static void DispatchSiegeGatesAndState(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x11:
            ReceiveGateState(packet.bytes);
            break;

        case 0x12:
            ReceiveGateOperator(packet.bytes);
            break;

        case 0x13:
            ReceiveGateCurrentState(packet.bytes);
            break;

        case 0x14:
            ReceiveCrownSwitchState(packet.bytes);
            break;

        case 0x15:
            ReceiveCrownRegist(packet.bytes);
            break;

        case 0x16:
            ReceiveCrownState(packet.bytes);
            break;

        case 0x17:
            ReceiveBattleCastleStart(packet.bytes);
            break;

        case 0x18:
            ReceiveBattleCastleProcess(packet.bytes);
            break;
    }
}

static void DispatchSiegeRegimentsAndTimer(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x19:
            ReceiveBattleCastleRegiment(packet.bytes);
            break;

        case 0x20:
            ReceiveBattleCasleSwitchInfo(packet.bytes);
            break;

        case 0x1B:
            ReceiveMapInfoResult(packet.bytes);
            break;

        case 0x1D:
            ReceiveGuildCommand(packet.bytes);
            break;

        case 0x1E:
            ReceiveMatchTimer(packet.view);
            break;
    }
}

static void DispatchCastleAdministration(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    DispatchCastleRegistrationAndTaxes(packet, subcode);
    DispatchSiegeGatesAndState(packet, subcode);
    DispatchSiegeRegimentsAndTimer(packet, subcode);
}

static void DispatchCastleListsAndSiege(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto bIsC1C3 = packet.shortHeader;
    switch (packet.code)
    {
        case 0xB3:
            ReceiveBCNPCList(received_span);
            break;
        case 0xB4:
            ReceiveBCDeclareGuildList(received_span);
            break;
        case 0xB5:
            ReceiveBCGuildList(received_span);
            break;
        case 0xB6:
            ReceiveGuildMemberLocation(received_span);
            break;
        case 0xBB:
            ReceiveGuildNpcLocation(received_span);
            break;
        case 0xB7: {
            int subcode;
            if (bIsC1C3)
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            else
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            switch (subcode)
            {
                case 0x00:
                    ReceiveCatapultState(ReceiveBuffer);
                    break;

                case 0x01:
                    ReceiveCatapultFire(ReceiveBuffer);
                    break;

                case 0x02:
                    ReceiveCatapultFireToMe(ReceiveBuffer);
                    break;

                case 0x03:
                    //                ReceiveDamageFrmeCatapult ( ReceiveBuffer );
                    break;
            }
        }
        break;
    }
}

static void DispatchSiegeHuntAndTrial(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto Size = packet.size;
    const auto bIsC1C3 = packet.shortHeader;
    switch (packet.code)
    {
        case 0xB8: {
            int subcode;
            if (bIsC1C3)
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            else
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            switch (subcode)
            {
                case 0x01:
                    ReceiveKillCount(ReceiveBuffer);
                    break;

                case 0x02:
                    break;
            }
        }
        break;
        case 0xB9: {
            int subcode;
            if (bIsC1C3)
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            else
            {
                auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
                subcode   = Data->SubCode;
            }
            switch (subcode)
            {
                case 0x01:
                    ReceiveBuildTime(ReceiveBuffer);
                    break;

                case 0x02:
                    ReceiveCastleGuildMark(ReceiveBuffer);
                    break;

                case 0x03:
                    ReceiveCastleHuntZoneInfo(ReceiveBuffer);
                    break;

                case 0x05:
                    ReceiveCastleHuntZoneResult(ReceiveBuffer);
                    break;
            }
        }
        break;

        case 0xBA:
            ReceiveSkillCount(ReceiveBuffer, Size);
            break;
    }
}

static void DispatchTrialAndAreaEffects(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    switch (subcode)
    {
        case 0x00:
            ReceiveCrywolfInfo(ReceiveBuffer);
            break;
        case 0x02:
            ReceiveCrywolStateAltarfInfo(ReceiveBuffer);
            break;
        case 0x03:
            ReceiveCrywolfAltarContract(ReceiveBuffer);
            break;
        case 0x04:
            ReceiveCrywolfLifeTime(ReceiveBuffer);
            break;
        case 0x0C:
            ReceiveCrywolfTankerHit(ReceiveBuffer);
            break;
        case 0x05:
            ReceiveCrywolfBossMonsterInfo(ReceiveBuffer);
            break;
        case 0x07:
            ReceiveCrywolfPersonalRank(ReceiveBuffer);
            break;
        case 0x09:
            ReceiveCrywolfBenefitPlusChaosRate(ReceiveBuffer);
            break;
        case 0x08:
            ReceiveCrywolfHeroList(received_span);
            break;
    }
}

static void DispatchFriendAndMail(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case 0xC0:
            ReceiveFriendList(received_span);
            break;
        case 0xC1:
            ReceiveAddFriendResult(ReceiveBuffer);
            break;
        case 0xC2:
            ReceiveRequestAcceptAddFriend(ReceiveBuffer);
            break;
        case 0xC3:
            ReceiveDeleteFriendResult(ReceiveBuffer);
            break;
        case 0xC4:
            ReceiveFriendStateChange(ReceiveBuffer);
            break;
        case 0xC5:
            ReceiveLetterSendResult(ReceiveBuffer);
            break;
        case 0xC6:
            ReceiveLetter(ReceiveBuffer);
            break;
        case 0xC7:
            ReceiveLetterText(received_span, false);
            break;
        case 0xC8:
            ReceiveLetterDeleteResult(ReceiveBuffer);
            break;
        case 0xCA:
            ReceiveCreateChatRoomResult(ReceiveBuffer);
            break;
        case 0xCB:
            ReceiveChatRoomInviteResult(ReceiveBuffer);
            break;
        case 0x2D:
            ReceiveBuffState(ReceiveBuffer);
            break;
    }
}

static void DispatchKanturuAndRaklion(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    switch (subcode)
    {
        case 0x00:
            ReceiveKanturu3rdStateInfo(ReceiveBuffer);
            break;
        case 0x01:
            ReceiveKanturu3rdEnterBossMap(ReceiveBuffer);
            break;
        case 0x02:
            ReceiveKanturu3rdCurrentState(ReceiveBuffer);
            break;
        case 0x03:
            ReceiveKanturu3rdState(ReceiveBuffer);
            break;
        case 0x04:
            ReceiveKanturu3rdResult(ReceiveBuffer);
            break;
        case 0x05:
            ReceiveKanturu3rdTimer(ReceiveBuffer);
            break;
        case 0x06:
            RecevieKanturu3rdMayaSKill(ReceiveBuffer);
            break;
        case 0x07:
            RecevieKanturu3rdLeftUserandMonsterCount(ReceiveBuffer);
            break;
        case 0x10:
            ReceiveRaklionStateInfo(ReceiveBuffer);
            break;
        case 0x11:
            ReceiveRaklionCurrentState(ReceiveBuffer);
            break;
        case 0x12:
            RecevieRaklionStateChange(ReceiveBuffer);
            break;
        case 0x13:
            RecevieRaklionBattleResult(ReceiveBuffer);
            break;
        case 0x14:
            RecevieRaklionWideAreaAttack(ReceiveBuffer);
            break;
        case 0x15:
            RecevieRaklionUserMonsterCount(ReceiveBuffer);
            break;
    }
}

static void DispatchCursedTempleAndLuckyCoin(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x00:
            ReceiveCursedTempleEnterResult(packet.bytes);
            break;
        case 0x01:
            ReceiveCursedTempleInfo(packet.bytes);
            break;
        case 0x02:
            ReceiveCursedTempMagicResult(packet.bytes, packet.size);
            break;
        case 0x03:
            ReceiveCursedTempleEnterInfo(packet.bytes);
            break;
        case 0x04:
            ReceiveCursedTempleGameResult(packet.bytes);
            break;
        case 0x06:
            ReceiveCursedTempSkillPoint(packet.bytes);
            break;
        case 0x07:
            ReceiveCursedTempSkillEnd(packet.bytes);
            break;
        case 0x08:
            ReceiveCursedTempleHolyItemRelics(packet.bytes);
            break;
        case 0x09:
            ReceiveCursedTempleState(packet.bytes);
            break;
        case 0x0a:
            ReceiveChainMagic(packet.view);
            break;
        case 0x0B:
            ReceiveRegistedLuckyCoin(packet.bytes);
            break;
        case 0x0C:
            ReceiveRegistLuckyCoin(packet.bytes);
            break;
        case 0x0D:
            ReceiveRequestExChangeLuckyCoin(packet.bytes);
            break;
    }
}

static void DispatchDoppelgangerAndHelper(const PacketDispatchContext& packet, int subcode)
{
    switch (subcode)
    {
        case 0x0E:
            ReceiveEnterDoppelGangerEvent(packet.bytes);
            break;
        case 0x0F:
            ReceiveDoppelGangerMonsterPosition(packet.bytes);
            break;
        case 0x10:
            ReceiveDoppelGangerState(packet.bytes);
            break;
        case 0x11:
            ReceiveDoppelGangerIcewalkerState(packet.bytes);
            break;
        case 0x12:
            ReceiveDoppelGangerTimePartyState(packet.view);
            break;
        case 0x13:
            ReceiveDoppelGangerResult(packet.bytes);
            break;
        case 0x14:
            ReceiveDoppelGangerMonsterGoal(packet.bytes);
            break;
#ifdef PBG_ADD_SECRETBUFF
        case 0x15:
            ReceiveFatigueTime(packet.bytes);
            break;
#endif  //PBG_ADD_SECRETBUFF
#ifdef LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        case 0x20:
            ReceiveEquippingInventoryItem(packet.bytes);
            break;
#endif  //LJH_ADD_SYSTEM_OF_EQUIPPING_ITEM_FROM_INVENTORY
        case 0x51:
            ReceiveMuHelperStatusUpdate(packet.view);
            break;
    }
}

static void DispatchTempleDoppelgangerAndHelper(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode;
    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }

    DispatchCursedTempleAndLuckyCoin(packet, subcode);
    DispatchDoppelgangerAndHelper(packet, subcode);
}

static void DispatchCharacterCards(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto bIsC1C3 = packet.shortHeader;
    int subcode = 0;

    if (bIsC1C3)
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE)ReceiveBuffer;
        subcode   = Data->SubCode;
    }
    else
    {
        auto Data = (LPPHEADER_DEFAULT_SUBCODE_WORD)ReceiveBuffer;
        subcode   = Data->SubCode;
    }

    switch (subcode)
    {
        case 0x00:
            ReceiveCharacterCard_New(ReceiveBuffer);
            break;
    }
}

#ifdef KJH_PBG_ADD_INGAMESHOP_SYSTEM
static void DispatchCashShop(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    if (Network::SoloCashShop::HandlePacket(received_span))
        return;
    auto* Data = (PBMSG_HEADER2*)ReceiveBuffer;
    switch (Data->m_bySubCode)
    {
        case 0x01:
            ReceiveIGS_CashPoint(ReceiveBuffer);
            break;
        case 0x02:
            ReceiveIGS_ShopOpenResult(ReceiveBuffer);
            break;
        case 0x03:
            ReceiveIGS_BuyItem(ReceiveBuffer);
            break;
        case 0x04:
            ReceiveIGS_SendItemGift(ReceiveBuffer);
            break;
        case 0x06:
            ReceiveIGS_StorageItemListCount(ReceiveBuffer);
            break;
        case 0x07:
            ReceiveIGS_SendCashGift(ReceiveBuffer);
            break;
        case 0x08:
            ReceiveIGS_PossibleBuy(ReceiveBuffer);
            break;
        case 0x09:
            ReceiveIGS_LeftCountItem(ReceiveBuffer);
            break;
        case 0x0B:
            ReceiveIGS_UseStorageItem(ReceiveBuffer);
            break;
        case 0x0C:
            ReceiveIGS_UpdateScript(ReceiveBuffer);
            break;
        case 0x0D:
            ReceiveIGS_StorageItemList(ReceiveBuffer);
            break;
        case 0x0E:
            ReceiveIGS_StorageGiftItemList(ReceiveBuffer);
            break;
        case 0x13:
            ReceiveIGS_EventItemlistCnt(ReceiveBuffer);
            break;
        case 0x14:
            ReceiveIGS_EventItemlist(ReceiveBuffer);
            break;
        case 0x15:
            ReceiveIGS_UpdateBanner(ReceiveBuffer);
            break;
#ifdef KJH_ADD_PERIOD_ITEM_SYSTEM
        case 0x11:
            ReceivePeriodItemListCount(ReceiveBuffer);
            break;
        case 0x12:
            ReceivePeriodItemList(ReceiveBuffer);
            break;
#endif  // KJH_ADD_PERIOD_ITEM_SYSTEM
    }
}
#endif  // KJH_PBG_ADD_INGAMESHOP_SYSTEM

static void DispatchMonkAndHelperConfiguration(const PacketDispatchContext& packet)
{
    const auto ReceiveBuffer = packet.bytes;
    const auto received_span = packet.view;
    const auto Size = packet.size;
    const auto bEncrypted = packet.encrypted;
    switch (packet.code)
    {
        case 0x4A:
            ReceiveStraightAttack(ReceiveBuffer, Size, bEncrypted);
            break;
        case 0x4B:
            ReceiveDarkside(ReceiveBuffer);
            break;
        case 0xAE:
            // Received mu helper config from server
            ReceiveMuHelperConfigurationData(received_span);
            break;
    }
}

using PacketHandler = void (*)(const PacketDispatchContext&);
struct PacketRoute { BYTE code; PacketHandler handler; };

// One byte indexes the checked opcode directly; empty slots remain no-ops.
constexpr PacketRoute kPacketRoutes[] = {
    {0xF1, DispatchAccountReply},
    {0xF3, DispatchCharacterState},
    {0xF4, DispatchMapTransfer},
    {0x00, DispatchChatAndAnnouncements},
    {0x01, DispatchChatAndAnnouncements},
    {0x02, DispatchChatAndAnnouncements},
    {0x03, DispatchChatAndAnnouncements},
    {0x0B, DispatchChatAndAnnouncements},
    {0x0C, DispatchChatAndAnnouncements},
    {0x0D, DispatchChatAndAnnouncements},
    {0x0f, DispatchChatAndAnnouncements},
    {PACKET_MOVE, DispatchViewportMovement},
    {PACKET_POSITION, DispatchViewportMovement},
    {0x12, DispatchViewportMovement},
    {0x13, DispatchViewportMovement},
    {0x1F, DispatchViewportMovement},
    {0x45, DispatchViewportMovement},
    {0x14, DispatchViewportMovement},
    {0x20, DispatchItemsAndEquipment},
    {0x2F, DispatchItemsAndEquipment},
    {0x21, DispatchItemsAndEquipment},
    {0x22, DispatchItemsAndEquipment},
    {0x23, DispatchItemsAndEquipment},
    {0x24, DispatchItemsAndEquipment},
    {0x25, DispatchItemsAndEquipment},
    {PACKET_ATTACK, DispatchCombat},
    {0x18, DispatchCombat},
    {0x19, DispatchCombat},
    {0x69, DispatchCombat},
    {0x1A, DispatchCombat},
    {0x1E, DispatchCombat},
    {0x1B, DispatchCombat},
    {0x07, DispatchCombat},
    {0x16, DispatchDeathAndCharacterVitals},
    {0x17, DispatchDeathAndCharacterVitals},
    {0x2A, DispatchDeathAndCharacterVitals},
    {0x26, DispatchDeathAndCharacterVitals},
    {0x28, DispatchDeathAndCharacterVitals},
    {0x29, DispatchDeathAndCharacterVitals},
    {0x2c, DispatchDeathAndCharacterVitals},
    {0x30, DispatchDeathAndCharacterVitals},
    {Network::MerchantPrices::QuoteCache::PacketCode, DispatchQuotesAndInventory},
    {0x31, DispatchNpcCommerceAndTrade},
    {0x32, DispatchNpcCommerceAndTrade},
    {0x33, DispatchNpcCommerceAndTrade},
    {0x34, DispatchNpcCommerceAndTrade},
    {0x36, DispatchNpcCommerceAndTrade},
    {0x37, DispatchNpcCommerceAndTrade},
    {0x38, DispatchNpcCommerceAndTrade},
    {0x39, DispatchNpcCommerceAndTrade},
    {0x3A, DispatchNpcCommerceAndTrade},
    {0x3B, DispatchNpcCommerceAndTrade},
    {0x3C, DispatchNpcCommerceAndTrade},
    {0x3D, DispatchNpcCommerceAndTrade},
    {0x1C, DispatchNpcCommerceAndTrade},
    {0x40, DispatchPartyAndDuel},
    {0x41, DispatchPartyAndDuel},
    {0x42, DispatchPartyAndDuel},
    {0x43, DispatchPartyAndDuel},
    {0x44, DispatchPartyAndDuel},
    {0x46, DispatchPartyAndDuel},
    {0x47, DispatchPartyAndDuel},
    {0x48, DispatchPartyAndDuel},
    {0x50, DispatchGuildMembership},
    {0x51, DispatchGuildMembership},
    {0x52, DispatchGuildMembership},
    {0x53, DispatchGuildMembership},
    {0x54, DispatchGuildMembership},
    {0x55, DispatchGuildMembership},
    {0x56, DispatchGuildMembership},
    {0x65, DispatchGuildMembership},
    {0x66, DispatchGuildMembership},
    {0x5D, DispatchGuildMembership},
    {0x60, DispatchGuildWarAndAlliances},
    {0x61, DispatchGuildWarAndAlliances},
    {0x62, DispatchGuildWarAndAlliances},
    {0x63, DispatchGuildWarAndAlliances},
    {0x64, DispatchGuildWarAndAlliances},
    {0xE1, DispatchGuildWarAndAlliances},
    {0xE5, DispatchGuildWarAndAlliances},
    {0xE6, DispatchGuildWarAndAlliances},
    {0xEB, DispatchGuildWarAndAlliances},
    {0x67, DispatchGuildWarAndAlliances},
    {0xE9, DispatchGuildWarAndAlliances},
    {0xBC, DispatchGemStorageAndMix},
    {0x68, DispatchGemStorageAndMix},
    {0x71, DispatchGemStorageAndMix},
    {0x81, DispatchGemStorageAndMix},
    {0x82, DispatchGemStorageAndMix},
    {0x83, DispatchGemStorageAndMix},
    {0x86, DispatchGemStorageAndMix},
    {0x87, DispatchGemStorageAndMix},
    {0x8E, DispatchEventsAndPet},
    {0x90, DispatchEventsAndPet},
    {0x91, DispatchEventsAndPet},
    {0x92, DispatchEventsAndPet},
    {0x93, DispatchEventsAndPet},
    {0x9A, DispatchEventsAndPet},
    {0x9B, DispatchEventsAndPet},
    {0x94, DispatchEventStatusAndPetCommands},
    {0x95, DispatchEventStatusAndPetCommands},
    {0x96, DispatchEventStatusAndPetCommands},
    {0x99, DispatchEventStatusAndPetCommands},
    {0x9D, DispatchEventStatusAndPetCommands},
    {0x9E, DispatchEventStatusAndPetCommands},
    {0x9F, DispatchEventStatusAndPetCommands},
    {0xA0, DispatchEventStatusAndPetCommands},
    {0xA1, DispatchEventStatusAndPetCommands},
    {0xA2, DispatchEventStatusAndPetCommands},
    {0xA3, DispatchEventStatusAndPetCommands},
    {0xA4, DispatchEventStatusAndPetCommands},
    {0xF5, DispatchMasterAndQuest},
    {0xF6, DispatchQuests},
#ifdef ASG_ADD_GENS_SYSTEM
    {0xF8, DispatchGensSystem},
#endif
    {0xF9, DispatchGensAndEvents},
    {0xA7, DispatchGensAndEvents},
    {0xA8, DispatchGensAndEvents},
    {0xA9, DispatchGensAndEvents},
    {0xAA, DispatchPlayerShop},
    {0xF7, DispatchEnterEventAndExpansion},
    {0x3F, DispatchPersonalShop},
    {0xAF, DispatchWorldEventInformation},
    {0xB1, DispatchWorldEventInformation},
    {0xB2, DispatchCastleAdministration},
    {0xB3, DispatchCastleListsAndSiege},
    {0xB4, DispatchCastleListsAndSiege},
    {0xB5, DispatchCastleListsAndSiege},
    {0xB6, DispatchCastleListsAndSiege},
    {0xBB, DispatchCastleListsAndSiege},
    {0xB7, DispatchCastleListsAndSiege},
    {0xB8, DispatchSiegeHuntAndTrial},
    {0xB9, DispatchSiegeHuntAndTrial},
    {0xBA, DispatchSiegeHuntAndTrial},
    {0xBD, DispatchTrialAndAreaEffects},
    {0xC0, DispatchFriendAndMail},
    {0xC1, DispatchFriendAndMail},
    {0xC2, DispatchFriendAndMail},
    {0xC3, DispatchFriendAndMail},
    {0xC4, DispatchFriendAndMail},
    {0xC5, DispatchFriendAndMail},
    {0xC6, DispatchFriendAndMail},
    {0xC7, DispatchFriendAndMail},
    {0xC8, DispatchFriendAndMail},
    {0xCA, DispatchFriendAndMail},
    {0xCB, DispatchFriendAndMail},
    {0x2D, DispatchFriendAndMail},
    {0xD1, DispatchKanturuAndRaklion},
    {0xBF, DispatchTempleDoppelgangerAndHelper},
    {0xDE, DispatchCharacterCards},
#ifdef KJH_PBG_ADD_INGAMESHOP_SYSTEM
    {0xD2, DispatchCashShop},
#endif
    {0x4A, DispatchMonkAndHelperConfiguration},
    {0x4B, DispatchMonkAndHelperConfiguration},
    {0xAE, DispatchMonkAndHelperConfiguration},
};

consteval auto BuildPacketRoutes()
{
    std::array<PacketHandler, 256> handlers{};
    for (const auto& route : kPacketRoutes)
    {
        if (route.code == Network::Chronicle::Code || handlers[route.code])
            throw "duplicate game packet opcode";

        handlers[route.code] = route.handler;
    }
    return handlers;
}

constexpr auto kPacketHandlers = BuildPacketRoutes();

void DispatchCheckedPacket(const PacketDispatchContext& packet)
{
    const auto received_span = packet.view;
    switch (packet.code)
    {
        case Network::Chronicle::Code:
            (void)Network::Chronicle::Journal().Receive(received_span);
            break;
        default:
            if (const auto handler = kPacketHandlers[packet.code])
                handler(packet);
            break;
    }
}
}

static void ProcessPacket(const BYTE* ReceiveBuffer, int32_t Size)
{
    constexpr int MinimumC1PacketSize = 3;
    constexpr int MinimumC2PacketSize = 4;
    if (ReceiveBuffer == nullptr || Size < MinimumC1PacketSize)
    {
        g_ErrorReport.Write(L"Rejected a packet shorter than the minimum header size (%d bytes).\r\n", Size);
        return;
    }

    auto received_span = std::span<const BYTE>(ReceiveBuffer, Size);
    BYTE HeadCode      = 0;
    BOOL bEncrypted    = ReceiveBuffer[0] >= 0xC3;
    BOOL bIsC1C3       = ReceiveBuffer[0] % 2 == 1;
    if (bIsC1C3)  // C1 and C3
    {
        HeadCode = ReceiveBuffer[2];
    }
    else
    {
        if (Size < MinimumC2PacketSize)
        {
            g_ErrorReport.Write(L"Rejected a C2 packet shorter than the minimum header size (%d bytes).\r\n", Size);
            return;
        }

        HeadCode = ReceiveBuffer[3];
    }

    // Do not read a multiplexed subcode before the framing gate passes.
    if (!PacketDispatchPolicy::PassesDispatchGate(bIsC1C3, HeadCode, Size))
    {
        g_ErrorReport.Write(L"Rejected packet with HeadCode 0x%02X: size %d is less than required %d header bytes.\r\n",
                            HeadCode, Size, PacketDispatchPolicy::MinimumDispatchBytes(bIsC1C3, HeadCode));
        return;
    }

    BYTE SubCode = 0;
    if (PacketDispatchPolicy::IsMultiplexedHeadCode(HeadCode))
    {
        SubCode = bIsC1C3 ? ReceiveBuffer[3] : ReceiveBuffer[4];
    }

    const int expectedMinSize = PacketDispatchPolicy::ExpectedPacketMinSize(bIsC1C3, HeadCode, SubCode);
    if (Size < expectedMinSize)
    {
        g_ErrorReport.Write(
            L"Rejected truncated packet [HeadCode 0x%02X, SubCode 0x%02X]: "
            L"size %d is less than expected minimum structure size %d.\r\n",
            HeadCode, SubCode, Size, expectedMinSize);
        return;
    }
    const PacketDispatchContext packet{ReceiveBuffer, received_span, Size, bEncrypted, bIsC1C3, HeadCode};
    DispatchCheckedPacket(packet);
}

void ProcessPacketCallback(const BYTE* data, int32_t size)
{
    try
    {
        ProcessPacket(data, size);
    }
    catch (const std::exception&)
    {}
}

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
#include "PacketRoutes.h"
#include "PacketFrameView.h"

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

static void LoginOutcome(const PacketDispatchContext& p)
{
    ApplyLoginReply(p.bytes[4]);
}

static void AccountCreationOutcome(const PacketDispatchContext& p)
{
    switch (p.bytes[4])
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
}

static void MapJoinOutcome(const PacketDispatchContext& p)
{
    if (!ReceiveJoinMapServer(p.view))
    {
        g_ConsoleDebug->Write(
            MCD_ERROR,
            L"[ReceiveJoinMapServer] dropped -- protocol state stays REQUEST_JOIN_MAP_SERVER, "
            L"main render will not be enabled (loading screen will appear frozen).");
    }
}

static void AttributePointReply(const PacketDispatchContext& p)
{
    if (p.size >= sizeof(PRECEIVE_ADD_POINT_EXTENDED))
    {
        ReceiveAddPointExtended(p.bytes);
    }
    else
    {
        ReceiveAddPoint(p.bytes);
    }
}

static void DebugWorldEvent(const PacketDispatchContext& p)
{
    AddDebugText(p.bytes, p.size);
    ReceiveEvent(p.bytes);
}

static void DebugViewportPlayers(const PacketDispatchContext& p)
{
    AddDebugText(p.bytes, p.size);
    ReceiveCreatePlayerViewportExtended(p.view);
}

static void DebugEquipment(const PacketDispatchContext& p)
{
    AddDebugText(p.bytes, p.size);
    ReceiveEquipmentItemExtended(p.view);
}

static void DeathExperience(const PacketDispatchContext& p)
{
    if (p.size >= sizeof(PRECEIVE_EXP_EXTENDED))
    {
        ReceiveDieExpLarge(p.bytes, p.encrypted);
    }
    else
    {
        ReceiveDieExp(p.bytes, p.encrypted);
    }
}

static void DebugItemDurability(const PacketDispatchContext& p)
{
    AddDebugText(p.bytes, p.size);
    ReceiveDurability(p.bytes);
}

static void PricesAndCharacterSheets(const PacketDispatchContext& p)
{
    if (p.view.size() > 4 && p.view[4] == 4)
    {
        if (Network::SoloSheet::HeroStats().Receive(p.view))
            gSkillManager.InvalidateSkillAttributeRequirementsCache();
    }
    else if (p.view.size() > 4 && p.view[4] == 3)
        (void)Network::SoloSheet::Items().Receive(p.view);
    else if (p.view.size() > 4 && p.view[4] == 2)
    {
        if (Network::SoloSheet::Skills().Receive(p.view))
            gSkillManager.InvalidateSkillAttributeRequirementsCache();
    }
    else if (p.view.size() > 4 && p.view[4] == Network::TravelQuotes::QuoteCache::Subtype)
        (void)Network::TravelQuotes::Cache().Receive(p.view);
    else
        Network::MerchantPrices::Cache().Receive(p.view);
}

static void DebugTeleport(const PacketDispatchContext& p)
{
    AddDebugText(p.bytes, p.size);
    (void)ReceiveTeleport(p.bytes, p.encrypted);
}

static void ChatCommandCatalog(const PacketDispatchContext& p)
{
    GameLogic::Commands::Catalog().AddFromPacket(p.bytes, p.size);
}

static void LetterBody(const PacketDispatchContext& p)
{
    ReceiveLetterText(p.view, false);
}

using PacketHandler = void (*)(const PacketDispatchContext&);
namespace Routes = Network::Server::Routes;
static_assert(PACKET_MOVE == 0xD4 && PACKET_ATTACK == 0x11 && PACKET_POSITION == 0x15);
static_assert(Network::MerchantPrices::QuoteCache::PacketCode == 0xFA && Network::Chronicle::Code == 0xED);

// Bind the original handler signature without converting spans to unchecked raw buffers.
#define MU_CALL_Bytes(name, p) name(p.bytes)
#define MU_CALL_View(name, p) name(p.view)
#define MU_CALL_Size(name, p) name(p.bytes, p.size)
#define MU_CALL_Secret(name, p) name(p.bytes, p.encrypted)
#define MU_CALL_SizeSecret(name, p) name(p.bytes, p.size, p.encrypted)
#define MU_CALL_Custom(name, p) name(p)
#define MU_CALL_Noop(name, p) ((void)0)
#define MU_PACKET_ROUTE(head, sub, name, style) +[](const PacketDispatchContext& p) { (void)MU_CALL_##style(name, p); },
constexpr PacketHandler Handlers[] = {
    nullptr,
#include "PacketRoutes.def"
};
#undef MU_PACKET_ROUTE
#undef MU_CALL_Noop
#undef MU_CALL_Custom
#undef MU_CALL_SizeSecret
#undef MU_CALL_Secret
#undef MU_CALL_Size
#undef MU_CALL_View
#undef MU_CALL_Bytes
static_assert(std::size(Handlers) == static_cast<std::size_t>(Routes::Action::Count));

void DispatchCheckedPacket(const PacketDispatchContext& p, BYTE subcode)
{
    switch (p.code)
    {
        case Network::Chronicle::Code:
            (void)Network::Chronicle::Journal().Receive(p.view);
            return;
        case 0xF3:
            g_ConsoleDebug->Write(MCD_RECEIVE, L"Recv [0xF3][0x%02x]", subcode);
            break;
        case 0xF5:
            if (subcode != 1)
                g_ConsoleDebug->Write(MCD_RECEIVE, L"Recv [0xF5][0x%02x] (unknown)", subcode);
            break;
#ifdef KJH_PBG_ADD_INGAMESHOP_SYSTEM
        case 0xD2:
            if (Network::SoloCashShop::HandlePacket(p.view))
                return;
            break;
#endif
    }

    const auto legacySub = Routes::UsesShortLayout(p.code) ? p.bytes[3] : subcode;
    const auto slot = Routes::Resolve(p.code, subcode, legacySub);
    if (const auto handler = Handlers[static_cast<std::size_t>(slot)])
        handler(p);
}
}

static void ProcessPacket(const BYTE* ReceiveBuffer, int32_t Size)
{
    if (!ReceiveBuffer || Size < 0)
        return;
    const auto raw = std::span<const BYTE>(ReceiveBuffer, static_cast<std::size_t>(Size));
    const auto frame = Network::Server::InspectEnvelope(raw);
    if (frame.error != Network::Server::FrameError::None)
    {
        g_ErrorReport.Write(L"Rejected frame: reason=%u code=%02X sub=%02X delivered=%d minimum=%d.\\r\\n",
                            static_cast<unsigned>(frame.error), frame.head, frame.sub, Size, frame.minimum);
        return;
    }

    const PacketDispatchContext packet{frame.bytes.data(), frame.bytes, static_cast<int>(frame.bytes.size()),
                                       frame.encrypted, frame.shortHeader, frame.head};
    DispatchCheckedPacket(packet, frame.sub);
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

// Unit and regression tests for CSMServer handover lifecycle and StartGame hero ID propagation (OMU-10).
#include <doctest.h>

#include "Data/Translation/MultiLanguage.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Network/Server/CSMapServer.h"
#include "Network/Server/WSclient.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Globals required by CSMapServer.cpp
int                  LogIn                                  = 0;
wchar_t              LogInID[MAX_USERNAME_SIZE + 1]         = {};
int                  HeroKey                                = 0;
BYTE                 Version[SIZE_PROTOCOLVERSION]          = {1, 2, 3, 4, 5};
BYTE                 Serial[SIZE_PROTOCOLSERIAL + 1]        = {'S','E','R','I','A','L','0','1','2','3','4','5','6','7','8','9',0};
BOOL                 g_bGameServerConnected                 = FALSE;
Connection*          SocketClient                           = nullptr;
CHARACTER_ATTRIBUTE* CharacterAttribute                     = nullptr;

namespace
{
struct CapturedAuthPacket
{
    std::array<BYTE, MAX_USERNAME_SIZE>    accountXor3{};
    std::uint32_t                          accountLength{0};
    std::array<BYTE, MAX_USERNAME_SIZE>    characterNameXor3{};
    std::uint32_t                          characterNameLength{0};
    std::uint32_t                          authCode1{0};
    std::uint32_t                          authCode2{0};
    std::uint32_t                          authCode3{0};
    std::uint32_t                          authCode4{0};
    std::uint32_t                          tickCount{0};
    std::array<BYTE, SIZE_PROTOCOLVERSION> version{};
    std::uint32_t                          versionLength{0};
    std::array<BYTE, SIZE_PROTOCOLSERIAL>  serial{};
    std::uint32_t                          serialLength{0};
};

struct TestHarness
{
    int                              deleteSocketCalls{0};
    int                              saveOptionsCalls{0};
    int                              saveMacroCalls{0};
    int                              createSocketCalls{0};
    int                              clearCharactersCalls{0};
    int                              initGameCalls{0};
    BOOL                             createSocketResult{TRUE};
    std::wstring                     lastSocketIp;
    std::uint16_t                    lastSocketPort{0};
    std::vector<CapturedAuthPacket>  sentPackets;
    CHARACTER_ATTRIBUTE              attribute{};
    PacketFunctions_ClientToServer   gameServer{};
    Connection                       connection{};

    void Reset()
    {
        deleteSocketCalls    = 0;
        saveOptionsCalls     = 0;
        saveMacroCalls       = 0;
        createSocketCalls    = 0;
        clearCharactersCalls = 0;
        initGameCalls        = 0;
        createSocketResult   = TRUE;
        lastSocketIp.clear();
        lastSocketPort = 0;
        sentPackets.clear();
        attribute             = {};
        connection.gameServer = &gameServer;
        SocketClient          = &connection;
        CharacterAttribute    = &attribute;
        LogIn                 = 1;
        g_bGameServerConnected = FALSE;
        g_csMapServer.Init();
    }
};

TestHarness g_harness;

MServerInfo MakeServerInfo(const char* ip, std::uint16_t port, std::uint16_t code, std::int32_t c1, std::int32_t c2,
                           std::int32_t c3, std::int32_t c4)
{
    MServerInfo info{};
    const std::size_t len = std::min<std::size_t>(std::strlen(ip), info.m_szMapSvrIpAddress.size() - 1);
    std::memcpy(info.m_szMapSvrIpAddress.data(), ip, len);
    info.m_wMapSvrPort    = port;
    info.m_wMapSvrCode    = code;
    info.m_iJoinAuthCode1 = c1;
    info.m_iJoinAuthCode2 = c2;
    info.m_iJoinAuthCode3 = c3;
    info.m_iJoinAuthCode4 = c4;
    return info;
}

std::string DecodeBuxField(const std::array<BYTE, MAX_USERNAME_SIZE>& encrypted)
{
    std::array<BYTE, MAX_USERNAME_SIZE> plain = encrypted;
    BuxConvert(plain.data(), MAX_USERNAME_SIZE);
    std::size_t length = 0;
    while (length < MAX_USERNAME_SIZE && plain[length] != 0)
    {
        ++length;
    }
    return std::string(reinterpret_cast<const char*>(plain.data()), length);
}

void CopyWideName(wchar_t* dest, std::size_t capacity, const wchar_t* src)
{
    if (capacity == 0)
    {
        return;
    }
    const std::size_t len = std::min<std::size_t>(std::wcslen(src), capacity - 1);
    std::wmemcpy(dest, src, len);
    dest[len] = L'\0';
}
}  // namespace

std::int32_t CMultiLanguage::ConvertFromUtf8Buffer(wchar_t* target, std::size_t targetCapacity, const char* source,
                                                   int maxSourceLength)
{
    if (target == nullptr || targetCapacity == 0)
    {
        return 0;
    }
    if (source == nullptr || maxSourceLength == 0)
    {
        target[0] = L'\0';
        return 0;
    }

    std::size_t written = 0;
    for (int i = 0; i < maxSourceLength && source[i] != '\0' && written + 1 < targetCapacity; ++i)
    {
        target[written++] = static_cast<wchar_t>(static_cast<unsigned char>(source[i]));
    }
    target[written] = L'\0';
    return static_cast<std::int32_t>(written);
}

std::int32_t CMultiLanguage::ConvertToUtf8(char* target, const wchar_t* source, int maxSourceLength)
{
    if (target == nullptr || source == nullptr)
    {
        return 0;
    }

    std::string utf8;
    for (const wchar_t* p = source; *p != L'\0'; ++p)
    {
        const auto cp = static_cast<std::uint32_t>(*p);
        if (cp <= 0x7Fu)
        {
            utf8.push_back(static_cast<char>(cp));
        }
        else if (cp <= 0x7FFu)
        {
            utf8.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            utf8.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
        else
        {
            utf8.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
            utf8.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            utf8.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    const std::size_t limit = (maxSourceLength > 0) ? static_cast<std::size_t>(maxSourceLength - 1) : utf8.size();
    const std::size_t count = std::min<std::size_t>(utf8.size(), limit);
    if (count > 0)
    {
        std::memcpy(target, utf8.data(), count);
    }
    target[count] = '\0';
    return static_cast<std::int32_t>(count);
}

void PacketFunctions_ClientToServer::SendServerChangeAuthentication(
    const BYTE* accountXor3, std::uint32_t accountXor3ByteLength, const BYTE* characterNameXor3,
    std::uint32_t characterNameXor3ByteLength, std::uint32_t authCode1, std::uint32_t authCode2,
    std::uint32_t authCode3, std::uint32_t authCode4, std::uint32_t tickCount, const BYTE* clientVersion,
    std::uint32_t clientVersionByteLength, const BYTE* clientSerial, std::uint32_t clientSerialByteLength)
{
    CapturedAuthPacket packet{};
    packet.accountLength       = accountXor3ByteLength;
    packet.characterNameLength = characterNameXor3ByteLength;
    packet.authCode1           = authCode1;
    packet.authCode2           = authCode2;
    packet.authCode3           = authCode3;
    packet.authCode4           = authCode4;
    packet.tickCount           = tickCount;
    packet.versionLength       = clientVersionByteLength;
    packet.serialLength        = clientSerialByteLength;

    std::memcpy(packet.accountXor3.data(), accountXor3,
                std::min<std::size_t>(accountXor3ByteLength, packet.accountXor3.size()));
    std::memcpy(packet.characterNameXor3.data(), characterNameXor3,
                std::min<std::size_t>(characterNameXor3ByteLength, packet.characterNameXor3.size()));
    std::memcpy(packet.version.data(), clientVersion,
                std::min<std::size_t>(clientVersionByteLength, packet.version.size()));
    std::memcpy(packet.serial.data(), clientSerial,
                std::min<std::size_t>(clientSerialByteLength, packet.serial.size()));

    g_harness.sentPackets.push_back(packet);
}

void DeleteSocket()
{
    ++g_harness.deleteSocketCalls;
}

BOOL CreateSocket(const wchar_t* ipAddress, std::uint16_t port)
{
    ++g_harness.createSocketCalls;
    g_harness.lastSocketIp   = (ipAddress != nullptr) ? ipAddress : L"";
    g_harness.lastSocketPort = port;
    return g_harness.createSocketResult;
}

void ClearCharacters(int)
{
    ++g_harness.clearCharactersCalls;
}

void InitGame()
{
    ++g_harness.initGameCalls;
}

void SaveOptions()
{
    ++g_harness.saveOptionsCalls;
}

void SaveMacro(const wchar_t*)
{
    ++g_harness.saveMacroCalls;
}

TEST_CASE("Reconnect Init plus StartGame hero propagation preserves map-server auth wire payload")
{
    g_harness.Reset();

    // Simulate disconnect teardown clearing hero ID, followed by StartGame populating it.
    g_csMapServer.SetHeroID(L"OldHero");
    g_csMapServer.Init();
    CHECK(g_csMapServer.GetHeroID().empty());

    CopyWideName(CharacterAttribute->Name, MAX_USERNAME_SIZE + 1, L"DarkKnight");
    g_csMapServer.SetHeroID(CharacterAttribute->Name);
    CHECK(g_csMapServer.GetHeroID() == L"DarkKnight");

    const MServerInfo info = MakeServerInfo("10.0.0.19", 55919, 19, 101, 202, 303, 404);
    g_csMapServer.ConnectChangeMapServer(info);
    CHECK(g_harness.deleteSocketCalls == 1);
    CHECK(g_harness.createSocketCalls == 1);
    CHECK(g_harness.lastSocketIp == L"10.0.0.19");
    CHECK(g_harness.lastSocketPort == 55919);
    CHECK(g_bGameServerConnected == TRUE);
    CHECK(g_csMapServer.HasServerInfo());

    g_csMapServer.SendChangeMapServer();
    REQUIRE(g_harness.sentPackets.size() == 1);

    const auto& packet = g_harness.sentPackets.front();
    CHECK(packet.accountLength == MAX_USERNAME_SIZE);
    CHECK(packet.characterNameLength == MAX_USERNAME_SIZE);
    CHECK(DecodeBuxField(packet.accountXor3).empty());
    CHECK(DecodeBuxField(packet.characterNameXor3) == "DarkKnight");
    CHECK(packet.authCode1 == 101u);
    CHECK(packet.authCode2 == 202u);
    CHECK(packet.authCode3 == 303u);
    CHECK(packet.authCode4 == 404u);
    CHECK(packet.versionLength == SIZE_PROTOCOLVERSION);
    CHECK(std::memcmp(packet.version.data(), Version, SIZE_PROTOCOLVERSION) == 0);
    CHECK(packet.serialLength == SIZE_PROTOCOLSERIAL);
    CHECK(std::memcmp(packet.serial.data(), Serial, SIZE_PROTOCOLSERIAL) == 0);
    CHECK(g_harness.clearCharactersCalls == 1);
    CHECK(g_harness.initGameCalls == 1);
}

TEST_CASE("SendChangeMapServer consumes one-time auth codes while preserving hero ID for later transfers")
{
    g_harness.Reset();
    g_csMapServer.SetHeroID(L"ElfRanger");

    const MServerInfo first = MakeServerInfo("127.0.0.1", 55901, 1, 11, 22, 33, 44);
    g_csMapServer.ConnectChangeMapServer(first);
    g_csMapServer.SendChangeMapServer();

    REQUIRE(g_harness.sentPackets.size() == 1);
    CHECK_FALSE(g_csMapServer.HasServerInfo());
    CHECK(g_csMapServer.GetServerPort() == 0);
    CHECK(g_csMapServer.GetServerCode() == 0);

    MServerInfo queried{};
    g_csMapServer.GetServerInfo(queried);
    CHECK(queried.m_wMapSvrPort == 0);
    CHECK(queried.m_iJoinAuthCode1 == 0);

    // A second call must not replay one-time tokens or wipe game state.
    g_csMapServer.SendChangeMapServer();
    CHECK(g_harness.sentPackets.size() == 1);
    CHECK(g_harness.clearCharactersCalls == 1);
    CHECK(g_harness.initGameCalls == 1);

    // Hero ID remains intact for a subsequent legitimate map transfer.
    const MServerInfo second = MakeServerInfo("127.0.0.2", 55902, 2, 55, 66, 77, 88);
    g_csMapServer.ConnectChangeMapServer(second);
    g_csMapServer.SendChangeMapServer();
    REQUIRE(g_harness.sentPackets.size() == 2);
    CHECK(DecodeBuxField(g_harness.sentPackets[1].characterNameXor3) == "ElfRanger");
    CHECK(g_harness.sentPackets[1].authCode1 == 55u);
}

TEST_CASE("SendChangeMapServer falls back to CharacterAttribute Name or aborts cleanly when empty")
{
    g_harness.Reset();
    CopyWideName(CharacterAttribute->Name, MAX_USERNAME_SIZE + 1, L"SoulMaster");

    const MServerInfo info = MakeServerInfo("127.0.0.1", 55905, 5, 1, 2, 3, 4);
    g_csMapServer.ConnectChangeMapServer(info);
    g_csMapServer.SendChangeMapServer();
    REQUIRE(g_harness.sentPackets.size() == 1);
    CHECK(DecodeBuxField(g_harness.sentPackets[0].characterNameXor3) == "SoulMaster");

    // When both m_heroId and CharacterAttribute->Name are empty, abort and clear stale server info.
    g_harness.Reset();
    g_csMapServer.ConnectChangeMapServer(info);
    CHECK(g_csMapServer.HasServerInfo());
    g_csMapServer.SendChangeMapServer();
    CHECK(g_harness.sentPackets.empty());
    CHECK(g_harness.clearCharactersCalls == 0);
    CHECK(g_harness.initGameCalls == 0);
    CHECK_FALSE(g_csMapServer.HasServerInfo());
}

TEST_CASE("ConnectChangeMapServer clears server info when CreateSocket fails or LogIn is zero")
{
    g_harness.Reset();
    g_harness.createSocketResult = FALSE;

    const MServerInfo info = MakeServerInfo("192.0.2.10", 55910, 10, 9, 8, 7, 6);
    g_csMapServer.SetHeroID(L"Blade");
    g_csMapServer.ConnectChangeMapServer(info);

    CHECK(g_bGameServerConnected == FALSE);
    CHECK_FALSE(g_csMapServer.HasServerInfo());
    CHECK(g_csMapServer.GetServerPort() == 0);
    CHECK(g_csMapServer.GetServerCode() == 0);

    g_csMapServer.SendChangeMapServer();
    CHECK(g_harness.sentPackets.empty());

    // Logged-out call must not cache stale server info or open sockets.
    g_harness.Reset();
    LogIn = 0;
    g_csMapServer.ConnectChangeMapServer(info);
    CHECK(g_harness.createSocketCalls == 0);
    CHECK_FALSE(g_csMapServer.HasServerInfo());
}

TEST_CASE("SendChangeMapServer safely guards null SocketClient and null ToGameServer")
{
    g_harness.Reset();
    g_csMapServer.SetHeroID(L"Summoner");
    const MServerInfo info = MakeServerInfo("127.0.0.1", 55911, 11, 1, 2, 3, 4);

    // Null SocketClient
    g_csMapServer.ConnectChangeMapServer(info);
    SocketClient = nullptr;
    g_csMapServer.SendChangeMapServer();
    CHECK(g_harness.sentPackets.empty());
    CHECK(g_harness.clearCharactersCalls == 0);
    CHECK(g_harness.initGameCalls == 0);
    CHECK_FALSE(g_csMapServer.HasServerInfo());

    // Non-null SocketClient with null ToGameServer()
    g_harness.Reset();
    g_csMapServer.SetHeroID(L"Summoner");
    g_csMapServer.ConnectChangeMapServer(info);
    g_harness.connection.gameServer = nullptr;
    g_csMapServer.SendChangeMapServer();
    CHECK(g_harness.sentPackets.empty());
    CHECK(g_harness.clearCharactersCalls == 0);
    CHECK(g_harness.initGameCalls == 0);
    CHECK_FALSE(g_csMapServer.HasServerInfo());
}

TEST_CASE("ConnectChangeMapServer does not sleep on the main thread")
{
    g_harness.Reset();
    const MServerInfo info = MakeServerInfo("127.0.0.1", 55912, 12, 1, 2, 3, 4);

    constexpr int kIterations = 50;
    const auto    start       = std::chrono::steady_clock::now();
    for (int i = 0; i < kIterations; ++i)
    {
        g_csMapServer.ConnectChangeMapServer(info);
    }
    const auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();

    // With the legacy 20ms sleep, 50 calls would take >= 1000ms.
    CHECK(elapsedMs < 200);
}

#ifdef MU_CHARACTER_SCENE_CPP_PATH
TEST_CASE("CharacterScene sets hero ID in StartGame rather than RenderSelectedCharacterEffects")
{
    std::ifstream input(MU_CHARACTER_SCENE_CPP_PATH);
    REQUIRE(input.is_open());
    std::ostringstream buffer;
    buffer << input.rdbuf();
    const std::string source = buffer.str();

    const std::size_t startGamePos = source.find("void StartGame()");
    const std::size_t createPos    = source.find("void CreateCharacterScene()");
    REQUIRE(startGamePos != std::string::npos);
    REQUIRE(createPos != std::string::npos);
    const std::string startGameBody = source.substr(startGamePos, createPos - startGamePos);
    CHECK(startGameBody.find("g_csMapServer.SetHeroID(CharactersClient[SelectedHero].ID);") != std::string::npos);

    const std::size_t renderPos   = source.find("static void RenderSelectedCharacterEffects()");
    const std::size_t renderUiPos = source.find("static void RenderCharacterSceneUI()");
    REQUIRE(renderPos != std::string::npos);
    REQUIRE(renderUiPos != std::string::npos);
    const std::string renderBody = source.substr(renderPos, renderUiPos - renderPos);
    CHECK(renderBody.find("SetHeroID") == std::string::npos);
}
#endif

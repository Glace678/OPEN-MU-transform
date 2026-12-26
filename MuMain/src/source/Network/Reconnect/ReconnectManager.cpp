// 在掉线后按探测、登录、选角、进图的顺序恢复会话。
// Update 在场景更新阶段推进，窗口输入只设置取消意图。
// 探测期间可能仍在绘制旧世界，拆除必须发生在帧间。
// 等待时间来自 WorldTime，统一以毫秒计；倒计时向上取整为秒。
// 重连步骤仍以实际服务端状态应答为准。
#include "stdafx.h"
#include "ReconnectManager.h"
#include "ReconnectRetryTransition.h"

#include "Core/Platform/WinSock.h"  // GetAddrInfoW + BSD-socket shims for the reachability probe

#include <cmath>
#include <cwchar>
#ifndef _WIN32
#include <poll.h>
#endif

#include "Network/Server/WSclient.h"     // SocketClient, CreateSocket, DeleteSocket,
                                         // ResetClientToLoginScene, protocol states
#include "Scenes/SceneCore.h"            // SceneFlag
#include "Scenes/SceneCommon.h"          // SelectedHero, MAX_CHARACTERS_PER_ACCOUNT
#include "Scenes/CharacterScene.h"       // StartGame
#include "Engine/Object/ZzzCharacter.h"  // CharactersClient
#include "UI/Legacy/UIMng.h"             // CUIMng, m_LoginWin
#include "MUHelper/MuHelper.h"           // MUHelper::g_MuHelper

// Timing (milliseconds). WorldTime is the wall-clock ms timer the rest of the
// client uses for timeouts (see ZzzAI.cpp).
namespace
{
constexpr double PROBE_INTERVAL_MS  = 5000.0;   // gap between reachability probes
constexpr double PROBE_TIMEOUT_MS   = 2000.0;   // allow a probe this long to connect
constexpr double CONNECT_TIMEOUT_MS = 10000.0;  // wait for the server hello
constexpr double LOGIN_TIMEOUT_MS   = 10000.0;  // login -> character list
constexpr double RETRY_INTERVAL_MS  = 5000.0;   // gap between re-login retries
constexpr int    STEP_COUNT         = 4;        // progress-bar steps

const uintptr_t NO_PROBE = static_cast<uintptr_t>(~0ull);  // == INVALID_SOCKET

enum class ProbeStatus { Pending, Ready, Failed };

ProbeStatus GetProbeStatus(SOCKET socket)
{
#ifdef _WIN32
    fd_set writeSet;
    fd_set errorSet;
    FD_ZERO(&writeSet);
    FD_ZERO(&errorSet);
    FD_SET(socket, &writeSet);
    FD_SET(socket, &errorSet);
    timeval immediate = {};
    const int ready = select(0, nullptr, &writeSet, &errorSet, &immediate);
    if (ready < 0 || (ready > 0 && FD_ISSET(socket, &errorSet)))
        return ProbeStatus::Failed;
    return ready > 0 && FD_ISSET(socket, &writeSet) ? ProbeStatus::Ready : ProbeStatus::Pending;
#else
    pollfd descriptor{socket, POLLOUT, 0};
    const int ready = poll(&descriptor, 1, 0);
    if (ready < 0 || (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)))
        return ProbeStatus::Failed;
    return descriptor.revents & POLLOUT ? ProbeStatus::Ready : ProbeStatus::Pending;
#endif
}
}

extern double  WorldTime;
extern int     LogIn;
extern wchar_t LogInID[MAX_USERNAME_SIZE + 1];
extern BYTE    Version[SIZE_PROTOCOLVERSION];
extern BYTE    Serial[SIZE_PROTOCOLSERIAL + 1];
extern BOOL    g_bGameServerConnected;

struct ReconnectManager::TransitionHooks
{
    ReconnectManager& manager;

    void closeProbe() const { manager.CloseProbe(); }
    void deleteSocket() const { DeleteSocket(); }
    void createSocket(const wchar_t* ip, unsigned short port) const { CreateSocket(ip, port); }
    bool isSocketAlive() const { return manager.IsSocketAlive(); }
    void markGameServerConnected() const { g_bGameServerConnected = TRUE; }
    void resetClientToLoginScene() const { ResetClientToLoginScene(); }

    void resetToLoginScene() const
    {
        // Begin() already released the in-game data, so this only needs to land
        // on a usable login screen. Resetting scene init and switching to
        // LOG_IN_SCENE lets CreateLogInScene open a single socket to the
        // preserved ConnectServer endpoint on the same frame.
        g_sceneInit.ResetForDisconnect();
        SceneFlag            = LOG_IN_SCENE;
        LogIn                = 0;
        CurrentProtocolState = REQUEST_JOIN_SERVER;
    }
};

ReconnectManager& ReconnectManager::Instance()
{
    static ReconnectManager instance;
    return instance;
}

void ReconnectManager::CacheServer(const wchar_t* ip, unsigned short port)
{
    if (ip == nullptr)
    {
        return;
    }

    wcscpy_s(m_serverIp, _countof(m_serverIp), ip);
    m_serverPort = port;
}

void ReconnectManager::CacheCredentials(const wchar_t* username, const wchar_t* password)
{
    if (username == nullptr || password == nullptr)
    {
        return;
    }

    wcscpy_s(m_username, _countof(m_username), username);
    wcscpy_s(m_password, _countof(m_password), password);
}

void ReconnectManager::CacheCharacter(const wchar_t* characterName)
{
    if (characterName == nullptr)
    {
        return;
    }

    wcscpy_s(m_characterName, _countof(m_characterName), characterName);

    // A full session is only usable once we know the server, the account, and
    // the character to resume.
    m_hasSession = m_serverIp[0] != L'\0' && m_username[0] != L'\0' && m_characterName[0] != L'\0';
}

void ReconnectManager::ClearSession()
{
    m_hasSession       = false;
    m_serverIp[0]      = L'\0';
    m_username[0]      = L'\0';
    m_password[0]      = L'\0';
    m_characterName[0] = L'\0';
}

void ReconnectManager::RequestBegin()
{
    if (m_transition.IsActive() || !m_hasSession)
    {
        return;
    }

    // Capture the MU Helper state now (at the moment of disconnect), before
    // anything in the reconnect can touch it, so it can be restored afterwards.
    m_muHelperWasActive = MUHelper::g_MuHelper.IsActive();

    // Don't tear the game down yet: keep the main scene rendering (frozen, since
    // no server data arrives) and probe the server in the background. Only once
    // it answers do we tear down and re-login. This just sets state, so it's safe
    // to call from the render path.
    m_transition.active = true;
    EnterPhase(Phase::Probing);
    // Probe straight away instead of waiting out the first interval, so a brief
    // blip recovers quickly.
    m_phaseStartTime = WorldTime - PROBE_INTERVAL_MS;
}

void ReconnectManager::Begin()
{
    // Runs in the window-proc context once a probe found the server alive. The
    // teardown (ReleaseMainData etc.) must run here, not mid-render.
    // szServerIpAddress and g_ServerPort stay untouched so ConnectServer
    // navigation remains intact; CreateLogInScene skips auto-connect while
    // reconnect is active.
    const auto outcome = Network::Reconnect::ExecuteBeginTransition(
        m_transition, Network::Reconnect::Endpoint{m_serverIp, m_serverPort}, TransitionHooks{*this});

    switch (outcome)
    {
        case Network::Reconnect::BeginOutcome::Connected:
            EnterPhase(Phase::Connecting);
            break;
        case Network::Reconnect::BeginOutcome::RetryNeeded:
            // Rare: the server went down again between the probe and the connect.
            // Retry (we've already torn down, so this just re-opens the socket).
            EnterPhase(Phase::Retrying);
            break;
        case Network::Reconnect::BeginOutcome::Aborted:
            m_phase = Phase::Idle;
            break;
        case Network::Reconnect::BeginOutcome::Skipped:
            break;
    }
}

void ReconnectManager::RequestCancel()
{
    if (!m_transition.active)
    {
        return;
    }

    // Processed by Update() (scene-update phase) so the teardown never runs from
    // the dialog's render call.
    m_transition.cancelRequested = true;
}

void ReconnectManager::Update()
{
    if (m_transition.cancelRequested)
    {
        m_transition.cancelRequested = false;
        if (!m_transition.active)
            return;
        if (m_phase != Phase::Probing || SceneFlag != MAIN_SCENE)
        {
            Abort();
            return;
        }
        // The world is still drawn during probing. Let Begin tear it down between frames.
        m_transition.abortAfterTeardown = true;
        m_transition.beginPending       = true;
        return;
    }

    if (!m_transition.active)
    {
        return;
    }

    switch (m_phase)
    {
        case Phase::Probing:
            UpdateProbing();
            break;
        case Phase::Connecting:
            UpdateConnecting();
            break;
        case Phase::LoggingIn:
            UpdateLoggingIn();
            break;
        case Phase::SelectingChar:
            UpdateSelectingChar();
            break;
        case Phase::Joining:
            UpdateJoining();
            break;
        case Phase::Retrying:
            UpdateRetrying();
            break;
        default:
            break;
    }
}

void ReconnectManager::UpdateProbing()
{
    // A probe found the server; waiting for Begin() to run in the window proc.
    if (m_transition.beginPending)
    {
        return;
    }

    if (m_probeSocket == NO_PROBE)
    {
        if (ElapsedMs() >= PROBE_INTERVAL_MS)
        {
            StartProbe();
        }
        return;
    }

    PollProbe();
}

void ReconnectManager::StartProbe()
{
    static bool s_wsaInitialised = false;
    if (!s_wsaInitialised)
    {
        WSADATA wsaData;
        WSAStartup(MAKEWORD(2, 2), &wsaData);
        s_wsaInitialised = true;
    }

    const SOCKET probe = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (probe == INVALID_SOCKET)
    {
        EnterPhase(Phase::Probing);  // reset the interval timer and retry later
        return;
    }

    // Resolve the cached address - works for both an IPv4 literal and a hostname.
    addrinfoW hints   = {};
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfoW* resolved = nullptr;
    if (GetAddrInfoW(m_serverIp, nullptr, &hints, &resolved) != 0 || resolved == nullptr)
    {
        closesocket(probe);
        EnterPhase(Phase::Probing);  // unresolvable right now; try again later
        return;
    }

    sockaddr_in addr = *reinterpret_cast<sockaddr_in*>(resolved->ai_addr);
    addr.sin_port    = htons(m_serverPort);
    FreeAddrInfoW(resolved);

    u_long nonBlocking = 1;
    ioctlsocket(probe, FIONBIO, &nonBlocking);

    connect(probe, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));  // WSAEWOULDBLOCK expected

    m_probeSocket    = static_cast<uintptr_t>(probe);
    m_probeStartTime = WorldTime;
}

void ReconnectManager::PollProbe()
{
    const SOCKET probe = static_cast<SOCKET>(m_probeSocket);

    const auto status = GetProbeStatus(probe);
    if (status == ProbeStatus::Ready)
    {
        int       soError = 0;
        socklen_t len     = sizeof(soError);
        const int result = getsockopt(probe, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &len);
        CloseProbe();

        if (result == 0 && soError == 0)
        {
            // Server is up - defer to Begin() (called by the main loop each
            // frame) to tear down and re-login between frames.
            m_transition.beginPending = true;
        }
        else
        {
            EnterPhase(Phase::Probing);
        }
        return;
    }

    if (status == ProbeStatus::Failed || (WorldTime - m_probeStartTime) > PROBE_TIMEOUT_MS)
    {
        CloseProbe();
        EnterPhase(Phase::Probing);
    }
}

void ReconnectManager::CloseProbe()
{
    if (m_probeSocket != NO_PROBE)
    {
        closesocket(static_cast<SOCKET>(m_probeSocket));
        m_probeSocket = NO_PROBE;
    }
}

void ReconnectManager::UpdateConnecting()
{
    if (!IsSocketAlive())
    {
        EnterPhase(Phase::Retrying);
        return;
    }

    // The game server answers a fresh connection with its hello packet, which
    // ReceiveJoinServer turns into RECEIVE_JOIN_SERVER_SUCCESS (LogIn was reset
    // to 0 by the teardown, so it takes the login branch).
    if (CurrentProtocolState == RECEIVE_JOIN_SERVER_SUCCESS)
    {
        CUIMng& uiMng = CUIMng::Instance();
        uiMng.HideWin(&uiMng.m_LoginWin);

        LogIn = 1;
        wcscpy_s(LogInID, _countof(LogInID), m_username);
        CurrentProtocolState = REQUEST_LOG_IN;
        SocketClient->ToGameServer()->SendLogin(m_username, m_password, Version, Serial);

        EnterPhase(Phase::LoggingIn);
        return;
    }

    if (ElapsedMs() > CONNECT_TIMEOUT_MS)
    {
        EnterPhase(Phase::Retrying);
    }
}

void ReconnectManager::UpdateLoggingIn()
{
    if (!IsSocketAlive())
    {
        EnterPhase(Phase::Retrying);
        return;
    }

    // On login success the login-scene loop (NewMoveLogInScene) requests the
    // character list and switches to the character scene on its own. Wait for
    // the list to arrive.
    if (SceneFlag == CHARACTER_SCENE && CurrentProtocolState == RECEIVE_CHARACTERS_LIST)
    {
        EnterPhase(Phase::SelectingChar);
        return;
    }

    // No progress: most often the server still has the old session marked
    // "logged in" right after the crash and rejects the re-login. Retry - it
    // clears within a few seconds. (The player can Cancel if credentials are
    // genuinely wrong.)
    if (ElapsedMs() > LOGIN_TIMEOUT_MS)
    {
        EnterPhase(Phase::Retrying);
    }
}

void ReconnectManager::UpdateSelectingChar()
{
    if (!IsSocketAlive())
    {
        EnterPhase(Phase::Retrying);
        return;
    }

    if (TrySelectCachedCharacter())
    {
        EnterPhase(Phase::Joining);
        return;
    }

    // The character is gone (deleted on another client?) - fall back to manual
    // selection rather than looping forever.
    Abort();
}

void ReconnectManager::UpdateJoining()
{
    if (SceneFlag == MAIN_SCENE)
    {
        // Back in the world exactly where we left off.
        if (m_muHelperWasActive)
        {
            // Resume the client-side MU Helper so its state matches what the
            // player left running (and so the stop toggle works again).
            MUHelper::g_MuHelper.Start();
            m_muHelperWasActive = false;
        }

        m_transition.active = false;
        m_phase             = Phase::Idle;
        return;
    }

    // Loading can be slow, so only retry if the socket actually died.
    if (!IsSocketAlive())
    {
        EnterPhase(Phase::Retrying);
    }
}

void ReconnectManager::UpdateRetrying()
{
    if (ElapsedMs() < RETRY_INTERVAL_MS)
    {
        return;
    }

    // Already torn down (Begin ran once); restore LOG_IN_SCENE if a prior
    // attempt advanced into CHARACTER_SCENE or LOADING_SCENE so
    // NewMoveLogInScene can drive RECEIVE_LOG_IN_SUCCESS -> character list.
    const Network::Reconnect::RetryTargetEndpoint target{m_serverIp, m_serverPort};
    Network::Reconnect::RetryClientState          state{
        SceneFlag,
        LogIn,
        CurrentProtocolState,
    };

    struct RetryHooks
    {
        const ReconnectManager* manager;

        void DeleteSocket() const { ::DeleteSocket(); }
        void ResetSceneForDisconnect() const { g_sceneInit.ResetForDisconnect(); }
        void CreateSocket(const wchar_t* ip, unsigned short port) const { ::CreateSocket(ip, port); }
        bool IsSocketAlive() const { return manager->IsSocketAlive(); }
    };

    RetryHooks hooks{this};
    if (Network::Reconnect::ExecuteRetryTransition(target, state, REQUEST_JOIN_SERVER, hooks))
    {
        g_bGameServerConnected = TRUE;
        EnterPhase(Phase::Connecting);
        return;
    }

    EnterPhase(Phase::Retrying);  // server not reachable this time; wait and retry
}

bool ReconnectManager::TrySelectCachedCharacter()
{
    if (m_characterName[0] == L'\0' || CharactersClient == nullptr)
    {
        return false;
    }

    for (int i = 0; i < MAX_CHARACTERS_PER_ACCOUNT; ++i)
    {
        if (wcscmp(CharactersClient[i].ID, m_characterName) == 0)
        {
            SelectedHero = i;
            StartGame();  // -> LOADING_SCENE -> MAIN_SCENE (sends SelectCharacter)
            return true;
        }
    }

    return false;
}

void ReconnectManager::Abort()
{
    m_phase = Phase::Idle;
    Network::Reconnect::ExecuteAbortTransition(m_transition, TransitionHooks{*this});
}

void ReconnectManager::EnterPhase(Phase phase)
{
    m_phase          = phase;
    m_phaseStartTime = WorldTime;
}

double ReconnectManager::ElapsedMs() const
{
    return WorldTime - m_phaseStartTime;
}

bool ReconnectManager::IsSocketAlive() const
{
    return SocketClient != nullptr && SocketClient->IsConnected();
}

int ReconnectManager::GetStepCount()
{
    return STEP_COUNT;
}

int ReconnectManager::GetStepIndex() const
{
    switch (m_phase)
    {
        // Probing/Retrying/Connecting share a step so the bar doesn't jump forward
        // and snap back when a connect attempt fails and retries.
        case Phase::Probing:
            return 1;
        case Phase::Retrying:
            return 1;
        case Phase::Connecting:
            return 1;
        case Phase::LoggingIn:
            return 2;
        case Phase::SelectingChar:
            return 3;
        case Phase::Joining:
            return 4;
        default:
            return 0;
    }
}

int ReconnectManager::GetCountdownSeconds() const
{
    // Seconds until the next attempt, for the dialog's "retrying in N" text.
    double interval = 0.0;
    if (m_phase == Phase::Probing && m_probeSocket == NO_PROBE)
    {
        interval = PROBE_INTERVAL_MS;
    }
    else if (m_phase == Phase::Retrying)
    {
        interval = RETRY_INTERVAL_MS;
    }
    else
    {
        return 0;
    }

    const double remainingMs = interval - ElapsedMs();
    if (remainingMs <= 0.0)
    {
        return 0;
    }

    constexpr double millisecondsPerSecond = 1000.0;
    return static_cast<int>(std::ceil(remainingMs / millisecondsPerSecond));
}

// 职责：验证自动重连 Begin/Abort 切换、登录场景建连抑制与 ConnectServer 全局保留回归。
// 入口：doctest TEST_CASE 集合。
// 协作者：Network/Reconnect/ReconnectTransition.h。
// 不变量：重连切换绝不覆盖 ConnectServer 全局地址/端口；Begin 与 Abort 每帧最多建立一条连接。
#include <doctest.h>

#include "Network/Reconnect/ReconnectTransition.h"

#include <string>
#include <vector>

namespace
{

struct SocketAttempt
{
    std::wstring   ip;
    unsigned short port = 0;

    bool operator==(const SocketAttempt& other) const = default;
};

struct FakeClientHarness
{
    // Mirrors SceneCore globals: szServerIpAddress / g_ServerPort.
    const wchar_t* connectServerIp   = L"192.0.2.10";
    unsigned short connectServerPort = 44406;

    // Mirrors cached game server endpoint inside ReconnectManager.
    const wchar_t* gameServerIp   = L"198.51.100.25";
    unsigned short gameServerPort = 55901;

    // Scene and connection state.
    bool loginSceneInitialized     = true;
    bool inLoginScene              = false;
    bool gameServerConnected       = false;
    bool offlineGamepadAcceptance  = false;
    bool socketConnectShouldSucceed = true;
    bool socketAlive               = false;

    int closeProbeCalls              = 0;
    int deleteSocketCalls            = 0;
    int resetClientToLoginSceneCalls = 0;
    int resetToLoginSceneCalls       = 0;

    std::vector<SocketAttempt> createdSockets;

    struct Hooks
    {
        FakeClientHarness& harness;

        void closeProbe() const { ++harness.closeProbeCalls; }

        void deleteSocket() const
        {
            ++harness.deleteSocketCalls;
            harness.socketAlive         = false;
            harness.gameServerConnected = false;
        }

        void createSocket(const wchar_t* ip, unsigned short port) const
        {
            // Production CreateSocket() calls DeleteSocket() first.
            deleteSocket();
            harness.createdSockets.push_back(SocketAttempt{ip != nullptr ? ip : L"", port});
            harness.socketAlive = harness.socketConnectShouldSucceed;
        }

        bool isSocketAlive() const { return harness.socketAlive; }

        void markGameServerConnected() const { harness.gameServerConnected = true; }

        void resetClientToLoginScene() const
        {
            ++harness.resetClientToLoginSceneCalls;
            harness.inLoginScene          = true;
            harness.loginSceneInitialized = false;
            harness.gameServerConnected   = false;
        }

        void resetToLoginScene() const
        {
            ++harness.resetToLoginSceneCalls;
            harness.inLoginScene          = true;
            harness.loginSceneInitialized = false;
        }
    };

    Hooks MakeHooks() { return Hooks{*this}; }

    // Mirrors NewMoveLogInScene() -> CreateLogInScene() running on the same frame.
    void RunLoginSceneFrame(const Network::Reconnect::TransitionState& state)
    {
        if (!inLoginScene || loginSceneInitialized)
        {
            return;
        }

        loginSceneInitialized = true;
        if (Network::Reconnect::ShouldAutoConnectLoginScene(offlineGamepadAcceptance, state.IsActive()))
        {
            MakeHooks().createSocket(connectServerIp, connectServerPort);
        }
    }
};

}  // namespace

TEST_CASE("Begin preserves ConnectServer globals, opens one GameServer socket, and suppresses login auto-connect")
{
    FakeClientHarness harness;
    Network::Reconnect::TransitionState state;
    state.active       = true;
    state.beginPending = true;

    const auto outcome = Network::Reconnect::ExecuteBeginTransition(
        state, Network::Reconnect::Endpoint{harness.gameServerIp, harness.gameServerPort}, harness.MakeHooks());

    CHECK(outcome == Network::Reconnect::BeginOutcome::Connected);
    CHECK(state.active);
    CHECK_FALSE(state.beginPending);
    CHECK(harness.gameServerConnected);
    CHECK(harness.resetClientToLoginSceneCalls == 1);

    // Same-frame NewMoveLogInScene() -> CreateLogInScene() must not tear down the reconnect socket.
    harness.RunLoginSceneFrame(state);

    REQUIRE(harness.createdSockets.size() == 1);
    CHECK(harness.createdSockets[0] == SocketAttempt{L"198.51.100.25", 55901});
    CHECK(harness.socketAlive);

    // ConnectServer globals remain untouched for LoginWin::CancelLogin, RegisterWin, and PasswordServiceWin.
    CHECK(std::wstring(harness.connectServerIp) == L"192.0.2.10");
    CHECK(harness.connectServerPort == 44406);
}

TEST_CASE("Begin returning RetryNeeded still preserves ConnectServer globals and suppresses login auto-connect")
{
    FakeClientHarness harness;
    harness.socketConnectShouldSucceed = false;

    Network::Reconnect::TransitionState state;
    state.active       = true;
    state.beginPending = true;

    const auto outcome = Network::Reconnect::ExecuteBeginTransition(
        state, Network::Reconnect::Endpoint{harness.gameServerIp, harness.gameServerPort}, harness.MakeHooks());

    CHECK(outcome == Network::Reconnect::BeginOutcome::RetryNeeded);
    CHECK(state.active);
    CHECK_FALSE(harness.gameServerConnected);

    harness.RunLoginSceneFrame(state);

    REQUIRE(harness.createdSockets.size() == 1);
    CHECK(harness.createdSockets[0] == SocketAttempt{L"198.51.100.25", 55901});
    CHECK(std::wstring(harness.connectServerIp) == L"192.0.2.10");
    CHECK(harness.connectServerPort == 44406);
}

TEST_CASE("Abort opens no socket itself and lets CreateLogInScene open one socket to the preserved ConnectServer")
{
    FakeClientHarness harness;
    Network::Reconnect::TransitionState state;
    state.active       = true;
    state.beginPending = true;

    // First run Begin so a reconnect cycle has already started.
    const auto beginOutcome = Network::Reconnect::ExecuteBeginTransition(
        state, Network::Reconnect::Endpoint{harness.gameServerIp, harness.gameServerPort}, harness.MakeHooks());
    REQUIRE(beginOutcome == Network::Reconnect::BeginOutcome::Connected);
    harness.RunLoginSceneFrame(state);
    REQUIRE(harness.createdSockets.size() == 1);

    // Now player cancels reconnect.
    harness.createdSockets.clear();
    Network::Reconnect::ExecuteAbortTransition(state, harness.MakeHooks());

    CHECK_FALSE(state.IsActive());
    CHECK(harness.closeProbeCalls == 1);
    CHECK(harness.resetToLoginSceneCalls == 1);
    CHECK(harness.createdSockets.empty());

    // Same-frame login scene initialization opens the single ConnectServer socket.
    harness.RunLoginSceneFrame(state);

    REQUIRE(harness.createdSockets.size() == 1);
    CHECK(harness.createdSockets[0] == SocketAttempt{L"192.0.2.10", 44406});
    CHECK(harness.socketAlive);
    CHECK(std::wstring(harness.connectServerIp) == L"192.0.2.10");
    CHECK(harness.connectServerPort == 44406);
}

TEST_CASE("Cancel during Probing aborts after teardown and reconnects once to the original ConnectServer")
{
    FakeClientHarness harness;
    Network::Reconnect::TransitionState state;
    state.active             = true;
    state.beginPending       = true;
    state.abortAfterTeardown = true;

    const auto outcome = Network::Reconnect::ExecuteBeginTransition(
        state, Network::Reconnect::Endpoint{harness.gameServerIp, harness.gameServerPort}, harness.MakeHooks());

    CHECK(outcome == Network::Reconnect::BeginOutcome::Aborted);
    CHECK_FALSE(state.IsActive());
    CHECK_FALSE(state.abortAfterTeardown);
    CHECK(harness.resetClientToLoginSceneCalls == 1);
    CHECK(harness.resetToLoginSceneCalls == 1);
    CHECK(harness.closeProbeCalls == 1);
    CHECK(harness.createdSockets.empty());

    harness.RunLoginSceneFrame(state);

    REQUIRE(harness.createdSockets.size() == 1);
    CHECK(harness.createdSockets[0] == SocketAttempt{L"192.0.2.10", 44406});
    CHECK(std::wstring(harness.connectServerIp) == L"192.0.2.10");
    CHECK(harness.connectServerPort == 44406);
}

TEST_CASE("Begin skips work when not pending or not active")
{
    FakeClientHarness harness;
    Network::Reconnect::TransitionState state;

    CHECK(Network::Reconnect::ExecuteBeginTransition(
              state, Network::Reconnect::Endpoint{harness.gameServerIp, harness.gameServerPort}, harness.MakeHooks()) ==
          Network::Reconnect::BeginOutcome::Skipped);

    state.beginPending = true;
    state.active       = false;
    CHECK(Network::Reconnect::ExecuteBeginTransition(
              state, Network::Reconnect::Endpoint{harness.gameServerIp, harness.gameServerPort}, harness.MakeHooks()) ==
          Network::Reconnect::BeginOutcome::Skipped);
    CHECK_FALSE(state.beginPending);
    CHECK(harness.createdSockets.empty());
    CHECK(harness.resetClientToLoginSceneCalls == 0);
}

TEST_CASE("ShouldAutoConnectLoginScene preserves offline gamepad acceptance and active-reconnect suppression")
{
    CHECK(Network::Reconnect::ShouldAutoConnectLoginScene(false, false));
    CHECK_FALSE(Network::Reconnect::ShouldAutoConnectLoginScene(false, true));
    CHECK_FALSE(Network::Reconnect::ShouldAutoConnectLoginScene(true, false));
    CHECK_FALSE(Network::Reconnect::ShouldAutoConnectLoginScene(true, true));
    CHECK(Network::Reconnect::ShouldResetLoginProtocolState(false));
    CHECK_FALSE(Network::Reconnect::ShouldResetLoginProtocolState(true));
}

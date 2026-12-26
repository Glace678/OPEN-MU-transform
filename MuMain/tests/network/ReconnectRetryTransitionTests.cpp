// 职责：验证自动重连重试阶段从 CHARACTER_SCENE / LOADING_SCENE / LOG_IN_SCENE
//       复位场景与协议状态的契约，防止断线后卡死在登录超时循环（OMU-10）。
// 入口：doctest 用例，直接调用 Network::Reconnect::ExecuteRetryTransition。
// 协作者：Network/Reconnect/ReconnectRetryTransition.h、Scenes/SceneConstants.h。
// 不变量：重连前后目标端点保持为缓存游戏服，非 LOG_IN_SCENE 必须执行轻量复位且回到 LOG_IN_SCENE，
//         已在 LOG_IN_SCENE 时不重复触发场景复位。
#include "doctest.h"

#include "Network/Reconnect/ReconnectRetryTransition.h"

#include <string>
#include <vector>

namespace
{

constexpr int kRequestJoinServer     = 0;
constexpr int kReceiveLogInSuccess   = 3;
constexpr int kRequestCharactersList = 4;
constexpr int kReceiveCharactersList = 5;

struct FakeRetryHarness
{
    const wchar_t* serverIpAddress = L"127.0.0.1";
    unsigned short serverPort      = 44405;  // stale connect-server port
    EGameScene     sceneFlag       = LOG_IN_SCENE;
    int            loginFlag       = 1;
    int            protocolState   = kReceiveCharactersList;

    bool initLogIn       = true;
    bool socketAlive     = false;
    bool nextConnectOk   = true;
    int  resetCalls      = 0;
    int  deleteCalls     = 0;
    int  createCalls     = 0;

    std::wstring             lastCreatedIp;
    unsigned short           lastCreatedPort = 0;
    std::vector<std::string> callOrder;

    void DeleteSocket()
    {
        ++deleteCalls;
        socketAlive = false;
        callOrder.push_back("DeleteSocket");
    }

    void ResetSceneForDisconnect()
    {
        ++resetCalls;
        initLogIn = false;
        callOrder.push_back("ResetSceneForDisconnect");
    }

    void CreateSocket(const wchar_t* ip, unsigned short port)
    {
        ++createCalls;
        lastCreatedIp   = ip != nullptr ? ip : L"";
        lastCreatedPort = port;
        socketAlive     = nextConnectOk;
        callOrder.push_back("CreateSocket");
    }

    bool IsSocketAlive()
    {
        callOrder.push_back("IsSocketAlive");
        return socketAlive;
    }

    // Simulates the next frame's NewMoveLogInScene() gate:
    // 1. If !initLogIn, CreateLogInScene() reconnects to serverIpAddress/serverPort.
    // 2. When RECEIVE_LOG_IN_SUCCESS arrives while in LOG_IN_SCENE, it transitions
    //    to CHARACTER_SCENE and requests the character list.
    bool SimulateLoginSceneProgression()
    {
        if (sceneFlag != LOG_IN_SCENE)
        {
            return false;
        }

        if (!initLogIn)
        {
            initLogIn     = true;
            protocolState = kRequestJoinServer;
            CreateSocket(serverIpAddress, serverPort);
        }

        if (!socketAlive)
        {
            return false;
        }

        // Server accepts login.
        protocolState = kReceiveLogInSuccess;

        if (protocolState == kReceiveLogInSuccess)
        {
            sceneFlag     = CHARACTER_SCENE;
            protocolState = kRequestCharactersList;
            return true;
        }

        return false;
    }
};

}  // namespace

TEST_CASE("Retry from CHARACTER_SCENE resets to LOG_IN_SCENE and unblocks login progression")
{
    FakeRetryHarness harness;
    harness.sceneFlag     = CHARACTER_SCENE;
    harness.loginFlag     = 1;
    harness.protocolState = kReceiveCharactersList;

    const Network::Reconnect::RetryTargetEndpoint target{L"10.0.0.42", 55901};
    Network::Reconnect::RetryClientState          state{
        harness.serverIpAddress,
        harness.serverPort,
        harness.sceneFlag,
        harness.loginFlag,
        harness.protocolState,
    };

    const bool connected =
        Network::Reconnect::ExecuteRetryTransition(target, state, kRequestJoinServer, harness);

    CHECK(connected);
    CHECK(harness.sceneFlag == LOG_IN_SCENE);
    CHECK(harness.loginFlag == 0);
    CHECK(harness.protocolState == kRequestJoinServer);
    CHECK(std::wstring(harness.serverIpAddress) == L"10.0.0.42");
    CHECK(harness.serverPort == 55901);
    CHECK(harness.resetCalls == 1);
    CHECK_FALSE(harness.initLogIn);
    CHECK(harness.lastCreatedIp == L"10.0.0.42");
    CHECK(harness.lastCreatedPort == 55901);
    CHECK(harness.callOrder == std::vector<std::string>{
                                   "DeleteSocket",
                                   "ResetSceneForDisconnect",
                                   "CreateSocket",
                                   "IsSocketAlive",
                               });

    // Next frame: CreateLogInScene uses the preserved game-server endpoint and
    // NewMoveLogInScene advances RECEIVE_LOG_IN_SUCCESS -> REQUEST_CHARACTERS_LIST.
    CHECK(harness.SimulateLoginSceneProgression());
    CHECK(harness.lastCreatedIp == L"10.0.0.42");
    CHECK(harness.lastCreatedPort == 55901);
    CHECK(harness.sceneFlag == CHARACTER_SCENE);
    CHECK(harness.protocolState == kRequestCharactersList);
}

TEST_CASE("Retry from LOADING_SCENE resets to LOG_IN_SCENE and unblocks login progression")
{
    FakeRetryHarness harness;
    harness.sceneFlag     = LOADING_SCENE;
    harness.loginFlag     = 1;
    harness.protocolState = kReceiveCharactersList;

    const Network::Reconnect::RetryTargetEndpoint target{L"10.0.0.42", 55901};
    Network::Reconnect::RetryClientState          state{
        harness.serverIpAddress,
        harness.serverPort,
        harness.sceneFlag,
        harness.loginFlag,
        harness.protocolState,
    };

    const bool connected =
        Network::Reconnect::ExecuteRetryTransition(target, state, kRequestJoinServer, harness);

    CHECK(connected);
    CHECK(harness.sceneFlag == LOG_IN_SCENE);
    CHECK(harness.loginFlag == 0);
    CHECK(harness.protocolState == kRequestJoinServer);
    CHECK(std::wstring(harness.serverIpAddress) == L"10.0.0.42");
    CHECK(harness.serverPort == 55901);
    CHECK(harness.resetCalls == 1);
    CHECK_FALSE(harness.initLogIn);
    CHECK(harness.callOrder == std::vector<std::string>{
                                   "DeleteSocket",
                                   "ResetSceneForDisconnect",
                                   "CreateSocket",
                                   "IsSocketAlive",
                               });

    CHECK(harness.SimulateLoginSceneProgression());
    CHECK(harness.sceneFlag == CHARACTER_SCENE);
    CHECK(harness.protocolState == kRequestCharactersList);
}

TEST_CASE("Retry while already in LOG_IN_SCENE reconnects without redundant scene reset")
{
    FakeRetryHarness harness;
    harness.sceneFlag     = LOG_IN_SCENE;
    harness.initLogIn     = true;
    harness.loginFlag     = 1;
    harness.protocolState = kReceiveLogInSuccess;

    const Network::Reconnect::RetryTargetEndpoint target{L"10.0.0.42", 55901};
    Network::Reconnect::RetryClientState          state{
        harness.serverIpAddress,
        harness.serverPort,
        harness.sceneFlag,
        harness.loginFlag,
        harness.protocolState,
    };

    const bool connected =
        Network::Reconnect::ExecuteRetryTransition(target, state, kRequestJoinServer, harness);

    CHECK(connected);
    CHECK(harness.sceneFlag == LOG_IN_SCENE);
    CHECK(harness.loginFlag == 0);
    CHECK(harness.protocolState == kRequestJoinServer);
    CHECK(std::wstring(harness.serverIpAddress) == L"10.0.0.42");
    CHECK(harness.serverPort == 55901);
    CHECK(harness.resetCalls == 0);
    CHECK(harness.initLogIn);
    CHECK(harness.callOrder == std::vector<std::string>{
                                   "DeleteSocket",
                                   "CreateSocket",
                                   "IsSocketAlive",
                               });

    CHECK(harness.SimulateLoginSceneProgression());
    CHECK(harness.createCalls == 1);
    CHECK(harness.sceneFlag == CHARACTER_SCENE);
    CHECK(harness.protocolState == kRequestCharactersList);
}

TEST_CASE("Failed socket reopen still resets scene and endpoint for subsequent retries")
{
    FakeRetryHarness harness;
    harness.sceneFlag     = LOADING_SCENE;
    harness.nextConnectOk = false;

    const Network::Reconnect::RetryTargetEndpoint target{L"10.0.0.42", 55901};
    Network::Reconnect::RetryClientState          state{
        harness.serverIpAddress,
        harness.serverPort,
        harness.sceneFlag,
        harness.loginFlag,
        harness.protocolState,
    };

    const bool connected =
        Network::Reconnect::ExecuteRetryTransition(target, state, kRequestJoinServer, harness);

    CHECK_FALSE(connected);
    CHECK(harness.sceneFlag == LOG_IN_SCENE);
    CHECK(harness.loginFlag == 0);
    CHECK(harness.protocolState == kRequestJoinServer);
    CHECK(std::wstring(harness.serverIpAddress) == L"10.0.0.42");
    CHECK(harness.serverPort == 55901);
    CHECK(harness.resetCalls == 1);
}

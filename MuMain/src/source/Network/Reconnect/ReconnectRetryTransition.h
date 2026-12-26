// 职责：封装自动重连重试阶段（Phase::Retrying）的场景复位与重连顺序。
// 入口：Network::Reconnect::ExecuteRetryTransition，由 ReconnectManager::UpdateRetrying 调用。
// 协作者：SceneConstants（EGameScene）、WSclient（DeleteSocket/CreateSocket）与 SceneCommon（ResetForDisconnect）。
// 不变量：重连前保持登录目标指向缓存游戏服，避免 CreateLogInScene 用旧连接服地址劫持游戏服套接字；
//         仅在 SceneFlag != LOG_IN_SCENE 时执行轻量 ResetForDisconnect + LOG_IN_SCENE 切换，不触发重型拆除。
#pragma once

#include "Scenes/SceneConstants.h"

namespace Network::Reconnect
{

struct RetryTargetEndpoint
{
    const wchar_t* ip   = nullptr;
    unsigned short port = 0;
};

struct RetryClientState
{
    const wchar_t*& serverIpAddress;
    unsigned short& serverPort;
    EGameScene&     sceneFlag;
    int&            loginFlag;
    int&            protocolState;
};

template <typename Hooks>
bool ExecuteRetryTransition(
    const RetryTargetEndpoint& target,
    RetryClientState&          state,
    int                        requestJoinServerState,
    Hooks&                     hooks)
{
    // Keep the login-scene endpoint pointed at the cached game server so a
    // subsequent CreateLogInScene() does not hijack the socket with a stale
    // connect-server address (same invariant as ReconnectManager::Begin).
    state.serverIpAddress = target.ip;
    state.serverPort      = target.port;

    hooks.DeleteSocket();

    if (state.sceneFlag != LOG_IN_SCENE)
    {
        // Light scene reset matching ReconnectManager::Abort(): Begin() already
        // released in-game data, and Update() runs in the scene-update phase.
        hooks.ResetSceneForDisconnect();
        state.sceneFlag = LOG_IN_SCENE;
    }

    state.loginFlag     = 0;
    state.protocolState = requestJoinServerState;
    hooks.CreateSocket(target.ip, target.port);

    return hooks.IsSocketAlive();
}

}  // namespace Network::Reconnect

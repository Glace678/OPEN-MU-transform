// 职责：封装自动重连重试阶段（Phase::Retrying）的场景复位与重连顺序。
// 入口：Network::Reconnect::ExecuteRetryTransition，由 ReconnectManager::UpdateRetrying 调用。
// 协作者：SceneConstants（EGameScene）、WSclient（DeleteSocket/CreateSocket）与 SceneCommon（ResetForDisconnect）。
// 不变量：重试切换绝不修改 ConnectServer 地址/端口全局值（CreateLogInScene 在重连活跃时跳过自动建连）；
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
    EGameScene& sceneFlag;
    int&        loginFlag;
    int&        protocolState;
};

template <typename Hooks>
bool ExecuteRetryTransition(
    const RetryTargetEndpoint& target,
    RetryClientState&          state,
    int                        requestJoinServerState,
    Hooks&                     hooks)
{
    // Preserve ConnectServer globals (szServerIpAddress / g_ServerPort).
    // CreateLogInScene skips auto-connect while reconnect is active, so retry
    // only opens the cached game-server socket after resetting non-login scenes.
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

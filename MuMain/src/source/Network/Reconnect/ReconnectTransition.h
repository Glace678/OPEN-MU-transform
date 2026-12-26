// 职责：封装自动重连 Begin/Abort 切换与登录场景自动建连判定，隔离全局状态以便单元测试。
// 入口：ShouldAutoConnectLoginScene、ExecuteBeginTransition、ExecuteAbortTransition。
// 协作者：ReconnectManager（驱动重连状态机）、LoginScene（登录场景初始化建连）。
// 不变量：重连切换绝不修改 ConnectServer 地址/端口全局值；Begin 与 Abort 每次切换最多建立一条连接。
#pragma once

namespace Network::Reconnect
{

struct Endpoint
{
    const wchar_t* ip   = nullptr;
    unsigned short port = 0;
};

struct TransitionState
{
    bool active             = false;
    bool beginPending       = false;
    bool cancelRequested    = false;
    bool abortAfterTeardown = false;

    bool IsActive() const { return active || beginPending; }
};

enum class BeginOutcome
{
    Skipped,
    Aborted,
    Connected,
    RetryNeeded,
};

inline bool ShouldAutoConnectLoginScene(bool isOfflineGamepadAcceptance, bool isReconnectActive)
{
    return !isOfflineGamepadAcceptance && !isReconnectActive;
}

inline bool ShouldResetLoginProtocolState(bool isReconnectActive)
{
    // Active reconnect already reset CurrentProtocolState before opening its
    // game-server socket; a fast hello can arrive before CreateLogInScene runs.
    return !isReconnectActive;
}

template <typename Hooks>
void ExecuteAbortTransition(TransitionState& state, Hooks&& hooks)
{
    state.active             = false;
    state.beginPending       = false;
    state.cancelRequested    = false;
    state.abortAfterTeardown = false;

    hooks.closeProbe();
    hooks.deleteSocket();
    hooks.resetToLoginScene();
}

template <typename Hooks>
BeginOutcome ExecuteBeginTransition(TransitionState& state, const Endpoint& gameServer, Hooks&& hooks)
{
    if (!state.beginPending)
    {
        return BeginOutcome::Skipped;
    }

    state.beginPending = false;

    if (!state.active)
    {
        return BeginOutcome::Skipped;
    }

    // Preserve ConnectServer globals (szServerIpAddress / g_ServerPort).
    // CreateLogInScene skips auto-connect while reconnect is active, so Begin
    // opens the sole game-server socket directly after tearing down the session.
    hooks.resetClientToLoginScene();

    if (state.abortAfterTeardown)
    {
        state.abortAfterTeardown = false;
        ExecuteAbortTransition(state, hooks);
        return BeginOutcome::Aborted;
    }

    hooks.deleteSocket();
    hooks.createSocket(gameServer.ip, gameServer.port);

    if (hooks.isSocketAlive())
    {
        hooks.markGameServerConnected();
        return BeginOutcome::Connected;
    }

    return BeginOutcome::RetryNeeded;
}

}  // namespace Network::Reconnect

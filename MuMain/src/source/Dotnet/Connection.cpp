#include "stdafx.h"
#include <array>
#include <atomic>
#include <mutex>
#include <shared_mutex>
#include <utility>
#include <vector>

#include "Connection.h"
#include "Network/IncomingPacketQueue.h"

#include "PacketBindings_ChatServer.h"
#include "PacketBindings_ConnectServer.h"
#include "PacketBindings_ClientToServer.h"

namespace
{
constexpr std::size_t kDirectHandleTableSize = 4096;

std::shared_mutex                                  g_connectionsMutex;
std::array<Connection*, kDirectHandleTableSize>    g_directConnections{};
std::vector<std::pair<int32_t, Connection*>>       g_overflowConnections;
std::atomic<std::size_t>                           g_pendingDeferredDisconnects{0};

Connection* FindConnectionLocked(int32_t handle)
{
    if (handle > 0 && static_cast<std::size_t>(handle) < g_directConnections.size())
    {
        return g_directConnections[static_cast<std::size_t>(handle)];
    }

    for (const auto& [entryHandle, connection] : g_overflowConnections)
    {
        if (entryHandle == handle)
        {
            return connection;
        }
    }
    return nullptr;
}

void InsertConnectionLocked(int32_t handle, Connection* connection)
{
    if (handle > 0 && static_cast<std::size_t>(handle) < g_directConnections.size())
    {
        g_directConnections[static_cast<std::size_t>(handle)] = connection;
        return;
    }

    for (auto& [entryHandle, entryConnection] : g_overflowConnections)
    {
        if (entryHandle == handle)
        {
            entryConnection = connection;
            return;
        }
    }
    g_overflowConnections.emplace_back(handle, connection);
}

void EraseConnectionLocked(int32_t handle, Connection* expected)
{
    if (handle > 0 && static_cast<std::size_t>(handle) < g_directConnections.size())
    {
        auto& slot = g_directConnections[static_cast<std::size_t>(handle)];
        if (slot == expected)
        {
            slot = nullptr;
        }
        return;
    }

    for (std::size_t i = 0; i < g_overflowConnections.size(); ++i)
    {
        if (g_overflowConnections[i].first == handle && g_overflowConnections[i].second == expected)
        {
            g_overflowConnections[i] = g_overflowConnections.back();
            g_overflowConnections.pop_back();
            return;
        }
    }
}
}  // namespace

namespace DotNetBridge
{
std::atomic<bool> g_dotnetErrorDisplayed{false};

void ReportDotNetError(const char* detail)
{
    if (g_dotnetErrorDisplayed.exchange(true, std::memory_order_acq_rel))
    {
        return;
    }

    wchar_t buffer[512];
    std::swprintf(
        buffer, std::size(buffer),
        L"Failed to initialize the managed client library (%hs). The game client cannot connect to the server.",
        detail ? detail : "unknown error");
#ifdef _WIN32
    MessageBoxW(nullptr, buffer, L"MuMainClient", MB_ICONERROR | MB_OK);
#else
    wprintf(L"%ls\n", buffer);
#endif
}

bool IsManagedLibraryAvailable()
{
    if (munique_client_library_handle)
    {
        return true;
    }

    ReportDotNetError(MUniqueClientLibraryFileName);
    return false;
}
}

using DotNetBridge::ReportDotNetError;
using DotNetBridge::IsManagedLibraryAvailable;

typedef void(CORECLR_DELEGATE_CALLTYPE* onPacketReceived)(int32_t, int32_t, BYTE*);
typedef void(CORECLR_DELEGATE_CALLTYPE* onDisconnected)(int32_t);

typedef int32_t(CORECLR_DELEGATE_CALLTYPE* Connect)(const wchar_t*, int32_t, BYTE, onPacketReceived, onDisconnected);
typedef void(CORECLR_DELEGATE_CALLTYPE* Disconnect)(int32_t);
typedef void(CORECLR_DELEGATE_CALLTYPE* BeginReceive)(int32_t);
typedef void(CORECLR_DELEGATE_CALLTYPE* Send)(int32_t, const BYTE*, int32_t);

Connect dotnet_connect = LoadManagedSymbol<Connect>("ConnectionManager_Connect");

Disconnect dotnet_disconnect = LoadManagedSymbol<Disconnect>("ConnectionManager_Disconnect");

BeginReceive dotnet_beginreceive = LoadManagedSymbol<BeginReceive>("ConnectionManager_BeginReceive");

Send dotnet_send = LoadManagedSymbol<Send>("ConnectionManager_Send");

void CORECLR_DELEGATE_CALLTYPE Connection::OnPacketReceivedS(const int32_t handle, const int32_t size, BYTE* data)
{
    Network::QueuedPacketCallbacks::SessionPtr callbackInbox;
    {
        std::shared_lock lock(g_connectionsMutex);
        Connection*      connection = FindConnectionLocked(handle);
        if (!connection)
            return;
        callbackInbox = connection->_callbackInbox;
    }
    // Neither queue may wait for space while holding the native registry lock.
    if (callbackInbox)
        Network::QueuedPacketCallbacks::Instance().Push(callbackInbox, data, size);
    else
        Network::IncomingPacketQueue::Instance().Push(handle, data, size);
}

void CORECLR_DELEGATE_CALLTYPE Connection::OnDisconnectedS(const int32_t handle)
{
    std::unique_lock lock(g_connectionsMutex);
    Connection*      connection = FindConnectionLocked(handle);
    if (!connection)
    {
        return;
    }

    connection->OnDisconnected();
}

Connection::Connection(const wchar_t* host, int32_t port, bool isEncrypted,
                       PacketHandler packetHandler, bool gameInbox)
{
    if (!dotnet_connect)
    {
        ReportDotNetError("ConnectionManager_Connect");
        this->_handle.store(0, std::memory_order_release);
        return;
    }

    const int32_t newHandle = dotnet_connect(host, port, isEncrypted ? 1 : 0, &OnPacketReceivedS, &OnDisconnectedS);
    this->_handle.store(newHandle, std::memory_order_release);

    if (newHandle > 0)
    {
        if (gameInbox)
        {
            _inboxHandle = newHandle;
            Network::IncomingPacketQueue::Instance().Open(newHandle);
        }
        else
        {
            _callbackInbox = Network::QueuedPacketCallbacks::Instance().Open(newHandle, packetHandler);
        }
        _chatServer    = new PacketFunctions_ChatServer();
        _connectServer = new PacketFunctions_ConnectServer();
        _gameServer    = new PacketFunctions_ClientToServer();

        _chatServer->SetHandle(newHandle);
        _connectServer->SetHandle(newHandle);
        _gameServer->SetHandle(newHandle);

        {
            std::unique_lock lock(g_connectionsMutex);
            InsertConnectionLocked(newHandle, this);
        }

        if (dotnet_beginreceive)
        {
            dotnet_beginreceive(newHandle);
        }
    }
}

Connection::~Connection()
{
    Close();

    SafeDelete(_chatServer);
    SafeDelete(_connectServer);
    SafeDelete(_gameServer);
}

void Connection::DrainIncomingPackets(void (*processor)(const BYTE*, int32_t))
{
    Network::IncomingPacketQueue::Instance().DrainTo(processor);
    Network::QueuedPacketCallbacks::Instance().Drain();
    FinalizeDrainedDisconnects();
}

bool Connection::IsConnected()
{
    return this->_handle.load(std::memory_order_acquire) > 0;
}

void Connection::Send(const BYTE* data, const int32_t size)
{
    if (this->_remoteDisconnected.load(std::memory_order_acquire))
    {
        return;
    }

    const int32_t handle = this->_handle.load(std::memory_order_acquire);
    if (handle <= 0 || data == nullptr || size <= 0)
    {
        return;
    }

    if (!dotnet_send)
    {
        ReportDotNetError("ConnectionManager_Send");
        return;
    }

    dotnet_send(handle, data, size);
}

void Connection::Close()
{
    Network::QueuedPacketCallbacks::Instance().Close(_callbackInbox);
    if (_inboxHandle != 0)
        Network::IncomingPacketQueue::Instance().Close(_inboxHandle);
    int32_t handle = 0;
    {
        std::unique_lock lock(g_connectionsMutex);
        if (_disconnectDeferred)
        {
            _disconnectDeferred = false;
            g_pendingDeferredDisconnects.fetch_sub(1, std::memory_order_acq_rel);
        }
        handle = this->_handle.exchange(0, std::memory_order_acq_rel);
        if (handle > 0)
        {
            EraseConnectionLocked(handle, this);
        }
    }

    if (handle > 0 && dotnet_disconnect)
    {
        dotnet_disconnect(handle);
    }
}

bool Connection::HasPendingIncomingPackets() const
{
    if (_callbackInbox)
    {
        return Network::QueuedPacketCallbacks::Instance().HasPending(_callbackInbox);
    }
    if (_inboxHandle != 0)
    {
        return Network::IncomingPacketQueue::Instance().HasPending(_inboxHandle);
    }
    return false;
}

void Connection::FinalizeDrainedDisconnects()
{
    if (g_pendingDeferredDisconnects.load(std::memory_order_acquire) == 0)
    {
        return;
    }

    std::unique_lock lock(g_connectionsMutex);
    auto tryFinalize = [](Connection* connection) -> bool {
        if (connection == nullptr || !connection->_disconnectDeferred ||
            connection->HasPendingIncomingPackets())
        {
            return false;
        }
        connection->_disconnectDeferred = false;
        g_pendingDeferredDisconnects.fetch_sub(1, std::memory_order_acq_rel);
        connection->_handle.store(0, std::memory_order_release);
        return true;
    };

    for (Connection*& slot : g_directConnections)
    {
        if (tryFinalize(slot))
        {
            slot = nullptr;
        }
    }

    for (std::size_t i = 0; i < g_overflowConnections.size();)
    {
        if (tryFinalize(g_overflowConnections[i].second))
        {
            g_overflowConnections[i] = g_overflowConnections.back();
            g_overflowConnections.pop_back();
            continue;
        }
        ++i;
    }
}

// Caller must hold std::unique_lock(g_connectionsMutex).
// Half-close the inbox and defer clearing _handle until pre-EOF packets drain on the main loop;
// Connection::Close() still closes immediately on local teardown.
void Connection::OnDisconnected()
{
    if (this->_handle.load(std::memory_order_acquire) <= 0)
    {
        return;
    }

    this->_remoteDisconnected.store(true, std::memory_order_release);
    if (_callbackInbox)
    {
        Network::QueuedPacketCallbacks::Instance().HalfClose(_callbackInbox);
    }
    if (_inboxHandle != 0)
    {
        Network::IncomingPacketQueue::Instance().HalfClose(_inboxHandle);
    }

    if (HasPendingIncomingPackets())
    {
        if (!_disconnectDeferred)
        {
            _disconnectDeferred = true;
            g_pendingDeferredDisconnects.fetch_add(1, std::memory_order_release);
        }
        return;
    }

    if (_disconnectDeferred)
    {
        _disconnectDeferred = false;
        g_pendingDeferredDisconnects.fetch_sub(1, std::memory_order_acq_rel);
    }

    const int32_t handle = this->_handle.exchange(0, std::memory_order_acq_rel);
    if (handle <= 0)
    {
        return;
    }

    EraseConnectionLocked(handle, this);
}

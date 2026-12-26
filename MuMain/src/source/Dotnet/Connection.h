#pragma once

#include "stdafx.h"

#include <coreclr_delegates.h>

#include "PacketFunctions_ChatServer.h"
#include "PacketFunctions_ConnectServer.h"
#include "PacketFunctions_ClientToServer.h"

#include "Network/QueuedPacketCallbacks.h"

#include <atomic>
#include <cwchar>

#include "ClientLibraryResolver.h"

#ifdef _WIN32
#include "Core/Platform/WinCompat.h"
#define symLoad(handle, name) ((handle) ? ::GetProcAddress((handle), (name)) : nullptr)
#else
#include "dlfcn.h"
#include <array>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <TargetConditionals.h>
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif
#define symLoad(handle, name) ((handle) ? ::dlsym((handle), (name)) : nullptr)
#endif

#ifdef _WIN32
inline constexpr char MUniqueClientLibraryFileName[] = "MUnique.Client.Library.dll";
#elif defined(__APPLE__)
#if TARGET_OS_IPHONE
inline constexpr char MUniqueClientLibraryFileName[] = "libMUnique.Client.Library.dylib";
#else
inline constexpr char MUniqueClientLibraryFileName[] = "MUnique.Client.Library.dylib";
#endif
#elif defined(__ANDROID__) || defined(__OHOS__)
inline constexpr char MUniqueClientLibraryFileName[] = "libMUnique.Client.Library.so";
#else
inline constexpr char MUniqueClientLibraryFileName[] = "MUnique.Client.Library.so";
#endif

namespace DotNetBridge
{
constexpr ClientLibraryPlatform CurrentClientLibraryPlatform() noexcept
{
#ifdef _WIN32
    return ClientLibraryPlatform::Windows;
#elif defined(__APPLE__)
#if TARGET_OS_IPHONE
    return ClientLibraryPlatform::iOS;
#else
    return ClientLibraryPlatform::macOS;
#endif
#elif defined(__ANDROID__)
    return ClientLibraryPlatform::Android;
#elif defined(__OHOS__)
    return ClientLibraryPlatform::HarmonyOS;
#else
    return ClientLibraryPlatform::Linux;
#endif
}

static_assert(
    std::string_view(MUniqueClientLibraryFileName) ==
        GetClientLibraryFileName(CurrentClientLibraryPlatform()),
    "MUniqueClientLibraryFileName must stay in sync with ClientLibraryResolver");
}  // namespace DotNetBridge

// Construct-on-first-use: the library handle is loaded lazily on first access.
// The inline dotnet_* symbol globals (defined in other translation units) load
// through this handle during their own dynamic initialization, so a plain inline
// global here would risk a static-initialization-order fiasco. A function-local
// static is initialized on first call instead, which is well-defined. The macro
// keeps every existing call site (`munique_client_library_handle`) unchanged.
#ifdef _WIN32
inline HINSTANCE get_munique_client_library_handle()
{
    static const HINSTANCE handle = []() -> HINSTANCE {
        HINSTANCE h = LoadLibraryW(L"MUnique.Client.Library.dll");
        return h;
    }();
    return handle;
}
#else
inline void* get_munique_client_library_handle()
{
    // Native AOT emits a platform-native shared library next to the executable.
    // Resolve that executable directory first so launching from another working
    // directory still works, then fall back to the platform loader search path.
    // Not const-qualified return: dlsym() takes a non-const void* handle.
    static void* const handle = []() -> void* {
#ifdef __APPLE__
        std::array<char, 4096> executableBuffer{};
        uint32_t               bufferSize = static_cast<uint32_t>(executableBuffer.size());
        std::string            executablePath;
        if (_NSGetExecutablePath(executableBuffer.data(), &bufferSize) == 0)
        {
            executablePath.assign(executableBuffer.data());
        }
        else if (bufferSize > executableBuffer.size())
        {
            std::vector<char> expandedBuffer(bufferSize);
            if (_NSGetExecutablePath(expandedBuffer.data(), &bufferSize) == 0)
            {
                executablePath.assign(expandedBuffer.data());
            }
        }
#else
        std::array<char, 4096> executableBuffer{};
        const ssize_t     length = ::readlink("/proc/self/exe", executableBuffer.data(), executableBuffer.size() - 1);
        const std::string executablePath =
            length > 0 ? std::string(executableBuffer.data(), static_cast<size_t>(length)) : std::string();
#endif
        const auto candidates = DotNetBridge::BuildClientLibraryCandidates(
            DotNetBridge::CurrentClientLibraryPlatform(), executablePath);
        for (const std::string& candidate : candidates)
        {
            if (void* loadedLibrary = dlopen(candidate.c_str(), RTLD_LAZY))
            {
                return loadedLibrary;
            }
        }
        return nullptr;
    }();
    return handle;
}
#endif
#define munique_client_library_handle get_munique_client_library_handle()

namespace DotNetBridge
{
void ReportDotNetError(const char* detail);
bool IsManagedLibraryAvailable();

template <typename T> T LoadManagedSymbol(const char* name)
{
    if (!IsManagedLibraryAvailable())
    {
        return nullptr;
    }

    const auto handle = munique_client_library_handle;
    const auto symbol = reinterpret_cast<T>(symLoad(handle, name));
    if (!symbol)
    {
        ReportDotNetError(name);
    }

    return symbol;
}

template <typename Fn> struct NonNullManagedSymbolHelper;

template <typename... Args> struct NonNullManagedSymbolHelper<void(CORECLR_DELEGATE_CALLTYPE*)(Args...)>
{
    static void CORECLR_DELEGATE_CALLTYPE Fallback(Args...)
    {
        ReportDotNetError("missing managed packet export");
    }

    static auto Bind(const char* name) noexcept -> void(CORECLR_DELEGATE_CALLTYPE*)(Args...)
    {
        const auto handle = munique_client_library_handle;
        if (handle)
        {
            if (const auto sym = reinterpret_cast<void(CORECLR_DELEGATE_CALLTYPE*)(Args...)>(symLoad(handle, name)))
            {
                return sym;
            }
        }
        return &Fallback;
    }
};

template <typename Fn> Fn BindManagedPacketSymbol(const char* name) noexcept
{
    return NonNullManagedSymbolHelper<Fn>::Bind(name);
}
}

using DotNetBridge::BindManagedPacketSymbol;
using DotNetBridge::LoadManagedSymbol;

class Connection
{
private:
    static void CORECLR_DELEGATE_CALLTYPE OnPacketReceivedS(int32_t handle, int32_t size, BYTE* data);
    static void CORECLR_DELEGATE_CALLTYPE OnDisconnectedS(int32_t handle);

    PacketFunctions_ChatServer*     _chatServer    = {};
    PacketFunctions_ConnectServer*  _connectServer = {};
    PacketFunctions_ClientToServer* _gameServer    = {};

    std::atomic<int32_t> _handle{0};
    std::atomic<bool>    _remoteDisconnected{false};
    bool                 _disconnectDeferred = false; // guarded by g_connectionsMutex

    int32_t _inboxHandle = 0; // immutable once the receive loop is published
    void OnDisconnected();
    bool HasPendingIncomingPackets() const;
    static void FinalizeDrainedDisconnects();
    Network::QueuedPacketCallbacks::SessionPtr _callbackInbox;

public:
    struct GameInbox {};
    using PacketHandler = void (*)(int32_t, const BYTE*, int32_t);
    Connection(const wchar_t* host, int32_t port, bool isEncrypted, PacketHandler packetHandler)
        : Connection(host, port, isEncrypted, packetHandler, false) {}
    Connection(const wchar_t* host, int32_t port, bool isEncrypted, GameInbox)
        : Connection(host, port, isEncrypted, nullptr, true) {}
private:
    Connection(const wchar_t* host, int32_t port, bool isEncrypted, PacketHandler packetHandler, bool gameInbox);

public:
    ~Connection();

    // Called once by the main loop; both game and auxiliary connection handlers run there.
    static void DrainIncomingPackets(void (*processor)(const BYTE*, int32_t));
    bool IsConnected();
    void Send(const BYTE* data, const int32_t length);
    void Close();

    int32_t GetHandle() const { return _handle.load(std::memory_order_acquire); }

    PacketFunctions_ChatServer*     ToChatServer() const { return _chatServer; }
    PacketFunctions_ConnectServer*  ToConnectServer() const { return _connectServer; }
    PacketFunctions_ClientToServer* ToGameServer() const { return _gameServer; }
};

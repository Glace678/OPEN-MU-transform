// Portable shims for the Win32 timer / wide-string / path helpers the engine
// calls (issue #462, Phase 3). On Windows these come from the SDK/CRT, so this
// header is empty there; elsewhere it maps them onto the standard library.
#pragma once

#ifndef _WIN32

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <pthread.h>
#include <cstdlib>
#include <cstring>  // strlen
#include <ctime>    // tzset
#include <cwchar>
#include <cwctype>
#include <string>
#include <strings.h>  // strcasecmp
#include <thread>     // Sleep
#include <type_traits>
#include <unistd.h>                     // readlink
#if defined(__APPLE__)
#include <mach-o/dyld.h>                // _NSGetExecutablePath
#endif
#include "Core/Platform/WinCompat.h"    // DWORD, FILE handle types
#include "Core/Platform/WinNls.h"       // MultiByteToWideChar / CP_UTF8
#include "Core/Platform/PathResolve.h"  // MuResolvePath
#include "Core/Platform/SecureCrt.h"    // _vsnwprintf, va_list

namespace mu_detail
{
// Non-zero baseline offset (1 hour) so startup cooldown checks like
// `GetTickCount64() - CooldownMs` do not underflow immediately after launch.
inline constexpr std::uint64_t kInitialTickOffsetMs = 3600000ULL;

// Shared monotonic epoch so GetTickCount(), timeGetTime(), and GetTickCount64() agree.
inline std::chrono::steady_clock::time_point tickEpoch()
{
    static const std::chrono::steady_clock::time_point epoch = std::chrono::steady_clock::now();
    return epoch;
}

inline std::uint64_t tickMilliseconds()
{
    using namespace std::chrono;
    const auto elapsedMs = duration_cast<milliseconds>(steady_clock::now() - tickEpoch()).count();
    return kInitialTickOffsetMs + static_cast<std::uint64_t>(elapsedMs > 0 ? elapsedMs : 0);
}

#if defined(__APPLE__)
inline std::string readExecutablePathUtf8()
{
    constexpr std::uint32_t kInitialPathCapacity = 1024u;
    constexpr std::uint32_t kMaxPathCapacity     = 32768u;
    std::uint32_t           bufferSize           = kInitialPathCapacity;
    std::string             pathBuffer(bufferSize, '\0');
    if (_NSGetExecutablePath(pathBuffer.data(), &bufferSize) == 0)
    {
        pathBuffer.resize(std::strlen(pathBuffer.c_str()));
        return pathBuffer;
    }
    if (bufferSize == 0 || bufferSize > kMaxPathCapacity)
        return {};
    pathBuffer.assign(bufferSize, '\0');
    if (_NSGetExecutablePath(pathBuffer.data(), &bufferSize) != 0)
        return {};
    pathBuffer.resize(std::strlen(pathBuffer.c_str()));
    return pathBuffer;
}
#else
inline std::string readExecutablePathUtf8()
{
    constexpr std::size_t kInitialPathCapacity = 1024u;
    constexpr std::size_t kMaxPathCapacity     = 32768u;
    std::size_t           capacity             = kInitialPathCapacity;
    while (capacity <= kMaxPathCapacity)
    {
        std::string   pathBuffer(capacity, '\0');
        const ssize_t bytesRead = ::readlink("/proc/self/exe", pathBuffer.data(), capacity);
        if (bytesRead <= 0)
            return {};
        if (static_cast<std::size_t>(bytesRead) < capacity)
        {
            pathBuffer.resize(static_cast<std::size_t>(bytesRead));
            return pathBuffer;
        }
        if (capacity == kMaxPathCapacity)
            return {};
        capacity = (capacity > kMaxPathCapacity / 2u) ? kMaxPathCapacity : (capacity * 2u);
    }
    return {};
}
#endif

template <typename ThreadId> inline std::uintptr_t threadIdValue(ThreadId id)
{
    if constexpr (std::is_pointer_v<ThreadId>)
    {
        return reinterpret_cast<std::uintptr_t>(id);
    }
    else
    {
        return static_cast<std::uintptr_t>(id);
    }
}
}

// Milliseconds since process start plus kInitialTickOffsetMs (relative timing).
inline DWORD GetTickCount()
{
    return static_cast<DWORD>(mu_detail::tickMilliseconds());
}
inline DWORD timeGetTime()
{
    return static_cast<DWORD>(mu_detail::tickMilliseconds());
}

// Block the calling thread (Win32 Sleep, milliseconds).
inline void Sleep(DWORD dwMilliseconds)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(dwMilliseconds));
}

// Thread-local error of the last failing call. The shimmed APIs sit on POSIX,
// so errno is that error.
inline DWORD GetLastError()
{
    return static_cast<DWORD>(errno);
}

// winmm timer-resolution requests are no-ops without the Windows scheduler API.
#ifndef TIMERR_NOERROR
#define TIMERR_NOERROR 0
#endif
inline unsigned int timeBeginPeriod(unsigned int)
{
    return TIMERR_NOERROR;
}
inline unsigned int timeEndPeriod(unsigned int)
{
    return TIMERR_NOERROR;
}

// 64-bit millisecond tick (no 49-day wrap).
inline unsigned long long GetTickCount64()
{
    return static_cast<unsigned long long>(mu_detail::tickMilliseconds());
}

// Debug output -> byte-oriented stderr so narrow and wide calls never clash.
inline void OutputDebugStringA(const char* s)
{
    if (s)
        std::fputs(s, stderr);
}
inline void OutputDebugStringW(const wchar_t* s)
{
    if (!s || s[0] == L'\0')
        return;

    const int requiredBytes = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (requiredBytes <= 1)
        return;

    std::string utf8Message(static_cast<std::size_t>(requiredBytes), '\0');
    const int   convertedBytes =
        WideCharToMultiByte(CP_UTF8, 0, s, -1, utf8Message.data(), requiredBytes, nullptr, nullptr);
    if (convertedBytes <= 1)
        return;

    std::fputs(utf8Message.c_str(), stderr);
}
#ifndef OutputDebugString
#define OutputDebugString OutputDebugStringW
#endif

// Non-secure _snwprintf(buf, count, fmt, ...) -> the bounded _vsnwprintf core.
inline int _snwprintf(wchar_t* buf, size_t count, const wchar_t* fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    const int r = _vsnwprintf(buf, count, fmt, a);
    va_end(a);
    return r;
}

inline void _tzset()
{
    ::tzset();
}

// Narrow int -> string (MSVC itoa/_itoa); a leading '-' only for base 10.
inline char* itoa(int value, char* buffer, int radix)
{
    if (!buffer)
        return buffer;
    if (radix < 2 || radix > 36)
    {
        buffer[0] = '\0';
        return buffer;
    }
    const bool   negative = (value < 0 && radix == 10);
    unsigned int v        = negative ? -static_cast<unsigned int>(value) : static_cast<unsigned int>(value);
    char         digits[33];
    int          n = 0;
    do
    {
        const unsigned int d = v % static_cast<unsigned int>(radix);
        digits[n++]          = static_cast<char>(d < 10 ? '0' + d : 'a' + (d - 10));
        v /= static_cast<unsigned int>(radix);
    } while (v != 0);
    int j = 0;
    if (negative)
        buffer[j++] = '-';
    while (n > 0)
        buffer[j++] = digits[--n];
    buffer[j] = '\0';
    return buffer;
}
inline char* _itoa(int value, char* buffer, int radix)
{
    return itoa(value, buffer, radix);
}

// Path of the running executable (Win32 GetModuleFileNameW). The engine only
// queries its own module (hModule == null).
inline DWORD GetModuleFileNameW(HMODULE /*hModule*/, LPWSTR lpFilename, DWORD nSize)
{
    if (!lpFilename || nSize == 0)
        return 0;

    const std::string utf8Path = mu_detail::readExecutablePathUtf8();
    if (utf8Path.empty())
    {
        lpFilename[0] = L'\0';
        return 0;
    }

    // UTF-8 -> wide via the project's own converter (locale-independent, unlike
    // mbstowcs which fails on non-ASCII paths in the default "C" locale).
    const int utf8Length        = static_cast<int>(utf8Path.size());
    const int requiredWideChars = MultiByteToWideChar(CP_UTF8, 0, utf8Path.data(), utf8Length, nullptr, 0);
    if (requiredWideChars <= 0)
    {
        lpFilename[0] = L'\0';
        return 0;
    }

    if (nSize == 1)
    {
        lpFilename[0] = L'\0';
        return 1;
    }

    std::wstring widePath(static_cast<std::size_t>(requiredWideChars), L'\0');
    const int    convertedWideChars =
        MultiByteToWideChar(CP_UTF8, 0, utf8Path.data(), utf8Length, widePath.data(), requiredWideChars);
    if (convertedWideChars <= 0)
    {
        lpFilename[0] = L'\0';
        return 0;
    }

    if (static_cast<DWORD>(convertedWideChars) >= nSize)
    {
        const std::size_t copyCount = static_cast<std::size_t>(nSize - 1);
        std::wmemcpy(lpFilename, widePath.data(), copyCount);
        lpFilename[copyCount] = L'\0';
        return nSize;
    }

    const std::size_t copyCount = static_cast<std::size_t>(convertedWideChars);
    std::wmemcpy(lpFilename, widePath.data(), copyCount);
    lpFilename[copyCount] = L'\0';
    return static_cast<DWORD>(convertedWideChars);
}
#ifndef GetModuleFileName
#define GetModuleFileName GetModuleFileNameW
#endif

// Terminate the process (Win32 ExitProcess). Never returns, like the real one.
[[noreturn]] inline void ExitProcess(UINT uExitCode)
{
    exit(static_cast<int>(uExitCode));
}

// Process / thread identifiers (Win32). Used only to tag temp file names, so
// the POSIX pid / thread id serve the same uniqueness purpose.
inline DWORD GetCurrentProcessId()
{
    return static_cast<DWORD>(::getpid());
}
inline DWORD GetCurrentThreadId()
{
    // pthread_t is 8 bytes on LP64; fold the high half into the low half before
    // truncating so two threads are less likely to collide on the low 32 bits.
    const std::uint64_t id = mu_detail::threadIdValue(pthread_self());
    return static_cast<DWORD>(id ^ (id >> 32));
}

// String length (Win32 lstrlen; the engine builds UNICODE, hence the wide form).
inline int lstrlen(const wchar_t* s)
{
    return s ? static_cast<int>(wcslen(s)) : 0;
}
inline int lstrlen(const char* s)
{
    return s ? static_cast<int>(strlen(s)) : 0;
}

// Wide string -> int.
inline int _wtoi(const wchar_t* s)
{
    return s ? static_cast<int>(wcstol(s, nullptr, 10)) : 0;
}

// Bytes in the multibyte character at c. Narrow strings are UTF-8 on Linux, so
// this is the UTF-8 sequence length taken from the lead byte.
inline size_t _mbclen(const unsigned char* c)
{
    if (!c || *c < 0x80)
        return 1;
    if ((*c & 0xE0) == 0xC0)
        return 2;
    if ((*c & 0xF0) == 0xE0)
        return 3;
    if ((*c & 0xF8) == 0xF0)
        return 4;
    return 1;
}

// Int -> wide string in the given radix (MSVC _itow). A leading '-' is emitted
// only for base 10, matching MSVC; the caller's buffer must be large enough.
inline wchar_t* _itow(int value, wchar_t* buffer, int radix)
{
    if (!buffer)
        return buffer;
    if (radix < 2 || radix > 36)
    {
        buffer[0] = L'\0';
        return buffer;
    }

    const bool negative = (value < 0 && radix == 10);
    // Unsigned negation is well-defined and yields the correct magnitude even
    // for INT_MIN, unlike negating through a (possibly 32-bit) signed long.
    unsigned int v = negative ? -static_cast<unsigned int>(value) : static_cast<unsigned int>(value);

    wchar_t digits[33];
    int     n = 0;
    do
    {
        const unsigned int d = v % static_cast<unsigned int>(radix);
        digits[n++]          = static_cast<wchar_t>(d < 10 ? L'0' + d : L'a' + (d - 10));
        v /= static_cast<unsigned int>(radix);
    } while (v != 0);

    int j = 0;
    if (negative)
        buffer[j++] = L'-';
    while (n > 0)
        buffer[j++] = digits[--n];
    buffer[j] = L'\0';
    return buffer;
}

// Case-insensitive, length-limited wide compare (MSVC _wcsnicmp/wcsnicmp).
inline int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n)
{
    for (size_t i = 0; i < n; ++i)
    {
        const wint_t ca = towlower(static_cast<wint_t>(a[i]));
        const wint_t cb = towlower(static_cast<wint_t>(b[i]));
        if (ca != cb)
            return (ca < cb) ? -1 : 1;
        if (a[i] == L'\0')
            break;
    }
    return 0;
}
inline int wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n)
{
    return _wcsnicmp(a, b, n);
}

// Case-insensitive compares.
inline int _wcsicmp(const wchar_t* a, const wchar_t* b)
{
    return wcscasecmp(a, b);
}
inline int wcsicmp(const wchar_t* a, const wchar_t* b)
{
    return wcscasecmp(a, b);
}
inline int _stricmp(const char* a, const char* b)
{
    return strcasecmp(a, b);
}

// In-place wide upper-case.
inline wchar_t* _wcsupr(wchar_t* s)
{
    if (!s)
        return nullptr;
    for (wchar_t* p = s; *p; ++p)
        *p = static_cast<wchar_t>(towupper(*p));
    return s;
}

// Wide fopen: convert the path/mode to UTF-8 and open. The path goes through
// the case-correcting resolver because asset paths are Windows-spelled.
inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode)
{
    if (!path || !mode)
        return nullptr;
    char narrowPath[4096] = {0};
    char narrowMode[16]   = {0};
    if (WideCharToMultiByte(CP_UTF8, 0, path, -1, narrowPath, sizeof(narrowPath) - 1, nullptr, nullptr) == 0)
        return nullptr;
    if (WideCharToMultiByte(CP_UTF8, 0, mode, -1, narrowMode, sizeof(narrowMode) - 1, nullptr, nullptr) == 0)
        return nullptr;
    return fopen(MuResolvePath(narrowPath).c_str(), narrowMode);
}

// Split a wide path into components (POSIX has no drive). Matches MSVC's
// _wsplitpath: any output may be null; `ext` keeps its leading dot.
inline void _wsplitpath(const wchar_t* path, wchar_t* drive, wchar_t* dir, wchar_t* fname, wchar_t* ext)
{
    if (!path)
        return;
    if (drive)
        drive[0] = L'\0';

    const wchar_t* lastSep = nullptr;
    for (const wchar_t* p = path; *p; ++p)
        if (*p == L'/' || *p == L'\\')
            lastSep = p;
    const wchar_t* nameStart = lastSep ? lastSep + 1 : path;

    if (dir)
    {
        const size_t dlen = static_cast<size_t>(nameStart - path);
        wmemcpy(dir, path, dlen);
        dir[dlen] = L'\0';
    }

    const wchar_t* dot = nullptr;
    for (const wchar_t* p = nameStart; *p; ++p)
        if (*p == L'.')
            dot = p;

    if (fname)
    {
        const size_t flen = dot ? static_cast<size_t>(dot - nameStart) : wcslen(nameStart);
        wmemcpy(fname, nameStart, flen);
        fname[flen] = L'\0';
    }
    if (ext)
    {
        if (dot)
            wcscpy(ext, dot);
        else
            ext[0] = L'\0';
    }
}

#endif  // !_WIN32

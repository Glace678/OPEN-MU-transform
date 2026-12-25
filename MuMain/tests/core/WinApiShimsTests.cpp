// Regression tests for non-Windows WinApiShims.h contracts:
// executable path truncation/retry, monotonic tick baseline, and byte-oriented stderr logging.
#include <doctest.h>

#include "Core/Platform/WinApiShims.h"

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <unistd.h>

namespace
{
class StderrPipeCapture
{
public:
    StderrPipeCapture()
    {
        std::fflush(stderr);
        if (::pipe(m_pipeFds) != 0)
            return;
        m_savedStderrFd = ::dup(STDERR_FILENO);
        if (m_savedStderrFd < 0)
        {
            closePipe();
            return;
        }
        if (::dup2(m_pipeFds[1], STDERR_FILENO) < 0)
        {
            ::close(m_savedStderrFd);
            m_savedStderrFd = -1;
            closePipe();
            return;
        }
        ::close(m_pipeFds[1]);
        m_pipeFds[1] = -1;
        m_active     = true;
    }

    ~StderrPipeCapture()
    {
        restoreStderr();
        closePipe();
    }

    bool IsActive() const
    {
        return m_active;
    }

    std::string FinishAndRead()
    {
        restoreStderr();
        std::string captured;
        if (m_pipeFds[0] < 0)
            return captured;

        char    chunk[256];
        ssize_t bytesRead = 0;
        while ((bytesRead = ::read(m_pipeFds[0], chunk, sizeof(chunk))) > 0)
            captured.append(chunk, static_cast<std::size_t>(bytesRead));
        ::close(m_pipeFds[0]);
        m_pipeFds[0] = -1;
        return captured;
    }

private:
    void restoreStderr()
    {
        if (!m_active)
            return;
        std::fflush(stderr);
        ::dup2(m_savedStderrFd, STDERR_FILENO);
        ::close(m_savedStderrFd);
        m_savedStderrFd = -1;
        m_active        = false;
    }

    void closePipe()
    {
        if (m_pipeFds[0] >= 0)
        {
            ::close(m_pipeFds[0]);
            m_pipeFds[0] = -1;
        }
        if (m_pipeFds[1] >= 0)
        {
            ::close(m_pipeFds[1]);
            m_pipeFds[1] = -1;
        }
    }

    int  m_pipeFds[2]{-1, -1};
    int  m_savedStderrFd = -1;
    bool m_active        = false;
};

std::wstring QueryFullModulePath()
{
    std::wstring pathBuffer(4096, L'\0');
    const DWORD  length = GetModuleFileNameW(nullptr, pathBuffer.data(), static_cast<DWORD>(pathBuffer.size()));
    REQUIRE(length > 4);
    REQUIRE(length < pathBuffer.size());
    CHECK(pathBuffer[length] == L'\0');
    pathBuffer.resize(static_cast<std::size_t>(length));
    return pathBuffer;
}
}

TEST_CASE("GetModuleFileNameW guards null pointers and zero-length buffers")
{
    CHECK(GetModuleFileNameW(nullptr, nullptr, 0) == 0);
    CHECK(GetModuleFileNameW(nullptr, nullptr, 16) == 0);

    wchar_t sentinel[2] = {L'X', L'Y'};
    CHECK(GetModuleFileNameW(nullptr, sentinel, 0) == 0);
    CHECK(sentinel[0] == L'X');
    CHECK(sentinel[1] == L'Y');
}

TEST_CASE("GetModuleFileNameW handles nSize == 1 without out-of-bounds write")
{
    auto singleCharBuffer = std::make_unique<wchar_t[]>(1);
    singleCharBuffer[0]   = L'Z';

    const DWORD result = GetModuleFileNameW(nullptr, singleCharBuffer.get(), 1);
    CHECK(result == 1);
    CHECK(singleCharBuffer[0] == L'\0');
}

TEST_CASE("GetModuleFileNameW truncates small buffers and satisfies Win32 grow-buffer retry loops")
{
    const std::wstring fullPath = QueryFullModulePath();
    const DWORD        fullLen  = static_cast<DWORD>(fullPath.size());

    auto        smallBuffer = std::make_unique<wchar_t[]>(4);
    const DWORD smallResult = GetModuleFileNameW(nullptr, smallBuffer.get(), 4);
    CHECK(smallResult == 4);
    CHECK(smallBuffer[3] == L'\0');
    CHECK(std::wstring(smallBuffer.get()) == fullPath.substr(0, 3));

    auto        exactTooSmall = std::make_unique<wchar_t[]>(fullLen);
    const DWORD boundaryRes   = GetModuleFileNameW(nullptr, exactTooSmall.get(), fullLen);
    CHECK(boundaryRes == fullLen);
    CHECK(exactTooSmall[fullLen - 1] == L'\0');
    CHECK(std::wstring(exactTooSmall.get()) == fullPath.substr(0, fullLen - 1));

    auto        exactFit    = std::make_unique<wchar_t[]>(fullLen + 1);
    const DWORD exactFitRes = GetModuleFileNameW(nullptr, exactFit.get(), fullLen + 1);
    CHECK(exactFitRes == fullLen);
    CHECK(exactFit[fullLen] == L'\0');
    CHECK(std::wstring(exactFit.get()) == fullPath);

    std::wstring retryBuffer(4, L'\0');
    DWORD        retryLen = 0;
    while (retryBuffer.size() <= 32768)
    {
        retryLen = GetModuleFileNameW(nullptr, retryBuffer.data(), static_cast<DWORD>(retryBuffer.size()));
        REQUIRE(retryLen != 0);
        if (retryLen < retryBuffer.size() - 1)
        {
            retryBuffer.resize(static_cast<std::size_t>(retryLen));
            break;
        }
        retryBuffer.resize(retryBuffer.size() * 2, L'\0');
    }
    CHECK(retryBuffer == fullPath);
}

TEST_CASE("Monotonic tick shims start above startup cooldowns and stay synchronized")
{
    constexpr std::uint64_t kMaxStartupCooldownMs = 300000ULL;
    constexpr std::uint64_t kMacroCooldownMs      = 4000ULL;

    const DWORD              tick32Start = GetTickCount();
    const DWORD              timeMsStart = timeGetTime();
    const unsigned long long tick64Start = GetTickCount64();

    CHECK(tick64Start >= mu_detail::kInitialTickOffsetMs);
    CHECK(tick64Start > kMaxStartupCooldownMs);
    CHECK(tick32Start >= mu_detail::kInitialTickOffsetMs);
    CHECK(timeMsStart >= mu_detail::kInitialTickOffsetMs);
    CHECK(tick64Start - kMacroCooldownMs < tick64Start);
    CHECK(tick64Start - kMaxStartupCooldownMs < tick64Start);

    const std::uint64_t tick32Diff =
        (tick64Start >= tick32Start) ? (tick64Start - tick32Start) : (tick32Start - tick64Start);
    const std::uint64_t timeMsDiff =
        (tick64Start >= timeMsStart) ? (tick64Start - timeMsStart) : (timeMsStart - tick64Start);
    CHECK(tick32Diff < 1000ULL);
    CHECK(timeMsDiff < 1000ULL);

    Sleep(5);
    const DWORD              tick32After = GetTickCount();
    const DWORD              timeMsAfter = timeGetTime();
    const unsigned long long tick64After = GetTickCount64();
    CHECK(tick32After >= tick32Start);
    CHECK(timeMsAfter >= timeMsStart);
    CHECK(tick64After >= tick64Start);
}

TEST_CASE("Interleaved OutputDebugStringA and OutputDebugStringW preserve all stderr logs")
{
    StderrPipeCapture capture;
    REQUIRE(capture.IsActive());

    OutputDebugStringW(nullptr);
    OutputDebugStringW(L"");
    OutputDebugStringA(nullptr);
    OutputDebugStringW(L"wide-first-\u4f60\u597d\n");
    OutputDebugStringA("narrow-middle\n");
    OutputDebugStringW(L"wide-last-ok\n");
    OutputDebugStringA("narrow-end\n");

    const std::string output = capture.FinishAndRead();
    CHECK(output == "wide-first-\xE4\xBD\xA0\xE5\xA5\xBD\nnarrow-middle\nwide-last-ok\nnarrow-end\n");
}

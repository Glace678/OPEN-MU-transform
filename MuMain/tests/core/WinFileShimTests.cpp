// Regression tests for the POSIX WinFile.h shim: offset fd-0 handle encoding,
// invalid handle guards, EINTR retry, short-transfer completion, zero-byte I/O, and EOF.
#include <doctest.h>

#include "Core/Platform/WinFile.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{
class TemporaryDirectory
{
public:
    TemporaryDirectory()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "openmu-winfile-XXXXXX").string();
        const auto* createdPath = ::mkdtemp(pattern.data());
        if (createdPath == nullptr)
            throw std::runtime_error("Could not create temporary directory for WinFile tests");
        m_directory = createdPath;
    }

    ~TemporaryDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_directory, ignored);
    }

    std::wstring FilePath(const char* fileName) const
    {
        return (m_directory / fileName).wstring();
    }

private:
    std::filesystem::path m_directory;
};

// Saves fd 0 and frees it for the scope so CreateFileW is guaranteed to receive fd 0.
class ScopedFreeFdZero
{
public:
    ScopedFreeFdZero()
    {
        m_savedStdinFd = ::dup(STDIN_FILENO);
        if (m_savedStdinFd < 0)
            throw std::runtime_error("Could not duplicate stdin before freeing fd 0");
        if (::close(STDIN_FILENO) != 0)
        {
            ::close(m_savedStdinFd);
            throw std::runtime_error("Could not close stdin to free fd 0");
        }
    }

    ~ScopedFreeFdZero()
    {
        ::dup2(m_savedStdinFd, STDIN_FILENO);
        ::close(m_savedStdinFd);
    }

private:
    int m_savedStdinFd = -1;
};

class ScopedPipe
{
public:
    ScopedPipe()
    {
        if (::pipe(m_fds) != 0)
            throw std::runtime_error("Could not create POSIX pipe");
    }

    ~ScopedPipe()
    {
        CloseRead();
        CloseWrite();
    }

    HANDLE ReadHandle() const { return mu_detail::FdToHandle(m_fds[0]); }
    HANDLE WriteHandle() const { return mu_detail::FdToHandle(m_fds[1]); }
    int ReadFd() const { return m_fds[0]; }
    int WriteFd() const { return m_fds[1]; }

    void CloseRead()
    {
        if (m_fds[0] >= 0)
        {
            ::close(m_fds[0]);
            m_fds[0] = -1;
        }
    }

    void CloseWrite()
    {
        if (m_fds[1] >= 0)
        {
            ::close(m_fds[1]);
            m_fds[1] = -1;
        }
    }

private:
    int m_fds[2] = {-1, -1};
};

volatile std::sig_atomic_t g_alarmSignalCount = 0;

void OnAlarmSignal(int /*signalNumber*/)
{
    g_alarmSignalCount = g_alarmSignalCount + 1;
}

class ScopedAlarmHandler
{
public:
    ScopedAlarmHandler()
    {
        g_alarmSignalCount = 0;
        struct sigaction action{};
        action.sa_handler = OnAlarmSignal;
        sigemptyset(&action.sa_mask);
        action.sa_flags = 0;  // Omit SA_RESTART so blocking syscalls return EINTR.
        if (::sigaction(SIGALRM, &action, &m_previousAction) != 0)
            throw std::runtime_error("Could not install SIGALRM handler");
    }

    ~ScopedAlarmHandler()
    {
        struct itimerval disabledTimer{};
        ::setitimer(ITIMER_REAL, &disabledTimer, nullptr);
        ::sigaction(SIGALRM, &m_previousAction, nullptr);
    }

private:
    struct sigaction m_previousAction{};
};

void WriteAllRaw(int fd, const std::uint8_t* data, std::size_t byteCount)
{
    std::size_t totalWritten = 0;
    while (totalWritten < byteCount)
    {
        const ssize_t written = ::write(fd, data + totalWritten, byteCount - totalWritten);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            break;
        totalWritten += static_cast<std::size_t>(written);
    }
}
}  // namespace

TEST_CASE("WinFile shim encodes descriptor 0 as a valid non-null handle and closes it cleanly")
{
    TemporaryDirectory tempDir;
    const std::wstring filePath = tempDir.FilePath("fd-zero.bin");
    const std::string payload = "descriptor-zero-roundtrip-payload";

    ScopedFreeFdZero freeFdZero;
    HANDLE fileHandle = CreateFileW(
        filePath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(fileHandle != INVALID_HANDLE_VALUE);
    REQUIRE(fileHandle != nullptr);
    CHECK(MuFileHandleValid(fileHandle));
    CHECK(mu_detail::HandleToFd(fileHandle) == 0);

    DWORD bytesWritten = 0;
    REQUIRE(WriteFile(fileHandle, payload.data(), static_cast<DWORD>(payload.size()), &bytesWritten, nullptr) == TRUE);
    CHECK(bytesWritten == payload.size());
    CHECK(GetFileSize(fileHandle, nullptr) == payload.size());
    CHECK(SetFilePointer(fileHandle, 0, nullptr, FILE_BEGIN) == 0);

    std::string readBack(payload.size(), '\0');
    DWORD bytesRead = 0;
    REQUIRE(ReadFile(fileHandle, readBack.data(), static_cast<DWORD>(readBack.size()), &bytesRead, nullptr) == TRUE);
    CHECK(bytesRead == payload.size());
    CHECK(readBack == payload);

    REQUIRE(CloseHandle(fileHandle) == TRUE);
    errno = 0;
    const int fdFlags = ::fcntl(0, F_GETFD);
    const int fdCheckErrno = errno;
    CHECK(fdFlags == -1);
    CHECK(fdCheckErrno == EBADF);
}

TEST_CASE("WinFile shim rejects invalid handles and null non-zero I/O buffers")
{
    const HANDLE invalidHandles[] = {
        nullptr,
        INVALID_HANDLE_VALUE,
        reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-2)),
    };

    char buffer[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    for (HANDLE invalidHandle : invalidHandles)
    {
        CHECK_FALSE(MuFileHandleValid(invalidHandle));

        DWORD transferred = 99;
        CHECK(ReadFile(invalidHandle, buffer, sizeof(buffer), &transferred, nullptr) == FALSE);
        CHECK(transferred == 0);

        transferred = 99;
        CHECK(WriteFile(invalidHandle, buffer, sizeof(buffer), &transferred, nullptr) == FALSE);
        CHECK(transferred == 0);

        CHECK(CloseHandle(invalidHandle) == FALSE);
        CHECK(SetFilePointer(invalidHandle, 0, nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER);
        CHECK(GetFileSize(invalidHandle, nullptr) == INVALID_FILE_SIZE);
    }

    TemporaryDirectory tempDir;
    const std::wstring filePath = tempDir.FilePath("null-buffer.bin");
    HANDLE fileHandle = CreateFileW(
        filePath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(fileHandle != INVALID_HANDLE_VALUE);

    DWORD transferred = 99;
    CHECK(ReadFile(fileHandle, nullptr, 4, &transferred, nullptr) == FALSE);
    CHECK(transferred == 0);

    transferred = 99;
    CHECK(WriteFile(fileHandle, nullptr, 4, &transferred, nullptr) == FALSE);
    CHECK(transferred == 0);

    CHECK(CloseHandle(fileHandle) == TRUE);
}

TEST_CASE("ReadFile retries across SIGALRM without SA_RESTART and assembles short pipe reads")
{
    ScopedPipe pipeHandles;
    ScopedAlarmHandler alarmHandler;

    constexpr std::size_t kTotalBytes = 64;
    constexpr std::size_t kFirstChunkBytes = 24;
    std::vector<std::uint8_t> expected(kTotalBytes);
    for (std::size_t index = 0; index < kTotalBytes; ++index)
        expected[index] = static_cast<std::uint8_t>((index * 13 + 7) & 0xFF);

    sigset_t alarmMask{};
    sigemptyset(&alarmMask);
    sigaddset(&alarmMask, SIGALRM);
    sigset_t previousMask{};
    REQUIRE(::pthread_sigmask(SIG_BLOCK, &alarmMask, &previousMask) == 0);

    // Writer inherits SIGALRM blocked so the signal interrupts the main thread's ::read.
    std::thread writer([&pipeHandles, &expected]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(35));
        WriteAllRaw(pipeHandles.WriteFd(), expected.data(), kFirstChunkBytes);
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        WriteAllRaw(pipeHandles.WriteFd(), expected.data() + kFirstChunkBytes, kTotalBytes - kFirstChunkBytes);
    });

    REQUIRE(::pthread_sigmask(SIG_SETMASK, &previousMask, nullptr) == 0);

    struct itimerval timerSpec{};
    timerSpec.it_value.tv_usec = 10000;
    timerSpec.it_interval.tv_usec = 10000;
    REQUIRE(::setitimer(ITIMER_REAL, &timerSpec, nullptr) == 0);

    std::vector<std::uint8_t> actual(kTotalBytes, 0);
    DWORD bytesRead = 0;
    const BOOL readSucceeded = ReadFile(pipeHandles.ReadHandle(), actual.data(), kTotalBytes, &bytesRead, nullptr);

    writer.join();

    CHECK(readSucceeded == TRUE);
    CHECK(bytesRead == kTotalBytes);
    CHECK(g_alarmSignalCount >= 1);
    CHECK(actual == expected);
}

TEST_CASE("WriteFile completes a 131072-byte pipe transfer across partial POSIX writes")
{
    ScopedPipe pipeHandles;
    constexpr std::size_t kPayloadBytes = 131072;
    std::vector<std::uint8_t> payload(kPayloadBytes);
    for (std::size_t index = 0; index < kPayloadBytes; ++index)
        payload[index] = static_cast<std::uint8_t>((index * 31 + 3) & 0xFF);

    std::vector<std::uint8_t> received;
    received.reserve(kPayloadBytes);
    std::thread reader([&pipeHandles, &received]() {
        std::uint8_t chunk[4096];
        while (received.size() < kPayloadBytes)
        {
            const ssize_t readCount = ::read(pipeHandles.ReadFd(), chunk, sizeof(chunk));
            if (readCount < 0 && errno == EINTR)
                continue;
            if (readCount <= 0)
                break;
            received.insert(received.end(), chunk, chunk + readCount);
        }
    });

    DWORD bytesWritten = 0;
    const BOOL writeSucceeded = WriteFile(
        pipeHandles.WriteHandle(), payload.data(), static_cast<DWORD>(payload.size()), &bytesWritten, nullptr);
    pipeHandles.CloseWrite();
    reader.join();

    CHECK(writeSucceeded == TRUE);
    CHECK(bytesWritten == kPayloadBytes);
    CHECK(received == payload);
}

TEST_CASE("ReadFile and WriteFile handle zero-byte transfers and EOF cleanly")
{
    TemporaryDirectory tempDir;
    const std::wstring filePath = tempDir.FilePath("zero-and-eof.bin");
    HANDLE fileHandle = CreateFileW(
        filePath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(fileHandle != INVALID_HANDLE_VALUE);

    char scratch[32] = {};
    DWORD transferred = 42;
    CHECK(WriteFile(fileHandle, nullptr, 0, &transferred, nullptr) == TRUE);
    CHECK(transferred == 0);

    transferred = 42;
    CHECK(WriteFile(fileHandle, scratch, 0, &transferred, nullptr) == TRUE);
    CHECK(transferred == 0);

    transferred = 42;
    CHECK(ReadFile(fileHandle, nullptr, 0, &transferred, nullptr) == TRUE);
    CHECK(transferred == 0);

    transferred = 42;
    CHECK(ReadFile(fileHandle, scratch, 0, &transferred, nullptr) == TRUE);
    CHECK(transferred == 0);

    const std::string shortPayload = "short-eof";
    REQUIRE(WriteFile(fileHandle, shortPayload.data(), static_cast<DWORD>(shortPayload.size()), &transferred, nullptr)
            == TRUE);
    CHECK(transferred == shortPayload.size());
    REQUIRE(SetFilePointer(fileHandle, 0, nullptr, FILE_BEGIN) == 0);

    std::string readBuffer(32, '\0');
    REQUIRE(ReadFile(fileHandle, readBuffer.data(), static_cast<DWORD>(readBuffer.size()), &transferred, nullptr)
            == TRUE);
    CHECK(transferred == shortPayload.size());
    CHECK(readBuffer.substr(0, transferred) == shortPayload);

    transferred = 42;
    REQUIRE(ReadFile(fileHandle, readBuffer.data(), static_cast<DWORD>(readBuffer.size()), &transferred, nullptr)
            == TRUE);
    CHECK(transferred == 0);

    CHECK(CloseHandle(fileHandle) == TRUE);
}

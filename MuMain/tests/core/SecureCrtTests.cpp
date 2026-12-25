// Responsibility: Regression tests for the non-Windows SecureCrt.h shims.
// Entry: Registered as core_secure_crt_tests via doctest under MuMain/tests/core.
// Collaborators: Core/Platform/SecureCrt.h, WinNls.cpp, PathResolve.cpp.
// Invariants: Source scans never read past caller bounds; _wfopen_s clears *pFile on every error.
#include <doctest.h>

#include "Core/Platform/SecureCrt.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
class TemporaryTestFile
{
public:
    explicit TemporaryTestFile(const std::string& contents)
    {
        auto pattern = (std::filesystem::temp_directory_path() / "openmu-crt-XXXXXX").string();
        const auto* directory = mkdtemp(pattern.data());
        if (directory == nullptr)
            throw std::runtime_error("Could not create temporary directory");
        m_directory = directory;
        m_path = (m_directory / "sample.txt").wstring();
        std::ofstream file(std::filesystem::path(m_path), std::ios::binary);
        file << contents;
        if (!file.good())
            throw std::runtime_error("Could not write temporary file");
    }

    ~TemporaryTestFile()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_directory, ignored);
    }

    const wchar_t* Path() const { return m_path.c_str(); }

private:
    std::filesystem::path m_directory;
    std::wstring m_path;
};

// Allocates an exact-sized wide buffer with no trailing null terminator so ASan
// catches any out-of-bounds read past elementCount.
std::unique_ptr<wchar_t[]> MakeUnterminatedBuffer(const wchar_t* chars, size_t elementCount)
{
    auto buffer = std::make_unique<wchar_t[]>(elementCount);
    wmemcpy(buffer.get(), chars, elementCount);
    return buffer;
}
}  // namespace

TEST_CASE("wcsncpy_s bounds source scan on non-null-terminated buffers")
{
    const auto rawSource = MakeUnterminatedBuffer(L"ABCD", 4);

    wchar_t exactDst[5] = {L'X', L'X', L'X', L'X', L'X'};
    CHECK(wcsncpy_s(exactDst, 5, rawSource.get(), 4) == 0);
    CHECK(std::wstring(exactDst) == L"ABCD");

    wchar_t partialDst[4] = {L'X', L'X', L'X', L'X'};
    CHECK(wcsncpy_s(partialDst, 4, rawSource.get(), 3) == 0);
    CHECK(std::wstring(partialDst) == L"ABC");

    wchar_t truncDst[4] = {L'X', L'X', L'X', L'X'};
    CHECK(wcsncpy_s(truncDst, 4, rawSource.get(), _TRUNCATE) == 0);
    CHECK(std::wstring(truncDst) == L"ABC");
}

TEST_CASE("wcsncpy_s handles edge counts, null source, and ERANGE clearing")
{
    const auto rawSource = MakeUnterminatedBuffer(L"ABCD", 4);

    wchar_t singleSlot[1] = {L'Z'};
    CHECK(wcsncpy_s(singleSlot, 1, rawSource.get(), _TRUNCATE) == 0);
    CHECK(singleSlot[0] == L'\0');

    wchar_t overflowDst[4] = {L'A', L'B', L'C', L'\0'};
    CHECK(wcsncpy_s(overflowDst, 4, rawSource.get(), 4) == ERANGE);
    CHECK(overflowDst[0] == L'\0');

    wchar_t nullZeroDst[4] = {L'A', L'B', L'C', L'\0'};
    CHECK(wcsncpy_s(nullZeroDst, 4, nullptr, 0) == 0);
    CHECK(nullZeroDst[0] == L'\0');

    wchar_t nullNonZeroDst[4] = {L'A', L'B', L'C', L'\0'};
    CHECK(wcsncpy_s(nullNonZeroDst, 4, nullptr, 2) == EINVAL);
    CHECK(nullNonZeroDst[0] == L'\0');

    wchar_t normalDst[8] = {};
    CHECK(wcsncpy_s(normalDst, L"hello", 10) == 0);
    CHECK(std::wstring(normalDst) == L"hello");
}

TEST_CASE("wcsncat_s bounds source scan on non-null-terminated buffers")
{
    const auto rawSource = MakeUnterminatedBuffer(L"1234", 4);

    wchar_t exactDst[7] = L"AB";
    CHECK(wcsncat_s(exactDst, 7, rawSource.get(), 4) == 0);
    CHECK(std::wstring(exactDst) == L"AB1234");

    wchar_t partialDst[6] = L"AB";
    CHECK(wcsncat_s(partialDst, 6, rawSource.get(), 3) == 0);
    CHECK(std::wstring(partialDst) == L"AB123");

    wchar_t truncDst[6] = L"AB";
    CHECK(wcsncat_s(truncDst, 6, rawSource.get(), _TRUNCATE) == 0);
    CHECK(std::wstring(truncDst) == L"AB123");
}

TEST_CASE("wcsncat_s handles edge counts, null source, and ERANGE clearing")
{
    const auto rawSource = MakeUnterminatedBuffer(L"1234", 4);

    wchar_t fullDst[3] = L"AB";
    CHECK(wcsncat_s(fullDst, 3, rawSource.get(), _TRUNCATE) == 0);
    CHECK(std::wstring(fullDst) == L"AB");

    wchar_t overflowDst[5] = L"AB";
    CHECK(wcsncat_s(overflowDst, 5, rawSource.get(), 3) == ERANGE);
    CHECK(overflowDst[0] == L'\0');

    wchar_t nullZeroDst[5] = L"AB";
    CHECK(wcsncat_s(nullZeroDst, 5, nullptr, 0) == 0);
    CHECK(std::wstring(nullZeroDst) == L"AB");

    wchar_t nullNonZeroDst[5] = L"AB";
    CHECK(wcsncat_s(nullNonZeroDst, 5, nullptr, 2) == EINVAL);
    CHECK(nullNonZeroDst[0] == L'\0');

    wchar_t normalDst[8] = L"hi";
    CHECK(wcsncat_s(normalDst, L"!", 5) == 0);
    CHECK(std::wstring(normalDst) == L"hi!");
}

TEST_CASE("_wfopen_s clears output pointer on every early error path")
{
    CHECK(_wfopen_s(nullptr, L"ignored.txt", L"rb") == EINVAL);

    FILE* file = stdin;
    CHECK(_wfopen_s(&file, nullptr, L"rb") == EINVAL);
    CHECK(file == nullptr);

    file = stdin;
    CHECK(_wfopen_s(&file, L"ignored.txt", nullptr) == EINVAL);
    CHECK(file == nullptr);

    const std::wstring overlongPath(5000, L'a');
    file = stdin;
    CHECK(_wfopen_s(&file, overlongPath.c_str(), L"rb") == EINVAL);
    CHECK(file == nullptr);

    const std::wstring overlongMode(32, L'r');
    file = stdin;
    CHECK(_wfopen_s(&file, L"ignored.txt", overlongMode.c_str()) == EINVAL);
    CHECK(file == nullptr);
}

TEST_CASE("_wfopen_s opens valid files and clears output pointer when missing")
{
    TemporaryTestFile tempFile("hello-secure-crt");
    FILE* file = nullptr;
    REQUIRE(_wfopen_s(&file, tempFile.Path(), L"rb") == 0);
    REQUIRE(file != nullptr);

    char buffer[32] = {};
    const size_t bytesRead = std::fread(buffer, 1, sizeof(buffer) - 1, file);
    std::fclose(file);
    CHECK(std::string(buffer, bytesRead) == "hello-secure-crt");

    file = stdin;
    const std::wstring missingPath = std::wstring(tempFile.Path()) + L".missing";
    CHECK(_wfopen_s(&file, missingPath.c_str(), L"rb") != 0);
    CHECK(file == nullptr);
}

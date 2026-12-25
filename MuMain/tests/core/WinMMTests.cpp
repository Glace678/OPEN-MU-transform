// Tests the portable mmioOpenW shim in the "C" locale with non-ASCII, ASCII,
// missing, null, empty, and over-4095-byte paths.
#include <doctest.h>

#include "Core/Platform/WinMM.h"
#include "Core/Platform/WinNls.h"

#include <climits>
#include <clocale>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace
{
constexpr size_t kLegacyPathBufferBytes = 4096;

class ScopedCLocale
{
public:
    ScopedCLocale()
    {
        const char* currentLocale = std::setlocale(LC_ALL, nullptr);
        if (currentLocale != nullptr)
            m_previousLocale = currentLocale;
        std::setlocale(LC_ALL, "C");
    }

    ~ScopedCLocale()
    {
        if (!m_previousLocale.empty())
            std::setlocale(LC_ALL, m_previousLocale.c_str());
    }

private:
    std::string m_previousLocale;
};

class TemporaryDirectory
{
public:
    TemporaryDirectory()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "openmu-winmm-XXXXXX").string();
        const auto* createdPath = mkdtemp(pattern.data());
        if (createdPath == nullptr)
            throw std::runtime_error("Could not create temporary test directory");
        m_rootPath = createdPath;
    }

    ~TemporaryDirectory()
    {
        std::error_code ignoredError;
        std::filesystem::remove_all(m_rootPath, ignoredError);
    }

    const std::filesystem::path& Root() const { return m_rootPath; }

private:
    std::filesystem::path m_rootPath;
};

std::wstring Utf8ToWide(const std::string& utf8Text)
{
    const int requiredChars =
        MultiByteToWideChar(CP_UTF8, 0, utf8Text.c_str(), -1, nullptr, 0);
    if (requiredChars <= 0)
        throw std::runtime_error("MultiByteToWideChar failed to size UTF-8 test path");

    std::wstring wideText(static_cast<size_t>(requiredChars), L'\0');
    const int writtenChars =
        MultiByteToWideChar(CP_UTF8, 0, utf8Text.c_str(), -1, wideText.data(), requiredChars);
    if (writtenChars <= 0)
        throw std::runtime_error("MultiByteToWideChar failed to convert UTF-8 test path");

    wideText.resize(static_cast<size_t>(writtenChars - 1));
    return wideText;
}

std::vector<uint8_t> BuildMinimalWavBytes()
{
    // Minimal 16-bit mono PCM RIFF/WAVE payload (44-byte header + 4 sample bytes).
    return {
        'R', 'I', 'F', 'F', 40, 0, 0, 0,
        'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0,
        1, 0, 1, 0, 0x44, 0xAC, 0, 0, 0x88, 0x58, 0x01, 0, 2, 0, 16, 0,
        'd', 'a', 't', 'a', 4, 0, 0, 0,
        0x11, 0x22, 0x33, 0x44,
    };
}

void WriteWavFile(const std::filesystem::path& filePath)
{
    std::filesystem::create_directories(filePath.parent_path());
    std::ofstream outputStream(filePath, std::ios::binary);
    const auto wavBytes = BuildMinimalWavBytes();
    outputStream.write(reinterpret_cast<const char*>(wavBytes.data()),
                       static_cast<std::streamsize>(wavBytes.size()));
    if (!outputStream.good())
        throw std::runtime_error("Could not write temporary WAV file");
}

void VerifyOpenAndReadWav(std::wstring widePath)
{
    HMMIO mmioHandle = mmioOpenW(widePath.data(), nullptr, MMIO_READ);
    REQUIRE(mmioHandle != nullptr);

    MMCKINFO riffChunk{};
    riffChunk.fccType = mmioFOURCC('W', 'A', 'V', 'E');
    CHECK(mmioDescend(mmioHandle, &riffChunk, nullptr, MMIO_FINDRIFF) == 0);

    MMCKINFO dataChunk{};
    dataChunk.ckid = mmioFOURCC('d', 'a', 't', 'a');
    CHECK(mmioDescend(mmioHandle, &dataChunk, &riffChunk, MMIO_FINDCHUNK) == 0);
    CHECK(dataChunk.cksize == 4);

    char sampleBytes[4]{};
    CHECK(mmioRead(mmioHandle, sampleBytes, sizeof(sampleBytes)) == 4);
    CHECK(static_cast<uint8_t>(sampleBytes[0]) == 0x11);
    CHECK(static_cast<uint8_t>(sampleBytes[3]) == 0x44);

    CHECK(mmioClose(mmioHandle, 0) == 0);
}
}  // namespace

TEST_CASE("mmioOpenW opens a WAV file under Korean and Chinese directories in the C locale")
{
    ScopedCLocale cLocaleGuard;
    TemporaryDirectory tempDir;

    const std::filesystem::path nonAsciiWavPath =
        tempDir.Root() / "\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4_\xE4\xB8\xAD\xE6\x96\x87_audio" /
        "\xEC\x86\x8C\xEB\xA6\xAC_\xE9\x9F\xB3\xE6\x95\x88.wav";
    WriteWavFile(nonAsciiWavPath);

    VerifyOpenAndReadWav(Utf8ToWide(nonAsciiWavPath.string()));
}

TEST_CASE("mmioOpenW opens a WAV file at an ASCII path in the C locale")
{
    ScopedCLocale cLocaleGuard;
    TemporaryDirectory tempDir;

    const std::filesystem::path asciiWavPath = tempDir.Root() / "sound" / "effect.wav";
    WriteWavFile(asciiWavPath);

    VerifyOpenAndReadWav(Utf8ToWide(asciiWavPath.string()));
}

TEST_CASE("mmioOpenW returns nullptr for null, empty, missing, and invalid surrogate paths")
{
    ScopedCLocale cLocaleGuard;
    TemporaryDirectory tempDir;

    CHECK(mmioOpenW(nullptr, nullptr, MMIO_READ) == nullptr);

    std::wstring emptyPath;
    CHECK(mmioOpenW(emptyPath.data(), nullptr, MMIO_READ) == nullptr);

    std::wstring missingAsciiPath = Utf8ToWide((tempDir.Root() / "does-not-exist.wav").string());
    CHECK(mmioOpenW(missingAsciiPath.data(), nullptr, MMIO_READ) == nullptr);

    std::wstring missingNonAsciiPath =
        Utf8ToWide((tempDir.Root() / "\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4_missing.wav").string());
    CHECK(mmioOpenW(missingNonAsciiPath.data(), nullptr, MMIO_READ) == nullptr);

    std::wstring invalidSurrogatePath = Utf8ToWide(tempDir.Root().string()) + L"/bad_";
    invalidSurrogatePath.push_back(static_cast<wchar_t>(0xD800));
    invalidSurrogatePath += L".wav";
    CHECK(mmioOpenW(invalidSurrogatePath.data(), nullptr, MMIO_READ) == nullptr);
}

TEST_CASE("mmioOpenW does not silently truncate paths exceeding 4095 UTF-8 bytes")
{
    ScopedCLocale cLocaleGuard;
    TemporaryDirectory tempDir;

    const long pathMax = ::pathconf(tempDir.Root().c_str(), _PC_PATH_MAX);
    if (pathMax > 0 && static_cast<size_t>(pathMax) < kLegacyPathBufferBytes)
        return;

    // Build a nested existing path whose UTF-8 length is exactly 4095 bytes, then
    // append a suffix so a legacy 4096-byte fixed buffer would silently truncate
    // to the existing file instead of failing on the non-existent longer path.
    std::string prefixUtf8 = tempDir.Root().string();
    constexpr size_t kSegmentBytes = 100;
    // Reserve at least 6 bytes for "/b.wav" so remainingBytes > 4 holds for every TMPDIR length.
    while (prefixUtf8.size() + 1 + kSegmentBytes + 6 <= kLegacyPathBufferBytes - 1)
    {
        prefixUtf8 += "/";
        prefixUtf8.append(kSegmentBytes, 'a');
    }

    const size_t remainingBytes = (kLegacyPathBufferBytes - 1) - prefixUtf8.size() - 1;
    REQUIRE(remainingBytes > 4);
    prefixUtf8 += "/";
    prefixUtf8.append(remainingBytes - 4, 'b');
    prefixUtf8 += ".wav";
    REQUIRE(prefixUtf8.size() == kLegacyPathBufferBytes - 1);

    WriteWavFile(std::filesystem::path(prefixUtf8));
    VerifyOpenAndReadWav(Utf8ToWide(prefixUtf8));

    std::wstring overlongMissingPath = Utf8ToWide(prefixUtf8 + "_extra");
    CHECK(mmioOpenW(overlongMissingPath.data(), nullptr, MMIO_READ) == nullptr);
}

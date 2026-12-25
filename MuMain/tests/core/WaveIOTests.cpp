// Exercises waveIO RIFF header writing/reading, instance reuse across bit depths,
// 8-bit silence padding, missing data chunk handling, and truncated payload reads.
#include "doctest.h"
#include "Audio/DSWaveIO.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
constexpr WORD  kMonoChannels    = 1;
constexpr WORD  kStereoChannels  = 2;
constexpr DWORD kSampleRate22k   = 22050;
constexpr WORD  kBitsPerSample8  = 8;
constexpr WORD  kBitsPerSample16 = 16;
constexpr std::uint8_t kSilent8BitSample = 128;
constexpr std::uint8_t kSentinelFillByte = 0x55;

PCMWAVEFORMAT MakePcmFormat(WORD channels, DWORD sampleRate, WORD bitsPerSample) noexcept
{
    PCMWAVEFORMAT format{};
    format.wf.wFormatTag      = WAVE_FORMAT_PCM;
    format.wf.nChannels       = channels;
    format.wf.nSamplesPerSec  = sampleRate;
    format.wf.nBlockAlign     = static_cast<WORD>((bitsPerSample / 8) * channels);
    format.wf.nAvgBytesPerSec = sampleRate * format.wf.nBlockAlign;
    format.wBitsPerSample     = bitsPerSample;
    return format;
}

class ScopedTempWavPath
{
public:
    explicit ScopedTempWavPath(const wchar_t* tag)
    {
        static std::atomic<std::uint64_t> counter{0};
        const auto                        id   = counter.fetch_add(1, std::memory_order_relaxed);
        const std::wstring name =
            std::wstring(L"mu_waveio_") + tag + L"_" + std::to_wstring(id) + L".wav";
        path_                                  = std::filesystem::temp_directory_path() / name;
        widePath_                              = path_.wstring();
    }

    ~ScopedTempWavPath()
    {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    const wchar_t*               Wide() const noexcept { return widePath_.c_str(); }
    const std::filesystem::path& Path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
    std::wstring          widePath_;
};

void WriteRawBytes(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    REQUIRE(out.good());
}

void AppendLe32(std::vector<std::uint8_t>& buffer, std::uint32_t value)
{
    buffer.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    buffer.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    buffer.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    buffer.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

void AppendFourCC(std::vector<std::uint8_t>& buffer, const char fourcc[4])
{
    for (int i = 0; i < 4; ++i)
    {
        buffer.push_back(static_cast<std::uint8_t>(fourcc[i]));
    }
}

void AppendPcmFormat(std::vector<std::uint8_t>& buffer, const PCMWAVEFORMAT& format)
{
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&format);
    buffer.insert(buffer.end(), raw, raw + sizeof(PCMWAVEFORMAT));
}
}  // namespace

TEST_CASE("WriteWaveHeader converts 16-byte PCMWAVEFORMAT safely and round-trips payload")
{
    ScopedTempWavPath tempFile(L"roundtrip");
    const PCMWAVEFORMAT format = MakePcmFormat(kStereoChannels, kSampleRate22k, kBitsPerSample16);
    const std::array<char, 8> expectedSamples = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};

    {
        waveIO writer(waveIO::Mode::Output);
        CHECK_FALSE(writer.WriteWaveHeader(tempFile.Wide(), format, -1));
        CHECK_FALSE(std::filesystem::exists(tempFile.Path()));

        REQUIRE(writer.WriteWaveHeader(tempFile.Wide(), format, static_cast<int>(expectedSamples.size())));
        const WAVEFORMATEX writtenFormat = writer.GetWaveFormatEx();
        CHECK(writtenFormat.wFormatTag == WAVE_FORMAT_PCM);
        CHECK(writtenFormat.nChannels == kStereoChannels);
        CHECK(writtenFormat.nSamplesPerSec == kSampleRate22k);
        CHECK(writtenFormat.nAvgBytesPerSec == format.wf.nAvgBytesPerSec);
        CHECK(writtenFormat.nBlockAlign == format.wf.nBlockAlign);
        CHECK(writtenFormat.wBitsPerSample == kBitsPerSample16);
        CHECK(writtenFormat.cbSize == 0);
        CHECK(writer.GetDataSize() == static_cast<int>(expectedSamples.size()));

        REQUIRE(writer.WriteWaveData(expectedSamples.data(), static_cast<int>(expectedSamples.size())));
        REQUIRE(writer.CloseWaveFile());
    }

    waveIO reader(waveIO::Mode::Input);
    REQUIRE(reader.LoadWaveHeader(tempFile.Wide()));
    const WAVEFORMATEX loadedFormat = reader.GetWaveFormatEx();
    CHECK(loadedFormat.wFormatTag == WAVE_FORMAT_PCM);
    CHECK(loadedFormat.nChannels == kStereoChannels);
    CHECK(loadedFormat.nSamplesPerSec == kSampleRate22k);
    CHECK(loadedFormat.wBitsPerSample == kBitsPerSample16);
    CHECK(loadedFormat.cbSize == 0);
    CHECK(reader.GetDataSize() == static_cast<int>(expectedSamples.size()));

    std::array<char, 8> actualSamples{};
    REQUIRE(reader.ReadWaveData(actualSamples.data(), static_cast<int>(actualSamples.size())));
    CHECK(actualSamples == expectedSamples);
}

TEST_CASE("ReadWaveData pads 8-bit PCM short reads with 128 silence")
{
    ScopedTempWavPath tempFile(L"pad8bit");
    const PCMWAVEFORMAT format = MakePcmFormat(kMonoChannels, kSampleRate22k, kBitsPerSample8);
    const std::array<std::uint8_t, 4> payload = {10, 20, 30, 40};

    {
        waveIO writer(waveIO::Mode::Output);
        REQUIRE(writer.WriteWaveHeader(tempFile.Wide(), format, static_cast<int>(payload.size())));
        REQUIRE(writer.WriteWaveData(reinterpret_cast<const char*>(payload.data()), static_cast<int>(payload.size())));
        REQUIRE(writer.CloseWaveFile());
    }

    waveIO reader(waveIO::Mode::Input);
    REQUIRE(reader.LoadWaveHeader(tempFile.Wide()));
    std::array<std::uint8_t, 10> readBuffer{};
    readBuffer.fill(kSentinelFillByte);

    REQUIRE(reader.ReadWaveData(reinterpret_cast<char*>(readBuffer.data()), static_cast<int>(readBuffer.size())));
    for (std::size_t i = 0; i < payload.size(); ++i)
    {
        CHECK(readBuffer[i] == payload[i]);
    }
    for (std::size_t i = payload.size(); i < readBuffer.size(); ++i)
    {
        CHECK(readBuffer[i] == kSilent8BitSample);
    }
}

TEST_CASE("LoadWaveHeader resets state when reusing waveIO from 8-bit to 16-bit PCM")
{
    ScopedTempWavPath wav8Bit(L"reuse8");
    ScopedTempWavPath wav16Bit(L"reuse16");
    const PCMWAVEFORMAT format8  = MakePcmFormat(kMonoChannels, kSampleRate22k, kBitsPerSample8);
    const PCMWAVEFORMAT format16 = MakePcmFormat(kStereoChannels, kSampleRate22k, kBitsPerSample16);
    const std::array<std::uint8_t, 2> payload8  = {12, 34};
    const std::array<std::uint8_t, 4> payload16 = {0x11, 0x22, 0x33, 0x44};

    {
        waveIO writer(waveIO::Mode::Output);
        REQUIRE(writer.WriteWaveHeader(wav8Bit.Wide(), format8, static_cast<int>(payload8.size())));
        REQUIRE(
            writer.WriteWaveData(reinterpret_cast<const char*>(payload8.data()), static_cast<int>(payload8.size())));
        REQUIRE(writer.WriteWaveHeader(wav16Bit.Wide(), format16, static_cast<int>(payload16.size())));
        REQUIRE(
            writer.WriteWaveData(reinterpret_cast<const char*>(payload16.data()), static_cast<int>(payload16.size())));
    }

    waveIO reader(waveIO::Mode::Input);
    REQUIRE(reader.LoadWaveHeader(wav8Bit.Wide()));
    std::array<std::uint8_t, 6> buffer8{};
    buffer8.fill(kSentinelFillByte);
    REQUIRE(reader.ReadWaveData(reinterpret_cast<char*>(buffer8.data()), static_cast<int>(buffer8.size())));
    CHECK(buffer8[5] == kSilent8BitSample);

    REQUIRE(reader.LoadWaveHeader(wav16Bit.Wide()));
    const WAVEFORMATEX loaded16 = reader.GetWaveFormatEx();
    CHECK(loaded16.wBitsPerSample == kBitsPerSample16);
    CHECK(loaded16.nChannels == kStereoChannels);
    CHECK(loaded16.cbSize == 0);
    CHECK(reader.GetDataSize() == static_cast<int>(payload16.size()));

    std::array<std::uint8_t, 8> buffer16{};
    buffer16.fill(kSentinelFillByte);
    REQUIRE(reader.ReadWaveData(reinterpret_cast<char*>(buffer16.data()), static_cast<int>(buffer16.size())));
    for (std::size_t i = 0; i < payload16.size(); ++i)
    {
        CHECK(buffer16[i] == payload16[i]);
    }
    for (std::size_t i = payload16.size(); i < buffer16.size(); ++i)
    {
        CHECK(buffer16[i] == 0);
    }
}

TEST_CASE("LoadWaveHeader fails cleanly without UI dialogs when data chunk is missing")
{
    ScopedTempWavPath tempFile(L"nodata");
    const PCMWAVEFORMAT format = MakePcmFormat(kMonoChannels, kSampleRate22k, kBitsPerSample16);

    std::vector<std::uint8_t> bytes;
    AppendFourCC(bytes, "RIFF");
    AppendLe32(bytes, 4 + 8 + static_cast<std::uint32_t>(sizeof(PCMWAVEFORMAT)));
    AppendFourCC(bytes, "WAVE");
    AppendFourCC(bytes, "fmt ");
    AppendLe32(bytes, static_cast<std::uint32_t>(sizeof(PCMWAVEFORMAT)));
    AppendPcmFormat(bytes, format);
    WriteRawBytes(tempFile.Path(), bytes);

    waveIO reader(waveIO::Mode::Input);
    CHECK_FALSE(reader.LoadWaveHeader(tempFile.Wide()));
    CHECK(reader.GetDataSize() == 0);
    CHECK(reader.GetWaveFormatEx().wFormatTag == 0);
}

TEST_CASE("LoadWaveHeader rejects truncated fmt chunk smaller than PCMWAVEFORMAT")
{
    ScopedTempWavPath tempFile(L"shortfmt");

    std::vector<std::uint8_t> bytes;
    AppendFourCC(bytes, "RIFF");
    AppendLe32(bytes, 4 + 8 + 8 + 8 + 4);
    AppendFourCC(bytes, "WAVE");
    AppendFourCC(bytes, "fmt ");
    AppendLe32(bytes, 8);
    bytes.insert(bytes.end(), 8, 0);
    AppendFourCC(bytes, "data");
    AppendLe32(bytes, 4);
    bytes.insert(bytes.end(), 4, 0x22);
    WriteRawBytes(tempFile.Path(), bytes);

    waveIO reader(waveIO::Mode::Input);
    CHECK_FALSE(reader.LoadWaveHeader(tempFile.Wide()));
    CHECK(reader.GetDataSize() == 0);
    CHECK(reader.GetWaveFormatEx().wFormatTag == 0);
}

TEST_CASE("ReadWaveData returns false when audio payload is truncated on disk")
{
    ScopedTempWavPath tempFile(L"truncated");
    const PCMWAVEFORMAT format = MakePcmFormat(kMonoChannels, kSampleRate22k, kBitsPerSample16);
    constexpr int kDeclaredDataBytes = 16;
    const std::array<std::uint8_t, 4> partialPayload = {0x10, 0x20, 0x30, 0x40};

    // Write raw bytes directly: Win32 winmm's mmioAscend/mmioClose patches data.cksize to the
    // written length on waveIO output, whereas raw bytes produce an actual truncated-on-disk WAV.
    std::vector<std::uint8_t> bytes;
    AppendFourCC(bytes, "RIFF");
    AppendLe32(bytes, 4 + 8 + static_cast<std::uint32_t>(sizeof(PCMWAVEFORMAT)) + 8 +
                          static_cast<std::uint32_t>(kDeclaredDataBytes));
    AppendFourCC(bytes, "WAVE");
    AppendFourCC(bytes, "fmt ");
    AppendLe32(bytes, static_cast<std::uint32_t>(sizeof(PCMWAVEFORMAT)));
    AppendPcmFormat(bytes, format);
    AppendFourCC(bytes, "data");
    AppendLe32(bytes, static_cast<std::uint32_t>(kDeclaredDataBytes));
    bytes.insert(bytes.end(), partialPayload.begin(), partialPayload.end());
    WriteRawBytes(tempFile.Path(), bytes);

    waveIO reader(waveIO::Mode::Input);
    REQUIRE(reader.LoadWaveHeader(tempFile.Wide()));

    std::array<char, kDeclaredDataBytes> buffer{};
    buffer.fill(static_cast<char>(kSentinelFillByte));
    if (reader.GetDataSize() == kDeclaredDataBytes)
    {
        // Linux WinMM shim and Wine preserve the declared chunk size; ReadWaveData must detect short reads.
        CHECK_FALSE(reader.ReadWaveData(buffer.data(), kDeclaredDataBytes));
    }
    else
    {
        // Native Windows 10/11 winmm.dll clamps dataChunk.cksize to the available bytes before EOF.
        CHECK(reader.GetDataSize() == static_cast<int>(partialPayload.size()));
        REQUIRE(reader.ReadWaveData(buffer.data(), kDeclaredDataBytes));
        for (std::size_t i = 0; i < partialPayload.size(); ++i)
        {
            CHECK(static_cast<std::uint8_t>(buffer[i]) == partialPayload[i]);
        }
        for (std::size_t i = partialPayload.size(); i < buffer.size(); ++i)
        {
            CHECK(buffer[i] == 0);
        }
        CHECK_FALSE(reader.ReadWaveData(buffer.data(), 1));
    }
}

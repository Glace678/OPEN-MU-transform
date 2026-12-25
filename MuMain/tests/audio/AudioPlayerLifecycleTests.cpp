// Responsibilities: headless lifecycle and shutdown tests for AudioPlayer using
// SDL3's dummy audio driver and temporary PCM WAV fixtures.
#include "stdafx.h"
#include "doctest.h"

#include "Audio/AudioPlayer.h"
#include "Data/GameConfig/GameConfig.h"
#include "App/Platform/Windows/Winmain.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

extern void StopMusic();

// Minimal engine globals required by AudioPlayer.cpp.
bool Destroy      = false;
int  m_MusicOnOff = 1;

GameConfig::GameConfig()
    : m_windowWidth(800)
    , m_windowHeight(600)
    , m_windowMode(true)
    , m_soundVolume(AudioPlayer::DefaultVolumeLevel)
    , m_musicVolume(AudioPlayer::DefaultVolumeLevel)
    , m_rememberMe(false)
    , m_savePassword(false)
    , m_serverPort(44405)
    , m_zoom(0)
{
}

GameConfig& GameConfig::GetInstance()
{
    static GameConfig instance;
    return instance;
}

namespace
{
void AppendLittleEndian16(std::vector<uint8_t>& bytes, uint16_t value)
{
    bytes.push_back(static_cast<uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
}

void AppendLittleEndian32(std::vector<uint8_t>& bytes, uint32_t value)
{
    bytes.push_back(static_cast<uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    bytes.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    bytes.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
}

void WriteSilentWav(const std::filesystem::path& filePath, uint32_t durationMs)
{
    constexpr uint32_t sampleRateHz  = 22050;
    constexpr uint16_t channelCount  = 1;
    constexpr uint16_t bitsPerSample = 16;
    constexpr uint16_t blockAlign    = channelCount * (bitsPerSample / 8);
    const uint32_t     sampleCount   = (sampleRateHz * durationMs) / 1000u;
    const uint32_t     dataBytes     = sampleCount * blockAlign;
    const uint32_t     riffChunkSize = 36u + dataBytes;

    std::vector<uint8_t> wav;
    wav.reserve(44u + dataBytes);
    wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
    AppendLittleEndian32(wav, riffChunkSize);
    wav.insert(wav.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    AppendLittleEndian32(wav, 16u);
    AppendLittleEndian16(wav, 1u);
    AppendLittleEndian16(wav, channelCount);
    AppendLittleEndian32(wav, sampleRateHz);
    AppendLittleEndian32(wav, sampleRateHz * blockAlign);
    AppendLittleEndian16(wav, blockAlign);
    AppendLittleEndian16(wav, bitsPerSample);
    wav.insert(wav.end(), {'d', 'a', 't', 'a'});
    AppendLittleEndian32(wav, dataBytes);
    wav.resize(wav.size() + dataBytes, 0u);

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out.write(reinterpret_cast<const char*>(wav.data()), static_cast<std::streamsize>(wav.size()));
    REQUIRE(out.good());
}

struct ScopedTempAudioDir
{
    std::filesystem::path dirPath;

    explicit ScopedTempAudioDir(const char* suffix)
    {
        dirPath = std::filesystem::temp_directory_path() / ("mu_audio_test_" + std::string(suffix));
        std::error_code ec;
        std::filesystem::remove_all(dirPath, ec);
        std::filesystem::create_directories(dirPath, ec);
        REQUIRE(!ec);
    }

    ~ScopedTempAudioDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(dirPath, ec);
    }
};

struct ScopedAudioPlayer
{
    ScopedAudioPlayer()
    {
        Destroy      = false;
        m_MusicOnOff = 1;
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
        AudioPlayer::Initialize();
        REQUIRE(AudioPlayer::GetMixer() != nullptr);
    }

    ~ScopedAudioPlayer()
    {
        AudioPlayer::Shutdown();
    }
};

bool WaitForTrackEnd(int timeoutMs)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline)
    {
        if (IsEndMp3())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return IsEndMp3();
}
}  // namespace

TEST_CASE("AudioPlayer: StopMusic clears state so the same track replays")
{
    ScopedTempAudioDir tempDir("stop_music_replay");
    const auto         trackPath = (tempDir.dirPath / "theme.wav").string();
    WriteSilentWav(trackPath, 120u);

    ScopedAudioPlayer player;
    PlayMp3(trackPath.c_str());
    REQUIRE_FALSE(IsEndMp3());

    StopMusic();
    CHECK(GetMp3PlayPosition() == 0);
    CHECK_FALSE(IsEndMp3());

    // Replaying the exact same path must load and play rather than exiting early.
    PlayMp3(trackPath.c_str());
    CHECK_FALSE(IsEndMp3());
    CHECK(WaitForTrackEnd(3000));
}

TEST_CASE("AudioPlayer: failed PlayMp3 clears prior path so retry succeeds")
{
    ScopedTempAudioDir tempDir("failed_play_retry");
    const auto         validTrackPath   = (tempDir.dirPath / "valid.wav").string();
    const auto         missingTrackPath = (tempDir.dirPath / "missing.wav").string();
    WriteSilentWav(validTrackPath, 120u);

    ScopedAudioPlayer player;
    PlayMp3(validTrackPath.c_str());
    REQUIRE_FALSE(IsEndMp3());

    PlayMp3(missingTrackPath.c_str());
    CHECK(GetMp3PlayPosition() == 0);
    CHECK_FALSE(IsEndMp3());

    PlayMp3(validTrackPath.c_str());
    CHECK_FALSE(IsEndMp3());
    CHECK(WaitForTrackEnd(3000));
}

TEST_CASE("AudioPlayer: null and empty Name arguments are safe no-ops")
{
    ScopedTempAudioDir tempDir("null_name_guards");
    const auto         trackPath = (tempDir.dirPath / "active.wav").string();
    WriteSilentWav(trackPath, 1000u);

    ScopedAudioPlayer player;
    PlayMp3(nullptr);
    PlayMp3("");
    StopMp3(nullptr);
    StopMp3("");

    PlayMp3(trackPath.c_str());
    REQUIRE_FALSE(IsEndMp3());

    PlayMp3(nullptr);
    PlayMp3("");
    StopMp3(nullptr);
    StopMp3("");
    CHECK_FALSE(IsEndMp3());

    StopMp3(trackPath.c_str());
    CHECK(GetMp3PlayPosition() == 0);
}

TEST_CASE("AudioPlayer: GetMp3PlayPosition returns zero after natural track end")
{
    ScopedTempAudioDir tempDir("natural_end_position");
    const auto         shortTrackPath = (tempDir.dirPath / "short.wav").string();
    WriteSilentWav(shortTrackPath, 80u);

    ScopedAudioPlayer player;
    PlayMp3(shortTrackPath.c_str());
    REQUIRE(WaitForTrackEnd(3000));
    CHECK(IsEndMp3());
    CHECK(GetMp3PlayPosition() == 0);
}

TEST_CASE("AudioPlayer: Shutdown without successful Initialize preserves external SDL_INIT_AUDIO hold")
{
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    REQUIRE(SDL_InitSubSystem(SDL_INIT_AUDIO));

    // Skipped Initialize must not drop the caller's SDL_INIT_AUDIO reference.
    AudioPlayer::Shutdown();
    CHECK((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0u);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);

    // Failed Initialize must also leave a later Shutdown as a no-op.
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "nonexistent_driver_for_test", SDL_HINT_OVERRIDE);
    AudioPlayer::Initialize();
    CHECK(AudioPlayer::GetMixer() == nullptr);

    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
    REQUIRE(SDL_InitSubSystem(SDL_INIT_AUDIO));
    AudioPlayer::Shutdown();
    CHECK((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0u);

    // Repeated Shutdown after a valid Initialize must only release its own hold once.
    AudioPlayer::Initialize();
    REQUIRE(AudioPlayer::GetMixer() != nullptr);
    AudioPlayer::Shutdown();
    CHECK(AudioPlayer::GetMixer() == nullptr);
    CHECK((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0u);

    AudioPlayer::Shutdown();
    CHECK((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0u);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

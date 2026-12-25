// Headless unit and concurrency tests for SdlSfxPlayer.cpp.
// Exercises SdlSfxManager synchronization, null-mixer TOCTOU closure, mixer
// re-initialization cleanup, and DirectSound 2D channel/loop/volume parity
// using SDL3's dummy audio driver and a temporary PCM WAV fixture.

#include "stdafx.h"

#include <doctest.h>

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "Audio/AudioPlayer.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Audio/DSPlaySound.h"

TestErrorReport   g_ErrorReport{};
static TestConsoleDebug g_ConsoleDebugInstance{};
TestConsoleDebug* g_ConsoleDebug = &g_ConsoleDebugInstance;

namespace
{
std::atomic<MIX_Mixer*> g_TestMixer{nullptr};

void WriteLe16(std::ofstream& out, uint16_t value)
{
    const char bytes[2] = {
        static_cast<char>(value & 0xFFu),
        static_cast<char>((value >> 8u) & 0xFFu),
    };
    out.write(bytes, sizeof(bytes));
}

void WriteLe32(std::ofstream& out, uint32_t value)
{
    const char bytes[4] = {
        static_cast<char>(value & 0xFFu),
        static_cast<char>((value >> 8u) & 0xFFu),
        static_cast<char>((value >> 16u) & 0xFFu),
        static_cast<char>((value >> 24u) & 0xFFu),
    };
    out.write(bytes, sizeof(bytes));
}

// Writes a valid 16-bit mono PCM WAV file into a temporary test path so tests
// never touch repository audio assets.
void WriteMinimalPcmWav(const std::filesystem::path& filePath, uint32_t sampleRateHz, uint32_t durationMs)
{
    constexpr uint16_t kChannels       = 1;
    constexpr uint16_t kBitsPerSample  = 16;
    constexpr uint16_t kBytesPerSample = kBitsPerSample / 8;
    const uint32_t     sampleCount     = (sampleRateHz * durationMs) / 1000u;
    const uint32_t     dataBytes       = sampleCount * kChannels * kBytesPerSample;
    const uint32_t     riffChunkBytes  = 36u + dataBytes;

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());

    out.write("RIFF", 4);
    WriteLe32(out, riffChunkBytes);
    out.write("WAVE", 4);

    out.write("fmt ", 4);
    WriteLe32(out, 16u);
    WriteLe16(out, 1u);  // PCM
    WriteLe16(out, kChannels);
    WriteLe32(out, sampleRateHz);
    WriteLe32(out, sampleRateHz * kChannels * kBytesPerSample);
    WriteLe16(out, kChannels * kBytesPerSample);
    WriteLe16(out, kBitsPerSample);

    out.write("data", 4);
    WriteLe32(out, dataBytes);

    std::vector<int16_t> samples(sampleCount, 0);
    for (uint32_t i = 0; i < sampleCount; ++i)
    {
        samples[i] = static_cast<int16_t>((i % 32u < 16u) ? 1000 : -1000);
    }
    out.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(dataBytes));
    out.flush();
    REQUIRE(out.good());
}

std::wstring Utf8PathToWide(const std::filesystem::path& filePath)
{
    const std::string utf8 = filePath.string();
    return std::wstring(utf8.begin(), utf8.end());
}

class SdlAudioTestFixture
{
public:
    explicit SdlAudioTestFixture(const char* testTag)
    {
        REQUIRE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        REQUIRE(SDL_InitSubSystem(SDL_INIT_AUDIO));
        REQUIRE(MIX_Init());

        const auto uniqueSuffix = std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count());
        tempDir_ = std::filesystem::temp_directory_path() / (std::string("mu_sdl_sfx_") + testTag + "_" + uniqueSuffix);
        std::filesystem::create_directories(tempDir_);

        wavPath_ = tempDir_ / "tone.wav";
        WriteMinimalPcmWav(wavPath_, 44100u, 200u);
        wideWavPath_ = Utf8PathToWide(wavPath_);
    }

    ~SdlAudioTestFixture()
    {
        FreeDirectSound();
        g_TestMixer.store(nullptr, std::memory_order_release);
        for (MIX_Mixer* mixer : ownedMixers_)
        {
            if (mixer != nullptr)
            {
                MIX_DestroyMixer(mixer);
            }
        }
        ownedMixers_.clear();
        MIX_Quit();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);

        std::error_code ec;
        std::filesystem::remove_all(tempDir_, ec);
    }

    MIX_Mixer* CreateMixer()
    {
        MIX_Mixer* mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        REQUIRE(mixer != nullptr);
        ownedMixers_.push_back(mixer);
        return mixer;
    }

    void DestroyMixerNow(MIX_Mixer* mixer)
    {
        for (MIX_Mixer*& slot : ownedMixers_)
        {
            if (slot == mixer)
            {
                MIX_DestroyMixer(slot);
                slot = nullptr;
                return;
            }
        }
    }

    const wchar_t* WavPathWide() const noexcept
    {
        return wideWavPath_.c_str();
    }

private:
    std::vector<MIX_Mixer*> ownedMixers_;
    std::filesystem::path   tempDir_;
    std::filesystem::path   wavPath_;
    std::wstring            wideWavPath_;
};
}  // namespace

namespace AudioPlayer
{
MIX_Mixer* GetMixer()
{
    return g_TestMixer.load(std::memory_order_acquire);
}
}  // namespace AudioPlayer

TEST_CASE("audio_sdl_sfx_tests: concurrent SetEnableSound and PlayBuffer")
{
    SdlAudioTestFixture fixture("concurrent_enable_play");
    MIX_Mixer*          mixer = fixture.CreateMixer();
    g_TestMixer.store(mixer, std::memory_order_release);

    REQUIRE(InitDirectSound(nullptr) == S_OK);
    LoadWaveFile(SOUND_CLICK01, fixture.WavPathWide(), 2, false);
    REQUIRE(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);

    std::atomic<bool> stopRequested{false};
    std::thread       toggleThread([&]() {
        for (int iteration = 0; iteration < 400; ++iteration)
        {
            SetEnableSound((iteration % 2) == 0);
        }
        stopRequested.store(true, std::memory_order_release);
    });

    std::thread playThread([&]() {
        while (!stopRequested.load(std::memory_order_acquire))
        {
            const HRESULT result = PlayBuffer(SOUND_CLICK01, nullptr, FALSE);
            CHECK((result == S_OK || result == E_FAIL));
        }
    });

    toggleThread.join();
    playThread.join();

    SetEnableSound(false);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);

    SetEnableSound(true);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);
}

TEST_CASE("audio_sdl_sfx_tests: concurrent FreeDirectSound and LoadWaveFile")
{
    SdlAudioTestFixture fixture("concurrent_free_load");
    MIX_Mixer*          mixer = fixture.CreateMixer();
    g_TestMixer.store(mixer, std::memory_order_release);

    REQUIRE(InitDirectSound(nullptr) == S_OK);

    std::atomic<bool> stopRequested{false};
    std::thread       lifecycleThread([&]() {
        for (int iteration = 0; iteration < 150; ++iteration)
        {
            FreeDirectSound();
            CHECK(InitDirectSound(nullptr) == S_OK);
        }
        stopRequested.store(true, std::memory_order_release);
    });

    std::thread loaderThread([&]() {
        while (!stopRequested.load(std::memory_order_acquire))
        {
            LoadWaveFile(SOUND_CLICK01, fixture.WavPathWide(), 2, false);
            const HRESULT playResult = PlayBuffer(SOUND_CLICK01, nullptr, FALSE);
            CHECK((playResult == S_OK || playResult == E_FAIL));
            CHECK(ReleaseBuffer(SOUND_CLICK01) == S_OK);
        }
    });

    lifecycleThread.join();
    loaderThread.join();

    FreeDirectSound();
    LoadWaveFile(SOUND_CLICK01, fixture.WavPathWide(), 2, false);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);
}

TEST_CASE("audio_sdl_sfx_tests: mixer re-initialization preserves same mixer and releases stale entries")
{
    SdlAudioTestFixture fixture("mixer_reinit");
    MIX_Mixer*          mixerA = fixture.CreateMixer();
    MIX_Mixer*          mixerB = fixture.CreateMixer();
    REQUIRE(mixerA != mixerB);

    g_TestMixer.store(mixerA, std::memory_order_release);
    REQUIRE(InitDirectSound(nullptr) == S_OK);
    LoadWaveFile(SOUND_CLICK01, fixture.WavPathWide(), 2, false);
    REQUIRE(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);

    // Re-initializing with the same live mixer keeps loaded entries and re-enables sound.
    SetEnableSound(false);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);
    REQUIRE(InitDirectSound(nullptr) == S_OK);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);

    // Switching to a new mixer releases stale entries bound to mixerA.
    g_TestMixer.store(mixerB, std::memory_order_release);
    REQUIRE(InitDirectSound(nullptr) == S_OK);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);

    // Safe to destroy mixerA immediately because its tracks were released above.
    fixture.DestroyMixerNow(mixerA);

    LoadWaveFile(SOUND_CLICK01, fixture.WavPathWide(), 2, false);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);

    // Re-initializing with a null mixer releases entries and disables sound.
    g_TestMixer.store(nullptr, std::memory_order_release);
    CHECK(InitDirectSound(nullptr) == E_FAIL);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);

    SetEnableSound(true);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);
    fixture.DestroyMixerNow(mixerB);
}

TEST_CASE("audio_sdl_sfx_tests: round-robin channel parity, looping, and volume controls")
{
    SdlAudioTestFixture fixture("channel_parity");
    MIX_Mixer*          mixer = fixture.CreateMixer();
    g_TestMixer.store(mixer, std::memory_order_release);

    REQUIRE(InitDirectSound(nullptr) == S_OK);

    // Verify invalid buffer indices and null filename handling.
    CHECK(PlayBuffer(static_cast<ESound>(-1), nullptr, FALSE) == E_INVALIDARG);
    CHECK(PlayBuffer(MAX_BUFFER, nullptr, FALSE) == E_INVALIDARG);
    CHECK(ReleaseBuffer(-1) == E_INVALIDARG);
    CHECK(ReleaseBuffer(MAX_BUFFER) == E_INVALIDARG);
    LoadWaveFile(SOUND_CLICK01, nullptr, 2, false);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);

    // Load a 2-channel buffer and exercise round-robin channel cycling + no-op replay.
    LoadWaveFile(SOUND_CLICK01, fixture.WavPathWide(), 2, false);
    for (int playIndex = 0; playIndex < 6; ++playIndex)
    {
        CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);
    }

    // Exercise clamped channel count (below 1 and above MAX_CHANNEL) and looped playback.
    LoadWaveFile(SOUND_WIND01, fixture.WavPathWide(), 0, false);
    LoadWaveFile(SOUND_RAIN01, fixture.WavPathWide(), MAX_CHANNEL + 4, false);
    CHECK(PlayBuffer(SOUND_WIND01, nullptr, TRUE) == S_OK);
    CHECK(PlayBuffer(SOUND_RAIN01, nullptr, FALSE) == S_OK);

    SetVolume(SOUND_CLICK01, -2000);
    SetVolume(SOUND_WIND01, -10000);
    SetMasterVolume(-1000);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == S_OK);

    StopBuffer(SOUND_WIND01, TRUE);
    AllStopSound();
    CHECK(ReleaseBuffer(SOUND_CLICK01) == S_OK);
    CHECK(PlayBuffer(SOUND_CLICK01, nullptr, FALSE) == E_FAIL);
}

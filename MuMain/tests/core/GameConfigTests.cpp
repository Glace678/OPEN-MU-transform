// Regression tests for GameConfig::Load single-pass read-only INI snapshot parsing.
#include <doctest.h>

#include "Data/GameConfig/GameConfig.h"
#include "Data/GameConfig/GameConfigConstants.h"

#include <SDL3/SDL_stdinc.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace
{
class ConfigTestFixture
{
public:
    static ConfigTestFixture& Shared()
    {
        static ConfigTestFixture instance;
        return instance;
    }

    const std::filesystem::path& ConfigPath() const { return m_configPath; }

    void RemoveConfig() const
    {
        std::error_code ignored;
        std::filesystem::remove(m_configPath, ignored);
    }

    void WriteRaw(const std::string& bytes) const
    {
        std::ofstream output(m_configPath, std::ios::binary | std::ios::trunc);
        output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!output.good())
            throw std::runtime_error("Could not write temporary config.ini");
    }

    std::string ReadRaw() const
    {
        std::ifstream input(m_configPath, std::ios::binary);
        if (!input.is_open())
            throw std::runtime_error("Could not read temporary config.ini");
        return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    }

private:
    ConfigTestFixture()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        m_directory      = std::filesystem::temp_directory_path() / ("openmu-gameconfig-" + std::to_string(stamp));
        std::filesystem::create_directories(m_directory);
        m_configPath = m_directory / "config.ini";
        const auto        u8Path = m_configPath.u8string();
        const std::string utf8Path(reinterpret_cast<const char*>(u8Path.data()), u8Path.size());
        SDL_setenv_unsafe("MU_CONFIG_FILE", utf8Path.c_str(), 1);
    }

    ~ConfigTestFixture()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_directory, ignored);
    }

    std::filesystem::path m_directory;
    std::filesystem::path m_configPath;
};

constexpr const char* kUtf8Bom = "\xEF\xBB\xBF";

std::string LoadTemplateConfig()
{
    const std::filesystem::path templatePath = std::filesystem::path(MU_GAMECONFIG_TEMPLATE_PATH);
    std::ifstream               input(templatePath, std::ios::binary);
    if (!input.is_open())
        throw std::runtime_error("Could not open config.ini.template");
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}
}

TEST_CASE("GameConfig::Load keeps missing config.ini absent and applies defaults")
{
    auto& fixture = ConfigTestFixture::Shared();
    fixture.RemoveConfig();

    GameConfig& config = GameConfig::GetInstance();
    config.Load();

    CHECK_FALSE(std::filesystem::exists(fixture.ConfigPath()));
    CHECK(config.GetWindowWidth() == CfgDefaults::CfgDefaultWindowWidth);
    CHECK(config.GetWindowHeight() == CfgDefaults::CfgDefaultWindowHeight);
    CHECK(config.GetWindowMode() == CfgDefaults::CfgDefaultWindowed);
    CHECK(config.GetRenderLevel() == CfgDefaults::CfgDefaultRenderLevel);
    CHECK(config.GetRenderAllEffects() == CfgDefaults::CfgDefaultRenderAllEffects);
    CHECK(config.GetSoundVolume() == CfgDefaults::CfgDefaultSoundVolume);
    CHECK(config.GetMusicVolume() == CfgDefaults::CfgDefaultMusicVolume);
    CHECK(config.GetLanguageSelection() == CfgDefaults::CfgDefaultLanguage);
    CHECK(config.GetServerIP() == CfgDefaults::CfgDefaultServerIP);
    CHECK(config.GetServerPort() == CfgDefaults::CfgDefaultServerPort);
    CHECK(config.GetUILocale() == CfgDefaults::CfgDefaultUILocale);
    CHECK(config.GetZoom() == CfgDefaults::CfgDefaultZoom);
    CHECK(config.HasCompletedTutorial() == CfgDefaults::CfgDefaultTutorialCompleted);
}

TEST_CASE("GameConfig::Load parses clean config.ini.template with value parity and zero writes")
{
    auto&             fixture       = ConfigTestFixture::Shared();
    const std::string templateBytes = LoadTemplateConfig();
    fixture.WriteRaw(templateBytes);

    GameConfig& config = GameConfig::GetInstance();
    config.Load();

    CHECK(fixture.ReadRaw() == templateBytes);
    CHECK(config.GetRememberMe() == false);
    CHECK(config.GetLanguageSelection() == L"Chs");
    CHECK(config.GetWindowWidth() == 1024);
    CHECK(config.GetWindowHeight() == 768);
    CHECK(config.GetWindowMode() == false);
    CHECK(config.GetSoundVolume() == 5);
    CHECK(config.GetMusicVolume() == 5);
    CHECK(config.GetServerIP() == L"127.0.0.1");
    CHECK(config.GetServerPort() == 44406);
    CHECK(config.GetAccountPortalUrl() == L"http://127.0.0.1:5080");
    CHECK(config.GetUILocale() == L"zh-CN");
    CHECK(config.GetUIFontSize() == 1);
    CHECK(config.GetFontSelection().empty());
    CHECK(config.GetFrameTimingSettings().mode == Core::Time::FrameRateMode::DisplayMaximum);
    CHECK(config.GetFrameTimingSettings().fixedFrameRate == doctest::Approx(60.0));
    CHECK(config.GetFrameTimingSettings().backgroundFrameRate == 30);
    CHECK(config.GetFrameTimingSettings().verticalSync == false);
    CHECK(config.GetGamepadSettings().enabled == true);
    CHECK(config.GetGamepadSettings().stickDeadZone == doctest::Approx(0.18f));
    CHECK(config.GetGamepadSettings().triggerDeadZone == doctest::Approx(0.08f));
    CHECK(config.GetGamepadSettings().pointerSpeed == doctest::Approx(520.0f));
    CHECK(config.GetHapticSettings().enabled == true);
    CHECK(config.GetHapticSettings().intensityPercent == 70);
}

TEST_CASE("GameConfig::Load preserves user comments and exact file bytes on clean config")
{
    auto&             fixture = ConfigTestFixture::Shared();
    const std::string content = "; Top-level user comment\n"
                                "# Hash comment before sections\n"
                                "[Window]\n"
                                "; Keep custom resolution\n"
                                "Width=1600\n"
                                "Height=900\n"
                                "Windowed=1\n"
                                "\n"
                                "[Audio]\n"
                                "# Audio comment\n"
                                "SoundVolume=8\n"
                                "MusicVolume=3\n";
    fixture.WriteRaw(content);

    GameConfig& config = GameConfig::GetInstance();
    config.Load();

    CHECK(fixture.ReadRaw() == content);
    CHECK(config.GetWindowWidth() == 1600);
    CHECK(config.GetWindowHeight() == 900);
    CHECK(config.GetWindowMode() == true);
    CHECK(config.GetSoundVolume() == 8);
    CHECK(config.GetMusicVolume() == 3);
}

TEST_CASE("GameConfig::Load handles UTF-8 BOM, case-insensitivity, duplicates, and quoted strings")
{
    auto&             fixture = ConfigTestFixture::Shared();
    const std::string content = std::string(kUtf8Bom) +
                                "[window]\r\n"
                                "width=1280\r\n"
                                "WIDTH=640\r\n"
                                "height=720\r\n"
                                "[CONNECTION SETTINGS]\r\n"
                                "ServerIP=\"192.168.1.50\"\r\n"
                                "[ChatCommands]\r\n"
                                "TemplateCount=1\r\n"
                                "Template0=你好 " +
                                kUtf8Bom + "世界\r\n";
    fixture.WriteRaw(content);

    GameConfig& config = GameConfig::GetInstance();
    config.Load();

    CHECK(fixture.ReadRaw() == content);
    CHECK(config.GetWindowWidth() == 1280);
    CHECK(config.GetWindowHeight() == 720);
    CHECK(config.GetServerIP() == L"192.168.1.50");
    REQUIRE(config.GetChatCommandTemplates().size() == 1);
    CHECK(config.GetChatCommandTemplates()[0] == L"你好 \uFEFF世界");
}

TEST_CASE("GameConfig::Load migrates legacy Graphics/FPSLimit and removes obsolete entries")
{
    auto&             fixture = ConfigTestFixture::Shared();
    const std::string content = "[Window]\n"
                                "Width=1366\n"
                                "Height=768\n"
                                "[Graphics]\n"
                                "FPSLimit=144\n"
                                "RenderTextType=1\n"
                                "ColorDepth=32\n"
                                "[Audio]\n"
                                "SoundVolume=6\n"
                                "SoundEnabled=1\n"
                                "MusicEnabled=1\n"
                                "VolumeLevel=5\n"
                                "[LOGIN]\n"
                                "Language=Eng\n"
                                "Version=1.04\n"
                                "TestVersion=1\n"
                                "[PARTITION]\n"
                                "Partition=0\n";
    fixture.WriteRaw(content);

    GameConfig& config = GameConfig::GetInstance();
    config.Load();

    CHECK(config.GetFrameTimingSettings().mode == Core::Time::FrameRateMode::Fixed);
    CHECK(config.GetFrameTimingSettings().fixedFrameRate == doctest::Approx(144.0));

    const std::string updated = fixture.ReadRaw();
    CHECK(updated.find("[Graphics]") == std::string::npos);
    CHECK(updated.find("FPSLimit") == std::string::npos);
    CHECK(updated.find("RenderTextType") == std::string::npos);
    CHECK(updated.find("ColorDepth") == std::string::npos);
    CHECK(updated.find("SoundEnabled") == std::string::npos);
    CHECK(updated.find("MusicEnabled") == std::string::npos);
    CHECK(updated.find("VolumeLevel") == std::string::npos);
    CHECK(updated.find("Version=") == std::string::npos);
    CHECK(updated.find("TestVersion=") == std::string::npos);
    CHECK(updated.find("[PARTITION]") == std::string::npos);
    CHECK(updated.find("FrameRateMode=Fixed") != std::string::npos);
    CHECK(updated.find("FrameRateLimit=144") != std::string::npos);
    CHECK(updated.find("FrameRateLimitMilliHz=144000") != std::string::npos);

    // Reloading the cleaned file must be read-only and preserve migrated settings.
    config.Load();
    CHECK(fixture.ReadRaw() == updated);
    CHECK(config.GetFrameTimingSettings().mode == Core::Time::FrameRateMode::Fixed);
    CHECK(config.GetFrameTimingSettings().fixedFrameRate == doctest::Approx(144.0));
}

TEST_CASE("GameConfig::Load bounds execution on huge FavouriteCount and preserves valid entries")
{
    auto&             fixture = ConfigTestFixture::Shared();
    const std::string content = "[ChatCommands]\n"
                                "FavouriteCount=500000\n"
                                "Favourite0=/post hello\n"
                                "Favourite12=/trade\n"
                                "Favourite500000=/out-of-range\n"
                                "TemplateCount=500000\n"
                                "Template3=buff|/buff|all\n";
    fixture.WriteRaw(content);

    GameConfig& config = GameConfig::GetInstance();
    const auto  start  = std::chrono::steady_clock::now();
    config.Load();
    const auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();

    CHECK(elapsedMs < 500);
    CHECK(fixture.ReadRaw() == content);
    REQUIRE(config.GetChatCommandFavourites().size() == 2);
    CHECK(config.GetChatCommandFavourites()[0] == L"/post hello");
    CHECK(config.GetChatCommandFavourites()[1] == L"/trade");
    REQUIRE(config.GetChatCommandTemplates().size() == 1);
    CHECK(config.GetChatCommandTemplates()[0] == L"buff|/buff|all");
}

#ifndef _WIN32
TEST_CASE("GameConfig::Load resolves mixed-case Config.ini on case-sensitive filesystems")
{
    auto&                       fixture        = ConfigTestFixture::Shared();
    const std::filesystem::path mixedCasePath  = fixture.ConfigPath().parent_path() / "Config.ini";
    fixture.RemoveConfig();
    {
        std::ofstream output(mixedCasePath, std::ios::binary | std::ios::trunc);
        output << "[Connection Settings]\nServerPort=55999\n";
    }

    GameConfig& config = GameConfig::GetInstance();
    config.Load();
    CHECK(config.GetServerPort() == 55999);

    std::error_code ignored;
    std::filesystem::remove(mixedCasePath, ignored);
}
#endif

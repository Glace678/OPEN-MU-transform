// Tests the real portable config reader/writer with disposable UTF-8 settings.
#include <doctest.h>

#include "Core/Platform/WinIni.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace
{
class TemporaryIni
{
public:
    explicit TemporaryIni(const std::string& contents)
    {
        auto pattern = (std::filesystem::temp_directory_path() / "openmu-ini-XXXXXX").string();
        const auto* directory = mkdtemp(pattern.data());
        if (directory == nullptr)
            throw std::runtime_error("Could not create a temporary settings directory");
        m_directory = directory;
        m_path = (m_directory / "config.ini").wstring();
        std::ofstream file(std::filesystem::path(m_path), std::ios::binary);
        file << contents;
        if (!file.good())
            throw std::runtime_error("Could not write the temporary settings file");
    }

    ~TemporaryIni()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_directory, ignored);
    }

    const wchar_t* Path() const { return m_path.c_str(); }

private:
    std::filesystem::path m_directory;
    std::wstring m_path;
};

constexpr const char* Utf8Bom = "\xEF\xBB\xBF";
}

TEST_CASE("portable INI reads the first section with or without a UTF-8 BOM")
{
    for (const auto* prefix : {"", Utf8Bom})
    {
        TemporaryIni ini(std::string(prefix) + "[Window]\r\nWidth=1920\r\nHeight=1080\r\nWindowed=0\r\n");
        CHECK(GetPrivateProfileIntW(L"window", L"width", 640, ini.Path()) == 1920);
        CHECK(GetPrivateProfileIntW(L"Window", L"Height", 480, ini.Path()) == 1080);
        CHECK(GetPrivateProfileIntW(L"Window", L"Windowed", 1, ini.Path()) == 0);
    }
}

TEST_CASE("portable INI saves another setting without dropping the BOM-prefixed first section")
{
    TemporaryIni ini(std::string(Utf8Bom) + "[Window]\nWidth=1920\nHeight=1080\n[Audio]\nMusicVolume=3\n");
    REQUIRE(WritePrivateProfileStringW(L"Audio", L"MusicVolume", L"7", ini.Path()));
    CHECK(GetPrivateProfileIntW(L"Window", L"Width", 640, ini.Path()) == 1920);
    CHECK(GetPrivateProfileIntW(L"Window", L"Height", 480, ini.Path()) == 1080);
    CHECK(GetPrivateProfileIntW(L"Audio", L"MusicVolume", 0, ini.Path()) == 7);

    REQUIRE(WritePrivateProfileStringW(L"Window", L"Width", L"2560", ini.Path()));
    CHECK(GetPrivateProfileIntW(L"Window", L"Width", 640, ini.Path()) == 2560);
    CHECK(GetPrivateProfileIntW(L"Window", L"Height", 480, ini.Path()) == 1080);
}

TEST_CASE("portable INI preserves Unicode values and an embedded BOM during a settings round trip")
{
    TemporaryIni ini(std::string(Utf8Bom) + "[ChatCommands]\nTemplate0=你好 " + Utf8Bom + "世界\n");
    REQUIRE(WritePrivateProfileStringW(L"UI", L"Locale", L"zh-CN", ini.Path()));
    wchar_t text[64]{};
    const std::wstring expected = L"你好 \uFEFF世界";
    CHECK(GetPrivateProfileStringW(L"ChatCommands", L"Template0", L"", text, 64, ini.Path()) == expected.size());
    CHECK(std::wstring(text) == expected);
}

TEST_CASE("portable INI accepts an empty file or a BOM-only file")
{
    for (const auto* contents : {"", Utf8Bom})
    {
        TemporaryIni ini(contents);
        CHECK(GetPrivateProfileIntW(L"Window", L"Width", 800, ini.Path()) == 800);
        REQUIRE(WritePrivateProfileStringW(L"Window", L"Width", L"1280", ini.Path()));
        CHECK(GetPrivateProfileIntW(L"Window", L"Width", 800, ini.Path()) == 1280);
    }
}

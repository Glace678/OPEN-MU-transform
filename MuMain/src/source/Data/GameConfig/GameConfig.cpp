#include "stdafx.h"
#include "GameConfig.h"
#include <cstdlib>
#include <cstring>
#include <SDL3/SDL_stdinc.h>

#ifdef _WIN32
#include <imagehlp.h>
#endif

#include "GameConfigConstants.h"
#include "Core/Platform/WinCompat.h"
#include "Core/Platform/WinIni.h"  // private-profile (.ini) API
#include "Core/Platform/Dpapi.h"   // DPAPI credential crypto (no-op off Windows)
#ifndef _WIN32
#include "Core/Platform/PathResolve.h"
#endif
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

namespace Data::Config
{
constexpr const char* kConfigurationPathEnvironment = "MU_CONFIG_FILE";

namespace
{
std::string AsciiLower(std::string value)
{
    for (char& c : value)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return value;
}

std::string TrimAscii(std::string value)
{
    const auto isBlank = [](char c) { return c == ' ' || c == '\t'; };
    while (!value.empty() && isBlank(value.front()))
        value.erase(value.begin());
    while (!value.empty() && isBlank(value.back()))
        value.pop_back();
    return value;
}

std::string NarrowUtf8(const wchar_t* text)
{
    if (!text || !text[0])
        return {};
    const int length = static_cast<int>(std::wcslen(text));
    const int size   = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return {};
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring DecodeIniValue(const std::string& raw)
{
    if (raw.empty())
        return {};

    const int rawLength = static_cast<int>(raw.size());
    UINT      codePage  = CP_UTF8;
#ifdef _WIN32
    DWORD flags = MB_ERR_INVALID_CHARS;
#else
    DWORD flags = 0;
#endif
    int wideLength = MultiByteToWideChar(codePage, flags, raw.data(), rawLength, nullptr, 0);
#ifdef _WIN32
    if (wideLength <= 0)
    {
        codePage   = CP_ACP;
        flags      = 0;
        wideLength = MultiByteToWideChar(codePage, flags, raw.data(), rawLength, nullptr, 0);
    }
#endif
    if (wideLength <= 0)
        return {};

    std::wstring result(static_cast<size_t>(wideLength), L'\0');
    if (MultiByteToWideChar(codePage, flags, raw.data(), rawLength, result.data(), wideLength) != wideLength)
        return {};
    return result;
}

struct IniSnapshot
{
    bool                                                      loaded = false;
    std::map<std::string, std::map<std::string, std::string>> sections;
};

void ParseIniLine(const std::string& rawLine, IniSnapshot& snapshot, std::map<std::string, std::string>*& current)
{
    const std::string line = TrimAscii(rawLine);
    if (line.empty() || line[0] == ';' || line[0] == '#')
        return;

    if (line.size() >= 2 && line.front() == '[' && line.back() == ']')
    {
        const std::string sectionName = AsciiLower(TrimAscii(line.substr(1, line.size() - 2)));
        current                       = &snapshot.sections[sectionName];
        return;
    }

    if (!current)
        return;

    const size_t equals = line.find('=');
    if (equals == std::string::npos)
        return;

    const std::string keyLower = AsciiLower(TrimAscii(line.substr(0, equals)));
    if (keyLower.empty())
        return;

    current->emplace(keyLower, TrimAscii(line.substr(equals + 1)));
}

IniSnapshot LoadIniSnapshot(const std::filesystem::path& path)
{
    IniSnapshot snapshot;
#ifndef _WIN32
    const std::string           resolvedUtf8 = MuResolvePath(NarrowUtf8(path.wstring().c_str()).c_str());
    const std::filesystem::path openPath     = std::filesystem::u8path(resolvedUtf8);
    std::ifstream               input(openPath, std::ios::binary);
#else
    std::ifstream input(path, std::ios::binary);
#endif
    if (!input.is_open())
        return snapshot;

    std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    snapshot.loaded = true;

    static constexpr char Utf8Bom[3] = {static_cast<char>(0xEF), static_cast<char>(0xBB), static_cast<char>(0xBF)};
    size_t                pos        = (content.size() >= 3 && content.compare(0, 3, Utf8Bom, 3) == 0) ? 3 : 0;
    std::map<std::string, std::string>* currentSection = nullptr;

    while (pos < content.size())
    {
        const size_t newline = content.find('\n', pos);
        const size_t end     = newline == std::string::npos ? content.size() : newline;
        std::string  rawLine = content.substr(pos, end - pos);
        pos                  = newline == std::string::npos ? content.size() : newline + 1;
        if (!rawLine.empty() && rawLine.back() == '\r')
            rawLine.pop_back();
        ParseIniLine(rawLine, snapshot, currentSection);
    }

    return snapshot;
}

const std::string* SnapshotFindValue(const IniSnapshot& snapshot, const wchar_t* section, const wchar_t* key)
{
    if (!snapshot.loaded || !section || !key)
        return nullptr;

    const auto secIt = snapshot.sections.find(AsciiLower(NarrowUtf8(section)));
    if (secIt == snapshot.sections.end())
        return nullptr;

    const auto keyIt = secIt->second.find(AsciiLower(NarrowUtf8(key)));
    return keyIt == secIt->second.end() ? nullptr : &keyIt->second;
}

bool SnapshotHasSection(const IniSnapshot& snapshot, const wchar_t* section)
{
    if (!snapshot.loaded || !section)
        return false;
    return snapshot.sections.find(AsciiLower(NarrowUtf8(section))) != snapshot.sections.end();
}

int SnapshotReadInt(const IniSnapshot& snapshot, const wchar_t* section, const wchar_t* key, int defaultValue)
{
    const std::string* found = SnapshotFindValue(snapshot, section, key);
    if (!found)
        return defaultValue;
    return static_cast<int>(std::strtol(found->c_str(), nullptr, 10));
}

bool SnapshotReadBool(const IniSnapshot& snapshot, const wchar_t* section, const wchar_t* key, bool defaultValue)
{
    return SnapshotReadInt(snapshot, section, key, defaultValue ? 1 : 0) != 0;
}

std::wstring DecodeUnquotedValue(const std::string& raw)
{
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"')
        return DecodeIniValue(raw.substr(1, raw.size() - 2));
    return DecodeIniValue(raw);
}

std::wstring SnapshotReadString(const IniSnapshot& snapshot, const wchar_t* section, const wchar_t* key,
                                const std::wstring& defaultValue)
{
    const std::string* found = SnapshotFindValue(snapshot, section, key);
    if (!found)
        return defaultValue;
    return DecodeUnquotedValue(*found);
}

bool ParseListEntryIndex(const std::string& key, const std::string& prefixLower, int count, int& indexOut)
{
    if (key.size() <= prefixLower.size() || key.compare(0, prefixLower.size(), prefixLower) != 0)
        return false;

    const std::string suffix = key.substr(prefixLower.size());
    char*             endPtr = nullptr;
    const long        parsed = std::strtol(suffix.c_str(), &endPtr, 10);
    if (!endPtr || *endPtr != '\0' || parsed < 0 || parsed >= count)
        return false;

    indexOut = static_cast<int>(parsed);
    return std::to_string(indexOut) == suffix;
}

std::vector<std::wstring> SnapshotReadStringList(const IniSnapshot& snapshot, const wchar_t* section,
                                                 const wchar_t* keyPrefix)
{
    std::vector<std::wstring> result;
    if (!snapshot.loaded || !section || !keyPrefix)
        return result;

    const auto secIt = snapshot.sections.find(AsciiLower(NarrowUtf8(section)));
    if (secIt == snapshot.sections.end() || secIt->second.empty())
        return result;

    const int count = SnapshotReadInt(snapshot, section, (std::wstring(keyPrefix) + L"Count").c_str(), 0);
    if (count <= 0)
        return result;

    const std::string           prefixLower = AsciiLower(NarrowUtf8(keyPrefix));
    std::map<int, std::wstring> orderedEntries;
    for (const auto& [entryKey, rawValue] : secIt->second)
    {
        int index = 0;
        if (!ParseListEntryIndex(entryKey, prefixLower, count, index))
            continue;
        std::wstring value = DecodeUnquotedValue(rawValue);
        if (!value.empty())
            orderedEntries.emplace(index, std::move(value));
    }

    result.reserve(orderedEntries.size());
    for (auto& [index, value] : orderedEntries)
        result.push_back(std::move(value));
    return result;
}

void LoadRenderSettings(const IniSnapshot& snapshot, Core::Time::FrameTimingSettings& frameTiming, int& renderLevel,
                        bool& renderAllEffects)
{
    using namespace CfgSections;
    using namespace CfgKeys;
    using namespace CfgDefaults;

    const std::wstring frameRateMode =
        SnapshotReadString(snapshot, CfgSectionRender, CfgKeyFrameRateMode, CfgDefaultFrameRateMode);
    if (frameRateMode == L"Fixed")
        frameTiming.mode = Core::Time::FrameRateMode::Fixed;
    else if (frameRateMode == L"FollowDisplay")
        frameTiming.mode = Core::Time::FrameRateMode::FollowDisplay;
    else
        frameTiming.mode = Core::Time::FrameRateMode::DisplayMaximum;

    const int frameRateMilliHz = SnapshotReadInt(snapshot, CfgSectionRender, CfgKeyFrameRateLimitMilliHz, 0);
    frameTiming.fixedFrameRate =
        frameRateMilliHz > 0
            ? std::clamp(frameRateMilliHz / 1000.0, 30.0, 1000.0)
            : std::clamp(SnapshotReadInt(snapshot, CfgSectionRender, CfgKeyFrameRateLimit, CfgDefaultFrameRateLimit),
                         30, 1000);
    frameTiming.backgroundFrameRate = std::clamp(
        SnapshotReadInt(snapshot, CfgSectionRender, CfgKeyBackgroundFrameRate, CfgDefaultBackgroundFrameRate), 1, 240);
    frameTiming.verticalSync = SnapshotReadBool(snapshot, CfgSectionRender, CfgKeyVSync, CfgDefaultVSync);
    renderLevel = std::clamp(SnapshotReadInt(snapshot, CfgSectionRender, CfgKeyRenderLevel, CfgDefaultRenderLevel), 0,
                             4);
    renderAllEffects = SnapshotReadBool(snapshot, CfgSectionRender, CfgKeyRenderAllEffects, CfgDefaultRenderAllEffects);
}

void LoadInputSettings(const IniSnapshot& snapshot, Core::Input::GamepadSettings& gamepadSettings,
                       bool& mobileLeftHanded)
{
    using namespace CfgSections;
    using namespace CfgKeys;
    using namespace CfgDefaults;

    gamepadSettings.enabled = SnapshotReadBool(snapshot, CfgSectionInput, CfgKeyGamepadEnabled,
                                               CfgDefaultGamepadEnabled);
    gamepadSettings.stickDeadZone =
        std::clamp(SnapshotReadInt(snapshot, CfgSectionInput, CfgKeyStickDeadZonePercent,
                                   CfgDefaultStickDeadZonePercent),
                   0, 95) /
        100.0f;
    gamepadSettings.triggerDeadZone =
        std::clamp(SnapshotReadInt(snapshot, CfgSectionInput, CfgKeyTriggerDeadZonePercent,
                                   CfgDefaultTriggerDeadZonePercent),
                   0, 95) /
        100.0f;
    gamepadSettings.pointerSpeed = static_cast<float>(
        std::clamp(SnapshotReadInt(snapshot, CfgSectionInput, CfgKeyPointerSpeed, CfgDefaultPointerSpeed), 100, 2000));
    gamepadSettings.invertPointerY =
        SnapshotReadBool(snapshot, CfgSectionInput, CfgKeyInvertPointerY, CfgDefaultInvertPointerY);
    mobileLeftHanded = SnapshotReadString(snapshot, CfgSectionInput, CfgKeyHandedness, CfgDefaultHandedness) == L"left";

    const Core::Input::GamepadBindings defaultBindings = Core::Input::DefaultGamepadBindings();
    for (std::size_t i = 0; i < gamepadSettings.bindings.size(); ++i)
    {
        const auto         action = static_cast<Core::Input::RemappableGamepadAction>(i);
        const std::wstring value  = SnapshotReadString(snapshot, CfgSectionInput,
                                                       Core::Input::GamepadBindingConfigKey(action),
                                                       Core::Input::GamepadControlConfigName(defaultBindings[i]));
        gamepadSettings.bindings[i] = Core::Input::ParseGamepadControl(value).value_or(defaultBindings[i]);
    }
    Core::Input::NormalizeGamepadBindings(gamepadSettings.bindings);
}

void LoadHapticSettings(const IniSnapshot& snapshot, Core::Haptics::HapticSettings& hapticSettings)
{
    using namespace CfgSections;
    using namespace CfgKeys;
    using namespace CfgDefaults;

    hapticSettings.enabled = SnapshotReadBool(snapshot, CfgSectionHaptics, CfgKeyHapticsEnabled,
                                              CfgDefaultHapticsEnabled);
    hapticSettings.intensityPercent =
        std::clamp(SnapshotReadInt(snapshot, CfgSectionHaptics, CfgKeyHapticsIntensity, CfgDefaultHapticsIntensity), 0,
                   100);
    hapticSettings.combatEnabled = SnapshotReadBool(snapshot, CfgSectionHaptics, CfgKeyHapticsCombat,
                                                    CfgDefaultHapticsCombat);
    hapticSettings.uiEnabled = SnapshotReadBool(snapshot, CfgSectionHaptics, CfgKeyHapticsUI, CfgDefaultHapticsUI);
    hapticSettings.transactionEnabled =
        SnapshotReadBool(snapshot, CfgSectionHaptics, CfgKeyHapticsTransaction, CfgDefaultHapticsTransaction);
}

#ifdef _WIN32
void SanitizeIniFile(const std::wstring& path);
#endif

void CleanObsoleteEntries(const IniSnapshot& snapshot, const std::filesystem::path& configPath)
{
    if (!snapshot.loaded)
        return;

    using namespace CfgSections;
    struct ObsoleteKey
    {
        const wchar_t* section;
        const wchar_t* key;
    };
    // Strip keys/sections we used to write but no longer use, so user config
    // files don't accumulate orphans. Append one entry per retired key.
    static constexpr ObsoleteKey kObsoleteKeys[] = {
        {CfgSectionGraphics, L"RenderTextType"},
        {CfgSectionGraphics, L"ColorDepth"},  // 16/32bpp toggle, dead since fullscreen uses GetDesktopBitsPerPel
        {CfgSectionAudio, L"SoundEnabled"},   // replaced by SoundVolume==0
        {CfgSectionAudio, L"MusicEnabled"},   // replaced by MusicVolume==0
        {CfgSectionAudio, L"VolumeLevel"},    // legacy single-volume key
        {CfgSectionLogin, L"Version"},        // launcher metadata, never read by client
        {CfgSectionLogin, L"TestVersion"},    // launcher metadata, never read by client
    };
    static constexpr const wchar_t* kObsoleteSections[] = {
        CfgSectionGraphics,  // empty after RenderTextType + ColorDepth removal
        L"PARTITION",        // launcher metadata, never read by client
    };

    const std::wstring widePath = configPath.wstring();
    bool               sanitized = false;
    auto               ensureSanitized = [&]() {
#ifdef _WIN32
        if (!sanitized)
        {
            SanitizeIniFile(widePath);
            sanitized = true;
        }
#else
        (void)sanitized;
#endif
    };
    for (const ObsoleteKey& entry : kObsoleteKeys)
    {
        if (SnapshotFindValue(snapshot, entry.section, entry.key) != nullptr)
        {
            ensureSanitized();
            WritePrivateProfileStringW(entry.section, entry.key, nullptr, widePath.c_str());
        }
    }
    for (const wchar_t* section : kObsoleteSections)
    {
        if (SnapshotHasSection(snapshot, section))
        {
            ensureSanitized();
            WritePrivateProfileStringW(section, nullptr, nullptr, widePath.c_str());
        }
    }
}
}

#ifdef _WIN32
namespace
{
// The Win32 private-profile API parses the file in the system ANSI code
// page. A UTF-8 BOM glued to the first section header makes that section
// invisible; subsequent WritePrivateProfileStringW calls then append a
// duplicate section at the end of the file, and reads silently return
// the appended values (observed: UI locale switched to Japanese while
// the data language kept loading "Eng" NPC names). Normalize the file
// to BOM-free, single-section content before touching it so the legacy
// API can only ever update keys in place. Content is byte-preserving
// for comments and non-ASCII values.

struct IniToken
{
    bool        isKeyValue = false;
    std::string keyLower;
    std::string keyText;
    std::string value;
    std::string raw;
};

struct IniSection
{
    std::string           nameLower;
    std::string           headerText;
    std::vector<IniToken> tokens;
};

void SanitizeIniFile(const std::wstring& path)
{
    std::ifstream input(std::filesystem::path(path), std::ios::binary);
    if (!input.is_open())
        return;

    std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    input.close();

    bool                  dirty            = false;
    static constexpr char ByteOrderMark[3] = {static_cast<char>(0xEF), static_cast<char>(0xBB),
                                              static_cast<char>(0xBF)};
    if (content.size() >= 3 && content.compare(0, 3, ByteOrderMark, 3) == 0)
    {
        content.erase(0, 3);
        dirty = true;
    }

    std::vector<std::string> lines;
    {
        std::string current;
        for (char c : content)
        {
            if (c == '\n')
            {
                if (!current.empty() && current.back() == '\r')
                    current.pop_back();
                else
                    dirty = true;  // lone LF: normalize to CRLF
                lines.push_back(current);
                current.clear();
            }
            else
            {
                current.push_back(c);
            }
        }
        if (!current.empty() && current.back() == '\r')
        {
            current.pop_back();
            dirty = true;
        }
        if (!current.empty() || (!content.empty() && content.back() == '\n'))
            lines.push_back(current);
    }

    std::vector<IniToken> leadingTokens;
    // std::map node addresses stay valid across later insertions, so
    // currentSection can keep a raw pointer through the whole parse.
    std::map<std::string, IniSection> sectionsByName;
    std::vector<std::string>          sectionOrder;
    IniSection*                       currentSection = nullptr;

    for (const std::string& originalLine : lines)
    {
        const std::string line   = TrimAscii(originalLine);
        auto&             bucket = currentSection == nullptr ? leadingTokens : currentSection->tokens;

        if (line.empty() || line[0] == ';' || line[0] == '#')
        {
            bucket.push_back(IniToken{false, {}, {}, {}, originalLine});
            continue;
        }

        if (line.front() == '[' && line.back() == ']' && line.size() >= 2)
        {
            const std::string name      = TrimAscii(line.substr(1, line.size() - 2));
            const std::string nameLower = AsciiLower(name);
            const auto        existing  = sectionsByName.find(nameLower);
            if (existing != sectionsByName.end())
            {
                // Merge a duplicate section into the first one so writes
                // can never land in a second, shadowing section.
                currentSection = &existing->second;
                dirty          = true;
            }
            else
            {
                IniSection section;
                section.nameLower  = nameLower;
                section.headerText = line;
                auto inserted      = sectionsByName.emplace(nameLower, std::move(section));
                sectionOrder.push_back(nameLower);
                currentSection = &inserted.first->second;
            }
            continue;
        }

        const auto equals = line.find('=');
        if (equals == std::string::npos)
        {
            bucket.push_back(IniToken{false, {}, {}, {}, originalLine});
            continue;
        }

        const std::string keyText  = TrimAscii(line.substr(0, equals));
        const std::string value    = line.substr(equals + 1);
        const std::string keyLower = AsciiLower(keyText);

        // The private-profile API returns the first matching key on a
        // BOM-free file, so duplicates keep the first value; later
        // copies are dropped on rewrite.
        bool duplicate = false;
        for (const IniToken& token : bucket)
        {
            if (token.isKeyValue && token.keyLower == keyLower)
            {
                duplicate = true;
                dirty     = true;
                break;
            }
        }
        if (!duplicate)
        {
            IniToken token;
            token.isKeyValue = true;
            token.keyLower   = keyLower;
            token.keyText    = keyText;
            token.value      = value;
            bucket.push_back(std::move(token));
        }
    }

    if (!dirty)
        return;

    std::string normalized;
    const auto  appendTokens = [&normalized](const std::vector<IniToken>& tokens) {
        for (const IniToken& token : tokens)
        {
            if (token.isKeyValue)
                normalized += token.keyText + "=" + token.value;
            else
                normalized += token.raw;
            normalized += "\r\n";
        }
    };
    appendTokens(leadingTokens);
    for (const std::string& name : sectionOrder)
    {
        const IniSection& section = sectionsByName.find(name)->second;
        normalized += section.headerText + "\r\n";
        appendTokens(section.tokens);
    }

    const std::wstring temporaryPath = path + L".sanitize.tmp";
    {
        std::ofstream output(std::filesystem::path(temporaryPath), std::ios::binary | std::ios::trunc);
        if (!output.is_open())
            return;
        output.write(normalized.data(), static_cast<std::streamsize>(normalized.size()));
        if (!output.good())
            return;
        output.close();
    }

    if (!MoveFileExW(temporaryPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(temporaryPath.c_str());
    }
}
}
#endif

std::wstring ConfigurationPathOverride()
{
    const char* path = SDL_getenv(kConfigurationPathEnvironment);
    if (!path || !path[0] || !std::filesystem::u8path(path).is_absolute())
        return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
    if (size <= 1)
        return {};
    std::wstring result(static_cast<size_t>(size), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, result.data(), size) != size)
        return {};
    result.resize(static_cast<size_t>(size - 1));
    return result;
}
}

GameConfig& GameConfig::GetInstance()
{
    static GameConfig instance;
    return instance;
}

GameConfig::GameConfig()
{
    // Get executable directory and construct config path
    std::wstring exePath(4096, L'\0');
    DWORD        exeLen = 0;
    while (true)
    {
        exeLen = GetModuleFileNameW(nullptr, exePath.data(), static_cast<DWORD>(exePath.size()));
        if (exeLen == 0)
        {
            exePath.clear();
            break;
        }
        if (exeLen < exePath.size() - 1)
        {
            exePath.resize(static_cast<size_t>(exeLen));
            break;
        }
        if (exePath.size() >= 32768)
        {
            exePath.clear();
            break;
        }
        exePath.resize(exePath.size() * 2, L'\0');
    }

    // Find the last path separator to get the directory. GetModuleFileNameW
    // returns backslashes on Windows but forward slashes on Linux (issue #462),
    // so accept either; truncating on the wrong one leaves the whole exe path
    // glued to "config.ini", and the file is silently never found (every
    // setting then falls back to its default).
    const size_t lastSlash = exePath.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos)
    {
        m_configPath = exePath.substr(0, lastSlash + 1);
    }
    else
    {
        m_configPath.clear();
    }
    m_configPath += L"config.ini";

    // Installed desktop bundles keep mutable settings in the user's data directory.
    const std::wstring configuredPath = Data::Config::ConfigurationPathOverride();
    if (!configuredPath.empty())
        m_configPath = configuredPath;

    // Load() parses the file directly without touching disk; Windows paths run
    // SanitizeIniFile() lazily right before any private-profile write.
    Load();
}

void GameConfig::Load()
{
    using namespace CfgSections;
    using namespace CfgKeys;
    using namespace CfgDefaults;
    using namespace Data::Config;

    const IniSnapshot snapshot = LoadIniSnapshot(m_configPath);

    m_windowWidth        = SnapshotReadInt(snapshot, CfgSectionWindow, CfgKeyWidth, CfgDefaultWindowWidth);
    m_windowHeight       = SnapshotReadInt(snapshot, CfgSectionWindow, CfgKeyHeight, CfgDefaultWindowHeight);
    m_windowMode         = SnapshotReadBool(snapshot, CfgSectionWindow, CfgKeyWindowed, CfgDefaultWindowed);
    m_soloBalanceEnabled = SnapshotReadBool(snapshot, L"Game", L"SoloBalance", false);
    if (const char* solo = std::getenv("MU_SOLO_BALANCE"))
        m_soloBalanceEnabled = std::strcmp(solo, "1") == 0;

    LoadRenderSettings(snapshot, m_frameTimingSettings, m_renderLevel, m_renderAllEffects);

    // Migrate the historical Graphics/FPSLimit key without discarding the
    // user's value. The source key is removed only after the new keys exist.
    const int legacyFrameRate = SnapshotReadInt(snapshot, CfgSectionGraphics, L"FPSLimit", 0);
    if (legacyFrameRate > 0)
    {
#ifdef _WIN32
        Data::Config::SanitizeIniFile(m_configPath);
#endif
        m_frameTimingSettings.mode           = Core::Time::FrameRateMode::Fixed;
        m_frameTimingSettings.fixedFrameRate = std::clamp(legacyFrameRate, 30, 1000);
        WriteString(CfgSectionRender, CfgKeyFrameRateMode, L"Fixed");
        WriteInt(CfgSectionRender, CfgKeyFrameRateLimit, static_cast<int>(m_frameTimingSettings.fixedFrameRate));
        WriteInt(CfgSectionRender, CfgKeyFrameRateLimitMilliHz,
                 static_cast<int>(m_frameTimingSettings.fixedFrameRate * 1000.0 + 0.5));
        RemoveObsoleteKey(CfgSectionGraphics, L"FPSLimit");
    }

    LoadInputSettings(snapshot, m_gamepadSettings, m_mobileLeftHanded);
    LoadHapticSettings(snapshot, m_hapticSettings);

    m_soundVolume = SnapshotReadInt(snapshot, CfgSectionAudio, CfgKeySoundVolume, CfgDefaultSoundVolume);
    m_musicVolume = SnapshotReadInt(snapshot, CfgSectionAudio, CfgKeyMusicVolume, CfgDefaultMusicVolume);

    m_rememberMe        = SnapshotReadBool(snapshot, CfgSectionLogin, CfgKeyRememberMe, CfgDefaultRememberMe);
    m_savePassword      = SnapshotReadBool(snapshot, CfgSectionLogin, CfgKeySavePassword, CfgDefaultSavePassword);
    m_languageSelection = SnapshotReadString(snapshot, CfgSectionLogin, CfgKeyLanguage, CfgDefaultLanguage);
    m_encryptedUsername =
        SnapshotReadString(snapshot, CfgSectionLogin, CfgKeyEncryptedUsername, CfgDefaultEncryptedUsername);
    m_encryptedPassword =
        SnapshotReadString(snapshot, CfgSectionLogin, CfgKeyEncryptedPassword, CfgDefaultEncryptedPassword);

    m_serverIP = SnapshotReadString(snapshot, CfgSectionConnectionSettings, CfgKeyServerIP, CfgDefaultServerIP);
    m_serverPort =
        SnapshotReadInt(snapshot, CfgSectionConnectionSettings, CfgKeyServerPort, CfgDefaultServerPort);
    m_accountPortalUrl = SnapshotReadString(snapshot, CfgSectionConnectionSettings, CfgKeyAccountPortalUrl, L"");

    m_chatCommandFavourites = SnapshotReadStringList(snapshot, L"ChatCommands", L"Favourite");
    m_chatCommandTemplates  = SnapshotReadStringList(snapshot, L"ChatCommands", L"Template");

    m_uiLocale      = SnapshotReadString(snapshot, CfgSectionUI, CfgKeyUILocale, CfgDefaultUILocale);
    SetUIFontSize(SnapshotReadInt(snapshot, CfgSectionUI, CfgKeyUIFontSize, 1));
    m_fontSelection = SnapshotReadString(snapshot, CfgSectionUI, CfgKeyFont, CfgDefaultFont);

    m_zoom = SnapshotReadInt(snapshot, CfgSectionCamera, CfgKeyZoom, CfgDefaultZoom);

    m_tutorialCompleted =
        SnapshotReadBool(snapshot, CfgSectionUI, CfgKeyTutorialCompleted, CfgDefaultTutorialCompleted);

    CleanObsoleteEntries(snapshot, m_configPath);
}

void GameConfig::Save()
{
#ifdef _WIN32
    // An external tool may have reintroduced a BOM or duplicate sections;
    // normalize first so the private-profile writes update keys in place.
    Data::Config::SanitizeIniFile(m_configPath);
#endif

    using namespace CfgSections;
    using namespace CfgKeys;

    WriteInt(CfgSectionWindow, CfgKeyWidth, m_windowWidth);
    WriteInt(CfgSectionWindow, CfgKeyHeight, m_windowHeight);
    WriteBool(CfgSectionWindow, CfgKeyWindowed, m_windowMode);

    WriteString(CfgSectionRender, CfgKeyFrameRateMode,
                m_frameTimingSettings.mode == Core::Time::FrameRateMode::Fixed           ? L"Fixed"
                : m_frameTimingSettings.mode == Core::Time::FrameRateMode::FollowDisplay ? L"FollowDisplay"
                                                                                         : L"DisplayMaximum");
    WriteInt(CfgSectionRender, CfgKeyFrameRateLimit, static_cast<int>(m_frameTimingSettings.fixedFrameRate));
    WriteInt(CfgSectionRender, CfgKeyFrameRateLimitMilliHz,
             static_cast<int>(m_frameTimingSettings.fixedFrameRate * 1000.0 + 0.5));
    WriteInt(CfgSectionRender, CfgKeyBackgroundFrameRate, static_cast<int>(m_frameTimingSettings.backgroundFrameRate));
    WriteBool(CfgSectionRender, CfgKeyVSync, m_frameTimingSettings.verticalSync);
    WriteInt(CfgSectionRender, CfgKeyRenderLevel, m_renderLevel);
    WriteBool(CfgSectionRender, CfgKeyRenderAllEffects, m_renderAllEffects);

    WriteBool(CfgSectionInput, CfgKeyGamepadEnabled, m_gamepadSettings.enabled);
    WriteInt(CfgSectionInput, CfgKeyStickDeadZonePercent,
             static_cast<int>(m_gamepadSettings.stickDeadZone * 100.0f + 0.5f));
    WriteInt(CfgSectionInput, CfgKeyTriggerDeadZonePercent,
             static_cast<int>(m_gamepadSettings.triggerDeadZone * 100.0f + 0.5f));
    WriteInt(CfgSectionInput, CfgKeyPointerSpeed, static_cast<int>(m_gamepadSettings.pointerSpeed));
    WriteBool(CfgSectionInput, CfgKeyInvertPointerY, m_gamepadSettings.invertPointerY);
    WriteString(CfgSectionInput, CfgKeyHandedness, m_mobileLeftHanded ? L"left" : L"right");
    for (std::size_t i = 0; i < m_gamepadSettings.bindings.size(); ++i)
    {
        WriteString(CfgSectionInput,
                    Core::Input::GamepadBindingConfigKey(static_cast<Core::Input::RemappableGamepadAction>(i)),
                    Core::Input::GamepadControlConfigName(m_gamepadSettings.bindings[i]));
    }

    WriteBool(CfgSectionHaptics, CfgKeyHapticsEnabled, m_hapticSettings.enabled);
    WriteInt(CfgSectionHaptics, CfgKeyHapticsIntensity, m_hapticSettings.intensityPercent);
    WriteBool(CfgSectionHaptics, CfgKeyHapticsCombat, m_hapticSettings.combatEnabled);
    WriteBool(CfgSectionHaptics, CfgKeyHapticsUI, m_hapticSettings.uiEnabled);
    WriteBool(CfgSectionHaptics, CfgKeyHapticsTransaction, m_hapticSettings.transactionEnabled);

    WriteInt(CfgSectionAudio, CfgKeySoundVolume, m_soundVolume);
    WriteInt(CfgSectionAudio, CfgKeyMusicVolume, m_musicVolume);

    WriteBool(CfgSectionLogin, CfgKeyRememberMe, m_rememberMe);
    WriteBool(CfgSectionLogin, CfgKeySavePassword, m_savePassword);
    WriteString(CfgSectionLogin, CfgKeyLanguage, m_languageSelection);
    WriteString(CfgSectionLogin, CfgKeyEncryptedUsername, m_encryptedUsername);
    WriteString(CfgSectionLogin, CfgKeyEncryptedPassword, m_encryptedPassword);

    WriteString(CfgSectionConnectionSettings, CfgKeyServerIP, m_serverIP);
    WriteInt(CfgSectionConnectionSettings, CfgKeyServerPort, m_serverPort);
    WriteString(CfgSectionConnectionSettings, CfgKeyAccountPortalUrl, m_accountPortalUrl);

    WriteStringList(L"ChatCommands", L"Favourite", m_chatCommandFavourites);
    WriteStringList(L"ChatCommands", L"Template", m_chatCommandTemplates);

    WriteString(CfgSectionUI, CfgKeyUILocale, m_uiLocale);
    WriteInt(CfgSectionUI, CfgKeyUIFontSize, m_uiFontSize);
    WriteString(CfgSectionUI, CfgKeyFont, m_fontSelection);

    WriteInt(CfgSectionCamera, CfgKeyZoom, m_zoom);

    WriteBool(CfgSectionUI, CfgKeyTutorialCompleted, m_tutorialCompleted);
}

std::vector<std::wstring> GameConfig::ReadStringList(const wchar_t* section, const wchar_t* keyPrefix)
{
    std::vector<std::wstring> result;
    const auto                count = ReadInt(section, (std::wstring(keyPrefix) + L"Count").c_str(), 0);
    for (int i = 0; i < count; ++i)
    {
        auto entry = ReadString(section, (std::wstring(keyPrefix) + std::to_wstring(i)).c_str(), L"");
        if (!entry.empty())
        {
            result.push_back(std::move(entry));
        }
    }

    return result;
}

void GameConfig::WriteStringList(const wchar_t* section, const wchar_t* keyPrefix,
                                 const std::vector<std::wstring>& values)
{
    WriteInt(section, (std::wstring(keyPrefix) + L"Count").c_str(), static_cast<int>(values.size()));
    for (size_t i = 0; i < values.size(); ++i)
    {
        WriteString(section, (std::wstring(keyPrefix) + std::to_wstring(i)).c_str(), values[i]);
    }
}

void GameConfig::SetChatCommandFavourites(const std::vector<std::wstring>& favourites)
{
    m_chatCommandFavourites = favourites;
    Save();
}

void GameConfig::SetChatCommandTemplates(const std::vector<std::wstring>& templates)
{
    m_chatCommandTemplates = templates;
    Save();
}

void GameConfig::SetWindowSize(int width, int height)
{
    m_windowWidth  = width;
    m_windowHeight = height;
}

void GameConfig::SetWindowMode(bool windowed)
{
    m_windowMode = windowed;
}

void GameConfig::SetFrameTimingSettings(const Core::Time::FrameTimingSettings& settings)
{
    m_frameTimingSettings = settings;
}

void GameConfig::SetRenderQuality(int renderLevel, bool renderAllEffects)
{
    m_renderLevel      = std::clamp(renderLevel, 0, 4);
    m_renderAllEffects = renderAllEffects;
}

int64_t GameConfig::ScaleSoloPrice(int64_t price) const
{
    constexpr int64_t SoloPriceDivisor = 1000;
    return m_soloBalanceEnabled && price > 0 ? std::max<int64_t>(1, price / SoloPriceDivisor) : price;
}

void GameConfig::SetGamepadSettings(const Core::Input::GamepadSettings& settings)
{
    m_gamepadSettings = settings;
}

void GameConfig::SetHapticSettings(const Core::Haptics::HapticSettings& settings)
{
    m_hapticSettings = settings;
}

void GameConfig::SetSoundVolume(int level)
{
    m_soundVolume = level;
}

void GameConfig::SetMusicVolume(int level)
{
    m_musicVolume = level;
}

void GameConfig::SetRememberMe(bool remember)
{
    m_rememberMe = remember;
}

void GameConfig::SetSavePassword(bool save)
{
    m_savePassword = save;
}

void GameConfig::ClearCredentials()
{
    m_encryptedUsername.clear();
    m_encryptedPassword.clear();
    m_savePassword = false;
    Save();
}

void GameConfig::SetLanguageSelection(const std::wstring& lang)
{
    m_languageSelection = lang;
}

void GameConfig::SetUILocale(const std::wstring& locale)
{
    m_uiLocale = locale;
}

void GameConfig::SetUIFontSize(int size)
{
    m_uiFontSize = std::clamp(size, 0, 2);
}

void GameConfig::SetFontSelection(const std::wstring& font)
{
    m_fontSelection = font;
}

void GameConfig::SetEncryptedUsername(const std::wstring& encryptedUsername)
{
    m_encryptedUsername = encryptedUsername;
}

void GameConfig::SetEncryptedPassword(const std::wstring& encryptedPassword)
{
    m_encryptedPassword = encryptedPassword;
}

void GameConfig::SetServerIP(const std::wstring& ip)
{
    m_serverIP = ip;
}

void GameConfig::SetServerPort(int port)
{
    m_serverPort = port;
}

void GameConfig::SetZoom(int zoom)
{
    m_zoom = zoom;
}

void GameConfig::SetTutorialCompleted(bool completed)
{
    m_tutorialCompleted = completed;
    Save();
}

// Helper function to convert binary data to hex string
std::wstring GameConfig::BinaryToHex(const BYTE* data, DWORD size)
{
    std::wstring hex;
    hex.reserve(size * 2);

    const wchar_t hexChars[] = L"0123456789ABCDEF";
    for (DWORD i = 0; i < size; ++i)
    {
        hex += hexChars[(data[i] >> 4) & 0x0F];
        hex += hexChars[data[i] & 0x0F];
    }

    return hex;
}

// Helper function to convert hex string to binary data
std::vector<BYTE> GameConfig::HexToBinary(const std::wstring& hex)
{
    std::vector<BYTE> binary;

    if (hex.empty() || hex.length() % 2 != 0)
        return binary;

    binary.reserve(hex.length() / 2);

    auto hex_char_to_byte = [](wchar_t c) -> BYTE {
        if (c >= L'0' && c <= L'9')
            return (c - L'0');
        if (c >= L'a' && c <= L'f')
            return (c - L'a' + 10);
        return (c - L'A' + 10);
    };

    for (size_t i = 0; i < hex.length(); i += 2)
    {
        wchar_t high = hex[i];
        wchar_t low  = hex[i + 1];

        if (!iswxdigit(high) || !iswxdigit(low))
        {
            // Invalid hex character detected, return empty vector
            return {};
        }

        binary.push_back((hex_char_to_byte(high) << 4) | hex_char_to_byte(low));
    }

    return binary;
}

void GameConfig::DecryptCredentials(wchar_t* outUser, wchar_t* outPass, size_t userBufSize, size_t passBufSize)
{
    // Start empty so a missing username/password never leaves stale text behind.
    if (outUser && userBufSize)
        outUser[0] = L'\0';
    if (outPass && passBufSize)
        outPass[0] = L'\0';

    // Decrypt Username
    std::wstring user = DecryptSetting(GetEncryptedUsername());
    if (!user.empty() && outUser && userBufSize)
    {
        wcsncpy_s(outUser, userBufSize, user.c_str(), _TRUNCATE);
    }

    // Decrypt Password only when the player consented to storing it; otherwise
    // only the username is remembered.
    if (m_savePassword)
    {
        std::wstring pass = DecryptSetting(GetEncryptedPassword());
        if (!pass.empty() && outPass && passBufSize)
        {
            wcsncpy_s(outPass, passBufSize, pass.c_str(), _TRUNCATE);
        }
    }
}

// Helper functions using Windows INI API
int GameConfig::ReadInt(const wchar_t* section, const wchar_t* key, int defaultValue)
{
    return GetPrivateProfileIntW(section, key, defaultValue, m_configPath.wstring().c_str());
}

void GameConfig::WriteInt(const wchar_t* section, const wchar_t* key, int value)
{
    wchar_t buffer[32];
    swprintf_s(buffer, L"%d", value);

    WritePrivateProfileStringW(section, key, buffer, m_configPath.wstring().c_str());
}

bool GameConfig::ReadBool(const wchar_t* section, const wchar_t* key, bool defaultValue)
{
    return GetPrivateProfileIntW(section, key, defaultValue ? 1 : 0, m_configPath.wstring().c_str()) != 0;
}

void GameConfig::WriteBool(const wchar_t* section, const wchar_t* key, bool value)
{
    WritePrivateProfileStringW(section, key, value ? L"1" : L"0", m_configPath.wstring().c_str());
}

std::wstring GameConfig::ReadString(const wchar_t* section, const wchar_t* key, const std::wstring& defaultValue)
{
    std::vector<wchar_t> buffer(2048);
    while (true)
    {
        DWORD charsRead = GetPrivateProfileStringW(section, key, defaultValue.c_str(), buffer.data(),
                                                   static_cast<DWORD>(buffer.size()), m_configPath.wstring().c_str());
        if (charsRead < buffer.size() - 1)
        {
            return std::wstring(buffer.data());
        }
        buffer.resize(buffer.size() * 2);
    }
}

void GameConfig::WriteString(const wchar_t* section, const wchar_t* key, const std::wstring& value)
{
    WritePrivateProfileStringW(section, key, value.c_str(), m_configPath.wstring().c_str());
}

void GameConfig::RemoveObsoleteKey(const wchar_t* section, const wchar_t* key)
{
    // Passing nullptr as the value deletes the key (Windows INI API).
    WritePrivateProfileStringW(section, key, nullptr, m_configPath.wstring().c_str());
}

void GameConfig::RemoveObsoleteSection(const wchar_t* section)
{
    // Passing nullptr as the key deletes the entire section.
    WritePrivateProfileStringW(section, nullptr, nullptr, m_configPath.wstring().c_str());
}

std::wstring GameConfig::DecryptSetting(const std::wstring& hexInput)
{
    if (hexInput.empty())
        return L"";

    // Convert Hex String back to Binary Blob
    std::vector<BYTE> encryptedData = HexToBinary(hexInput);
    if (encryptedData.empty())
        return L"";

    DATA_BLOB dataIn, dataOut;
    dataIn.pbData = encryptedData.data();
    dataIn.cbData = static_cast<DWORD>(encryptedData.size());

    // Decrypt using Windows DPAPI
    if (CryptUnprotectData(&dataIn, nullptr, nullptr, nullptr, nullptr, 0, &dataOut))
    {
        std::wstring result(reinterpret_cast<wchar_t*>(dataOut.pbData), dataOut.cbData / sizeof(wchar_t));
        LocalFree(dataOut.pbData);  // Safety: Windows allocated this, we free it
        // The decrypted string might contain the null terminator, let's remove it if it exists.
        if (!result.empty() && result.back() == L'\0')
        {
            result.pop_back();
        }
        return result;
    }

    return L"";
}

std::wstring GameConfig::EncryptSetting(const wchar_t* input)
{
    if (!input || wcslen(input) == 0)
        return L"";

    DATA_BLOB dataIn, dataOut;
    dataIn.cbData = static_cast<DWORD>((wcslen(input) + 1) * sizeof(wchar_t));
    dataIn.pbData = reinterpret_cast<BYTE*>(const_cast<wchar_t*>(input));

    if (CryptProtectData(&dataIn, nullptr, nullptr, nullptr, nullptr, 0, &dataOut))
    {
        std::wstring hexResult = BinaryToHex(dataOut.pbData, dataOut.cbData);
        LocalFree(dataOut.pbData);
        return hexResult;
    }
    return L"";
}

void GameConfig::EncryptAndSaveCredentials(const wchar_t* user, const wchar_t* pass)
{
    std::wstring encUser = EncryptSetting(user);
    if (encUser.empty())
    {
        // No username to remember; leave any prior credentials untouched.
        return;
    }

    SetEncryptedUsername(encUser);

    // The password is persisted only with explicit consent. Without it, clear
    // any previously stored password so it never lingers in config.ini.
    if (m_savePassword)
    {
        SetEncryptedPassword(EncryptSetting(pass));
    }
    else
    {
        SetEncryptedPassword(L"");
    }

    Save();  // Actually write to the .ini file
}

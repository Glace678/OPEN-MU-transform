#include "stdafx.h"

#include "doctest.h"

#include "Data/DataHandler/CommonDataSaver.h"
#include "UI/Console/MuEditorConsoleUI.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;

struct TestRuntimeRecord
{
    int32_t id;
    int32_t value;
};

struct TestFileRecord
{
    int32_t id;
    int32_t value;
};

struct TestLegacyRecord
{
    int32_t id;
};

struct ScopedTempDir
{
    fs::path path;

    ScopedTempDir()
    {
        static std::atomic<int> counter{0};
        const auto              id = counter.fetch_add(1);
        path                       = fs::temp_directory_path() /
               ("mu_common_data_saver_test_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(id));
        fs::remove_all(path);
        fs::create_directories(path);
    }

    ~ScopedTempDir()
    {
#ifndef _WIN32
        ::chmod(path.c_str(), 0755);
#endif
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

DWORD ComputeTestChecksum(BYTE* data, std::size_t size)
{
    DWORD hash = 0x811C9DC5u;
    for (std::size_t i = 0; i < size; ++i)
    {
        hash ^= data[i];
        hash *= 0x01000193u;
    }
    return hash;
}

void XorCipher(BYTE* data, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
    {
        data[i] ^= static_cast<BYTE>(0x5Au ^ static_cast<BYTE>(i & 0xFFu));
    }
}

std::vector<BYTE> ReadAllBytes(const fs::path& filePath)
{
    std::ifstream in(filePath, std::ios::binary);
    REQUIRE(in.good());
    return std::vector<BYTE>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void WriteAllBytes(const fs::path& filePath, const std::vector<BYTE>& bytes)
{
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    REQUIRE(out.good());
    if (!bytes.empty())
    {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    REQUIRE(out.good());
}

CommonDataSaver::SaveConfig<TestRuntimeRecord, TestFileRecord> MakeBaseConfig(const std::wstring& filePath,
                                                                               const std::vector<TestRuntimeRecord>& items,
                                                                               std::string* changeLog)
{
    CommonDataSaver::SaveConfig<TestRuntimeRecord, TestFileRecord> config;
    config.fileName    = filePath.c_str();
    config.itemCount   = items.size();
    config.runtimeData = items.empty() ? nullptr : items.data();

    config.convertToFile = [](TestFileRecord& dst, const TestRuntimeRecord& src) {
        dst.id    = src.id;
        dst.value = src.value;
    };
    config.convertFromFile = [](TestRuntimeRecord& dst, const TestFileRecord& src) {
        dst.id    = src.id;
        dst.value = src.value;
    };
    config.encryptRecord    = XorCipher;
    config.decryptRecord    = XorCipher;
    config.generateChecksum = ComputeTestChecksum;
    config.compareItems = [](const TestRuntimeRecord& oldItem, const TestRuntimeRecord& newItem,
                             std::stringstream& changes, bool& changed) {
        if (oldItem.id != newItem.id || oldItem.value != newItem.value)
        {
            changes << "  value: " << oldItem.value << " -> " << newItem.value << "\n";
            changed = true;
        }
    };
    config.getItemName = [](int index, const TestRuntimeRecord&) { return "Record#" + std::to_string(index); };
    config.outChangeLog = changeLog;
    return config;
}
}  // namespace

TEST_CASE("CommonDataSaver new save succeeds for all-zero runtime data without fake zero baseline")
{
    ScopedTempDir                    tempDir;
    const fs::path                   targetPath = tempDir.path / "new_zero_items.bmd";
    const std::wstring               widePath   = targetPath.wstring();
    std::vector<TestRuntimeRecord>   items(3);  // All zeros
    std::string                      changeLog;
    auto                             config = MakeBaseConfig(widePath, items, &changeLog);

    REQUIRE(CommonDataSaver::SaveData(config));
    REQUIRE(fs::exists(targetPath));

    const auto written = ReadAllBytes(targetPath);
    CHECK(written.size() == items.size() * sizeof(TestFileRecord) + sizeof(DWORD));
    CHECK(changeLog.empty());

    // Saving again with unchanged data should now load the real baseline and skip writing.
    std::string secondLog;
    config.outChangeLog = &secondLog;
    CHECK_FALSE(CommonDataSaver::SaveData(config));
    CHECK(secondLog == "No changes detected.\n");
}

TEST_CASE("CommonDataSaver zero-item save does not fail fread or fwrite")
{
    ScopedTempDir                  tempDir;
    const fs::path                 targetPath = tempDir.path / "empty_items.bmd";
    const std::wstring             widePath   = targetPath.wstring();
    std::vector<TestRuntimeRecord> emptyItems;
    std::string                    changeLog;
    auto                           config = MakeBaseConfig(widePath, emptyItems, &changeLog);

    REQUIRE(CommonDataSaver::SaveData(config));
    REQUIRE(fs::exists(targetPath));
    CHECK(ReadAllBytes(targetPath).size() == sizeof(DWORD));

    // Re-saving an existing zero-item file with valid checksum detects no changes.
    std::string secondLog;
    config.outChangeLog = &secondLog;
    CHECK_FALSE(CommonDataSaver::SaveData(config));
    CHECK(secondLog == "No changes detected.\n");
}

TEST_CASE("CommonDataSaver rejects baseline on checksum mismatch without decrypting corrupted bytes")
{
    ScopedTempDir                  tempDir;
    const fs::path                 targetPath = tempDir.path / "corrupt_checksum.bmd";
    const std::wstring             widePath   = targetPath.wstring();
    std::vector<TestRuntimeRecord> initialItems{{1, 100}, {2, 200}};
    std::string                    initialLog;
    auto                           initialConfig = MakeBaseConfig(widePath, initialItems, &initialLog);
    REQUIRE(CommonDataSaver::SaveData(initialConfig));

    // Corrupt the trailing DWORD checksum on disk.
    auto diskBytes = ReadAllBytes(targetPath);
    REQUIRE(diskBytes.size() == initialItems.size() * sizeof(TestFileRecord) + sizeof(DWORD));
    diskBytes.back() ^= 0xFFu;
    WriteAllBytes(targetPath, diskBytes);

    // Direct verified read must reject the corrupted baseline.
    const auto verified = Data::EditorSave::ReadVerifiedOriginalRecords(
        widePath.c_str(), sizeof(TestFileRecord), initialItems.size(), 0, ComputeTestChecksum);
    CHECK(!verified.bytes);

    // SaveData must reject the corrupted baseline before calling decryptBuffer/decryptRecord,
    // and then proceed to write a clean replacement file.
    int         decryptCalls = 0;
    std::string saveLog;
    auto        saveConfig    = MakeBaseConfig(widePath, initialItems, &saveLog);
    saveConfig.decryptBuffer  = [&](BYTE*, std::size_t) { ++decryptCalls; };
    saveConfig.decryptRecord  = [&](BYTE* data, std::size_t size) {
        ++decryptCalls;
        XorCipher(data, size);
    };

    REQUIRE(CommonDataSaver::SaveData(saveConfig));
    CHECK(decryptCalls == 0);
    CHECK(saveLog.empty());

    // After saving, the file on disk has a valid checksum again.
    const auto repaired = Data::EditorSave::ReadVerifiedOriginalRecords(
        widePath.c_str(), sizeof(TestFileRecord), initialItems.size(), 0, ComputeTestChecksum);
    CHECK(static_cast<bool>(repaired.bytes));
}

TEST_CASE("CommonDataSaver loads legacy format without trailing checksum and diffs properly")
{
    ScopedTempDir                  tempDir;
    const fs::path                 targetPath = tempDir.path / "legacy_items.bmd";
    const std::wstring             widePath   = targetPath.wstring();
    std::vector<TestLegacyRecord>  legacyItems{{10}, {20}};
    std::vector<BYTE>              rawLegacy(legacyItems.size() * sizeof(TestLegacyRecord));
    std::memcpy(rawLegacy.data(), legacyItems.data(), rawLegacy.size());
    for (std::size_t i = 0; i < legacyItems.size(); ++i)
    {
        XorCipher(rawLegacy.data() + i * sizeof(TestLegacyRecord), sizeof(TestLegacyRecord));
    }
    WriteAllBytes(targetPath, rawLegacy);

    std::vector<TestRuntimeRecord> runtimeItems{{10, 0}, {20, 0}};
    std::string                    noChangeLog;
    auto                           config = MakeBaseConfig(widePath, runtimeItems, &noChangeLog);
    config.legacyFileStructSize           = sizeof(TestLegacyRecord);
    config.convertFromFileLegacy          = [](TestRuntimeRecord& dst, BYTE* raw, std::size_t size) {
        REQUIRE(size == sizeof(TestLegacyRecord));
        TestLegacyRecord legacy{};
        std::memcpy(&legacy, raw, sizeof(legacy));
        dst.id    = legacy.id;
        dst.value = 0;
    };

    // Identical data vs legacy baseline skips saving.
    CHECK_FALSE(CommonDataSaver::SaveData(config));
    CHECK(noChangeLog == "No changes detected.\n");

    // Modifying one item detects the change and saves in the new format with checksum.
    runtimeItems[1].value = 42;
    std::string changeLog;
    config.outChangeLog = &changeLog;
    REQUIRE(CommonDataSaver::SaveData(config));
    CHECK(changeLog.find("1 items modified") != std::string::npos);
    CHECK(ReadAllBytes(targetPath).size() == runtimeItems.size() * sizeof(TestFileRecord) + sizeof(DWORD));
}

TEST_CASE("CommonDataSaver clamps 19-digit backup filenames to INT_MAX without signed overflow")
{
    ScopedTempDir      tempDir;
    const fs::path     targetPath = tempDir.path / "items.bmd";
    const std::wstring widePath   = targetPath.wstring();
    WriteAllBytes(targetPath, {1, 2, 3, 4});

    const fs::path hugeBackup = tempDir.path / "items.bmd_N9999999999999999999_Y2026M01D01h00m00s00.bak";
    WriteAllBytes(hugeBackup, {9, 9, 9, 9});

    REQUIRE(CommonDataSaver::CreateBackup(widePath.c_str()));

    bool foundClampedBackup = false;
    const std::string expectedPrefix = "items.bmd_N" + std::to_string(INT_MAX) + "_Y";
    for (const auto& entry : fs::directory_iterator(tempDir.path))
    {
        const std::string name = entry.path().filename().string();
        if (name.rfind(expectedPrefix, 0) == 0 && name.size() >= 4 &&
            name.compare(name.size() - 4, 4, ".bak") == 0)
        {
            foundClampedBackup = true;
            break;
        }
    }
    CHECK(foundClampedBackup);
}

#ifndef _WIN32
TEST_CASE("CommonDataSaver aborts write and preserves live file when backup creation fails")
{
    if (::geteuid() == 0)
    {
        return;  // Root bypasses directory write permission checks.
    }

    ScopedTempDir                  tempDir;
    const fs::path                 targetPath = tempDir.path / "protected.bmd";
    const std::wstring             widePath   = targetPath.wstring();
    std::vector<TestRuntimeRecord> initialItems{{1, 10}, {2, 20}};
    std::string                    initialLog;
    auto                           initialConfig = MakeBaseConfig(widePath, initialItems, &initialLog);
    REQUIRE(CommonDataSaver::SaveData(initialConfig));

    const auto originalBytes = ReadAllBytes(targetPath);
    REQUIRE_FALSE(originalBytes.empty());

    // Keep the target file writable (0644) while making the parent directory read-only (0555).
    // CopyFileW cannot create a temp backup in the directory, whereas _wfopen(..., L"wb")
    // would succeed and truncate the live file if CreateBackup's failure were ignored.
    REQUIRE(::chmod(targetPath.c_str(), 0644) == 0);
    REQUIRE(::chmod(tempDir.path.c_str(), 0555) == 0);

    std::vector<TestRuntimeRecord> updatedItems{{1, 999}, {2, 888}};
    std::string                    updateLog;
    auto                           updateConfig = MakeBaseConfig(widePath, updatedItems, &updateLog);
    const bool                     saved        = CommonDataSaver::SaveData(updateConfig);

    REQUIRE(::chmod(tempDir.path.c_str(), 0755) == 0);

    CHECK_FALSE(saved);
    CHECK(ReadAllBytes(targetPath) == originalBytes);
}
#endif

// 职责：验证 ItemDataLoader、SkillDataLoader、ItemStructs/SkillStructs 与数据句柄的加固契约。
// 入口：doctest 用例（编译真实的生产加载器与句柄源码）。
// 协作者：data_loader_stubs.h、ItemDataLoader.h、SkillDataLoader.h、ItemDataHandler.h、SkillDataHandler.h。
// 不变量：不更改 BMD 线格式字节布局（84/104/88/108），所有临时文件通过 RAII 自动清理。

#include "doctest.h"
#include "stdafx.h"
#include "data_loader_stubs.h"

#include "Data/DataHandler/ItemData/ItemDataHandler.h"
#include "Data/DataHandler/ItemData/ItemDataLoader.h"
#include "Data/DataHandler/SkillData/SkillDataHandler.h"
#include "Data/DataHandler/SkillData/SkillDataLoader.h"
#include "Data/GameData/ItemData/ItemStructs.h"
#include "Data/GameData/SkillData/SkillStructs.h"
#include "Engine/Object/ZzzInfomation.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

extern ITEM_ATTRIBUTE*  ItemAttribute;
extern SKILL_ATTRIBUTE* SkillAttribute;

namespace
{
struct TempBinaryFile
{
    std::filesystem::path path;

    explicit TempBinaryFile(const std::string& filename)
        : path(std::filesystem::temp_directory_path() / filename)
    {
    }

    ~TempBinaryFile()
    {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    std::wstring WidePath() const { return path.wstring(); }
};

void WriteRawBytes(const std::filesystem::path& path, const std::vector<BYTE>& bytes)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    if (!bytes.empty())
    {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    REQUIRE(out.good());
}

void WriteEncryptedBmd(const std::filesystem::path& path, std::vector<BYTE> records, int recordSize, int recordCount,
                       WORD checksumKey)
{
    REQUIRE(records.size() == static_cast<size_t>(recordSize) * static_cast<size_t>(recordCount));
    for (int i = 0; i < recordCount; ++i)
    {
        BuxConvert(records.data() + static_cast<size_t>(i) * static_cast<size_t>(recordSize), recordSize);
    }
    const DWORD checksum = GenerateCheckSum2(records.data(), static_cast<int>(records.size()), checksumKey);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out.write(reinterpret_cast<const char*>(records.data()), static_cast<std::streamsize>(records.size()));
    out.write(reinterpret_cast<const char*>(&checksum), sizeof(DWORD));
    REQUIRE(out.good());
}

struct ScopedItemTable
{
    std::vector<ITEM_ATTRIBUTE> storage;
    ITEM_ATTRIBUTE*             previous = nullptr;

    ScopedItemTable() : storage(MAX_ITEM), previous(ItemAttribute)
    {
        std::memset(storage.data(), 0, storage.size() * sizeof(ITEM_ATTRIBUTE));
        ItemAttribute = storage.data();
    }

    ~ScopedItemTable() { ItemAttribute = previous; }
};

struct ScopedSkillTable
{
    std::vector<SKILL_ATTRIBUTE> storage;
    SKILL_ATTRIBUTE*             previous = nullptr;

    ScopedSkillTable() : storage(MAX_SKILLS), previous(SkillAttribute)
    {
        std::memset(storage.data(), 0, storage.size() * sizeof(SKILL_ATTRIBUTE));
        SkillAttribute = storage.data();
    }

    ~ScopedSkillTable() { SkillAttribute = previous; }
};
}  // namespace

TEST_SUITE("ItemSkillBinaryLoaders")
{
    TEST_CASE("wire struct sizes and TwoHand offsets stay invariant")
    {
        CHECK(sizeof(ITEM_ATTRIBUTE_FILE_LEGACY) == 84);
        CHECK(sizeof(ITEM_ATTRIBUTE_FILE) == 104);
        CHECK(sizeof(SKILL_ATTRIBUTE_FILE_LEGACY) == 88);
        CHECK(sizeof(SKILL_ATTRIBUTE_FILE) == 108);
        CHECK(offsetof(ITEM_ATTRIBUTE_FILE_LEGACY, TwoHand) == 30);
        CHECK(offsetof(ITEM_ATTRIBUTE_FILE, TwoHand) == 50);
    }

    TEST_CASE("item loader rejects empty, truncated, and oversized files with a single error")
    {
        ScopedItemTable table;
        const size_t    legacySize = sizeof(ITEM_ATTRIBUTE_FILE_LEGACY) * MAX_ITEM + sizeof(DWORD);
        const size_t    newSize    = sizeof(ITEM_ATTRIBUTE_FILE) * MAX_ITEM + sizeof(DWORD);

        const std::vector<std::pair<std::string, size_t>> cases = {
            {"mu_test_item_empty.bmd", 0},
            {"mu_test_item_truncated.bmd", legacySize - 1},
            {"mu_test_item_oversized.bmd", newSize + 16},
        };

        for (const auto& [name, byteCount] : cases)
        {
            ResetDataLoaderTestState();
            TempBinaryFile temp(name);
            WriteRawBytes(temp.path, std::vector<BYTE>(byteCount, 0xAA));
            std::wstring path = temp.WidePath();

            CHECK_FALSE(ItemDataLoader::Load(path.data()));
            REQUIRE(GetDataLoaderTestState().errorMessages.size() == 1);
            CHECK(GetDataLoaderTestState().errorMessages[0].find(L"Invalid item file size") != std::wstring::npos);
        }
    }

    TEST_CASE("skill loader rejects empty, truncated, and oversized files with a single error")
    {
        ScopedSkillTable table;
        const size_t     legacySize = sizeof(SKILL_ATTRIBUTE_FILE_LEGACY) * MAX_SKILLS + sizeof(DWORD);
        const size_t     newSize    = sizeof(SKILL_ATTRIBUTE_FILE) * MAX_SKILLS + sizeof(DWORD);

        const std::vector<std::pair<std::string, size_t>> cases = {
            {"mu_test_skill_empty.bmd", 0},
            {"mu_test_skill_truncated.bmd", legacySize - 1},
            {"mu_test_skill_oversized.bmd", newSize + 16},
        };

        for (const auto& [name, byteCount] : cases)
        {
            ResetDataLoaderTestState();
            TempBinaryFile temp(name);
            WriteRawBytes(temp.path, std::vector<BYTE>(byteCount, 0x55));
            std::wstring path = temp.WidePath();

            CHECK_FALSE(SkillDataLoader::Load(path.data()));
            REQUIRE(GetDataLoaderTestState().errorMessages.size() == 1);
            CHECK(GetDataLoaderTestState().errorMessages[0].find(L"Invalid skill file size") != std::wstring::npos);
        }
    }

    TEST_CASE("item loader sanitizes non-canonical TwoHand bytes in legacy and current formats")
    {
        ScopedItemTable table;

        SUBCASE("legacy 84-byte format")
        {
            ResetDataLoaderTestState();
            constexpr int     recordSize = sizeof(ITEM_ATTRIBUTE_FILE_LEGACY);
            std::vector<BYTE> raw(static_cast<size_t>(recordSize) * MAX_ITEM, 0);

            std::memcpy(raw.data(), "Broad Sword", 12);
            raw[offsetof(ITEM_ATTRIBUTE_FILE_LEGACY, TwoHand)] = 0x02;
            const WORD swordLevel                              = 18;
            std::memcpy(raw.data() + offsetof(ITEM_ATTRIBUTE_FILE_LEGACY, Level), &swordLevel, sizeof(WORD));

            BYTE* secondRecord                                      = raw.data() + recordSize;
            secondRecord[offsetof(ITEM_ATTRIBUTE_FILE_LEGACY, TwoHand)] = 0xFF;

            BYTE* thirdRecord                                      = raw.data() + recordSize * 2;
            thirdRecord[offsetof(ITEM_ATTRIBUTE_FILE_LEGACY, TwoHand)] = 0x00;

            TempBinaryFile temp("mu_test_item_legacy_twohand.bmd");
            WriteEncryptedBmd(temp.path, raw, recordSize, MAX_ITEM, 0xE2F1);
            std::wstring path = temp.WidePath();

            CHECK(ItemDataLoader::Load(path.data()));
            CHECK(GetDataLoaderTestState().errorMessages.empty());
            CHECK(std::wstring(ItemAttribute[0].Name) == L"Broad Sword");
            CHECK(ItemAttribute[0].TwoHand == true);
            CHECK(ItemAttribute[0].Level == 18);
            CHECK(ItemAttribute[1].TwoHand == true);
            CHECK(ItemAttribute[2].TwoHand == false);
        }

        SUBCASE("current 104-byte format")
        {
            ResetDataLoaderTestState();
            constexpr int     recordSize = sizeof(ITEM_ATTRIBUTE_FILE);
            std::vector<BYTE> raw(static_cast<size_t>(recordSize) * MAX_ITEM, 0);

            std::memcpy(raw.data(), "Dragon Spear", 13);
            raw[offsetof(ITEM_ATTRIBUTE_FILE, TwoHand)] = 0x02;
            const int zenPrice                          = 42000;
            std::memcpy(raw.data() + offsetof(ITEM_ATTRIBUTE_FILE, iZen), &zenPrice, sizeof(int));

            TempBinaryFile temp("mu_test_item_current_twohand.bmd");
            WriteEncryptedBmd(temp.path, raw, recordSize, MAX_ITEM, 0xE2F1);
            std::wstring path = temp.WidePath();

            CHECK(ItemDataLoader::Load(path.data()));
            CHECK(GetDataLoaderTestState().errorMessages.empty());
            CHECK(std::wstring(ItemAttribute[0].Name) == L"Dragon Spear");
            CHECK(ItemAttribute[0].TwoHand == true);
            CHECK(ItemAttribute[0].iZen == 42000);
        }
    }

    TEST_CASE("CopyItemAttributeFromSource sanitizes raw TwoHand byte 0x02 directly")
    {
        ITEM_ATTRIBUTE_FILE_LEGACY legacySrc{};
        BYTE                       legacyBytes[sizeof(ITEM_ATTRIBUTE_FILE_LEGACY)] = {};
        legacyBytes[offsetof(ITEM_ATTRIBUTE_FILE_LEGACY, TwoHand)]                 = 0x02;
        std::memcpy(&legacySrc, legacyBytes, sizeof(legacySrc));

        ITEM_ATTRIBUTE legacyDest{};
        CopyItemAttributeFromSource(legacyDest, legacySrc);
        CHECK(legacyDest.TwoHand == true);

        ITEM_ATTRIBUTE_FILE currentSrc{};
        BYTE                currentBytes[sizeof(ITEM_ATTRIBUTE_FILE)] = {};
        currentBytes[offsetof(ITEM_ATTRIBUTE_FILE, TwoHand)]          = 0x02;
        std::memcpy(&currentSrc, currentBytes, sizeof(currentSrc));

        ITEM_ATTRIBUTE currentDest{};
        CopyItemAttributeFromSource(currentDest, currentSrc);
        CHECK(currentDest.TwoHand == true);
    }

    TEST_CASE("skill loader loads valid legacy and current formats")
    {
        ScopedSkillTable table;

        SUBCASE("legacy 88-byte format")
        {
            ResetDataLoaderTestState();
            constexpr int     recordSize = sizeof(SKILL_ATTRIBUTE_FILE_LEGACY);
            std::vector<BYTE> raw(static_cast<size_t>(recordSize) * MAX_SKILLS, 0);

            std::memcpy(raw.data(), "Evil Spirit", 12);
            const WORD mana = 90;
            std::memcpy(raw.data() + offsetof(SKILL_ATTRIBUTE_FILE_LEGACY, Mana), &mana, sizeof(WORD));

            TempBinaryFile temp("mu_test_skill_legacy_valid.bmd");
            WriteEncryptedBmd(temp.path, raw, recordSize, MAX_SKILLS, 0x5A18);
            std::wstring path = temp.WidePath();

            CHECK(SkillDataLoader::Load(path.data()));
            CHECK(GetDataLoaderTestState().errorMessages.empty());
            CHECK(std::wstring(SkillAttribute[0].Name) == L"Evil Spirit");
            CHECK(SkillAttribute[0].Mana == 90);
        }

        SUBCASE("current 108-byte format")
        {
            ResetDataLoaderTestState();
            constexpr int     recordSize = sizeof(SKILL_ATTRIBUTE_FILE);
            std::vector<BYTE> raw(static_cast<size_t>(recordSize) * MAX_SKILLS, 0);

            std::memcpy(raw.data(), "Twisting Slash", 15);
            const DWORD distance = 6;
            std::memcpy(raw.data() + offsetof(SKILL_ATTRIBUTE_FILE, Distance), &distance, sizeof(DWORD));

            TempBinaryFile temp("mu_test_skill_current_valid.bmd");
            WriteEncryptedBmd(temp.path, raw, recordSize, MAX_SKILLS, 0x5A18);
            std::wstring path = temp.WidePath();

            CHECK(SkillDataLoader::Load(path.data()));
            CHECK(GetDataLoaderTestState().errorMessages.empty());
            CHECK(std::wstring(SkillAttribute[0].Name) == L"Twisting Slash");
            CHECK(SkillAttribute[0].Distance == 6);
        }
    }

    TEST_CASE("ReadBuffer failure does not emit duplicate ShowErrorAndExit dialogs")
    {
        ScopedItemTable  itemTable;
        ScopedSkillTable skillTable;

        {
            ResetDataLoaderTestState();
            GetDataLoaderTestState().forceReadBufferFailure = true;
            TempBinaryFile temp("mu_test_item_read_fail.bmd");
            WriteRawBytes(temp.path, std::vector<BYTE>(sizeof(ITEM_ATTRIBUTE_FILE) * MAX_ITEM + sizeof(DWORD), 0));
            std::wstring path = temp.WidePath();

            CHECK_FALSE(ItemDataLoader::Load(path.data()));
            CHECK(GetDataLoaderTestState().errorMessages.size() == 1);
        }

        {
            ResetDataLoaderTestState();
            GetDataLoaderTestState().forceReadBufferFailure = true;
            TempBinaryFile temp("mu_test_skill_read_fail.bmd");
            WriteRawBytes(temp.path, std::vector<BYTE>(sizeof(SKILL_ATTRIBUTE_FILE) * MAX_SKILLS + sizeof(DWORD), 0));
            std::wstring path = temp.WidePath();

            CHECK_FALSE(SkillDataLoader::Load(path.data()));
            CHECK(GetDataLoaderTestState().errorMessages.size() == 1);
        }
    }

    TEST_CASE("long file paths exceeding 256 wchars format without buffer overflow")
    {
        const std::wstring longMissingPath = L"/nonexistent_dir/" + std::wstring(320, L'a') + L"/missing.bmd";

        ResetDataLoaderTestState();
        std::wstring skillPath = longMissingPath;
        CHECK_FALSE(SkillDataLoader::Load(skillPath.data()));
        REQUIRE(GetDataLoaderTestState().errorMessages.size() == 1);
        CHECK(GetDataLoaderTestState().errorMessages[0].find(longMissingPath) != std::wstring::npos);

        ResetDataLoaderTestState();
        std::wstring itemPath = longMissingPath;
        CHECK_FALSE(ItemDataLoader::Load(itemPath.data()));
        REQUIRE(GetDataLoaderTestState().errorMessages.size() == 1);
        CHECK(GetDataLoaderTestState().errorMessages[0].find(longMissingPath) != std::wstring::npos);
    }

    TEST_CASE("data handlers guard null global pointers and out-of-range indices")
    {
        ItemAttribute  = nullptr;
        SkillAttribute = nullptr;

        auto& itemHandler  = CItemDataHandler::GetInstance();
        auto& skillHandler = CSkillDataHandler::GetInstance();

        CHECK(itemHandler.GetItemAttribute(0) == nullptr);
        CHECK(itemHandler.GetItemAttribute(1) == nullptr);
        CHECK(itemHandler.GetItemAttribute(-1) == nullptr);
        CHECK(itemHandler.GetItemAttribute(MAX_ITEM) == nullptr);

        CHECK(skillHandler.GetSkillAttribute(0) == nullptr);
        CHECK(skillHandler.GetSkillAttribute(1) == nullptr);
        CHECK(skillHandler.GetSkillAttribute(-1) == nullptr);
        CHECK(skillHandler.GetSkillAttribute(MAX_SKILLS) == nullptr);

        ScopedItemTable  itemTable;
        ScopedSkillTable skillTable;

        CHECK(itemHandler.GetItemAttribute(0) == &ItemAttribute[0]);
        CHECK(itemHandler.GetItemAttribute(MAX_ITEM - 1) == &ItemAttribute[MAX_ITEM - 1]);
        CHECK(itemHandler.GetItemAttribute(-1) == nullptr);
        CHECK(itemHandler.GetItemAttribute(MAX_ITEM) == nullptr);

        CHECK(skillHandler.GetSkillAttribute(0) == &SkillAttribute[0]);
        CHECK(skillHandler.GetSkillAttribute(MAX_SKILLS - 1) == &SkillAttribute[MAX_SKILLS - 1]);
        CHECK(skillHandler.GetSkillAttribute(-1) == nullptr);
        CHECK(skillHandler.GetSkillAttribute(MAX_SKILLS) == nullptr);
    }
}

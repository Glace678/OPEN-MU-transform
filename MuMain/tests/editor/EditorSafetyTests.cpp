// Responsibility: Unit tests for editor field hashing, bounded wide-string diffing, and export error propagation.
// Entry: Registered as editor_safety_tests in MuMain/tests/editor/CMakeLists.txt (doctest).
// Collaborators: FieldMetadataHelper.h, ChangeTracker.h, ItemDataExportAsCSV.cpp, SkillDataExportAsCSV.cpp,
//                ItemDataExportS6E3.cpp, SkillDataExportS6E3.cpp, and target-local stubs/.
// Invariants: All tests run cleanly under ASan + UBSan and never leak FILE* handles on simulated I/O failures.

#include "doctest.h"

#include "Core/Globals/_struct.h"
#include "Core/Platform/WinCompat.h"
#include "Core/Platform/WinNls.h"
#include "Data/DataHandler/ChangeTracker.h"
#include "Data/DataHandler/DataFileIO.h"
#include "Data/DataHandler/ItemData/ItemDataExportAsCSV.h"
#include "Data/DataHandler/ItemData/ItemDataExportS6E3.h"
#include "Data/DataHandler/SkillData/SkillDataExportAsCSV.h"
#include "Data/DataHandler/SkillData/SkillDataExportS6E3.h"
#include "Data/GameData/Common/FieldMetadataHelper.h"
#include "Data/GameData/ItemData/ItemStructs.h"
#include "Data/GameData/SkillData/SkillStructs.h"
#include "EditorIoHooks.h"
#include "../MuEditor/UI/Console/MuEditorConsoleUI.h"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
ITEM_ATTRIBUTE  g_testItems[MAX_ITEM]    = {};
SKILL_ATTRIBUTE g_testSkills[MAX_SKILLS] = {};

void ResetTestTables()
{
    std::memset(g_testItems, 0, sizeof(g_testItems));
    std::memset(g_testSkills, 0, sizeof(g_testSkills));
    std::wcsncpy(g_testItems[0].Name, L"Kris", MAX_ITEM_NAME - 1);
    g_testItems[0].DamageMin = 6;
    g_testItems[0].DamageMax = 11;
    std::wcsncpy(g_testSkills[0].Name, L"Poison", MAX_SKILL_NAME - 1);
    g_testSkills[0].Level  = 30;
    g_testSkills[0].Damage = 12;
}

uint32_t ReferenceUnsignedHash(const char* name)
{
    uint32_t hash = 0;
    for (const char* p = name; p && *p; ++p)
    {
        hash = (hash * 31u) + static_cast<uint32_t>(static_cast<unsigned char>(*p));
    }
    return hash;
}

struct RecordingColumns
{
    int         lastUniqueId = 0;
    const char* lastDisplay  = nullptr;

    void RenderBoolColumn(const char* d, int&, int, int id, bool&, bool&, bool)
    {
        lastDisplay  = d;
        lastUniqueId = id;
    }
    void RenderByteColumn(const char* d, int&, int, int id, BYTE&, bool&, bool)
    {
        lastDisplay  = d;
        lastUniqueId = id;
    }
    void RenderWordColumn(const char* d, int&, int, int id, WORD&, bool&, bool)
    {
        lastDisplay  = d;
        lastUniqueId = id;
    }
    void RenderIntColumn(const char* d, int&, int, int id, int&, bool&, bool)
    {
        lastDisplay  = d;
        lastUniqueId = id;
    }
    void RenderDWordColumn(const char* d, int&, int, int id, DWORD&, bool&, bool)
    {
        lastDisplay  = d;
        lastUniqueId = id;
    }
    void RenderWCharArrayColumn(const char* d, int&, int, int id, wchar_t*, int, bool&, bool)
    {
        lastDisplay  = d;
        lastUniqueId = id;
    }
};
}  // namespace

// Global tables and stubs required by the linked production exporter TUs.
ITEM_ATTRIBUTE*  ItemAttribute  = g_testItems;
SKILL_ATTRIBUTE* SkillAttribute = g_testSkills;

void BuxConvert(BYTE* buffer, int size)
{
    if (!buffer || size <= 0)
    {
        return;
    }
    for (int i = 0; i < size; ++i)
    {
        buffer[i] ^= 0x5Au;
    }
}

void CopyItemAttributeToDestination(ITEM_ATTRIBUTE_FILE_LEGACY& dest, const ITEM_ATTRIBUTE& src)
{
    std::memset(&dest, 0, sizeof(dest));
    dest.Level = static_cast<BYTE>(src.Level);
}

void CopySkillAttributeToDestination(SKILL_ATTRIBUTE_FILE_LEGACY& dest, const SKILL_ATTRIBUTE& src)
{
    std::memset(&dest, 0, sizeof(dest));
    dest.Level = src.Level;
}

CMuEditorConsoleUI::CMuEditorConsoleUI()  = default;
CMuEditorConsoleUI::~CMuEditorConsoleUI() = default;

CMuEditorConsoleUI& CMuEditorConsoleUI::GetInstance()
{
    static CMuEditorConsoleUI instance;
    return instance;
}

void CMuEditorConsoleUI::LogEditor(const std::string& message)
{
    m_strEditorConsole = message;
    EditorTestIo::State().lastLogMessage = message;
}

namespace DataFileIO
{
void EncryptBuffer(BYTE* buffer, const IOConfig& config)
{
    if (!buffer || !config.encryptRecord || config.itemSize <= 0 || config.itemCount <= 0)
    {
        return;
    }
    for (int i = 0; i < config.itemCount; ++i)
    {
        config.encryptRecord(buffer + (i * config.itemSize), config.itemSize);
    }
}

bool WriteBuffer(FILE* fp, BYTE* buffer, const IOConfig& config)
{
    auto& state = EditorTestIo::State();
    state.writeBufferCalls++;
    if (state.failWriteBuffer || fp == nullptr || buffer == nullptr)
    {
        return false;
    }
    const size_t totalBytes = static_cast<size_t>(config.itemSize) * static_cast<size_t>(config.itemCount);
    return std::fwrite(buffer, 1, totalBytes, fp) == totalBytes;
}
}  // namespace DataFileIO

namespace EditorTestIo
{
HookState& State()
{
    static HookState state;
    return state;
}

namespace
{
std::unordered_map<FILE*, std::filesystem::path>& OpenTempFiles()
{
    static std::unordered_map<FILE*, std::filesystem::path> files;
    return files;
}
}  // namespace

void Reset()
{
    for (const auto& [fp, tempPath] : OpenTempFiles())
    {
        if (fp != nullptr)
        {
            std::fclose(fp);
        }
        std::error_code ignored;
        std::filesystem::remove(tempPath, ignored);
    }
    OpenTempFiles().clear();
    State() = HookState{};
}

FILE* Wfopen(const wchar_t*, const wchar_t*)
{
    auto& state = State();
    state.openCalls++;
    if (state.failOpen)
    {
        return nullptr;
    }
    static std::atomic<std::uint64_t> counter{0};
    const auto stamp = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::filesystem::path tempPath = std::filesystem::temp_directory_path() /
        ("openmu_editor_test_" + std::to_string(stamp) + "_" + std::to_string(++counter) + ".tmp");
#ifdef _WIN32
    FILE* fp = _wfopen(tempPath.c_str(), L"w+b");
#else
    FILE* fp = std::fopen(tempPath.c_str(), "w+b");
#endif
    if (fp != nullptr)
    {
        OpenTempFiles().emplace(fp, tempPath);
    }
    return fp;
}

int Fprintf(FILE* fp, const char* fmt, ...)
{
    auto& state = State();
    state.fprintfCalls++;
    if (state.failFprintfOnCall > 0 && state.fprintfCalls == state.failFprintfOnCall)
    {
        return -1;
    }
    va_list args;
    va_start(args, fmt);
    const int written = std::vfprintf(fp, fmt, args);
    va_end(args);
    return written;
}

int Ferror(FILE* fp)
{
    if (State().forceFerror)
    {
        return 1;
    }
    return std::ferror(fp);
}

int Fclose(FILE* fp)
{
    auto& state = State();
    state.closeCalls++;
    const int rc = std::fclose(fp);
    auto&     files = OpenTempFiles();
    if (const auto it = files.find(fp); it != files.end())
    {
        std::error_code ignored;
        std::filesystem::remove(it->second, ignored);
        files.erase(it);
    }
    if (state.forceFcloseFailure)
    {
        return EOF;
    }
    return rc;
}
}  // namespace EditorTestIo

TEST_CASE("FieldMetadataHelper hashes long field names without signed overflow UB")
{
    struct DummyStruct
    {
        BYTE DamageMin;
    };
    DummyStruct      dummy{42};
    const char*      displaySlot = "MinDamage";
    RecordingColumns cols;
    int              colIdx        = 0;
    bool             rowInteracted = false;

    const char* fieldNames[] = {"DamageMin", "SuccessfulBlocking", "RequireStrength", "Level", "", nullptr};
    for (const char* name : fieldNames)
    {
        FieldDescriptor<DummyStruct> desc{name, &displaySlot, EFieldType::Byte, offsetof(DummyStruct, DamageMin), 60.0f};
        RenderFieldByDescriptor(desc, &cols, dummy, colIdx, 0, rowInteracted, true, 30);

        const int expectedId = static_cast<int>(ReferenceUnsignedHash(name));
        CHECK(cols.lastUniqueId == expectedId);
        CHECK(cols.lastDisplay == displaySlot);
    }
}

TEST_CASE("ChangeTracker::CompareWideString handles non-null-terminated fixed buffers safely")
{
    // Exact-size heap allocations let ASan catch any over-read past MAX_ITEM_NAME / MAX_SKILL_NAME.
    std::vector<wchar_t> oldItemName(MAX_ITEM_NAME, L'A');
    std::vector<wchar_t> newItemName(MAX_ITEM_NAME, L'A');

    std::stringstream changes;
    bool              changed = false;
    ChangeTracker::CompareWideString("Name", oldItemName.data(), newItemName.data(), changes, changed, MAX_ITEM_NAME);
    CHECK_FALSE(changed);
    CHECK(changes.str().empty());

    newItemName[MAX_ITEM_NAME - 1] = L'B';
    ChangeTracker::CompareWideString("Name", oldItemName.data(), newItemName.data(), changes, changed, MAX_ITEM_NAME);
    CHECK(changed);
    const std::string expectedOld(MAX_ITEM_NAME, 'A');
    std::string       expectedNew(MAX_ITEM_NAME, 'A');
    expectedNew[MAX_ITEM_NAME - 1] = 'B';
    CHECK(changes.str() == "  Name: \"" + expectedOld + "\" -> \"" + expectedNew + "\"\n");
}

TEST_CASE("ChangeTracker::CompareWideString handles empty, null, and oversized UTF-8 inputs safely")
{
    std::stringstream changes;
    bool              changed = false;
    ChangeTracker::CompareWideString("Name", nullptr, L"", changes, changed, MAX_SKILL_NAME);
    CHECK_FALSE(changed);

    ChangeTracker::CompareWideString("Name", L"", L"Twisting Slash", changes, changed, MAX_SKILL_NAME);
    CHECK(changed);
    CHECK(changes.str() == "  Name: \"\" -> \"Twisting Slash\"\n");

    // 400 CJK characters expand to 1200 UTF-8 bytes (> 1023), triggering WideCharToMultiByte failure.
    std::wstring      oversized(400, L'\u5251');
    std::stringstream overflowChanges;
    bool              overflowChanged = false;
    ChangeTracker::CompareWideString("Name", L"Short", oversized.c_str(), overflowChanges, overflowChanged, 400);
    CHECK(overflowChanged);
    CHECK(overflowChanges.str() == "  Name: [UTF-8 conversion failed]\n");
}

TEST_CASE("ItemDataExportAsCSV propagates fprintf, ferror, and fclose failures while closing handle")
{
    ResetTestTables();
    wchar_t path[] = L"items.csv";

    EditorTestIo::Reset();
    CHECK(ItemDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().openCalls == 1);
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().failFprintfOnCall = 1;  // BOM write fails
    CHECK_FALSE(ItemDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().failFprintfOnCall = 4;  // Mid-row field write fails
    CHECK_FALSE(ItemDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().forceFerror = true;
    CHECK_FALSE(ItemDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().forceFcloseFailure = true;
    CHECK_FALSE(ItemDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);
}

TEST_CASE("SkillDataExportAsCSV propagates write/flush failures and logs failure instead of success")
{
    ResetTestTables();
    wchar_t path[] = L"skills.csv";

    EditorTestIo::Reset();
    CHECK(SkillDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);
    CHECK(EditorTestIo::State().lastLogMessage.find("Successfully exported") != std::string::npos);

    EditorTestIo::Reset();
    EditorTestIo::State().failFprintfOnCall = 2;  // Header write fails
    CHECK_FALSE(SkillDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);
    CHECK(EditorTestIo::State().lastLogMessage.find("Failed") != std::string::npos);

    EditorTestIo::Reset();
    EditorTestIo::State().forceFerror = true;
    CHECK_FALSE(SkillDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);
    CHECK(EditorTestIo::State().lastLogMessage.find("Failed") != std::string::npos);

    EditorTestIo::Reset();
    EditorTestIo::State().forceFcloseFailure = true;
    CHECK_FALSE(SkillDataExportAsCSV::ExportToCsv(path));
    CHECK(EditorTestIo::State().closeCalls == 1);
    CHECK(EditorTestIo::State().lastLogMessage.find("Failed") != std::string::npos);
}

TEST_CASE("S6E3 item and skill exporters propagate WriteBuffer and fclose flush failures")
{
    ResetTestTables();
    wchar_t itemPath[]  = L"item_s6e3.bmd";
    wchar_t skillPath[] = L"skill_s6e3.bmd";

    EditorTestIo::Reset();
    CHECK(ItemDataExportS6E3::SaveLegacy(itemPath));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().failWriteBuffer = true;
    CHECK_FALSE(ItemDataExportS6E3::SaveLegacy(itemPath));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().forceFcloseFailure = true;
    CHECK_FALSE(ItemDataExportS6E3::SaveLegacy(itemPath));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    CHECK(SkillDataExportS6E3::SaveLegacy(skillPath));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().failWriteBuffer = true;
    CHECK_FALSE(SkillDataExportS6E3::SaveLegacy(skillPath));
    CHECK(EditorTestIo::State().closeCalls == 1);

    EditorTestIo::Reset();
    EditorTestIo::State().forceFcloseFailure = true;
    CHECK_FALSE(SkillDataExportS6E3::SaveLegacy(skillPath));
    CHECK(EditorTestIo::State().closeCalls == 1);
}

// 职责：声明编辑器存盘入口、备份协议及不依赖记录类型的读取接口。
// 入口：CommonDataSaver::SaveData 与 CreateBackup。
// 上游：各编辑器数据处理器填充 SaveConfig。
// 下游：CommonDataSaver.cpp 和模板专用 CommonDataSaver.inl。
// 不变量：保留原有新旧定长记录识别和最多十份备份策略。
#pragma once

#ifdef _EDITOR

#include <string>
#include <memory>
#include <functional>

namespace Data::EditorSave
{
struct OriginalRecords
{
    std::unique_ptr<BYTE[]> bytes;
    std::size_t recordSize;
    bool legacy;
};

OriginalRecords ReadOriginalRecords(const wchar_t* fileName, std::size_t recordSize,
    std::size_t itemCount, std::size_t legacyRecordSize);
}

// Generic Data Saving Operations
class CommonDataSaver
{
public:
    // Create a backup of the file before saving
    static bool CreateBackup(const wchar_t* fileName);

    // Generic save configuration
    template <typename TRuntime, typename TFile> struct SaveConfig
    {
        // File I/O
        const wchar_t* fileName;
        size_t         itemCount;

        // Data pointers
        const TRuntime* runtimeData;  // Current in-memory data

        // Conversion functions
        std::function<void(TFile&, const TRuntime&)> convertToFile;    // Runtime -> File format
        std::function<void(TRuntime&, const TFile&)> convertFromFile;  // File -> Runtime format

        // Legacy format support (optional)
        size_t legacyFileStructSize = 0;  // Set to sizeof(legacy struct) if legacy support needed
        std::function<void(TRuntime&, BYTE*, size_t)> convertFromFileLegacy;  // Legacy file -> Runtime

        // Encryption/Decryption (optional, can be nullptr for no encryption)
        std::function<void(BYTE*, std::size_t)> encryptBuffer;  // Called once on entire buffer
        std::function<void(BYTE*, std::size_t)> decryptBuffer;  // Called once on entire buffer
        std::function<void(BYTE*, std::size_t)> encryptRecord;  // Called per-record (like BuxConvert)
        std::function<void(BYTE*, std::size_t)> decryptRecord;  // Called per-record (like BuxConvert)

        // Checksum (optional)
        std::function<DWORD(BYTE*, std::size_t)> generateChecksum;

        // Change tracking (optional)
        std::function<void(const TRuntime&, const TRuntime&, std::stringstream&, bool&)> compareItems;
        std::function<std::string(int, const TRuntime&)>                                 getItemName;

        // Change log output
        std::string* outChangeLog = nullptr;
    };

    // Generic save method
    template <typename TRuntime, typename TFile> static bool SaveData(const SaveConfig<TRuntime, TFile>& config);

private:
    static constexpr int MaxBackups = 10;

    static void SplitPath(const wchar_t* fileName, std::wstring& outDir, std::wstring& outBaseName);

    static bool BuildBackupName(const wchar_t* fileName, int backupNumber, wchar_t* outBackupName,
                                size_t outBackupNameChars);
    static bool BuildTempBackupName(const wchar_t* fileName, wchar_t* outTempBackupName, size_t outTempBackupNameChars);

    static void EnsureMaxBackupsAfterSuccess(const wchar_t* fileName);  // prune only after temp is created
    static int  GetNextBackupNumber(const wchar_t* fileName);

    static bool MatchesBackupPattern(const wchar_t* fileName, const WIN32_FIND_DATAW& fd);
};

// Template implementation (must be in header)
#include "CommonDataSaver.inl"

#endif  // _EDITOR

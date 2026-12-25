// 职责：提供编辑器存盘的运行时记录到文件记录转换模板。
// 入口：CommonDataSaver::SaveData。
// 上游：由各数据处理器提供记录转换与加解密回调。
// 下游：CommonDataSaver.cpp 执行不依赖记录类型的文件定位和比较读取。
// 不变量：保留逐记录加密、可选整包加密及校验和顺序。
#pragma once

#ifdef _EDITOR

#include <sstream>
#include <vector>

namespace Data::EditorSave
{
OriginalRecords ReadVerifiedOriginalRecords(const wchar_t* fileName, std::size_t recordSize, std::size_t itemCount,
                                            std::size_t legacyRecordSize,
                                            const std::function<DWORD(BYTE*, std::size_t)>& generateChecksum);
}

template <typename TRuntime, typename TFile>
std::unique_ptr<TRuntime[]>
LoadOriginalDataForComparison(const typename CommonDataSaver::SaveConfig<TRuntime, TFile>& config,
                              size_t fileStructSize, size_t itemCount)
{
    const auto legacyRecordSize = config.convertFromFileLegacy ? config.legacyFileStructSize : 0;
    const auto source           = Data::EditorSave::ReadVerifiedOriginalRecords(
        config.fileName, fileStructSize, itemCount, legacyRecordSize, config.generateChecksum);
    if (!source.bytes)
        return nullptr;

    auto originalData = std::make_unique<TRuntime[]>(itemCount);
    if (itemCount > 0)
    {
        memset(originalData.get(), 0, sizeof(TRuntime) * itemCount);
    }

    const auto actualStructSize = source.recordSize;

    if (config.decryptBuffer)
    {
        config.decryptBuffer(source.bytes.get(), actualStructSize * itemCount);
    }

    // Decrypt and convert per-record
    BYTE* pSeek = source.bytes.get();
    for (size_t i = 0; i < itemCount; i++)
    {
        if (config.decryptRecord)
        {
            config.decryptRecord(pSeek, actualStructSize);
        }

        if (source.legacy)
        {
            config.convertFromFileLegacy(originalData[i], pSeek, actualStructSize);
        }
        else
        {
            TFile fileStruct;
            memset(&fileStruct, 0, fileStructSize);
            memcpy(&fileStruct, pSeek, actualStructSize);
            config.convertFromFile(originalData[i], fileStruct);
        }

        pSeek += actualStructSize;
    }

    return originalData;
}

// Helper: Convert runtime data to file format and track changes
template <typename TRuntime, typename TFile>
std::unique_ptr<BYTE[]>
ConvertToFileFormatAndTrackChanges(const typename CommonDataSaver::SaveConfig<TRuntime, TFile>& config,
                                   const TRuntime* originalData, size_t fileStructSize, size_t itemCount,
                                   int& outChangeCount, std::stringstream& outChangeLog)
{
    auto  buffer   = std::make_unique<BYTE[]>(fileStructSize * itemCount);
    BYTE* pSeek    = buffer.get();
    outChangeCount = 0;

    for (size_t i = 0; i < itemCount; i++)
    {
        TFile fileStruct;
        memset(&fileStruct, 0, fileStructSize);

        // Convert runtime to file format
        config.convertToFile(fileStruct, config.runtimeData[i]);

        // Track changes if comparison is enabled
        if (originalData && config.compareItems)
        {
            bool              changed = false;
            std::stringstream itemChanges;

            config.compareItems(originalData[i], config.runtimeData[i], itemChanges, changed);

            if (changed)
            {
                std::string itemName =
                    config.getItemName ? config.getItemName((int)i, config.runtimeData[i]) : std::to_string(i);
                outChangeLog << "[" << i << "] " << itemName << "\n" << itemChanges.str();
                outChangeCount++;
            }
        }

        // Encrypt per-record if needed (like BuxConvert)
        if (config.encryptRecord)
        {
            config.encryptRecord((BYTE*)&fileStruct, fileStructSize);
        }

        memcpy(pSeek, &fileStruct, fileStructSize);
        pSeek += fileStructSize;
    }

    return buffer;
}

// Helper: Write buffer to file with optional checksum
template <typename TRuntime, typename TFile>
bool WriteBufferToFile(const typename CommonDataSaver::SaveConfig<TRuntime, TFile>& config, BYTE* buffer,
                       size_t bufferSize)
{
    // Encrypt entire buffer if needed
    if (config.encryptBuffer)
    {
        config.encryptBuffer(buffer, bufferSize);
    }

    // Generate checksum if needed
    DWORD checksum = 0;
    if (config.generateChecksum)
    {
        checksum = config.generateChecksum(buffer, bufferSize);
    }

    // Create backup before truncating the target file
    if (!CommonDataSaver::CreateBackup(config.fileName))
    {
        return false;
    }

    // Open file for writing
    FILE* fp = _wfopen(config.fileName, L"wb");
    if (fp == NULL)
    {
        return false;
    }

    // Write buffer
    if (bufferSize > 0 && fwrite(buffer, bufferSize, 1, fp) != 1)
    {
        fclose(fp);
        return false;
    }

    // Write checksum if needed
    if (config.generateChecksum)
    {
        if (fwrite(&checksum, sizeof(DWORD), 1, fp) != 1)
        {
            fclose(fp);
            return false;
        }
    }

    if (fclose(fp) != 0)
    {
        return false;
    }
    return true;
}

// Generic helper: Create standard save configuration with BuxConvert encryption
template <typename TRuntime, typename TFile>
typename CommonDataSaver::SaveConfig<TRuntime, TFile>
CreateStandardSaveConfig(const wchar_t* fileName, size_t itemCount, const TRuntime* runtimeData,
                         std::function<void(TFile&, const TRuntime&)> convertToFile,
                         std::function<void(TRuntime&, const TFile&)> convertFromFile,
                         std::function<void(const TRuntime&, const TRuntime&, std::stringstream&, bool&)> compareItems,
                         std::function<std::string(int, const TRuntime&)> getItemName, DWORD checksumKey,
                         std::string* outChangeLog)
{
    typename CommonDataSaver::SaveConfig<TRuntime, TFile> config;

    config.fileName    = fileName;
    config.itemCount   = itemCount;
    config.runtimeData = runtimeData;

    // Conversion functions
    config.convertToFile   = convertToFile;
    config.convertFromFile = convertFromFile;

    // Encryption: BuxConvert per-record (standard for all MU data files)
    config.encryptRecord = [](BYTE* buffer, std::size_t size) { BuxConvert(buffer, size); };

    config.decryptRecord = [](BYTE* buffer, std::size_t size) { BuxConvert(buffer, size); };

    // Checksum with data-type-specific key
    config.generateChecksum = [checksumKey](BYTE* buffer, std::size_t size) -> DWORD {
        return GenerateCheckSum2(buffer, static_cast<DWORD>(size), checksumKey);
    };

    // Change tracking
    if (outChangeLog)
    {
        config.compareItems = compareItems;
        config.getItemName  = getItemName;
        config.outChangeLog = outChangeLog;
    }

    return config;
}

// Main save orchestrator
template <typename TRuntime, typename TFile> bool CommonDataSaver::SaveData(const SaveConfig<TRuntime, TFile>& config)
{
    const size_t fileStructSize = sizeof(TFile);
    const size_t itemCount      = config.itemCount;

    // Load original file for comparison if change tracking is requested
    std::unique_ptr<TRuntime[]> originalData;
    if (config.outChangeLog && config.compareItems)
    {
        originalData = LoadOriginalDataForComparison<TRuntime, TFile>(config, fileStructSize, itemCount);
    }

    // Convert runtime data to file format and track changes
    std::stringstream changeLog;
    int               changeCount = 0;
    auto buffer = ConvertToFileFormatAndTrackChanges<TRuntime, TFile>(config, originalData.get(), fileStructSize,
                                                                      itemCount, changeCount, changeLog);

    // Skip saving if no changes detected
    if (originalData && changeCount == 0)
    {
        if (config.outChangeLog)
        {
            *config.outChangeLog = "No changes detected.\n";
        }
        return false;
    }

    // Write to file
    bool success = WriteBufferToFile<TRuntime, TFile>(config, buffer.get(), fileStructSize * itemCount);

    if (!success)
    {
        return false;
    }

    // Generate change log
    if (originalData && config.outChangeLog && changeCount > 0)
    {
        *config.outChangeLog =
            "=== Changes (" + std::to_string(changeCount) + " items modified) ===\n" + changeLog.str();
    }

    return true;
}

#endif  // _EDITOR

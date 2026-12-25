// 职责：实现无头加载器测试所需的 DataFileIO 测试替身、加解密与 UTF-8 转换桩。
// 入口：供 ItemDataLoader.cpp、SkillDataLoader.cpp 与 DataHandler 链接使用。
// 协作者：data_loader_stubs.h、Data/DataHandler/DataFileIO.h。
// 不变量：ReadBuffer 失败分支与生产 DataFileIO.cpp 一致，内部调用一次 ShowErrorAndExit。
#include "stdafx.h"
#include "data_loader_stubs.h"

#include "Data/DataHandler/DataFileIO.h"
#include "Data/GameData/ItemData/ItemStructs.h"
#include "Data/GameData/SkillData/SkillStructs.h"
#include "Data/Translation/MultiLanguage.h"

#include <algorithm>
#include <memory>

ITEM_ATTRIBUTE*  ItemAttribute  = nullptr;
SKILL_ATTRIBUTE* SkillAttribute = nullptr;
HWND             g_hWnd         = nullptr;

CMultiLanguage* CMultiLanguage::ms_Singleton = nullptr;

DataLoaderTestState& GetDataLoaderTestState()
{
    static DataLoaderTestState state;
    return state;
}

void ResetDataLoaderTestState()
{
    auto& state                  = GetDataLoaderTestState();
    state.errorMessages.clear();
    state.editorLogs.clear();
    state.forceReadBufferFailure = false;
    state.forceChecksumMismatch  = false;
}

void BuxConvert(BYTE* Buffer, int Size)
{
    static constexpr BYTE kBuxCode[3] = {0xFC, 0xCF, 0xAB};
    for (int i = 0; i < Size; ++i)
    {
        Buffer[i] ^= kBuxCode[i % 3];
    }
}

DWORD GenerateCheckSum2(const BYTE* pbyBuffer, int dwSize, WORD wKey)
{
    DWORD dwKey       = static_cast<DWORD>(wKey);
    DWORD dwResult    = static_cast<DWORD>(wKey) << 9;
    const int blocks  = dwSize / 4;
    for (int i = 0; i < blocks; ++i)
    {
        DWORD dwTemp = 0;
        std::memcpy(&dwTemp, pbyBuffer + i * 4, sizeof(DWORD));
        if (((i * 4 + wKey) % 2) == 0)
        {
            dwResult ^= dwTemp;
        }
        else
        {
            dwResult += dwTemp;
        }
        if ((i % 16) == 0)
        {
            dwResult ^= (dwKey + dwResult) >> (((i * 4) % 8) + 1);
        }
    }
    return dwResult;
}

int32_t CMultiLanguage::ConvertFromUtf8Buffer(wchar_t* target, size_t targetCapacity, const char* source,
                                              int maxSourceLength)
{
    if (target == nullptr || source == nullptr || targetCapacity == 0)
    {
        return 0;
    }
    size_t srcLen = 0;
    if (maxSourceLength >= 0)
    {
        const size_t limit = static_cast<size_t>(maxSourceLength);
        while (srcLen < limit && source[srcLen] != '\0')
        {
            ++srcLen;
        }
    }
    else
    {
        srcLen = std::strlen(source);
    }
    const size_t copyCount = std::min(srcLen, targetCapacity - 1);
    for (size_t i = 0; i < copyCount; ++i)
    {
        target[i] = static_cast<wchar_t>(static_cast<unsigned char>(source[i]));
    }
    target[copyCount] = L'\0';
    return static_cast<int32_t>(copyCount);
}

int32_t CMultiLanguage::ConvertToUtf8(char* target, const wchar_t* source, int maxSourceLength)
{
    if (target == nullptr || source == nullptr || maxSourceLength <= 0)
    {
        return 0;
    }
    const size_t limit = static_cast<size_t>(maxSourceLength - 1);
    size_t       i     = 0;
    while (i < limit && source[i] != L'\0')
    {
        target[i] = static_cast<char>(source[i] & 0x7F);
        ++i;
    }
    target[i] = '\0';
    return static_cast<int32_t>(i);
}

namespace DataFileIO
{
std::unique_ptr<BYTE[]> ReadBuffer(FILE* fp, const IOConfig& config, DWORD* outChecksum)
{
    if (GetDataLoaderTestState().forceReadBufferFailure)
    {
        ShowErrorAndExit(L"Failed to read data from file");
        return nullptr;
    }
    if (fp == nullptr || config.itemSize <= 0 || config.itemCount <= 0)
    {
        ShowErrorAndExit(L"Invalid data file buffer configuration");
        return nullptr;
    }

    const size_t bufferSize = static_cast<size_t>(config.itemSize) * static_cast<size_t>(config.itemCount);
    auto         buffer     = std::make_unique<BYTE[]>(bufferSize);
    if (std::fread(buffer.get(), bufferSize, 1, fp) != 1)
    {
        ShowErrorAndExit(L"Failed to read data from file");
        return nullptr;
    }
    if (outChecksum != nullptr && std::fread(outChecksum, sizeof(DWORD), 1, fp) != 1)
    {
        ShowErrorAndExit(L"Failed to read checksum from file");
        return nullptr;
    }
    return buffer;
}

bool VerifyChecksum(const BYTE* buffer, const IOConfig& config, DWORD expectedChecksum)
{
    if (GetDataLoaderTestState().forceChecksumMismatch || buffer == nullptr)
    {
        return false;
    }
    const int bufferSize = config.itemSize * config.itemCount;
    return GenerateCheckSum2(buffer, bufferSize, config.checksumKey) == expectedChecksum;
}

void DecryptBuffer(BYTE* buffer, const IOConfig& config)
{
    if (!config.decryptRecord || buffer == nullptr)
    {
        return;
    }
    BYTE* pSeek = buffer;
    for (int i = 0; i < config.itemCount; ++i)
    {
        config.decryptRecord(pSeek, config.itemSize);
        pSeek += config.itemSize;
    }
}

void ShowErrorAndExit(const wchar_t* message)
{
    GetDataLoaderTestState().errorMessages.emplace_back(message != nullptr ? message : L"");
}
}  // namespace DataFileIO

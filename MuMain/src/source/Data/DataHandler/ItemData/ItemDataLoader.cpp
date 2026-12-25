#include "stdafx.h"

#include "ItemDataLoader.h"
#include "Data/DataHandler/DataFileIO.h"
#include "Data/GameData/ItemData/ItemStructs.h"
#include "Core/Globals/_struct.h"
#include "Core/Globals/_define.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Data/Translation/MultiLanguage.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include <cstddef>
#include <sstream>

#ifdef _EDITOR
#include "UI/Console/MuEditorConsoleUI.h"
#include "Core/Utilities/StringUtils.h"
#endif

// External references
extern ITEM_ATTRIBUTE* ItemAttribute;

bool ItemDataLoader::Load(wchar_t* fileName)
{
    if (fileName == nullptr)
    {
        DataFileIO::ShowErrorAndExit(L"Item file path is null.");
        return false;
    }

    FILE* fp = _wfopen(fileName, L"rb");
    if (fp == NULL)
    {
        std::wstringstream ss;
        ss << fileName << L" - File not exist.";
        DataFileIO::ShowErrorAndExit(ss.str().c_str());
        return false;
    }

    // Get file size to determine structure version
    fseek(fp, 0, SEEK_END);
    long fileSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    const int  LegacySize         = sizeof(ITEM_ATTRIBUTE_FILE_LEGACY);
    const int  NewSize            = sizeof(ITEM_ATTRIBUTE_FILE);
    const long expectedLegacySize = LegacySize * MAX_ITEM + sizeof(DWORD);
    const long expectedNewSize    = NewSize * MAX_ITEM + sizeof(DWORD);

    bool isLegacyFormat = (fileSize == expectedLegacySize);
    bool isNewFormat    = (fileSize == expectedNewSize);
    bool success        = false;

    // #32: reject a file whose size matches neither known exact format; a
    // truncated or oversized blob must not be parsed against MAX_ITEM.
    if (!isLegacyFormat && !isNewFormat)
    {
        fclose(fp);
        std::wstringstream ss;
        ss << fileName << L" - Invalid item file size (" << fileSize << L" bytes; expected "
           << expectedLegacySize << L" or " << expectedNewSize << L" bytes).";
        DataFileIO::ShowErrorAndExit(ss.str().c_str());
        return false;
    }

#ifdef _EDITOR
    if (isLegacyFormat)
    {
        g_MuEditorConsoleUI.LogEditor("Detected legacy item format (30-byte names)");
    }
#endif

    if (isLegacyFormat)
    {
        success = LoadLegacyFormat(fp, fileSize);
    }
    else
    {
        success = LoadNewFormat(fp, fileSize);
    }

    fclose(fp);

#ifdef _EDITOR
    if (success)
    {
        // Count non-empty items (items with names)
        int itemCount = 0;
        for (int i = 0; i < MAX_ITEM; i++)
        {
            if (ItemAttribute[i].Name[0] != L'\0')
            {
                itemCount++;
            }
        }

        std::wstringstream successMsg;
        successMsg << L"Loaded " << itemCount << L" items from " << fileName;
        g_MuEditorConsoleUI.LogEditor(StringUtils::WideToNarrow(successMsg.str().c_str()));
    }
#endif

    return success;
}

template <typename TFileFormat> bool ItemDataLoader::LoadFormat(FILE* fp, const wchar_t* formatName)
{
    const int Size = sizeof(TFileFormat);

    // Configure I/O
    DataFileIO::IOConfig config;
    config.itemSize      = Size;
    config.itemCount     = MAX_ITEM;
    config.checksumKey   = 0xE2F1;
    config.decryptRecord = [](BYTE* data, int size) { BuxConvert(data, size); };

    // Read buffer and checksum (ReadBuffer reports any I/O error via ShowErrorAndExit)
    DWORD dwCheckSum;
    auto  buffer = DataFileIO::ReadBuffer(fp, config, &dwCheckSum);
    if (!buffer)
    {
        return false;
    }

    // Verify checksum
    if (!DataFileIO::VerifyChecksum(buffer.get(), config, dwCheckSum))
    {
        std::wstringstream ss;
        ss << L"Item file corrupted (" << formatName << L").";
        DataFileIO::ShowErrorAndExit(ss.str().c_str());
        return false;
    }

    // Decrypt buffer
    DataFileIO::DecryptBuffer(buffer.get(), config);

    // Copy items
    BYTE* pSeek = buffer.get();
    for (int i = 0; i < MAX_ITEM; i++)
    {
        // Normalize raw TwoHand byte to 0/1 before copying into TFileFormat to avoid bool UB.
        pSeek[offsetof(TFileFormat, TwoHand)] = (pSeek[offsetof(TFileFormat, TwoHand)] != 0) ? 1 : 0;
        TFileFormat source;
        memcpy(&source, pSeek, sizeof(source));
        CopyItemAttributeFromSource(ItemAttribute[i], source);
        pSeek += Size;
    }

    return true;
}

bool ItemDataLoader::LoadLegacyFormat(FILE* fp, long fileSize)
{
    return LoadFormat<ITEM_ATTRIBUTE_FILE_LEGACY>(fp, L"legacy format");
}

bool ItemDataLoader::LoadNewFormat(FILE* fp, long fileSize)
{
    return LoadFormat<ITEM_ATTRIBUTE_FILE>(fp, L"new format");
}
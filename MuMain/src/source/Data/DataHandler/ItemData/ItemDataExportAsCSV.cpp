#include "stdafx.h"

#ifdef _EDITOR

#include "ItemDataExportAsCSV.h"
#include "Core/Globals/_struct.h"
#include "Core/Globals/_define.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Data/GameData/ItemData/ItemFieldDefs.h"
#include "Core/Utilities/StringUtils.h"
#include <string>

// External references
extern ITEM_ATTRIBUTE* ItemAttribute;

// X-Macro helpers for CSV generation
#define CSV_HEADER_SIMPLE(name, type, arraySize, width, i18nName)               "," #name
#define CSV_HEADER_ARRAY(nameWithIndex, baseName, index, type, width, i18nName) "," #nameWithIndex

// Complete CSV header with Index and Name
#define CSV_FULL_HEADER "Index,Name" ITEM_FIELDS_SIMPLE(CSV_HEADER_SIMPLE) ITEM_FIELDS_ARRAYS(CSV_HEADER_ARRAY)

// Helper to print field values (handles bool conversion)
#define PRINT_FIELD_Bool(item, name) (fprintf(csvFp, ",%d", (item).name ? 1 : 0) >= 0)
#define PRINT_FIELD_Byte(item, name) (fprintf(csvFp, ",%d", (item).name) >= 0)
#define PRINT_FIELD_Word(item, name) (fprintf(csvFp, ",%d", (item).name) >= 0)
#define PRINT_FIELD_Int(item, name)  (fprintf(csvFp, ",%d", (item).name) >= 0)

#define CSV_PRINT_SIMPLE(name, type, arraySize, width, i18nName) writeOk = writeOk && PRINT_FIELD_##type(item, name);
#define CSV_PRINT_ARRAY(nameWithIndex, baseName, index, type, width, i18nName) \
    writeOk = writeOk && (fprintf(csvFp, ",%d", item.baseName[index]) >= 0);

namespace
{
std::string EscapeCsvField(const std::string& utf8Value)
{
    std::string escaped;
    escaped.reserve(utf8Value.size() + 2);
    for (const char c : utf8Value)
    {
        if (c == '"')
        {
            escaped += "\"\"";
        }
        else if (c == '\r')
        {
            continue;
        }
        else if (c == '\n')
        {
            escaped += ' ';
        }
        else
        {
            escaped += c;
        }
    }
    return escaped;
}
}  // namespace

bool ItemDataExportAsCSV::ExportToCsv(wchar_t* fileName)
{
    FILE* csvFp = _wfopen(fileName, L"w");
    if (!csvFp)
    {
        return false;
    }

    // Write BOM for UTF-8 and CSV header using X-macros
    bool writeOk = (fprintf(csvFp, "\xEF\xBB\xBF") >= 0) && (fprintf(csvFp, CSV_FULL_HEADER "\n") >= 0);

    for (int i = 0; writeOk && i < MAX_ITEM; i++)
    {
        // Only export items with names
        if (ItemAttribute[i].Name[0] == 0)
        {
            continue;
        }

        // Convert wide char name to UTF-8 and escape for RFC 4180 single-line CSV
        const std::string escapedName = EscapeCsvField(StringUtils::WideToNarrow(ItemAttribute[i].Name));

        // Print index and name
        writeOk = writeOk && (fprintf(csvFp, "%d,\"%s\"", i, escapedName.c_str()) >= 0);

        // Print all fields using X-macros
        ITEM_ATTRIBUTE& item = ItemAttribute[i];
        ITEM_FIELDS_SIMPLE(CSV_PRINT_SIMPLE)
        ITEM_FIELDS_ARRAYS(CSV_PRINT_ARRAY)

        writeOk = writeOk && (fprintf(csvFp, "\n") >= 0);
    }

    const bool streamHadError = (ferror(csvFp) != 0);
    const bool closeOk        = (fclose(csvFp) == 0);
    return writeOk && !streamHadError && closeOk;
}

#endif  // _EDITOR

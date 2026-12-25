#pragma once

#include "Core/Platform/WinCompat.h"
#include "Data/Translation/MultiLanguage.h"

#include <cstddef>
#include <cstring>

// Forward declarations for constants
#ifndef MAX_CLASS
#define MAX_CLASS 7
#endif

#ifndef MAX_RESISTANCE
#define MAX_RESISTANCE 7
#endif

#ifndef MAX_ITEM_NAME
#define MAX_ITEM_NAME 50
#endif

// Include X-macro field definitions (single source of truth)
#include "ItemFieldDefs.h"

// Legacy file format structure (S6E3) with 30-byte name
// Used for backward compatibility with old BMD files
typedef struct
{
    char Name[30];
    ITEM_ATTRIBUTE_FIELDS
} ITEM_ATTRIBUTE_FILE_LEGACY;

static_assert(sizeof(ITEM_ATTRIBUTE_FILE_LEGACY) == 84,
              "ITEM_ATTRIBUTE_FILE_LEGACY wire size must remain 84 bytes");

// Current file format structure with MAX_ITEM_NAME byte name
// Used for reading/writing BMD files
typedef struct
{
    char Name[MAX_ITEM_NAME];
    ITEM_ATTRIBUTE_FIELDS
} ITEM_ATTRIBUTE_FILE;

static_assert(sizeof(ITEM_ATTRIBUTE_FILE) == 104,
              "ITEM_ATTRIBUTE_FILE wire size must remain 104 bytes");

// Runtime structure with wide-character name
// Used in-memory during gameplay
typedef struct
{
    wchar_t Name[MAX_ITEM_NAME];
    ITEM_ATTRIBUTE_FIELDS
} ITEM_ATTRIBUTE;

// ============================================================================
// COPY HELPERS (replaces ItemAttributeHelpers.h)
// ============================================================================

// Generate field copy statements from X-macro
#define COPY_FIELD(name, type, arraySize, width, i18nName) (dest).name = (source).name;

// Macro to copy all non-name fields from source to dest
#define COPY_ITEM_ATTRIBUTE_FIELDS(dest, source) \
    do \
    { \
        ITEM_FIELDS_SIMPLE(COPY_FIELD) \
        memcpy((dest).RequireClass, (source).RequireClass, sizeof((source).RequireClass)); \
        memcpy((dest).Resistance, (source).Resistance, sizeof((source).Resistance)); \
    } while (0)

// Helper template to copy from file structure to runtime structure
// Requires: #include "Data/Translation/MultiLanguage.h"
template <typename TSource> inline void CopyItemAttributeFromSource(ITEM_ATTRIBUTE& dest, const TSource& rawSource)
{
    static_assert(sizeof(rawSource.TwoHand) == 1, "TwoHand wire field must be 1 byte");
    unsigned char rawBytes[sizeof(TSource)]{};
    memcpy(rawBytes, &rawSource, sizeof(rawBytes));
    const size_t twoHandOffset = offsetof(TSource, TwoHand);
    rawBytes[twoHandOffset]    = (rawBytes[twoHandOffset] != 0) ? 1 : 0;

    TSource source{};
    memcpy(&source, rawBytes, sizeof(source));
    CMultiLanguage::ConvertFromUtf8(dest.Name, source.Name, static_cast<int>(sizeof(source.Name)));
    COPY_ITEM_ATTRIBUTE_FIELDS(dest, source);
}

// Helper template to copy from runtime structure to file structure
// Requires: #include "Data/Translation/MultiLanguage.h"
template <typename TDest> inline void CopyItemAttributeToDestination(TDest& dest, const ITEM_ATTRIBUTE& source)
{
    CMultiLanguage::ConvertToUtf8(dest.Name, source.Name, sizeof(dest.Name));
    COPY_ITEM_ATTRIBUTE_FIELDS(dest, source);
}

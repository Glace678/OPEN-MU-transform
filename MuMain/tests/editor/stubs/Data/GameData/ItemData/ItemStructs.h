// Responsibility: Minimal legacy item struct stub for S6E3 exporter tests.
// Entry: Included by ItemDataExportS6E3.cpp via target-local stubs/.
// Invariant: Fixed POD layout suitable for CopyItemAttributeToDestination stub.
#pragma once

#include "Core/Globals/_struct.h"

struct ITEM_ATTRIBUTE_FILE_LEGACY
{
    char Name[MAX_ITEM_NAME];
    BYTE Level;
};

void CopyItemAttributeToDestination(ITEM_ATTRIBUTE_FILE_LEGACY& dest, const ITEM_ATTRIBUTE& src);

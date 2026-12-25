// Responsibility: Minimal ITEM_ATTRIBUTE and SKILL_ATTRIBUTE structs built from real FieldDefs.
// Entry: Included by exporter TUs via target-local stubs/.
// Invariant: Field sets match real ItemFieldDefs.h and SkillFieldDefs.h X-macros.
#pragma once

#include "Core/Globals/_define.h"
#include "Core/Platform/WinCompat.h"
#include "Data/GameData/ItemData/ItemFieldDefs.h"
#include "Data/GameData/SkillData/SkillFieldDefs.h"

struct ITEM_ATTRIBUTE
{
    wchar_t Name[MAX_ITEM_NAME];
    ITEM_ATTRIBUTE_FIELDS
};

struct SKILL_ATTRIBUTE
{
    wchar_t Name[MAX_SKILL_NAME];
    SKILL_ATTRIBUTE_FIELDS
};

// Responsibility: Minimal legacy skill struct stub for S6E3 exporter tests.
// Entry: Included by SkillDataExportS6E3.cpp via target-local stubs/.
// Invariant: Fixed POD layout suitable for CopySkillAttributeToDestination stub.
#pragma once

#include "Core/Globals/_struct.h"

struct SKILL_ATTRIBUTE_FILE_LEGACY
{
    char Name[MAX_SKILL_NAME];
    WORD Level;
};

void CopySkillAttributeToDestination(SKILL_ATTRIBUTE_FILE_LEGACY& dest, const SKILL_ATTRIBUTE& src);
